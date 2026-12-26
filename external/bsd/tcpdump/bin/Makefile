#	$NetBSD: Makefile,v 1.31 2026/03/19 00:05:12 christos Exp $

.include <bsd.own.mk>

USE_FORT?= yes	# network client

WARNS?=	1	# XXX: need to cleanup later

BINDIR=	/usr/sbin
SRCDIR=	${.CURDIR}/../dist
.PATH:	${SRCDIR}

PROG=	tcpdump
MAN=	tcpdump.8

SRCS= \
fptype.c \
tcpdump.c \
addrtoname.c \
addrtostr.c \
af.c \
ascii_strcasecmp.c \
checksum.c \
cpack.c \
gmpls.c \
in_cksum.c \
ipproto.c \
l2vpn.c \
machdep.c \
netdissect.c \
netdissect-alloc.c \
nlpid.c \
ntp.c \
oui.c \
parsenfsfh.c \
print.c \
print-802_11.c \
print-802_15_4.c \
print-ah.c \
print-ahcp.c \
print-aodv.c \
print-aoe.c \
print-ap1394.c \
print-arcnet.c \
print-arista.c \
print-arp.c \
print-ascii.c \
print-atalk.c \
print-atm.c \
print-babel.c \
print-bcm-li.c \
print-beep.c \
print-bfd.c \
print-bgp.c \
print-bootp.c \
print-brcmtag.c \
print-bt.c \
print-calm-fast.c \
print-carp.c \
print-cdp.c \
print-cfm.c \
print-chdlc.c \
print-cip.c \
print-cnfp.c \
print-dccp.c \
print-decnet.c \
print-dhcp6.c \
print-domain.c \
print-dsa.c \
print-dtp.c \
print-dvmrp.c \
print-eap.c \
print-egp.c \
print-eigrp.c \
print-enc.c \
print-esp.c \
print-ether.c \
print-fddi.c \
print-forces.c \
print-fr.c \
print-frag6.c \
print-ftp.c \
print-geneve.c \
print-geonet.c \
print-gre.c \
print-hncp.c \
print-hsrp.c \
print-http.c \
print-icmp.c \
print-icmp6.c \
print-igmp.c \
print-igrp.c \
print-ip-demux.c \
print-ip.c \
print-ip6.c \
print-ip6opts.c \
print-ipcomp.c \
print-ipfc.c \
print-ipnet.c \
print-ipoib.c \
print-ipx.c \
print-isakmp.c \
print-isoclns.c \
print-juniper.c \
print-krb.c \
print-l2tp.c \
print-lane.c \
print-ldp.c \
print-lisp.c \
print-llc.c \
print-lldp.c \
print-lmp.c \
print-loopback.c \
print-lspping.c \
print-lwapp.c \
print-lwres.c \
print-m3ua.c \
print-macsec.c \
print-mobile.c \
print-mobility.c \
print-mpcp.c \
print-mpls.c \
print-mptcp.c \
print-msdp.c \
print-msnlb.c \
print-nflog.c \
print-nfs.c \
print-nsh.c \
print-ntp.c \
print-null.c \
print-olsr.c \
print-openflow-1.0.c \
print-openflow-1.3.c \
print-openflow.c \
print-ospf.c \
print-ospf6.c \
print-pflog.c \
print-pgm.c \
print-pim.c \
print-pktap.c \
print-ppi.c \
print-ppp.c \
print-pppoe.c \
print-pptp.c \
print-ptp.c \
print-radius.c \
print-raw.c \
print-realtek.c \
print-resp.c \
print-rip.c \
print-ripng.c \
print-rpki-rtr.c \
print-rsvp.c \
print-rt6.c \
print-rtsp.c \
print-rx.c \
print-sctp.c \
print-sflow.c \
print-sip.c \
print-sl.c \
print-sll.c \
print-slow.c \
print-smtp.c \
print-snmp.c \
print-someip.c \
print-ssh.c \
print-stp.c \
print-sunatm.c \
print-sunrpc.c \
print-symantec.c \
print-syslog.c \
print-tcp.c \
print-telnet.c \
print-tftp.c \
print-timed.c \
print-tipc.c \
print-token.c \
print-udld.c \
print-udp.c \
print-unsupported.c \
print-usb.c \
print-vjc.c \
print-vqp.c \
print-vrrp.c \
print-vsock.c \
print-vtp.c \
print-vxlan-gpe.c \
print-vxlan.c \
print-wb.c \
print-whois.c \
print-zep.c \
print-zephyr.c \
print-zeromq.c \
signature.c \
strtoaddr.c \
util-print.c

CPPFLAGS+=	-I${.CURDIR}/../include -I${SRCDIR}
CPPFLAGS+=	-DHAVE_CONFIG_H
CPPFLAGS+=	-DWITH_USER=\"_tcpdump\"
CPPFLAGS+=	-DWITH_CHROOT=\"/var/chroot/tcpdump\"

LDADD+=		-lpcap
DPADD+=		${LIBPCAP}

.if (${MKCRYPTO} != "no")
CPPFLAGS+=	-DHAVE_LIBCRYPTO=1 -DHAVE_OPENSSL_CRYPTO_H=1
CPPFLAGS+=	-DHAVE_OPENSSL_EVP_H=1 -DHAVE_OPENSSL_RSA_H=1
CPPFLAGS+=	-DHAVE_EVP_CIPHER_CTX_NEW=1 -DHAVE_EVP_DECRYPTINIT_EX=1
COPTS+=		-Wno-error=deprecated-declarations
LDADD+=		-lcrypto -lcrypt
DPADD+=		${LIBCRYPTO} ${LIBCRYPT}
.endif

CLEANFILES+=	tcpdump.8

tcpdump.8: tcpdump.1.in
	${_MKTARGET_CREATE}
	${TOOL_SED} -e 's,@MAN_FILE_FORMATS@,5,g' -e 's,@MAN_MISC_INFO@,7,g' \
	    -e 's,3PCAP,3,g' -e 's,^.TH TCPDUMP 1,.TH TCPDUMP 8,' \
	    < ${.ALLSRC} > ${.TARGET}

.include <bsd.prog.mk>
