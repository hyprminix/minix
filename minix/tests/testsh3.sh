#!/bin/sh

# Test test(1), in the shell and as a program, and $PPID.

PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH

echo -n "Test SH3 "

errors=0

# want RESULT ARGUMENT...: what test(1) says of these arguments.
want() {
	local r w

	w=$1
	shift
	test "$@" 2>/dev/null
	r=$?
	[ $r -eq $w ] || { echo "test $*: $r, not $w"; errors=$(($errors + 1)); }
	/bin/test "$@" 2>/dev/null
	r=$?
	[ $r -eq $w ] || { echo "/bin/test $*: $r, not $w"; errors=$(($errors + 1)); }
	[ "$@" ] 2>/dev/null
	r=$?
	[ $r -eq $w ] || { echo "[ $* ]: $r, not $w"; errors=$(($errors + 1)); }
}

# No, one and two arguments.
want 1
want 1 ''
for s in a '!' '(' ')' -n -z -f -a = ; do want 0 "$s"; done
want 0 '!' ''
want 1 '!' a
want 1 '!' '!'
want 1 '!' '('
want 0 -n a
want 1 -n ''
want 0 -z ''
want 0 -d /
want 0 -n =
want 0 -n '!'

# Three: a binary operator counts first.
for s in a '!' '(' ')' -n -z -f -a -o = '' -eq
do
	want 0 "$s" = "$s"
	want 1 "$s" != "$s"
	want 1 "$s" = other
	want 0 "$s" != other
done
want 1 '(' = ')'
want 0 '!' -a '!'
want 1 '!' -a ''
want 0 '!' -o ''
want 1 '' -o ''
want 0 '(' -a ')'
want 0 1 -lt 2
want 1 2 -lt 1
want 2 a -lt 1
want 1 '!' -n a
want 0 '!' -z a
want 0 '(' a ')'
want 1 '(' '' ')'
want 0 '(' '!' ')'

# Four.
want 1 '!' '!' = '!'
want 0 '!' '(' = ')'
want 1 '!' a = a
want 1 '!' '(' a ')'
want 0 '(' '!' '' ')'
want 1 '(' '!' a ')'
want 0 '(' -n a ')'
want 1 '(' -z a ')'

# More: the ones in common use, and special strings as operands.
want 0 a = a -a b = b
want 1 a = a -a b = c
want 0 a = b -o b = b
want 0 '(' a = a ')'
want 1 '!' '(' a = a ')'
want 0 '(' a = b -o b = b ')' -a c = c
want 0 -n a -a -n b -a -n c
want 0 '!' -f /none -a -d /
want 0 '!' = '!' -a '(' = '('
want 1 '!' = a -o '(' = ')'
want 0 '!' a = b -a c = c
want 0 '(' '!' = '!' ')'
want 0 '(' = = = ')'
want 2 a b c d e
want 2 a b

# PPID: a shell's parent, the same in a subshell, not taken from outside and
# not handed on.
[ "`sh -c 'echo $PPID'`" -gt 1 ] 2>/dev/null || {
	echo "PPID is no number"; errors=$(($errors + 1)); }
# (two commands each, or the shell would become the inner one)
got=`sh -c 'sh -c "echo \\$PPID; :"; echo $$'`
set -- $got
[ "$1" = "$2" ] || { echo "PPID $1, parent $2"; errors=$(($errors + 1)); }
here=$PPID
[ "`(echo $PPID)`" = "$here" ] || {
	echo "PPID changed in a subshell"; errors=$(($errors + 1)); }
[ "`PPID=1 sh -c 'echo $PPID; :'`" != 1 ] || {
	echo "PPID from the environment"; errors=$(($errors + 1)); }
sh -c 'env; :' | grep '^PPID=' && {
	echo "PPID was exported"; errors=$(($errors + 1)); }

[ $errors -eq 0 ] || exit 1
echo "ok"
exit 0
