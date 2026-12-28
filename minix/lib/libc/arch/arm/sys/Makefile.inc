# rts sources
HERE=${NETBSDSRCDIR}/minix/lib/libc/arch/${ARCHSUBDIR}/sys
.PATH: ${HERE}

TMP=ucontextoffsets.h.tmp
CF=${HERE}/ucontextoffsets.cf

INCS+=ucontextoffsets.h

ucontext.o: ucontextoffsets.h

SRCS+=   \
	__sigreturn.S \
	_do_kernel_call_intr.S \
	_ipc.S \
	brksize.S \
	ipc_minix_kerninfo.S \
	ipc_minix_random.S \
	ucontext.S

# <sys/types.h> needs <pthread_types.h>.  This is made by "make includes",
# before lib/libpthread installs that header into an empty DESTDIR.
ucontextoffsets.h: ${CF} 
ucontextoffsets.h: ${NETBSDSRCDIR}/sys/sys/ucontext.h
ucontextoffsets.h: ${NETBSDSRCDIR}/minix/include/arch/${MACHINE_ARCH}/include/stackframe.h
ucontextoffsets.h: 
	${_MKTARGET_CREATE}
	${TOOL_CAT} ${CF} | \
		${TOOL_GENASSYM} -- ${CC} ${CFLAGS:N-Wa,*} \
		${CPPFLAGS} ${PROF} ${GENASSYM_CPPFLAGS} \
		-idirafter ${NETBSDSRCDIR}/lib/libpthread >$TMP && \
	mv -f $TMP $@

