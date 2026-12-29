#!/bin/sh

# Test the limits on what system services can do, with a service that tries.

PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH

echo -n "Test RIGHTS "

# User processes may talk to the few services that list USER, also if those
# were started before init got its rights.
if [ -x /service/readclock.drv ] && ! readclock -n >/dev/null
then
	echo "cannot talk to the clock driver"
	exit 1
fi

if minix-service up `pwd`/rightstest/rightstest -label rightstest \
    -config rightstest/rightstest.conf
then
	minix-service down rightstest
	echo "ok"
	exit 0
fi

minix-service down rightstest 2>/dev/null
echo "the test service failed, see /var/log/messages"
exit 1
