# $NetBSD: Makefile,v 1.3 2026/01/30 15:49:13 christos Exp $

.include <bsd.init.mk>

.PATH:		${LIBARCHIVEDIR}/libarchive_fe

LIBISPRIVATE=	yes

CPPFLAGS+=	-I${LIBARCHIVEDIR}/libarchive

LIB=		archive_fe
SRCS=		lafe_err.c lafe_explicit_bzero.c lafe_fnmatch.c \
		lafe_getline.c lafe_setmode.c line_reader.c passphrase.c
NOMAN=		yes

.include <bsd.lib.mk>
