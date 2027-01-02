#!/bin/sh
# run.sh [CODEC-FILE PIN... -- PIN... -- PIN...] - the tests of test.c on the build
# machine, in a directory of their own.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/sys"
sed 's,<sys/ioccom.h>,<sys/ioctl.h>,' ../../../../include/soundcard.h > "$T/sys/soundcard.h"
${CC:-cc} -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I"$T" \
    -o "$T/test" test.c ../codec.c ../mix.c -lm
if [ $# -gt 0 ]; then "$T/test" codec "$@"; else "$T/test" mix; fi
