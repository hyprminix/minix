/* This file handles advisory file locking as required by POSIX.
 *
 * The entry points into this file are
 *   lock_op:	perform locking operations for FCNTL system call
 *   lock_release: release a process's locks on a file that it closes
 *   lock_revive: revive processes when a lock is released
 */

#include "fs.h"
#include <minix/com.h>
#include <minix/u64.h>
#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>
#include <assert.h>
#include "file.h"
#include "lock.h"
#include "vnode.h"

#define LOCK_MAX	((off_t) INT64_MAX)	/* "up to the end of the file" */

/*===========================================================================*
 *				lock_is_own				     *
 *===========================================================================*/
static int lock_is_own(const struct file_lock *flp, const struct vnode *vp)
{
/* Is this a lock of the calling process on this file? */

  return(flp->lock_type != 0 && flp->lock_vnode == vp &&
      flp->lock_pid == fp->fp_pid);
}

/*===========================================================================*
 *				lock_touches				     *
 *===========================================================================*/
static int lock_touches(const struct file_lock *flp, off_t first, off_t last)
{
/* Does this lock overlap the region, or end or begin right next to it? */

  if (first > flp->lock_last) return(first - 1 == flp->lock_last);
  if (last < flp->lock_first) return(last + 1 == flp->lock_first);
  return(TRUE);
}

/*===========================================================================*
 *				lock_alloc				     *
 *===========================================================================*/
static struct file_lock *lock_alloc(void)
{
/* Return a free slot.  The caller has checked that there is one. */
  struct file_lock *flp;

  for (flp = &file_lock[0]; flp < &file_lock[NR_LOCKS]; flp++) {
	if (flp->lock_type == 0) {
		nr_locks++;
		return(flp);
	}
  }
  panic("VFS: no free lock slot, %d in use", nr_locks);
}

/*===========================================================================*
 *				lock_free				     *
 *===========================================================================*/
static void lock_free(struct file_lock *flp)
{
  flp->lock_type = 0;
  nr_locks--;
}

/*===========================================================================*
 *				lock_op					     *
 *===========================================================================*/
int lock_op(int fd, int req, vir_bytes arg)
{
/* Perform the advisory locking required by POSIX.  A lock belongs to a process
 * (all of its threads), and a process has at most one lock on each byte of a
 * file: setting a lock replaces the process's own locks on that region, and
 * unlocking leaves the locks of other processes alone.  The locks of one
 * process on one file never overlap, and those of the same type are merged
 * when they touch.
 */
  int r, ltype, slots, released;
  mode_t mo;
  off_t first, last, base;
  struct filp *f;
  struct flock flock;
  struct file_lock *flp, *empty;

  assert(req == F_GETLK || req == F_SETLK || req == F_SETLKW);

  f = fp->fp_filp[fd];
  assert(f != NULL);

  /* Fetch the flock structure from user space. */
  r = sys_datacopy_wrapper(who_e, arg, VFS_PROC_NR, (vir_bytes)&flock,
      sizeof(flock));
  if (r != OK) return(EINVAL);

  /* Make some error checks. */
  ltype = flock.l_type;
  mo = f->filp_mode;
  if (ltype != F_UNLCK && ltype != F_RDLCK && ltype != F_WRLCK) return(EINVAL);
  if (req == F_GETLK && ltype == F_UNLCK) return(EINVAL);
  if (!S_ISREG(f->filp_vno->v_mode) && !S_ISBLK(f->filp_vno->v_mode))
	return(EINVAL);
  if (req != F_GETLK && ltype == F_RDLCK && (mo & R_BIT) == 0) return(EBADF);
  if (req != F_GETLK && ltype == F_WRLCK && (mo & W_BIT) == 0) return(EBADF);

  /* Compute the first and last bytes in the lock region. */
  switch (flock.l_whence) {
    case SEEK_SET:	base = 0; break;
    case SEEK_CUR:	base = f->filp_pos; break;
    case SEEK_END:	base = f->filp_vno->v_size; break;
    default:	return(EINVAL);
  }

  /* A length of zero is up to the end of the file, however large it gets; a
   * negative one is the region before the start.  Check for overflow.
   */
  if (flock.l_start > 0 && base > LOCK_MAX - flock.l_start) return(EINVAL);
  first = base + flock.l_start;
  if (first < 0) return(EINVAL);
  if (flock.l_len > 0) {
	if (flock.l_len - 1 > LOCK_MAX - first) return(EINVAL);
	last = first + flock.l_len - 1;
  } else if (flock.l_len < 0) {
	if (first + flock.l_len < 0) return(EINVAL);
	last = first - 1;
	first += flock.l_len;
  } else
	last = LOCK_MAX;

  /* Check if this region conflicts with a lock of another process. */
  if (ltype != F_UNLCK) {
	for (flp = &file_lock[0]; flp < &file_lock[NR_LOCKS]; flp++) {
		if (flp->lock_type == 0) continue;	/* unused slot */
		if (flp->lock_vnode != f->filp_vno) continue;
		if (flp->lock_pid == fp->fp_pid) continue;
		if (last < flp->lock_first || first > flp->lock_last) continue;
		if (ltype == F_WRLCK || flp->lock_type == F_WRLCK) break;
	}
	if (flp == &file_lock[NR_LOCKS]) flp = NULL;	/* no conflict */
  } else
	flp = NULL;

  if (req == F_GETLK) {
	if (flp != NULL) {
		/* Report on the conflicting lock. */
		flock.l_type = flp->lock_type;
		flock.l_whence = SEEK_SET;
		flock.l_start = flp->lock_first;
		flock.l_len = (flp->lock_last == LOCK_MAX) ? 0 :
		    flp->lock_last - flp->lock_first + 1;
		flock.l_pid = flp->lock_pid;
	} else
		flock.l_type = F_UNLCK;

	/* Copy the flock structure back to the caller. */
	return(sys_datacopy_wrapper(VFS_PROC_NR, (vir_bytes)&flock, who_e, arg,
	    sizeof(flock)));
  }

  if (flp != NULL) {
	if (req == F_SETLK) return(EAGAIN);

	/* For F_SETLKW, suspend the process. */
	fp->fp_flock.fd = fd;
	fp->fp_flock.cmd = req;
	fp->fp_flock.arg = arg;
	suspend(FP_BLOCKED_ON_FLOCK);
	return(SUSPEND);
  }

  /* Count the slots this takes, so that nothing changes if there are not
   * enough: one for the new lock and one if the region is in the middle of a
   * lock of the other type (or of any type, for unlocking), which is split in
   * two.  Locks that the region covers, or that are merged, give theirs back.
   */
  slots = (ltype != F_UNLCK) ? 1 : 0;
  for (flp = &file_lock[0]; flp < &file_lock[NR_LOCKS]; flp++) {
	if (!lock_is_own(flp, f->filp_vno)) continue;
	if (flp->lock_type == ltype) {
		if (lock_touches(flp, first, last)) slots--;
	} else if (first <= flp->lock_last && last >= flp->lock_first) {
		if (first <= flp->lock_first && last >= flp->lock_last)
			slots--;
		else if (first > flp->lock_first && last < flp->lock_last)
			slots++;
	}
  }
  if (nr_locks + slots > NR_LOCKS) return(ENOLCK);

  /* Take the region out of the process's own locks of the other type, and
   * merge those of the same type into the new lock.  The locks of a process do
   * not overlap, so a region that grows by merging covers no others.
   */
  released = FALSE;
  for (flp = &file_lock[0]; flp < &file_lock[NR_LOCKS]; flp++) {
	if (!lock_is_own(flp, f->filp_vno)) continue;

	if (flp->lock_type == ltype) {
		if (!lock_touches(flp, first, last)) continue;
		if (flp->lock_first < first) first = flp->lock_first;
		if (flp->lock_last > last) last = flp->lock_last;
		lock_free(flp);
		continue;
	}

	if (first > flp->lock_last || last < flp->lock_first) continue;
	released = TRUE;	/* unlocked, or no longer a write lock */

	if (first <= flp->lock_first && last >= flp->lock_last) {
		lock_free(flp);
	} else if (first <= flp->lock_first) {
		flp->lock_first = last + 1;
	} else if (last >= flp->lock_last) {
		flp->lock_last = first - 1;
	} else {
		/* Split in two.  No other lock of this process overlaps the
		 * region then, so the slot that was counted is still free.
		 */
		empty = lock_alloc();
		empty->lock_type = flp->lock_type;
		empty->lock_pid = flp->lock_pid;
		empty->lock_vnode = flp->lock_vnode;
		empty->lock_first = last + 1;
		empty->lock_last = flp->lock_last;
		flp->lock_last = first - 1;
		break;
	}
  }

  if (ltype != F_UNLCK) {
	empty = lock_alloc();
	empty->lock_type = ltype;
	empty->lock_pid = fp->fp_pid;
	empty->lock_vnode = f->filp_vno;
	empty->lock_first = first;
	empty->lock_last = last;
  }

  if (released) lock_revive();
  return(OK);
}


/*===========================================================================*
 *				lock_release				     *
 *===========================================================================*/
void lock_release(struct vnode *vp, pid_t pid)
{
/* A process closes a file: all of its locks on it go, also if it still has
 * the file open through another file descriptor.
 */
  struct file_lock *flp;
  int released;

  if (nr_locks == 0) return;

  released = FALSE;
  for (flp = &file_lock[0]; flp < &file_lock[NR_LOCKS]; flp++) {
	if (flp->lock_type != 0 && flp->lock_vnode == vp &&
	    flp->lock_pid == pid) {
		lock_free(flp);
		released = TRUE;
	}
  }
  if (released) lock_revive();
}


/*===========================================================================*
 *				lock_revive				     *
 *===========================================================================*/
void
lock_revive(void)
{
/* Go find all the processes that are waiting for any kind of lock and
 * revive them all.  The ones that are still blocked will block again when
 * they run.  The others will complete.  This strategy is a space-time
 * tradeoff.  Figuring out exactly which ones to unblock now would take
 * extra code, and the only thing it would win would be some performance in
 * extremely rare circumstances (namely, that somebody actually used
 * locking).
 */

  struct fproc *fptr;

  for (fptr = &fproc[0]; fptr < &fproc[NR_PROCS]; fptr++){
	if (fptr->fp_pid == PID_FREE) continue;
	if (fptr->fp_blocked_on == FP_BLOCKED_ON_FLOCK) {
		revive(fptr->fp_endpoint, 0);
	}
  }
}
