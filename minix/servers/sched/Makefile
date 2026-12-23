# Makefile for Scheduler (SCHED)
.include "../../kernel/smp.mk"

PROG=	sched
SRCS=	main.c schedule.c utility.c

DPADD+=	${LIBSYS}
LDADD+=	-lsys

.include <minix.service.mk>
