/* The MINIX model of memory allocation reserves a fixed amount of memory for
 * the combined text, data, and stack segments.  The amount used for a child
 * process created by FORK is the same as the parent had.  If the child does
 * an EXEC later, the new size is taken from the header of the file EXEC'ed.
 *
 * The layout in memory consists of the text segment, followed by the data
 * segment, followed by a gap (unused memory), followed by the stack segment.
 * The data segment grows upward and the stack grows downward, so each can
 * take memory from the gap.  If they meet, the process must be killed.  The
 * procedures in this file deal with the growth of the data and stack segments.
 *
 * The entry points into this file are:
 *   do_brk:      BRK/SBRK system calls to grow or shrink the data segment
 */

#define _SYSTEM 1

#include <minix/callnr.h>
#include <minix/com.h>
#include <minix/config.h>
#include <minix/const.h>
#include <minix/ds.h>
#include <minix/endpoint.h>
#include <minix/minlib.h>
#include <minix/type.h>
#include <minix/ipc.h>
#include <minix/sysutil.h>
#include <minix/syslib.h>
#include <minix/bitmap.h>

#include <errno.h>

#include "glo.h"
#include "vm.h"
#include "proto.h"
#include "util.h"
#include "region.h"

#define DATA_CHANGED       1    /* flag value when data segment size changed */
#define STACK_CHANGED      2    /* flag value when stack size changed */

/*===========================================================================*
 *				do_brk					     *
 *===========================================================================*/
int do_brk(message *msg)
{
/* Perform the brk(addr) system call.
 * The parameter, 'addr' is the new virtual address in D space.
 */
	int proc, r;
	struct vmproc *vmp;
	struct vir_region *vr;
	vir_bytes v = (vir_bytes) msg->m_lc_vm_brk.addr;
	vir_bytes from = (vir_bytes) msg->m_lc_vm_brk.cur_addr;

	if (vm_isokendpt(msg->m_source, &proc) != OK) {
		printf("VM: bogus endpoint VM_BRK %d\n", msg->m_source);
		return EINVAL;
	}

	vmp = &vmproc[proc];
	if (v > VM_DATATOP || from > VM_DATATOP)
		return ENOMEM;

	/* The heap must not grow over something else.  Memory up to the highest
	 * end so far belongs to it: we do not free anything if it shrinks.
	 * Before the first call only the process knows where the heap starts;
	 * an old C library does not tell.
	 */
	from = MAX(roundup(from, VM_PAGE_SIZE), vmp->vm_brk_max);
	if (from != 0 && v > from &&
	    (vr = region_search(&vmp->vm_regions_avl, from,
	    AVL_GREATER_EQUAL)) != NULL && vr->vaddr < v)
		return ENOMEM;

	if ((r = real_brk(vmp, v)) == OK)
		vmp->vm_brk_max = MAX(vmp->vm_brk_max,
		    roundup(v, VM_PAGE_SIZE));
	return r;
}

/*===========================================================================*
 *				real_brk				     *
 *===========================================================================*/
int real_brk(struct vmproc *vmp, vir_bytes v)
{
	if(map_region_extend_upto_v(vmp, v) == OK) {
		return OK;
	}

	return(ENOMEM);
}
