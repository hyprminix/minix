/*
 * What -fstack-protector needs.  A function that has arrays, or variables it
 * takes the address of, puts a copy of the guard between those and its return
 * address, and checks that it is still there before it returns.
 *
 * The code that runs before the kernel is mapped has a copy of this file (see
 * the arch Makefile.inc).  Its guard remains zero.
 */

#include "kernel/kernel.h"

unsigned long __stack_chk_guard;

void __stack_chk_fail(void);

void __stack_chk_fail(void)
{
	panic("stack overwritten, detected at %p",
	    __builtin_return_address(0));
}
