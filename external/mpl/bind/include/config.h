/*
 * Configuration of BIND for MINIX: only the libraries that dig, host and
 * nslookup need.  Written by hand from the list of checks in
 * dist/configure.ac; go through that list again when updating.
 */

/* Version, from dist/configure.ac and dist/srcid. */
#define PACKAGE "bind"
#define PACKAGE_BUILDER "make"
#define PACKAGE_CONFIGARGS "defaults"
#define PACKAGE_DESCRIPTION " (Stable Release)"
#define PACKAGE_NAME "BIND"
#define PACKAGE_SRCID "1d7ea6e"
#define PACKAGE_VERSION "9.20.32"
#define PACKAGE_STRING "BIND " PACKAGE_VERSION
#define PACKAGE_TARNAME "bind"
#define PACKAGE_URL "https://www.isc.org/downloads/"
#define PACKAGE_BUGREPORT \
	"https://gitlab.isc.org/isc-projects/bind9/-/issues/new?issuable_template=Bug"
#define PACKAGE_VERSION_EXTRA ""
#define PACKAGE_VERSION_MAJOR "9"
#define PACKAGE_VERSION_MINOR "20"
#define PACKAGE_VERSION_PATCH "32"

/* Choices. */
#define CACHEDB_DEFAULT "qpcache"
#define ZONEDB_DEFAULT "qpzone"
#define VALIDATION_DEFAULT "auto"
#define RCU_FLAVOR "liburcu-mb"
#define RCU_MB 1
#define RCU_VERSION "0.15.7"
#define DNSRPS_LIBRPZ_PATH "librpz.so"
#define DNSRPS_LIB_OPEN 0

/* The compiler.  (Clang 3.6 has no __builtin_*_overflow().) */
#define HAVE_BUILTIN_CLZ 1
#define HAVE_BUILTIN_UNREACHABLE 1
#define HAVE_FUNC_ATTRIBUTE_CONSTRUCTOR 1
#define HAVE_FUNC_ATTRIBUTE_DESTRUCTOR 1
#define HAVE_FUNC_ATTRIBUTE_MALLOC 1
#define HAVE_FUNC_ATTRIBUTE_NORETURN 1
#define HAVE_FUNC_ATTRIBUTE_RETURNS_NONNULL 1
#define HAVE_FUNC_ATTRIBUTE_WARN_UNUSED_RESULT 1
#define HAVE_STDATOMIC_H 1

/* The system. */
#define HAVE_ARC4RANDOM 1
#define HAVE_BACKTRACE_SYMBOLS 1
#define HAVE_CHROOT 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_FCNTL_H 1
#define HAVE_FLOCKFILE 1
#define HAVE_GETC_UNLOCKED 1
#define HAVE_GLOB_H 1
#define HAVE_IF_NAMETOINDEX 1
#define HAVE_NET_ROUTE_H 1
#define HAVE_PTHREAD 1
#define HAVE_PTHREAD_ATTR_GETSTACKSIZE 1
#define HAVE_PTHREAD_ATTR_SETSTACKSIZE 1
#define HAVE_PTHREAD_BARRIER_INIT 1
#define HAVE_PTHREAD_SETNAME_NP 1
#define HAVE_PTHREAD_SPIN_INIT 1
#define HAVE_REGEX_H 1
#define HAVE_SCHED_H 1
#define HAVE_SCHED_YIELD 1
#define HAVE_STAT_NSEC 1
#define HAVE_STRLCAT 1
#define HAVE_STRLCPY 1
#define HAVE_STRNSTR 1
#define HAVE_SYSCONF 1
#define HAVE_SYSCTLBYNAME 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_SOCKIO_H 1
#define HAVE_SYS_SYSCTL_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_TZSET 1
#define HAVE_UNAME 1
#define HAVE_UNISTD_H 1

/* OpenSSL 3.5. */
#define HAVE_BIO_READ_EX 1
#define HAVE_BIO_WRITE_EX 1
#define HAVE_BN_GENCB_NEW 1
#define HAVE_CRYPTO_ZALLOC 1
#define HAVE_ECDSA_SIG_GET0 1
#define HAVE_ERR_GET_ERROR_ALL 1
#define HAVE_EVP_CIPHER_CTX_FREE 1
#define HAVE_EVP_CIPHER_CTX_NEW 1
#define HAVE_EVP_DEFAULT_PROPERTIES_ENABLE_FIPS 1
#define HAVE_EVP_DIGESTSIGNINIT 1
#define HAVE_EVP_DIGESTVERIFYINIT 1
#define HAVE_EVP_MD_CTX_FREE 1
#define HAVE_EVP_MD_CTX_GET0_MD 1
#define HAVE_EVP_MD_CTX_NEW 1
#define HAVE_EVP_MD_CTX_RESET 1
#define HAVE_EVP_PKEY_EQ 1
#define HAVE_EVP_PKEY_GET0_EC_KEY 1
#define HAVE_EVP_PKEY_GET0_RSA 1
#define HAVE_EVP_PKEY_NEW_RAW_PRIVATE_KEY 1
#define HAVE_OPENSSL_CLEANUP 1
#define HAVE_OPENSSL_ED25519 1
#define HAVE_OPENSSL_ED448 1
#define HAVE_OPENSSL_INIT_CRYPTO 1
#define HAVE_OPENSSL_INIT_SSL 1
#define HAVE_RSA_SET0_KEY 1
#define HAVE_SSL_CTX_SET1_CERT_STORE 1
#define HAVE_SSL_CTX_SET_CIPHERSUITES 1
#define HAVE_SSL_CTX_SET_KEYLOG_CALLBACK 1
#define HAVE_SSL_CTX_UP_REF 1
#define HAVE_SSL_CTX_SET_MIN_PROTO_VERSION 1
#define HAVE_SSL_PEEK_EX 1
#define HAVE_SSL_READ_EX 1
#define HAVE_SSL_SESSION_IS_RESUMABLE 1
#define HAVE_SSL_WRITE_EX 1
#define HAVE_TLS_CLIENT_METHOD 1
#define HAVE_TLS_SERVER_METHOD 1
#define HAVE_X509_STORE_UP_REF 1

/* The other libraries. */
#define HAVE_DECL_UV_UDP_LINUX_RECVERR 1
#define HAVE_DECL_UV_UDP_MMSG_CHUNK 1
#define HAVE_DECL_UV_UDP_MMSG_FREE 1
#define HAVE_DECL_UV_UDP_RECVMMSG 1
#define HAVE_READLINE_READLINE 1
#define HAVE_URCU_ASSERT_H 1
#define HAVE_URCU_POINTER_H 1
#define HAVE_URCU_UATOMIC_H 1
#define HAVE_ZLIB 1

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef _NETBSD_SOURCE
#define _NETBSD_SOURCE 1
#endif
#define __APPLE_USE_RFC_3542 1
