# BIND 9: only dig, host and nslookup.  See README.MINIX.

.if !defined(BIND9_MAKEFILE_INC)
BIND9_MAKEFILE_INC=yes

USE_FORT?=	yes	# network client
WARNS?=		0

.include <bsd.own.mk>

BIND_SRCDIR=	${NETBSDSRCDIR}/external/mpl/bind
IDIST=		${BIND_SRCDIR}/dist
LIBUVDIR=	${NETBSDSRCDIR}/external/mit/libuv
LIBURCUDIR=	${NETBSDSRCDIR}/external/lgpl2/userspace-rcu

# C11, after the -std=gnu99 of <bsd.sys.mk>.
CWARNFLAGS+=	-std=gnu11
CPPFLAGS+=	-include ${BIND_SRCDIR}/include/config.h
CPPFLAGS+=	-I${BIND_SRCDIR}/include -I${IDIST} \
		-I${IDIST}/lib/isc/include \
		-I${IDIST}/lib/dns/include \
		-I${IDIST}/lib/isccfg/include \
		-I${LIBUVDIR}/dist/include \
		-I${LIBURCUDIR}/include -I${LIBURCUDIR}/dist/include
CPPFLAGS+=	-DNAMED_CONFFILE=\"/etc/named.conf\" \
		-DSESSION_KEYFILE=\"/var/run/named/session.key\"

.endif
