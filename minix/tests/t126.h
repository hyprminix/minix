#ifndef T126_H
#define T126_H

/* What test126 passes to t126a and t126b, and what it gets back. */

#define ARG1	"first argument"
#define LONGARG	30000
#define ENV0	"FIRST=1"
#define ENV1	"SECOND="

enum { P_TEXT, P_DATA, P_HEAP, P_LIBC, P_MMAP, P_STACK, NR_PLACES };

struct places {
	unsigned long at[NR_PLACES];
};

#endif
