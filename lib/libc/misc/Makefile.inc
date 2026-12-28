#	$NetBSD: Makefile.inc,v 1.2 2013/01/29 19:14:02 matt Exp $
#	@(#)Makefile.inc	8.3 (Berkeley) 10/24/94

.PATH: ${ARCHDIR}/misc ${.CURDIR}/misc

# constructor
SRCS+=	initfini.c

# for -fstack-protector
SRCS+=	stack_protector.c

.if defined(__MINIX)
# These set the guard, so they can not be protected themselves.
COPTS.initfini.c+=		-fno-stack-protector
COPTS.stack_protector.c+=	-fno-stack-protector
.endif # defined(__MINIX)
