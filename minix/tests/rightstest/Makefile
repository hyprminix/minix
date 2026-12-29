# Makefile for the service that tests the limits on services (rightstest)
PROG=	rightstest
SRCS=	rightstest.c
FILES=	rightstest.conf

DPADD+=	${LIBSYS}
LDADD+=	-lsys

MAN=

BINDIR?= /usr/tests/minix-posix/rightstest
FILESDIR?= /usr/tests/minix-posix/rightstest

.include <minix.service.mk>
