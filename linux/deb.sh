#!/bin/sh
# Makes build/pith_<release>_<arch>.deb from ./pith. Build that with -static first, so the package needs nothing else.
set -eu
cd "$(dirname "$0")/.."
version=$(./pith --version | cut -d' ' -f2) arch=$(dpkg --print-architecture)
root=$(mktemp -d)
trap 'rm -rf "${root:?}"' EXIT
chmod 755 "$root"
make -s install DESTDIR="$root" PREFIX=/usr
gzip -9n "$root/usr/share/man/man1/pith.1"
mkdir -p "$root/DEBIAN" "$root/usr/share/doc/pith" build
cp LICENSE "$root/usr/share/doc/pith/copyright"
cp NOTICE "$root/usr/share/doc/pith/NOTICE"
chmod 644 "$root"/usr/share/doc/pith/*
cat > "$root/DEBIAN/control" <<END
Package: pith
Version: $version
Architecture: $arch
Maintainer: nulljosh <154791387+nulljosh@users.noreply.github.com>
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Section: utils
Priority: optional
Homepage: https://pith.jaybulb.com
Description: lossless compressor that works from the middle outward
 Pith starts at the middle of a file and works outward both ways, guessing
 each byte from the ones before it. It makes smaller files than gzip, bzip2
 and xz, and takes longer. It has a command and a screen for the terminal.
END
dpkg-deb --root-owner-group --build "$root" "build/pith_${version}_$arch.deb"
