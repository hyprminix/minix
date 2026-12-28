#	$NetBSD: Makefile,v 1.4 2019/12/17 18:59:39 christos Exp $

.include <bsd.own.mk>

.include "../Makefile.inc"

.if ${MKSHARE} != "no"
FILESDIR=	${MFILESDIR}
FILES=		${MFILES}
.endif

PROG=		file
LDADD+=		-lmagic
DPADD+=		${LIBMAGIC} 
PROGDPLIBS	+= ${DPLIBS}
MAN=		file.1 magic.5

CLEANFILES+=	magic.mgc magdir
.if ${MKSHARE} != "no"
realall:	file magic.mgc
.endif

LIBMAGIC!= cd ${.CURDIR}/../lib && ${PRINTOBJDIR}
CPPFLAGS+=-I${LIBMAGIC}

.if ${MKSHARE} != "no"
magic.mgc: ${TOOL_MKMAGIC}
	${_MKTARGET_CREATE}
	# a relative name: the database holds the names of its sources
	@rm -f magdir && ln -s ${DIST}/magic/magdir magdir
	${TOOL_MKMAGIC} -C -m magdir
	@mv magdir.mgc ${.TARGET}

.else
magic.mgc:
.endif

.include <bsd.prog.mk>
