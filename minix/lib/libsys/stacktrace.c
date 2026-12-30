/*
stacktrace.c

Created:	Jan 19, 1993 by Philip Homburg

Copyright 1995 Philip Homburg
*/

#include <stdio.h>
#include <string.h>
#include <minix/sysutil.h>

typedef unsigned long reg_t;	/* a machine word on all our ports */

extern reg_t get_bp(void);

/* Return the difference between where this program is and where the linker put
 * it, for a position-independent one.
 */
static reg_t load_offset(void)
{
#if defined(__x86_64__) && defined(__PIE__)
	reg_t dynamic, link_address;

	/* The first word of the GOT is the link address of _DYNAMIC. */
	__asm__(".weak _DYNAMIC; .hidden _DYNAMIC; leaq _DYNAMIC(%%rip), %0"
	    : "=r" (dynamic));
	if (dynamic == 0)
		return 0;
	__asm__("movq _GLOBAL_OFFSET_TABLE_(%%rip), %0" : "=r" (link_address));

	return dynamic - link_address;
#else
	return 0;
#endif
}

void util_stacktrace(void)
{
#if USE_SYSDEBUG
	reg_t bp, pc, hbp, offset;

	/* Print the addresses that the program file has: those are the ones to
	 * look up, and the real ones should not end up in log files.
	 */
	offset= load_offset();
	bp= get_bp();
	while(bp)
	{
		pc= ((reg_t *)bp)[1];
		hbp= ((reg_t *)bp)[0];
		printf("0x%lx ", (unsigned long) (pc - offset));
		if (hbp != 0 && hbp <= bp)
		{
			printf("0x%lx ", (unsigned long) -1);
			break;
		}
		bp= hbp;
	}
	printf("\n");
#endif /* USE_SYSDEBUG */
}

