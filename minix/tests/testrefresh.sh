#!/bin/sh

# Test "minix-service refresh" on services that cannot start again without the
# state of the running instance.  RS must refuse that: it would stop them, and
# with them the system.  Services that can be restarted are in testsvcaddr.

PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH

echo -n "Test REFRESH "

fail() {
	echo "$1"
	exit 1
}

# The file systems: fs_<device>, and procfs.
fs=
for s in `ls /proc/service`
do
	case $s in
	fs_*|procfs)	fs="$fs $s" ;;
	esac
done
[ -n "$fs" ] || fail "no file system services found"

for s in rs vm pm sched vfs ds tty memory pfs $fs
do
	pid=`awk '/^pid:/ { print $2 }' /proc/service/$s`
	[ -n "$pid" ] || fail "no service $s"
	out=`LC_ALL=C minix-service refresh $s 2>&1` && fail "refreshed $s"
	case $out in
	*"Not supported"*)	;;
	*)			fail "$s: $out" ;;
	esac
	new=`awk '/^pid:/ { print $2 }' /proc/service/$s`
	[ "$pid" = "$new" ] || fail "$s is another process"
done

# The data store still answers: a driver publishes its name there.
minix-service refresh is || fail "cannot refresh is"

echo "ok"
exit 0
