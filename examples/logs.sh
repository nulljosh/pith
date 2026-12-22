#!/bin/sh
# Pack a folder, then check it comes back the same.
#   sh examples/logs.sh src
set -e
dir=${1:-src}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
./pith c "$dir" "$work/packed.pith"
./pith d "$work/packed.pith" "$work/back"
diff -r "$dir" "$work/back"
echo "$dir: $(tar cf - "$dir" | gzip -6c | wc -c | tr -d ' ') bytes as tar.gz, $(wc -c < "$work/packed.pith" | tr -d ' ') bytes as pith"
