#!/bin/sh
# The shapes left in item 200 of the roadmap: glTF, OBJ and point clouds, next
# to xz. Usage: sh examples/shapes.sh <files>
# Your own .gltf, .glb, .obj, .ply, .xyz or .pcd files. Needs xz.
# Each file is packed, unpacked and compared, or the script stops.
set -eu

[ $# -gt 0 ] || { echo "usage: sh examples/shapes.sh <files>" >&2; exit 2; }
command -v xz >/dev/null 2>&1 || { echo "install xz first" >&2; exit 1; }

here=$(cd "$(dirname "$0")/.." && pwd)
make -s -C "$here" pith
pith=$here/pith

work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT

size() { wc -c < "$1" | tr -d ' '; }
line() {
    awk -v f="$1" -v n="$2" -v p="$3" -v x="$4" 'BEGIN { if (n) printf "  %10d  pith %9d %5.1f%% smaller  xz %9d %5.1f%%  %s\n", n, p, 100 - 100 * p / n, x, 100 - 100 * x / n, f }'
}

raw=0 ours=0 theirs=0
for f in "$@"; do
    rm -f "$work/t.pith" "$work/back"
    "$pith" c "$f" "$work/t.pith" >/dev/null
    "$pith" d "$work/t.pith" "$work/back" >/dev/null
    cmp "$f" "$work/back"
    n=$(size "$f") p=$(size "$work/t.pith") x=$(xz -9 -c < "$f" | wc -c | tr -d ' ')
    raw=$((raw + n)) ours=$((ours + p)) theirs=$((theirs + x))
    line "$f" "$n" "$p" "$x"
done
line total "$raw" "$ours" "$theirs"
