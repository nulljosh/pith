#!/bin/sh
# The command line tool gives back exactly what it was given.
set -e
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cat src/*.hpp src/*.cpp Makefile > "$dir/in"
./pith c "$dir/in" "$dir/packed"
./pith d "$dir/packed" "$dir/out"
cmp "$dir/in" "$dir/out"
./pith c -b 1 -r - - < "$dir/in" | ./pith d - - | cmp - "$dir/in"
if ./pith d "$dir/in" "$dir/nope" 2>/dev/null; then echo "FAIL accepted a non-pith file"; exit 1; fi
echo "PASS command line round trip ($(wc -c < "$dir/in") to $(wc -c < "$dir/packed") bytes)"
