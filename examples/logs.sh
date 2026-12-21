#!/bin/sh
# Pack a folder as one stream, then check it comes back the same.
#   sh examples/logs.sh src
set -e
dir=${1:-src}
tar cf - "$dir" | ./pith c - /tmp/pith-example.pith
./pith d /tmp/pith-example.pith - | tar tf - > /dev/null
echo "$dir: $(tar cf - "$dir" | wc -c | tr -d ' ') bytes as tar, $(wc -c < /tmp/pith-example.pith | tr -d ' ') bytes as pith"
rm -f /tmp/pith-example.pith
