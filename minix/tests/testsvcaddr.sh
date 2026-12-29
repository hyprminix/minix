#!/bin/sh

# Test the random addresses of system services (amd64): each service has an
# address of its own, a new instance that takes over from an old one has the
# same address, and one that is started anew has not.

PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH

echo -n "Test SVCADDR "

fail() {
	echo "$1"
	exit 1
}

if [ "`uname -p`" != "x86_64" ] || [ "`sysenv no_aslr 2>/dev/null || echo 0`" != "0" ]
then
	echo "ok (no random addresses on this system)"
	exit 0
fi

# The address of the program of service $1.  procfs may need a moment to
# notice a new process.
addr() {
	local pid try map

	try=0
	while [ $try -lt 10 ]
	do
		pid=`awk '/^pid:/ { print $2 }' /proc/service/$1 2>/dev/null`
		map=`head -1 /proc/$pid/map 2>/dev/null`
		if [ -n "$map" ]
		then
			echo "${map%%-*}"
			return
		fi
		try=$(($try + 1))
		sleep 1
	done
}

value() {
	awk "/^$1:/ { print \$2 }" /proc/service/$2
}

# Services are between 0x100000000000 and 0x200000000000, all somewhere else.
# VM does not have a list of its own memory.
all=
for s in `ls /proc/service`
do
	[ $s = vm ] && continue
	a=`addr $s`
	case $a in
	1???????????)	;;
	*)		fail "service $s is at '$a'" ;;
	esac
	case " $all " in
	*" $a "*)	fail "service $s is at the address of another one: $a" ;;
	esac
	all="$all $a"
done

# A service that takes over.
old=`addr is`
n=`value restarts is`
minix-service refresh is || fail "cannot refresh is"
try=0
while [ "`value restarts is 2>/dev/null`" = "$n" ]
do
	try=$(($try + 1))
	[ $try -gt 10 ] && fail "is did not restart"
	sleep 1
done
new=`addr is`
[ "$old" = "$new" ] || fail "is went from $old to $new in a restart"

# One that starts anew.
minix-service down is || fail "cannot stop is"
try=0
until minix-service up /service/is -period 5HZ 2>/dev/null
do
	try=$(($try + 1))
	[ $try -gt 10 ] && fail "cannot start is"
	sleep 1
done
new=`addr is`
[ "$old" != "$new" ] || fail "a new is came to the same address, $old"

echo "ok"
exit 0
