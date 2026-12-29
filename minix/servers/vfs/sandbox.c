/* sandbox_enter(2): a process gives up all files but those that it lists, for
 * good.  PM and the kernel limit the other calls that it can make.
 *
 * Each rule has a directory, for which VFS holds a reference.  An absolute
 * path is compared with the paths of the rules, as text, and its lookup starts
 * in the directory of the longest one that matches and never goes up from
 * there: for that lookup the directory is the root directory ('l_root' in
 * struct lookup), as with chroot(2).  A symbolic link with an absolute path is
 * compared with the rules again.  So a wrong idea about a path, for example of
 * what ".." means after a symbolic link, may give the wrong file or none, but
 * never one outside the directories of the rules.
 *
 * Relative paths work only in the *at() calls, for reading, and do not leave
 * the directory that the file descriptor is for.
 *
 * The entry points into this file are:
 *   do_sandbox:	perform the SANDBOX call
 *   sandbox_check:	see whether a process in a sandbox may make a call
 *   sandbox_open_need:	the access that open(2) flags need
 *   sandbox_start:	where the lookup of an absolute path starts
 *   sandbox_start_at:	where the lookup of a relative path starts
 *   sandbox_dup:	a new process shares the sandbox of its parent
 *   sandbox_free:	a process ends
 */

#include "fs.h"
#include <minix/callnr.h>
#include <minix/sandbox.h>
#include <minix/vfsif.h>
#include <assert.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "file.h"
#include "path.h"
#include "vmnt.h"
#include "vnode.h"

#define ACCESS_MASK	(SANDBOX_READ | SANDBOX_WRITE | SANDBOX_CREATE)

/* fp_sbneed: SANDBOX_ values, or only the information that stat(2) gives. */
#define NEED_STAT	0x100

struct sb_rule {
  struct vnode *dir;		/* the directory, or that of the file */
  char *path;			/* normalized; "" for the root directory */
  size_t len;			/* its length */
  char *name;			/* the file (within 'path'), or NULL */
  int access;
};

struct sandbox {
  unsigned int refs;		/* number of processes with it */
  int flags;
  size_t nrules;
  struct sb_rule rules[SANDBOX_MAX_RULES];
};

/*===========================================================================*
 *				normalize				     *
 *===========================================================================*/
static void
normalize(char *path)
{
/* Remove empty, "." and ".." components from an absolute path, in place.  The
 * root directory becomes "".
 */
  char *src, *dst, *end;
  size_t len;

  src = dst = path;
  while (*src != '\0') {
	while (*src == '/') src++;
	if (*src == '\0') break;
	for (end = src; *end != '\0' && *end != '/'; end++);
	len = end - src;

	if (len == 1 && src[0] == '.') {
		/* Nothing to add. */
	} else if (len == 2 && src[0] == '.' && src[1] == '.') {
		while (dst > path && *--dst != '/');
	} else {
		*dst++ = '/';
		memmove(dst, src, len);
		dst += len;
	}
	src = end;
  }
  *dst = '\0';
}

/*===========================================================================*
 *				allowed					     *
 *===========================================================================*/
static int
allowed(int access, int need)
{
/* Does a rule with 'access' allow a call that needs 'need'? */

  switch (need) {
  case 0:		/* a call that should have no paths */
	return FALSE;
  case NEED_STAT:
	return (access & (SANDBOX_READ | SANDBOX_WRITE)) != 0;
  case SANDBOX_CREATE:
	return (access & (SANDBOX_CREATE | SANDBOX_WRITE)) != 0;
  default:
	return (access & need) == need;
  }
}

/*===========================================================================*
 *				sandbox_start				     *
 *===========================================================================*/
struct vnode *
sandbox_start(struct lookup *resolve, struct fproc *rfp)
{
/* Process 'rfp' in a sandbox looks up the absolute path in 'resolve'.  Return
 * the directory where the lookup starts, with l_root set and the path changed
 * to what is left of it; or NULL, with the reason in 'err_code'.
 */
  struct sandbox *sb = rfp->fp_sandbox;
  struct sb_rule *rule, *best = NULL;
  char *path = resolve->l_path, *rest;
  size_t i, len;
  int above = FALSE;

  assert(path[0] == '/');
  resolve->l_root = NULL;

  normalize(path);
  len = strlen(path);

  for (i = 0; i < sb->nrules; i++) {
	rule = &sb->rules[i];

	if (len <= rule->len) {
		/* Is this the rule's file or directory, or one above it? */
		if (strncmp(path, rule->path, len) != 0 ||
		    (rule->path[len] != '/' && rule->path[len] != '\0'))
			continue;
		above = TRUE;
		if (len < rule->len) continue;
	} else if (rule->name != NULL ||
	    strncmp(path, rule->path, rule->len) != 0 ||
	    path[rule->len] != '/')
		continue;

	if (best == NULL || rule->len > best->len) best = rule;
  }

  if (best != NULL && allowed(best->access, rfp->fp_sbneed)) {
	if (best->name != NULL)
		rest = path + (best->name - best->path);
	else {
		rest = path + best->len;
		if (*rest == '/') rest++;
	}
	if (*rest == '\0') {
		/* PATH_MAX is the size of all these buffers. */
		path[0] = '.';
		path[1] = '\0';
	} else
		memmove(path, rest, strlen(rest) + 1);

	return resolve->l_root = best->dir;
  }

  if (above && rfp->fp_sbneed == NEED_STAT) {
	/* realpath(3) and others look at all directories above a file. */
	if (len == 0) {
		path[0] = '/';
		path[1] = '\0';
	}
	return resolve->l_root = rfp->fp_rd;
  }

  err_code = (best != NULL) ? EACCES : ENOENT;
  return NULL;
}

/*===========================================================================*
 *				sandbox_start_at			     *
 *===========================================================================*/
struct vnode *
sandbox_start_at(struct lookup *resolve, struct fproc *rfp,
	struct vnode *atdir)
{
/* The same for a relative path, in an *at() call for directory 'atdir', or
 * NULL if it is relative to the working directory.
 */

  if (atdir == NULL || !allowed(SANDBOX_READ, rfp->fp_sbneed)) {
	err_code = EACCES;
	return NULL;
  }
  return resolve->l_root = atdir;
}

/*===========================================================================*
 *				sandbox_open_need			     *
 *===========================================================================*/
int
sandbox_open_need(int oflags)
{
  int need;

  if ((oflags & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL))
	return SANDBOX_CREATE;		/* a file of its own */

  switch (oflags & O_ACCMODE) {
  case O_RDONLY:	need = SANDBOX_READ;			break;
  case O_WRONLY:	need = SANDBOX_WRITE;			break;
  default:		need = SANDBOX_READ | SANDBOX_WRITE;	break;
  }
  if (oflags & (O_CREAT | O_TRUNC)) need |= SANDBOX_WRITE;
  return need;
}

/*===========================================================================*
 *				fd_writable				     *
 *===========================================================================*/
static int
fd_writable(int fd)
{
  struct filp *f;
  int r;

  if ((f = get_filp(fd, VNODE_READ)) == NULL) return FALSE;
  r = (f->filp_mode & W_BIT) != 0;
  unlock_filp(f);
  return r;
}

/*===========================================================================*
 *				sandbox_check				     *
 *===========================================================================*/
int
sandbox_check(int call)
{
/* The caller is in a sandbox.  See whether it may make this call, and note
 * what access the paths of the call need.
 */

  fp->fp_sbneed = 0;

  switch (call) {
  /* What it has open already. */
  case VFS_READ: case VFS_WRITE: case VFS_LSEEK: case VFS_CLOSE:
  case VFS_FSTAT: case VFS_FSTATVFS1: case VFS_GETDENTS: case VFS_FSYNC:
  case VFS_FCNTL: case VFS_SELECT: case VFS_UMASK:
  case VFS_FTRUNCATE:		/* checks that it is open for writing */
  case VFS_IOCTL:		/* checks the device; see do_ioctl() */
  case VFS_PIPE2: case VFS_SOCKETPAIR:
  case VFS_ACCEPT: case VFS_SENDTO: case VFS_SENDMSG:
  case VFS_RECVFROM: case VFS_RECVMSG: case VFS_SHUTDOWN:
  case VFS_SETSOCKOPT: case VFS_GETSOCKOPT:
  case VFS_GETSOCKNAME: case VFS_GETPEERNAME:
	/* A local address in VFS_SENDTO or VFS_SENDMSG is a path, which UDS
	 * lets us look up: refused, as no access is noted here.
	 */
	return OK;

  case VFS_FCHMOD:
	return fd_writable(job_m_in.m_lc_vfs_fchmod.fd) ? OK : EPERM;

  case VFS_SOCKET: case VFS_BIND: case VFS_CONNECT: case VFS_LISTEN:
	return (fp->fp_sandbox->flags & SANDBOX_INET) ? OK : EPERM;

  /* Paths. */
  case VFS_OPEN: case VFS_CREAT:
	return OK;		/* the flags tell: sandbox_open_need() */

  case VFS_STAT: case VFS_LSTAT: case VFS_ACCESS: case VFS_READLINK:
	fp->fp_sbneed = NEED_STAT;
	return OK;

  case VFS_STATVFS1:
	fp->fp_sbneed = SANDBOX_READ;
	return OK;

  case VFS_UNLINK:
	fp->fp_sbneed = SANDBOX_CREATE;
	return OK;

  case VFS_UTIMENS:
	if (job_m_in.m_vfs_utimens.name == NULL)
		return fd_writable(job_m_in.m_vfs_utimens.fd) ? OK : EPERM;
	/* FALLTHROUGH */
  case VFS_LINK: case VFS_RENAME: case VFS_SYMLINK:
  case VFS_MKDIR: case VFS_RMDIR: case VFS_CHMOD: case VFS_TRUNCATE:
	fp->fp_sbneed = SANDBOX_WRITE;
	return OK;

  default:
	return EPERM;
  }
}

/*===========================================================================*
 *				drop_ref				     *
 *===========================================================================*/
static void
drop_ref(struct sandbox *sb)
{
/* Drop a reference to a sandbox. */
  size_t i;

  assert(sb->refs > 0);
  if (--sb->refs > 0) return;

  for (i = 0; i < sb->nrules; i++) {
	put_vnode(sb->rules[i].dir);
	free(sb->rules[i].path);
  }
  free(sb);
}

/*===========================================================================*
 *				sandbox_dup				     *
 *===========================================================================*/
void
sandbox_dup(struct sandbox *sb)
{
  if (sb != NULL) sb->refs++;
}

/*===========================================================================*
 *				sandbox_free				     *
 *===========================================================================*/
void
sandbox_free(struct fproc *rfp)
{
  struct sandbox *sb = rfp->fp_sandbox;

  rfp->fp_sandbox = NULL;
  if (sb != NULL) drop_ref(sb);
}

/*===========================================================================*
 *				find_dir				     *
 *===========================================================================*/
static int
find_dir(char *path, struct sb_rule *rule)
{
/* Fill in rule->dir and rule->name for rule->path.  'path' is a buffer of
 * PATH_MAX.
 */
  struct lookup resolve;
  struct vmnt *vmp;
  struct vnode *vp;
  int r, isdir;

  strlcpy(path, rule->len == 0 ? "/" : rule->path, PATH_MAX);
  lookup_init(&resolve, path, PATH_NOFLAGS, &vmp, &vp);
  resolve.l_vmnt_lock = VMNT_READ;
  resolve.l_vnode_lock = VNODE_READ;
  if ((vp = eat_path(&resolve, fp)) != NULL) {
	isdir = S_ISDIR(vp->v_mode);
	unlock_vnode(vp);
	unlock_vmnt(vmp);
	if (isdir) {
		rule->dir = vp;		/* with its reference */
		rule->name = NULL;
		return OK;
	}
	put_vnode(vp);
  } else {
	/* A file that can be made need not exist yet. */
	r = err_code;
	if (r != ENOENT || !(rule->access & SANDBOX_WRITE)) return r;
  }

  /* The directory that it is in.  If it is a symbolic link itself, then what
   * that refers to needs a rule as well.
   */
  strlcpy(path, rule->path, PATH_MAX);
  lookup_init(&resolve, path, PATH_RET_SYMLINK, &vmp, &vp);
  resolve.l_vmnt_lock = VMNT_WRITE;
  resolve.l_vnode_lock = VNODE_READ;
  if ((vp = last_dir(&resolve, fp)) == NULL) return err_code;
  unlock_vnode(vp);
  unlock_vmnt(vmp);

  rule->dir = vp;
  rule->name = strrchr(rule->path, '/') + 1;
  return OK;
}

/*===========================================================================*
 *				do_sandbox				     *
 *===========================================================================*/
int
do_sandbox(void)
{
  struct sandbox_urule *urules = NULL;
  struct sandbox *sb;
  struct sb_rule *rule;
  char path[PATH_MAX];
  size_t i, n;
  int r, flags;

  n = job_m_in.m_lc_sandbox.nrules;
  flags = job_m_in.m_lc_sandbox.flags;

  if (fp->fp_sandbox != NULL || (fp->fp_flags & FP_SRV_PROC)) return EPERM;
  if (n > SANDBOX_MAX_RULES || (flags & ~(SANDBOX_INET | SANDBOX_SYSCTL)))
	return EINVAL;

  if ((sb = calloc(1, sizeof(*sb))) == NULL) return ENOMEM;
  sb->refs = 1;
  sb->flags = flags;

  r = OK;
  if (n > 0) {
	if ((urules = calloc(n, sizeof(urules[0]))) == NULL)
		r = ENOMEM;
	else
		r = sys_datacopy_wrapper(who_e, job_m_in.m_lc_sandbox.rules,
		    SELF, (vir_bytes) urules, n * sizeof(urules[0]));
  }

  for (i = 0; r == OK && i < n; i++) {
	if (!(urules[i].access & ACCESS_MASK) ||
	    (urules[i].access & ~(ACCESS_MASK | SANDBOX_OPTIONAL))) {
		r = EINVAL;
		break;
	}
	if (fetch_name((vir_bytes) urules[i].path, urules[i].len, path) !=
	    OK) {
		r = err_code;
		break;
	}
	if (path[0] != '/') {
		r = EINVAL;
		break;
	}
	normalize(path);

	/* nrules counts the rules that are complete. */
	rule = &sb->rules[sb->nrules];
	rule->access = urules[i].access & ACCESS_MASK;
	rule->len = strlen(path);
	if ((rule->path = strdup(path)) == NULL) {
		r = ENOMEM;
		break;
	}
	if ((r = find_dir(path, rule)) == OK) {
		sb->nrules++;
		continue;
	}
	free(rule->path);
	if (urules[i].access & SANDBOX_OPTIONAL) r = OK;
  }
  free(urules);

  /* Another thread may have been faster, while this one waited. */
  if (r == OK && fp->fp_sandbox != NULL) r = EPERM;
  if (r != OK) {
	drop_ref(sb);
	return r;
  }

  fp->fp_sandbox = sb;
  return OK;
}
