# The "mb" flavour, for BIND.  See ../README.MINIX.

LIBISPRIVATE=	yes

.include <bsd.own.mk>

LIB=	urcu
DIST=	${.CURDIR}/../dist
.PATH:	${DIST}/src

SRCS=	urcu.c urcu-pointer.c compat_arch.c compat_futex.c \
	wfqueue.c wfcqueue.c wfstack.c \
	rculfqueue.c rculfstack.c lfstack.c workqueue.c rculfhash.c \
	rculfhash-mm-order.c rculfhash-mm-chunk.c rculfhash-mm-mmap.c

CPPFLAGS+=	-DRCU_MB -D_NETBSD_SOURCE
CPPFLAGS+=	-I${.CURDIR}/../include -I${DIST}/include -I${DIST}/src
# C11, after the -std=gnu99 of <bsd.sys.mk>.
CWARNFLAGS+=	-std=gnu11
WARNS?=		0

.include <bsd.lib.mk>
