LIB=	dns

.include "../Makefile.inc"

DIST=	${IDIST}/lib/dns
.PATH:	${DIST}

# gen.c made the files in ../../include/dns.
SRCS=	acl.c adb.c badcache.c byaddr.c cache.c callbacks.c catz.c \
	client.c clientinfo.c compress.c db.c dbiterator.c diff.c \
	dispatch.c dlz.c dns64.c dnsrps.c dnssec.c ds.c dst_api.c \
	dst_parse.c dyndb.c ecs.c ede.c fixedname.c forward.c gssapictx.c \
	hmac_link.c ipkeylist.c iptable.c journal.c kasp.c key.c keydata.c \
	keymgr.c keystore.c keytable.c log.c master.c masterdump.c \
	message.c name.c nametree.c ncache.c nsec.c nsec3.c nta.c \
	openssl_link.c opensslecdsa_link.c openssleddsa_link.c \
	opensslrsa_link.c order.c peer.c private.c qp.c qpcache.c qpzone.c \
	rbt-cachedb.c rbt-zonedb.c rbt.c rbtdb.c rcode.c rdata.c \
	rdatalist.c rdataset.c rdatasetiter.c rdataslab.c remote.c \
	request.c resconf.c resolver.c result.c rootns.c rpz.c \
	rriterator.c rrl.c sdlz.c skr.c soa.c ssu.c ssu_external.c stats.c \
	time.c tkey.c transport.c tsig.c ttl.c update.c validator.c view.c \
	xfrin.c zone.c zonekey.c zoneverify.c zt.c

CPPFLAGS+=	-I${BIND_SRCDIR}/include/dns -I${DIST} -I${IDIST}/lib/isc

# Two harmless ones in rdata.c and zone.c.
CWARNFLAGS.clang+= -Wno-error=format -Wno-error=format-extra-args

.include <bsd.lib.mk>
