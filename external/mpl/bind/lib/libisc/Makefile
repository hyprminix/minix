LIB=	isc

.include "../Makefile.inc"

DIST=	${IDIST}/lib/isc
.PATH:	${DIST} ${DIST}/netmgr

SRCS=	ascii.c assertions.c async.c backtrace.c base32.c base64.c \
	commandline.c condition.c counter.c crc64.c dir.c errno.c \
	errno2result.c error.c file.c fips.c getaddresses.c hash.c \
	hashmap.c heap.c hex.c histo.c hmac.c ht.c httpd.c interfaceiter.c \
	iterated_hash.c job.c lex.c lib.c log.c loop.c managers.c md.c \
	mem.c meminfo.c mutex.c mutexblock.c net.c netaddr.c netscope.c \
	os.c parseint.c picohttpparser.c portset.c proxy2.c quota.c \
	radix.c random.c ratelimiter.c regex.c region.c result.c rwlock.c \
	safe.c serial.c signal.c sockaddr.c stats.c stdio.c stdtime.c \
	string.c symtab.c syslog.c thread.c tid.c time.c timer.c tls.c \
	url.c utf8.c uv.c work.c xml.c
# Without http.c, which needs nghttp2.
SRCS+=	netmgr.c proxystream.c proxyudp.c socket.c streamdns.c tcp.c \
	tlsstream.c udp.c

# There are two files with this name.
SRCS+=		netmgr-timer.c
CLEANFILES+=	netmgr-timer.c
netmgr-timer.c: ${DIST}/netmgr/timer.c
	${_MKTARGET_CREATE}
	${TOOL_CAT} ${.ALLSRC} > ${.TARGET}

CPPFLAGS+=	-I${BIND_SRCDIR}/include/isc -I${DIST} -I${DIST}/netmgr

.include <bsd.lib.mk>
