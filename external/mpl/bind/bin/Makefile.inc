# With the shared OpenSSL and threads library.
LDSTATIC=	-dynamic

BINDIR?=	/usr/bin

.include "../Makefile.inc"

DIST=		${IDIST}/bin/dig
.PATH:		${DIST} ${IDIST}/doc/man

# Not with PROGDPLIBS, which puts them after the libraries that they need.
.for L D in	isccfg ${BIND_SRCDIR}/lib/libisccfg \
		dns ${BIND_SRCDIR}/lib/libdns \
		isc ${BIND_SRCDIR}/lib/libisc \
		urcu ${LIBURCUDIR}/lib \
		uv ${LIBUVDIR}/lib
OBJDIR.$L!=	cd $D && ${PRINTOBJDIR}
LDADD+=		-L${OBJDIR.$L} -l$L
DPADD+=		${OBJDIR.$L}/lib$L.a
.endfor

# Nothing refers to the object with libisc's constructor, so that the linker
# would leave it out.
LDFLAGS+=	-Wl,-u,isc__initialize

LDADD+=		-lssl -lcrypto -lz -lexecinfo -lelf -lpthread -lm
DPADD+=		${LIBSSL} ${LIBCRYPTO} ${LIBZ} ${LIBEXECINFO} ${LIBELF} \
		${LIBPTHREAD} ${LIBM}

CLEANFILES+=	${MAN}
.SUFFIXES:	.1in .1
.1in.1:
	${_MKTARGET_CREATE}
	${TOOL_SED} -e 's,@PACKAGE_VERSION@,9.20.32,' \
	    -e 's,@RELEASE_DATE@,2026-12-02,' < ${.IMPSRC} > ${.TARGET}
