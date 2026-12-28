#include <minix/ipcconst.h>
#include <machine/asm.h>

ENTRY(ipc_minix_random)
	push	%ebp
	movl	%esp, %ebp
	push	%ebx
	movl	$0, %eax
	movl	$0, %ebx
	movl	$MINIX_RANDOM, %ecx
	int	$IPCVEC_INTR	/* trap to the kernel */
	movl	8(%ebp), %ecx	/* ecx = return pointer */
	movl	%ebx, (%ecx)
	pop	%ebx
	pop	%ebp
	ret

