#	$NetBSD: Makefile,v 1.24 2014/02/15 13:34:28 tsutsui Exp $

.include <bsd.own.mk>

MODULE=		binutils

GNUHOSTDIST=	${.CURDIR}/../../external/gpl3/binutils/dist

BRANDING?=	\
	--with-pkgversion="MINIX" \
	--with-bugurl="https://github.com/hyprminix/minix/issues" \
	--with-lib-path="=/usr/lib" --with-sysroot

# What both the tools and the native programs are built with.
FEATURES=	--disable-nls --disable-werror \
		--enable-plugins --disable-initfini-array \
		--disable-gprofng --disable-libctf \
		--without-debuginfod --without-msgpack --without-zstd

CONFIGURE_ARGS=	--target=${MACHINE_GNU_PLATFORM} \
		--program-transform-name="s,^,${MACHINE_GNU_PLATFORM}-," \
		${FEATURES} \
		${BRANDING}

# The makefiles of binutils need GNU make, which we expect on the build host.
HOST_GMAKE!=	for m in gmake make; do \
			if $$m --version 2>/dev/null | grep -q '^GNU Make'; \
			then command -v $$m; break; fi; \
		done
.if empty(HOST_GMAKE) && (make(all) || make(dependall) || make(realall))
.error "binutils needs GNU make: install it as gmake or make"
.endif
TOOL_GMAKE=	${HOST_GMAKE}
MAKE_PROGRAM=	${HOST_GMAKE}

MAKE_ARGS=	MACHINE= MAKEINFO=${TOOL_MAKEINFO:Q}

ALL_TARGET=	all-binutils all-gas all-ld
INSTALL_TARGET=	install-binutils install-gas install-ld
.if ${MKCROSSGPROF:Uno} != "no"
ALL_TARGET+=	all-gprof
INSTALL_TARGET+=install-gprof
.endif

.include "${.CURDIR}/../Makefile.gnuhost"

# The configuration of the native programs (external/gpl3/binutils) is made with
#	nbmake-<machine> -C tools/binutils native-binutils
# once the tools and the libraries of the system are there.  To make that of a
# machine for which there is no compiler at hand, NATIVE_TARGET and NATIVE_ARCH
# name it: earm can be made with the i386 tools, as only the targets differ.
# No thread-local variables: static programs of MINIX cannot have them.
CCADDFLAGS=	--sysroot=${DESTDIR}
NATIVE_TARGET?=	${MACHINE_GNU_PLATFORM}
NATIVE_ARCH?=	${MACHINE_ARCH}

NEWCONFIGDIR?=	${.CURDIR}/../..
MKNATIVE?=	${.CURDIR}/mknative-binutils

native-binutils: .native.${NATIVE_ARCH}/.configure_done
	@echo 'Extracting GNU binutils configury for a native toolchain.'
	MAKE=${HOST_GMAKE:Q} MACHINE_ARCH=${NATIVE_ARCH} \
		${HOST_SH} ${MKNATIVE} binutils \
		${.OBJDIR}/.native.${NATIVE_ARCH} ${NEWCONFIGDIR} ${NATIVE_TARGET}

.native.${NATIVE_ARCH}/.configure_done: ${_GNU_CFGSRC} ${.CURDIR}/Makefile
	mkdir ${.TARGET:H} 2>/dev/null || true
	(export ac_cv_tls=none; cd ${.TARGET:H} && PATH=${TOOLDIR}/bin:$$PATH \
		CC_FOR_BUILD=${HOST_CC:Q} \
		CC=${CC:Q}' '${CCADDFLAGS:Q} \
		CXX=${CXX:Q}' '${CCADDFLAGS:Q} \
		AR=${AR:Q} RANLIB=${RANLIB:Q} \
		CONFIG_SHELL=${HOST_SH:Q} MAKEINFO=true \
		${HOST_SH} ${GNUHOSTDIST}/configure \
		--build=`${GNUHOSTDIST}/config.guess` \
		--host=${MACHINE_GNU_PLATFORM} \
		--target=${NATIVE_TARGET} \
		--prefix=/usr --with-system-zlib --disable-dependency-tracking \
		${FEATURES} \
		${BRANDING} && \
	  ${HOST_GMAKE} configure-host && \
	  ${HOST_GMAKE} -C bfd bfd.h bfdver.h && \
	  ${HOST_GMAKE} -C ld ldemul-list.h)
	@touch $@

clean: clean.native
clean.native:
	-rm -r -f .native.*
