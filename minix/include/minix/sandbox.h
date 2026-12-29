#ifndef _MINIX_SANDBOX_H
#define _MINIX_SANDBOX_H

/*
 * sandbox_enter(2): a process limits itself, for good, before it handles data
 * that it does not trust.  See the manual page.
 */

#include <sys/cdefs.h>
#include <sys/types.h>

/* What a rule allows for a file, or for all in a directory. */
#define SANDBOX_READ		0x01	/* read files, list directories */
#define SANDBOX_WRITE		0x02	/* change, create and remove files */
#define SANDBOX_CREATE		0x04	/* make new files (O_CREAT|O_EXCL) and
					 * remove files, but not open old ones */
#define SANDBOX_OPTIONAL	0x08	/* no error if it does not exist */

/* What else is allowed. */
#define SANDBOX_INET		0x01	/* make and connect sockets */
#define SANDBOX_SYSCTL		0x02	/* use sysctl(3) */

#define SANDBOX_MAX_RULES	64

struct sandbox_rule {
	const char	*path;		/* an absolute path */
	int		 access;	/* SANDBOX_READ, ... */
};

__BEGIN_DECLS
int sandbox_enter(const struct sandbox_rule *, size_t, int);
__END_DECLS

/* A rule in the message to VFS. */
struct sandbox_urule {
	const char	*path;
	size_t		 len;		/* with the terminating nul */
	int		 access;
};

#endif /* !_MINIX_SANDBOX_H */
