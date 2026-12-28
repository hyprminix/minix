/* $NetBSD: crt0.S,v 1.3 2011/07/01 02:59:05 joerg Exp $ */

/*
 * Copyright (c) 1998 Christos Zoulas
 * Copyright (c) 1995 Christopher G. Demetriou
 * All rights reserved.
 * 
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *          This product includes software developed for the
 *          NetBSD Project.  See http://www.NetBSD.org/ for
 *          information about NetBSD.
 * 4. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <machine/asm.h>

RCSID("$NetBSD: crt0.S,v 1.3 2011/07/01 02:59:05 joerg Exp $")

STRONG_ALIAS(_start,__start)
	.hidden ___start
#ifdef __minix
	.weak	_DYNAMIC
#endif

_ENTRY(__start)
	andq    $~15,%rsp
#ifdef __minix
	/*
	 * ld.elf_so passes its object in %rcx, and has relocated the program.
	 * Exec leaves %rcx zero.  If the program has a dynamic section then,
	 * it is a static PIE, which has to relocate itself.
	 */
	testq	%rcx,%rcx
	jnz	1f
	leaq	_DYNAMIC(%rip),%rdi	# weak, 0 if there is none
	testq	%rdi,%rdi
	jz	1f
	leaq	_GLOBAL_OFFSET_TABLE_(%rip),%rax
	movq	%rdi,%rsi
	subq	(%rax),%rsi		# address - link address
	.hidden	__relocate_self
	call	__relocate_self		# keeps %rbx
	xorl	%edx,%edx		# no cleanup function
	xorl	%ecx,%ecx
1:
#endif
	subq    $8,%rsp
	movq	%rdx, %rdi
	movq	%rcx, %rsi
	movq	%rbx, %rdx
	jmp	___start
