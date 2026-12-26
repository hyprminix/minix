# $NetBSD: Makefile,v 1.5 2013/02/14 21:07:25 martin Exp $

PROG=		sqlite3

SRCS=		shell.c

COPTS.shell.c+=	-Wno-missing-prototypes -Wno-char-subscripts

DPADD+=		${LIBSQLITE3} ${LIBEDIT} ${LIBTERMINFO} ${LIBM}
LDADD+=		-lsqlite3 -ledit -lterminfo -lm

BINDIR=		/usr/bin

.include <bsd.prog.mk>
