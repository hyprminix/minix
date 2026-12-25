# The certificate authorities that ftp(1), libfetch (pkg_add, mpkg, fetch) and
# openssl(1) trust: Mozilla's list, in OpenSSL's default place.
# "openssl req" and others need openssl.cnf there too.
# cert.pem is https://curl.se/ca/cacert.pem; copy a newer one here to update.

.include <bsd.own.mk>

.PATH:		${NETBSDSRCDIR}/crypto/external/${EXTERNAL_OPENSSL_SUBDIR}/dist/apps

FILES=		cert.pem openssl.cnf
FILESDIR=	/etc/openssl

.include <bsd.prog.mk>
