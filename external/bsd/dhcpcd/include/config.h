/* netbsd */

#ifndef CONFIG_H
#define CONFIG_H

#ifndef	SYSCONFDIR
#define	SYSCONFDIR		"/etc"
#define	SBINDIR			"/sbin"
#define	LIBDIR			"/lib"
#define	LIBEXECDIR		"/libexec"
#define	DBDIR			"/var/db/dhcpcd"
#define	RUNDIR			"/var/run/dhcpcd"
#endif
#ifndef PRIVSEP_USER
#define PRIVSEP_USER		 "_dhcpcd"
#endif
#if !defined(__minix)
/* The MINIX routing messages and getifaddrs(3) are those of NetBSD-7. */
#define	HAVE_IFAM_PID
#define	HAVE_IFAM_ADDRFLAGS
#define	HAVE_IFADDRS_ADDRFLAGS
#else /* defined(__minix) */
/* From dist/compat, like pidfile.c */
#define	HAVE_EXPLICIT_MEMSET
#include "hmac.h"
#include "memset_explicit.h"
#endif /* defined(__minix) */
#define	HAVE_OPEN_MEMSTREAM
#define	HAVE_UTIL_H
#define HAVE_SETPROCTITLE
#define	HAVE_SYS_RBTREE_H
#define	HAVE_REALLOCARRAY
#define	HAVE_SYS_BITOPS_H
#define	HAVE_MD5_H
#define	SHA2_H			<sha2.h>

#endif /*CONFIG_H*/
