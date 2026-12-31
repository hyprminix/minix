#!/bin/sh

# Make sure we're in our directory (i.e., where this shell script is)
echo $0
cd `dirname $0` || exit 1

VERSION=2.47
TARBALL=binutils-${VERSION}.tar.bz2
SHA256=3068128c75cda9f898ccb4211d360246e8e195ffcc9dfb655b23ae23a54800e8

# Configure fetch method
URL="https://ftp.gnu.org/gnu/binutils/${TARBALL}"
BACKUP_URL="https://sourceware.org/pub/binutils/releases/${TARBALL}"
FETCH=ftp
which curl >/dev/null
if [ $? -eq 0 ]; then
	FETCH="curl -L -O -f"
fi

# The checksum of a file, with whatever this system has
sha256() {
	if which sha256sum >/dev/null 2>&1; then
		sha256sum "$1" | cut -d' ' -f1
	elif which shasum >/dev/null 2>&1; then
		shasum -a 256 "$1" | cut -d' ' -f1
	else
		cksum -n -a sha256 "$1" | cut -d' ' -f1
	fi
}

check() {
	[ -f ${TARBALL} ] && [ "`sha256 ${TARBALL}`" = ${SHA256} ]
}

# The sources of another version, or with other patches, are of no use.
STAMP="${VERSION} `cat patches/* | cksum`"
if [ -d dist ] && [ "`cat dist/.minix-version 2>/dev/null`" != "${STAMP}" ];
then
	rm -rf dist
fi

# Fetch sources if not available
if [ ! -d dist ];
then
	if ! check; then
		rm -f ${TARBALL}
		$FETCH $URL
		if ! check; then
			rm -f ${TARBALL}
			$FETCH $BACKUP_URL
		fi
	fi
	if ! check; then
		echo "$0: ${TARBALL} is missing or damaged" >&2
		exit 1
	fi

	rm -rf binutils-${VERSION}
	tar -oxjf ${TARBALL} && \
	cat patches/* | (cd binutils-${VERSION} && patch -p1) && \
	echo "${STAMP}" > binutils-${VERSION}/.minix-version && \
	mv binutils-${VERSION} dist
fi
