#!/bin/sh

# TLS test: ftp(1) and fetch(1), which uses libfetch, get a file from a local
# https server with a good certificate, and refuse one from a server whose
# certificate is unknown, for another host, or expired.

PATH=/bin:/usr/bin:/sbin:/usr/sbin
export PATH
unset SSL_CERT_FILE SSL_CERT_DIR SSL_NO_VERIFY_PEER FTPSSLNOVERIFY http_proxy https_proxy
export HOME=/nonexistent	# no .netrc or .ftpconf

DIR=DIR_TLS
PORT=44317
errs=0
server=

echo -n "Test TLS "

e() {
	echo "Subtest $1, error: $2"
	errs=$((errs + 1))
}

finish() {
	[ -n "$server" ] && kill $server 2>/dev/null
	cd ..
	rm -rf $DIR
	if [ $errs -eq 0 ]; then echo " ok"; exit 0; fi
	exit 1
}

# cert NAME X509-OPTIONS: a key and a certificate for localhost
cert() {
	n=$1; shift
	openssl req -config conf -newkey rsa:2048 -nodes -keyout $n.key \
	    -subj /CN=localhost -out $n.csr >>log 2>&1 &&
	openssl x509 -req -in $n.csr -CA ca.pem -CAkey ca.key -extfile conf \
	    -extensions host "$@" -out $n.pem >>log 2>&1
}

# serve NAME: (re)start the server with this certificate
serve() {
	if [ -n "$server" ]; then
		kill $server
		wait $server 2>/dev/null
	fi
	openssl s_server -accept 127.0.0.1:$PORT -cert $1.pem -key $1.key \
	    -WWW </dev/null >server.log 2>&1 &
	server=$!
	i=0
	until openssl s_client -connect 127.0.0.1:$PORT </dev/null 2>&1 |
	    grep -q "^CONNECTED"; do
		i=$((i + 1))
		[ $i -ge 20 ] && { e "$1" "server does not start"; cat server.log; finish; }
		sleep 1
	done
}

# get SUBTEST ok|no HOST [VAR=VALUE...]: both programs get the file, or do not
get() {
	t=$1; want=$2; host=$3; shift 3
	for p in "ftp -V -o" "fetch -q -o"; do
		rm -f out
		env "$@" $p out https://$host:$PORT/file >get.log 2>&1
		if [ $want = ok ]; then
			cmp -s file out || { e "$t" "${p%% *} fails"; cat get.log; }
		elif [ -s out ]; then
			e "$t" "${p%% *} accepts the certificate"
		elif ! grep -q "certificate not accepted" get.log; then
			e "$t" "${p%% *} fails for another reason"; cat get.log
		fi
	done
}

rm -rf $DIR
mkdir $DIR && cd $DIR || exit 1
: >log

cat >conf <<'END'
[req]
distinguished_name = dn
[dn]
[ca]
basicConstraints = critical, CA:TRUE
keyUsage = critical, keyCertSign
subjectKeyIdentifier = hash
[host]
subjectAltName = DNS:localhost
END
openssl req -config conf -x509 -newkey rsa:2048 -nodes -keyout ca.key \
    -out ca.pem -subj /CN=test-ca -extensions ca -days 2 >>log 2>&1 &&
cert good -days 1 &&
cert old -not_before 20200101000000Z -not_after 20200102000000Z || {
	e make "cannot make certificates"; cat log; finish; }

# 100000 bytes, so more than one TLS record
dd if=/dev/urandom of=file bs=1000 count=100 2>/dev/null

serve good
get good		ok localhost SSL_CERT_FILE=ca.pem
get unknown		no localhost
get other-host		no 127.0.0.1 SSL_CERT_FILE=ca.pem
get check-off		ok localhost FTPSSLNOVERIFY=1 SSL_NO_VERIFY_PEER=1
serve old
get expired		no localhost SSL_CERT_FILE=ca.pem

# the base system's list of authorities is there and readable
n=$(grep -c "BEGIN CERTIFICATE" /etc/openssl/cert.pem)
[ "${n:-0}" -gt 50 ] || e list "/etc/openssl/cert.pem has ${n:-0} certificates"
openssl x509 -in /etc/openssl/cert.pem -noout >/dev/null 2>&1 ||
    e list "/etc/openssl/cert.pem is not readable"

finish
