# Makefile for Pipe File System (PFS)
PROG=	pfs
SRCS=	pfs.c

DPADD+=	${LIBMINIXFS} ${LIBFSDRIVER} ${LIBBDEV} ${LIBSYS}
LDADD+=	-lminixfs -lfsdriver -lbdev -lsys

.include <minix.service.mk>
