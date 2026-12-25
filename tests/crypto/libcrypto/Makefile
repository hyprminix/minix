# $NetBSD: Makefile,v 1.19 2026/12/11 23:15:46 riastradh Exp $

.include <bsd.own.mk>

.if ${MKCRYPTO} != "no"

#MINIX: no engine (not configured) and threads
SUBDIR+=bf bn cast conf des dh dsa ec ecdsa evp hmac \
	rc2 rc4 rsa srp

SUBDIR+=idea mdc2
SUBDIR+=rc5

TESTSDIR=	${TESTSBASE}/crypto/libcrypto


TESTS_SH+=	t_ciphers
TESTS_SH+=	t_hashes
TESTS_SH+=	t_libcrypto
TESTS_SH+=	t_pubkey

.include <bsd.test.mk>

.else

NOPROG=

.include <bsd.prog.mk>

.endif
