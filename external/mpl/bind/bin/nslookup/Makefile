PROG=	nslookup
SRCS=	nslookup.c dighost.c
MAN=	nslookup.1

LDADD+=	-ledit -lterminfo
DPADD+=	${LIBEDIT} ${LIBTERMINFO}

.include <bsd.prog.mk>
