# Makefile for the Intel HD Audio driver
PROG=	hda
SRCS=	hda.c codec.c mix.c

FILES=${PROG}.conf
FILESNAME=${PROG}
FILESDIR= /etc/system.conf.d

DPADD+=	${LIBCHARDRIVER} ${LIBSYS}
LDADD+=	-lchardriver -lsys

WARNS?=	5

.include <minix.service.mk>
