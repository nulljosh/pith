#!/bin/sh
# Fetch the Canterbury corpus and compare pith with gzip, bzip2 and xz.
# Usage: examples/bench.sh [folder of your own files]
# Every pith file is unpacked again and compared with the original.
set -eu
cd "$(dirname "$0")/.."
make -s pith

dir=${1:-}
if [ -z "$dir" ]; then
    dir=${TMPDIR:-/tmp}/pith-corpus
    mkdir -p "$dir"
    base=https://raw.githubusercontent.com/pfalcon/canterbury-corpus/master/canterbury
    for f in alice29.txt asyoulik.txt cp.html fields.c grammar.lsp kennedy.xls \
             lcet10.txt plrabn12.txt ptt5 sum xargs.1; do
        [ -s "$dir/$f" ] || curl -fsS -o "$dir/$f" "$base/$f"
    done
fi

work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT

have() { command -v "$1" >/dev/null 2>&1; }
size() { wc -c < "$1" | tr -d ' '; }

raw=0 gz=0 bz=0 x=0 pi=0
printf '%-14s %10s %10s %10s %10s %10s\n' file bytes gzip bzip2 xz pith
for f in "$dir"/*; do
    [ -f "$f" ] || continue
    a=$(size "$f") b=0 c=0 d=0
    have gzip  && b=$(gzip -6 -c "$f" | wc -c | tr -d ' ')
    have bzip2 && c=$(bzip2 -9 -c "$f" | wc -c | tr -d ' ')
    have xz    && d=$(xz -6 -c "$f" | wc -c | tr -d ' ')
    ./pith c "$f" "$work/packed" >/dev/null
    ./pith d "$work/packed" "$work/back" >/dev/null
    cmp -s "$f" "$work/back" || { echo "FAIL $f did not come back the same" >&2; exit 1; }
    e=$(size "$work/packed")
    printf '%-14s %10d %10d %10d %10d %10d\n' "$(basename "$f")" "$a" "$b" "$c" "$d" "$e"
    raw=$((raw + a)) gz=$((gz + b)) bz=$((bz + c)) x=$((x + d)) pi=$((pi + e))
done
printf '%-14s %10d %10d %10d %10d %10d\n' total "$raw" "$gz" "$bz" "$x" "$pi"
echo "every file came back the same (0 means that tool is not installed)"
