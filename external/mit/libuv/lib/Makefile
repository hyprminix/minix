# See ../README.MINIX.

LIBISPRIVATE=	yes

.include <bsd.own.mk>

LIB=	uv
DIST=	${.CURDIR}/../dist
.PATH:	${DIST}/src ${DIST}/src/unix

SRCS=	fs-poll.c idna.c inet.c random.c strscpy.c strtok.c thread-common.c \
	threadpool.c timer.c uv-data-getter-setters.c uv-common.c version.c

SRCS+=	async.c core.c dl.c fs.c getaddrinfo.c getnameinfo.c loop.c \
	loop-watcher.c pipe.c poll.c process.c random-devurandom.c signal.c \
	stream.c tcp.c thread.c tty.c udp.c

SRCS+=	bsd-ifaddrs.c minix.c no-fsevents.c no-proctitle.c posix-hrtime.c \
	posix-poll.c

CPPFLAGS+=	-D_NETBSD_SOURCE -I${DIST}/include -I${DIST}/src
# C11, after the -std=gnu99 of <bsd.sys.mk>.
CWARNFLAGS+=	-std=gnu11
WARNS?=		0

# scandir() has another prototype here.
COPTS.fs.c+=	-Wno-incompatible-pointer-types

.include <bsd.lib.mk>
