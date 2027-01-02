#!/usr/bin/env python3
"""gate.py IMAGE [WORKDIR] - what comes out of the sound card?

Starts the amd64 disk image in QEMU with Intel HD Audio, lets it play tones of
many formats and rates, several at once, with changes of volume, and looks at
the file in which QEMU writes what it hears: right notes, right loudness, right
length, and nothing else - no clicks, no gaps.  Then the same while the
computer is busy, with the driver restarted, and test136.

Needs qemu and numpy.  Run from the top of the minix tree.
"""
import os
import subprocess
import sys
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

RATE = 48000
bad = 0


def check(ok, what):
    global bad
    print("SOUND: %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    bad += not ok
    return ok


def tone(path, hz, rate, chans, bits, seconds, level=0.5, right=None):
    """A WAVE file; hz is that of the left side, right that of the other."""
    t = np.arange(int(rate * seconds)) / rate
    fade = np.minimum(1, np.minimum(t, t[::-1]) / 0.01)
    x = np.stack([level * fade * np.sin(2 * np.pi * f * t)
                  for f in [hz, right or hz][:chans]], axis=1)
    if bits == 8:
        d = (np.round(x * 127) + 128).astype(np.uint8).tobytes()
    elif bits == 16:
        d = np.round(x * 32767).astype("<i2").tobytes()
    else:
        d = np.round(x * (2 ** (bits - 1) - 1)).astype("<i4")
        d = d.reshape(-1, 1).view(np.uint8)[:, :bits // 8].tobytes()
    with wave.open(path, "wb") as w:
        w.setnchannels(chans)
        w.setsampwidth(bits // 8)
        w.setframerate(rate)
        w.writeframes(d)


def heard(path):
    """What QEMU wrote.  (It may not have finished the header.)"""
    b = open(path, "rb").read()
    x = np.frombuffer(b[44:44 + (len(b) - 44) // 4 * 4], "<i2")
    return x.reshape(-1, 2) / 32768.0


def split(x, gap=0.15):
    """The sounds in it: what is between silences."""
    on = np.abs(x).max(axis=1) > 0.0005
    i = np.flatnonzero(on)
    if len(i) == 0:
        return []
    cut = np.flatnonzero(np.diff(i) > gap * RATE)
    return [x[a:b + 1] for a, b in zip(i[np.r_[0, cut + 1]],
                                       i[np.r_[cut, len(i) - 1]])]


def fit(y, freqs):
    """Levels of these tones in y, and of the rest in dB below full."""
    t = np.arange(len(y)) / RATE
    m = np.stack([f(2 * np.pi * hz * t) for hz in freqs
                  for f in (np.sin, np.cos)], axis=1)
    c, *_ = np.linalg.lstsq(m, y, rcond=None)
    rest = y - m @ c
    lev = np.hypot(c[0::2], c[1::2])
    return lev, 20 * np.log10(np.abs(rest).max() + 1e-9)


def is_tone(s, hz, seconds, level, what, noise=-50, right=None, slack=0.03):
    mid = s[int(0.05 * RATE):-int(0.05 * RATE)]
    l, nl = fit(mid[:, 0], [hz])
    r, nr = fit(mid[:, 1], [right or hz])
    n = len(s) / RATE
    return check(abs(n - seconds) < slack and abs(l[0] - level) < 0.02 and
                 abs(r[0] - level) < 0.02 and max(nl, nr) < noise,
                 "%s: %.2f s, level %.3f %.3f, worst sample of the rest "
                 "%.0f dB" % (what, n, l[0], r[0], max(nl, nr)))


def guest(image, work, name, cmds, payload=None, timeout=200, smp=4, mem=512,
          sound=True):
    wav = os.path.join(work, name + ".wav") if sound else "none"
    log = os.path.join(work, name + ".log")
    a = ["python3", "releasetools/x86_qemu.py", "--arch", "amd64", "--image",
         image, "--mem", str(mem), "--smp", str(smp), "--sound", wav,
         "--timeout", str(timeout), "--log", log]
    a += ["--payload", payload] if payload else ["--raw"]
    for c in cmds:
        a += ["--cmd", c]
    r = subprocess.run(a, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT)
    out = r.stdout.decode("utf-8", "replace").replace("\r", "")
    open(os.path.join(work, name + ".out"), "w").write(out)
    check(r.returncode == 0, "%s: the guest's commands" % name)
    text = open(log, errors="replace").read()
    check("panic" not in text and
          ("no interrupts" not in text or "recording has stopped" in text),
          "%s: no panic, interrupts arrive" % name)
    return split(heard(wav)) if sound else [], text.replace("\r", "")


def main():
    image = os.path.abspath(sys.argv[1])
    work = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else
                           ".harness/sound")
    pay = os.path.join(work, "pay")
    os.makedirs(pay, exist_ok=True)

    files = [(440, 48000, 2, 16), (1000, 44100, 2, 16), (440, 44100, 1, 16),
             (300, 8000, 1, 8), (1000, 11025, 1, 16), (1000, 22050, 2, 8),
             (1000, 32000, 2, 24), (5000, 96000, 2, 24), (997, 192000, 2, 32)]
    for i, (hz, rate, ch, bits) in enumerate(files):
        tone("%s/t%d.wav" % (pay, i), hz, rate, ch, bits, 0.6,
             right=hz * 1.5 if ch == 2 else None)
    tone(pay + "/a.wav", 440, 48000, 2, 16, 1.5, 0.25)
    tone(pay + "/b.wav", 1000, 44100, 2, 16, 1.0, 0.25)
    tone(pay + "/c.wav", 3000, 22050, 1, 16, 1.0, 0.25)
    tone(pay + "/long.wav", 1000, 44100, 2, 16, 8, 0.5)
    w = "/mnt/"
    gap = "; sleep 1; "

    def tones():
        cmds = ["mixer vol 100; sleep 1" + gap +
                gap.join("playwave -i %st%d.wav" % (w, i)
                         for i in range(len(files))) + gap + "true"]
        cmds += ["(playwave /mnt/a.wav & playwave /mnt/b.wav & "
                 "playwave /mnt/c.wav & wait)" + gap + "true"]
        cmds += ["mixer vol 50; playwave /mnt/t0.wav" + gap +
                 "mixer vol 100; playwave -v 50 /mnt/t0.wav" + gap +
                 "mixer vol mute; playwave /mnt/t0.wav; mixer vol unmute" + gap +
                 "cat /mnt/t0.wav | playwave -; mixer"]
        # The settings in a file, and back from it.
        cmds += ["cd /tmp; mixer vol 30:60; mixer rec mute; mixer out analog; "
                 "mixer -s a; mixer vol 90; mixer rec unmute; mixer out auto; "
                 "mixer -s b; (echo foo 3; echo vol x; echo out nix) >> a; "
                 "mixer -r a; mixer -s c; cat c; cmp b c; "
                 "test $? = 1 && grep 'vol 30:60' c && grep 'rec mute' c && "
                 "grep 'out analog' c && test ! -e c.new"]
        s, text = guest(image, work, "tones", cmds, pay)
        if check(len(s) == len(files) + 4, "%d sounds of %d" %
                 (len(s), len(files) + 4)):
            for (hz, rate, ch, bits), x in zip(files, s):
                is_tone(x, hz, 0.6, 0.5, "%d Hz, %d a second, %d x %d bits" %
                        (hz, rate, ch, bits), -38 if bits == 8 else -58,
                        hz * 1.5 if ch == 2 else None)
            x = s[len(files)]
            n = [int(v * RATE) for v in (0.3, 0.8)]
            lev, rest = fit(x[n[0]:n[1], 0], [440, 1000, 3000])
            check(np.abs(lev - 0.25).max() < 0.02 and rest < -58 and
                  1.45 < len(x) / RATE < 1.9, "three at once: levels "
                  "%.3f %.3f %.3f, rest %.0f dB, %.2f s" %
                  (*lev, rest, len(x) / RATE))
            x = s[len(files) + 1:]
            is_tone(x[0], 440, 0.6, 0.125, "volume 50", right=660)
            is_tone(x[1], 440, 0.6, 0.125, "50 for one program", right=660)
            is_tone(x[2], 440, 0.6, 0.5, "from a pipe, after silence", right=660)

    def busy(n):
        s, text = guest(image, work, "busy%d" % n, [
            "mixer vol 100; playwave /mnt/long.wav & for i in 1 2 3 4 5 6; do "
            "(while :; do :; done) & done; for i in 1 2; do (while :; do "
            "ls -lR /usr/include > /dev/null; done) & done; sleep 9; "
            "kill $(jobs -p) 2>/dev/null; true"], pay)
        if check(len(s) == 1, "busy computer: one sound, got %d" % len(s)):
            is_tone(s[0], 1000, 8, 0.5, "8 s on a busy computer", -58)

    def restart():
        s, text = guest(image, work, "restart", [
            "mixer vol 100; (playwave /mnt/long.wav; echo ended $?) & sleep 2; "
            "minix-service refresh hda; sleep 2; wait; mixer vol 100; "
            "playwave /mnt/t0.wav; echo after $?",
            "minix-service down hda; sleep 1; playwave /mnt/t0.wav; "
            "echo down $?; minix-service up /service/hda -dev /dev/audio; "
            "sleep 2; playwave /mnt/t0.wav; echo up $?",
            # QEMU gives no input with this kind of output.
            "recwave -t 1 /tmp/r.wav; echo rec $?; playwave /mnt/t0.wav"], pay)
        check("ended 1" in text and "after 0" in text and "down 1" in text and
              "up 0" in text, "restart of the driver: programs get an error, "
              "and it works again")
        check("Input/output error" in text and "recording has stopped" in text,
              "an input that stands still is an error")
        if s:
            is_tone(s[-1], 440, 0.6, 0.5 * 0.64, "after that", right=660)

    def test136(smp):
        s, text = guest(image, work, "test136-%d" % smp, [
            "cd /usr/tests/minix-posix && ./run -t 136",
            "recwave -s -t 1 /tmp/r.wav && ls -l /tmp/r.wav && "
            "[ $(wc -c < /tmp/r.wav) -eq 176444 ]"], smp=smp, sound=False)
        check("Test 136 ok" in text,
              "test136 on %d CPU" % smp)

    with ThreadPoolExecutor(6) as pool:
        for f in [pool.submit(tones), pool.submit(busy, 1), pool.submit(busy, 2),
                  pool.submit(restart),
                  pool.submit(test136, 1), pool.submit(test136, 4)]:
            f.result()

    print("SOUND-OK" if not bad else "SOUND-FAILED: %d" % bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
