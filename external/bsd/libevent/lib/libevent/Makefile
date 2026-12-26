# $NetBSD: Makefile,v 1.6 2023/06/03 21:30:20 lukem Exp $

USE_SHLIBDIR=yes
.include <bsd.own.mk>

LIB=event

# __MINIX: no kqueue

SRCS= \
buffer.c \
bufferevent.c \
bufferevent_filter.c \
bufferevent_pair.c \
bufferevent_ratelim.c \
bufferevent_sock.c \
evdns.c \
event.c \
event_tagging.c \
evmap.c \
evrpc.c \
evthread.c \
evutil.c \
evutil_rand.c \
evutil_time.c \
http.c \
listener.c \
log.c \
poll.c \
select.c \
signal.c

.include <bsd.lib.mk>
