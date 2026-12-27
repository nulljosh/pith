#!/bin/sh
# The command line tool gives back exactly what it was given.
set -e
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cat src/*.hpp src/*.cpp Makefile > "$dir/in"
./pith c "$dir/in" "$dir/packed"
./pith d "$dir/packed" "$dir/out"
cmp "$dir/in" "$dir/out"
./pith c -b 1 - - < "$dir/in" | ./pith d - - | cmp - "$dir/in"
if ./pith d "$dir/in" "$dir/nope" 2>/dev/null; then echo "FAIL accepted a non-pith file"; exit 1; fi
./pith c src "$dir/src.pith" && ./pith d "$dir/src.pith" "$dir/src" && diff -r src "$dir/src" || { echo "FAIL a folder does not come back"; exit 1; }
[ ! -e "$dir/nope" ] || { echo "FAIL left something behind"; exit 1; }
# Cut short or changed near the end: found out late, and still nothing is written.
size=$(wc -c < "$dir/packed")
head -c $((size - 3)) "$dir/packed" > "$dir/short"
if ./pith d "$dir/short" "$dir/nope" 2>/dev/null; then echo "FAIL accepted a short file"; exit 1; fi
{ head -c $((size - 1)) "$dir/packed"; printf '\377\377'; } > "$dir/long"
if ./pith d "$dir/long" "$dir/nope" 2>/dev/null; then echo "FAIL accepted a wrong checksum"; exit 1; fi
[ ! -e "$dir/nope" ] || { echo "FAIL left something behind"; exit 1; }
cp "$dir/in" "$dir/keep"
./pith d "$dir/short" "$dir/keep" 2>/dev/null || cmp "$dir/in" "$dir/keep"
# A pipe that hands over a little at a time gives the same bytes as a file.
i=0; while [ $i -lt 200 ]; do cat "$dir/in"; i=$((i + 1)); done > "$dir/big"
dd if="$dir/big" bs=1000 2>/dev/null | ./pith c -b 1 -t 3 - "$dir/a"
./pith c -b 1 "$dir/big" "$dir/b"
cmp "$dir/a" "$dir/b"
./pith d - - < "$dir/a" | cmp - "$dir/big"
# Three blocks with the first one broken: the other two come back, in their places.
head -c 3000000 "$dir/big" > "$dir/three"
./pith c -b 1 "$dir/three" "$dir/hurt"
./pith r "$dir/hurt" "$dir/whole" 2>/dev/null && cmp "$dir/three" "$dir/whole" || { echo "FAIL repair of a whole file"; exit 1; }
printf '\377\000\377\000' | dd of="$dir/hurt" bs=1 seek=1000 conv=notrunc 2>/dev/null
if ./pith r "$dir/hurt" "$dir/saved" 2>/dev/null; then echo "FAIL repair did not say what is lost"; exit 1; fi
[ "$(wc -c < "$dir/saved")" -eq 3000000 ] || { echo "FAIL repair moved the blocks"; exit 1; }
tail -c 1951424 "$dir/three" > "$dir/rest"
tail -c 1951424 "$dir/saved" | cmp - "$dir/rest"
if ./pith r "$dir/hurt" "$dir/hurt" 2>/dev/null || ./pith r "$dir/in" "$dir/nope" 2>/dev/null; then echo "FAIL repair wrote over a file or made one up"; exit 1; fi
[ ! -e "$dir/nope" ] || { echo "FAIL left something behind"; exit 1; }
./pith c -s "$dir/in" "$dir/small"
./pith d "$dir/small" - | cmp - "$dir/in"
[ "$(wc -c < "$dir/small")" -lt "$(wc -c < "$dir/packed")" ] || { echo "FAIL -s is not smaller"; exit 1; }
./pith c -l tests/frozen "$dir/learned" && ./pith d "$dir/learned" "$dir/frozen" && diff -r tests/frozen "$dir/frozen" || { echo "FAIL -l does not come back"; exit 1; }
: > "$dir/empty"; ./pith c "$dir/empty" - | ./pith d - - | cmp - "$dir/empty"
cp "$dir/in" "$dir/self"
chmod 600 "$dir/self"
ln -s self "$dir/link"
./pith c "$dir/link" "$dir/link"
./pith d "$dir/self" "$dir/self"
cmp "$dir/in" "$dir/self"
[ -L "$dir/link" ] && [ "$(ls -l "$dir/self" | cut -c1-10)" = "-rw-------" ] || { echo "FAIL lost a link or its permissions"; exit 1; }
[ -z "$(ls "$dir" | grep part)" ] || { echo "FAIL left a partial file"; exit 1; }
if [ -e /dev/full ] && ./pith c "$dir/in" - > /dev/full 2>/dev/null; then echo "FAIL ignored a full disk"; exit 1; fi
# The command, the Mac app, the iPhone app, the manual and the Arch package agree on the release.
v=$(./pith --version | cut -d' ' -f2)
grep -q "ShortVersionString</key><string>$v<" mac/Info.plist && grep -q "ShortVersionString</key><string>$v<" ios/Info.plist && grep -q "^.TH.*\"pith $v\"" docs/pith.1 && grep -qx "pkgver=$v" linux/PKGBUILD || { echo "FAIL versions differ"; exit 1; }
./pith --help | grep -q "^usage: pith"
make -s install DESTDIR="$dir/root" PREFIX=/usr
[ "$("$dir/root/usr/bin/pith" --version)" = "pith $v" ] && [ -s "$dir/root/usr/share/man/man1/pith.1" ] || { echo "FAIL make install"; exit 1; }
# Files made by version 10, and with -s by version 11, one of each kind of block. Every later version must
# open them. Never remake these: if one fails, the reader is what is wrong.
while read -r name sum bytes; do
    got=$(./pith d "tests/frozen/$name.pith" - | cksum)
    [ "$got" = "$sum $bytes" ] || { echo "FAIL cannot open tests/frozen/$name.pith"; exit 1; }
done < tests/frozen/sums
echo "PASS opens every frozen file ($(wc -l < tests/frozen/sums | tr -d ' '))"
echo "PASS command line round trip ($(wc -c < "$dir/in") to $(wc -c < "$dir/packed") bytes)"
