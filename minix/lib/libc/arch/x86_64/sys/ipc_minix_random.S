#include <minix/ipcconst.h>
#include <machine/asm.h>

/* int ipc_minix_random(unsigned long *ptr) */
ENTRY(ipc_minix_random)
	push	%rdi		/* save the return pointer */
	xorl	%edi, %edi
	xorl	%esi, %esi
	movl	$MINIX_RANDOM, %edx
	int	$IPCVEC_INTR	/* trap to the kernel */
	pop	%rcx		/* rcx = return pointer */
	movq	%rdx, (%rcx)
	ret
