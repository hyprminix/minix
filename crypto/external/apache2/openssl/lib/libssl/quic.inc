#	$NetBSD: quic.inc,v 1.2 2026/12/17 21:53:10 christos Exp $
#
#	@(#) Copyright (c) 1995 Simon J. Gerraty
#
#	SRCS extracted from ../../dist/openssl/ssl/Makefile.ssl
#

.PATH:	${OPENSSLSRC}/ssl/quic

CPPFLAGS+=	-I${OPENSSLSRC}/ssl/quic

SRCS+= \
quic_tls.c \
quic_tls_api.c \
