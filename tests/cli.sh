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
if ./pith c src "$dir/nope" 2>/dev/null; then echo "FAIL packed a folder as an empty file"; exit 1; fi
cp "$dir/in" "$dir/self"
chmod 600 "$dir/self"
ln -s self "$dir/link"
./pith c "$dir/link" "$dir/link"
./pith d "$dir/self" "$dir/self"
cmp "$dir/in" "$dir/self"
[ -L "$dir/link" ] && [ "$(ls -l "$dir/self" | cut -c1-10)" = "-rw-------" ] || { echo "FAIL lost a link or its permissions"; exit 1; }
[ -z "$(ls "$dir" | grep part)" ] || { echo "FAIL left a partial file"; exit 1; }
if [ -e /dev/full ] && ./pith c "$dir/in" - > /dev/full 2>/dev/null; then echo "FAIL ignored a full disk"; exit 1; fi
echo "PASS command line round trip ($(wc -c < "$dir/in") to $(wc -c < "$dir/packed") bytes)"
