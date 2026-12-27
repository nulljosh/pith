#!/bin/sh
# How far pith is from item 600 of the roadmap: as small as PAQ-class
# compressors on text, and a hundred times as fast.
# Usage: sh examples/paq.sh            the four books and plays in the Canterbury corpus
#        sh examples/paq.sh <files>    your own text
# Needs zpaq or paq8px, or both. Each program gets one thread.
# Every pith file is unpacked again and compared with the original.
set -eu

have() { command -v "$1" >/dev/null 2>&1; }
have zpaq || have paq8px || { echo "install zpaq or paq8px first" >&2; exit 1; }
[ -x /usr/bin/time ] || { echo "install time first: there is no /usr/bin/time" >&2; exit 1; }

here=$(cd "$(dirname "$0")/.." && pwd)
make -s -C "$here" pith
pith=$here/pith

if [ $# = 0 ]; then
    dir=${TMPDIR:-/tmp}/pith-corpus  # the same as bench.sh
    mkdir -p "$dir"
    base=https://raw.githubusercontent.com/pfalcon/canterbury-corpus/master/canterbury
    for f in alice29.txt asyoulik.txt lcet10.txt plrabn12.txt; do
        [ -s "$dir/$f" ] || curl -fsS -o "$dir/$f" "$base/$f"
        set -- "$@" "$dir/$f"
    done
fi

work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
out=$work/out.zpaq  # zpaq wants its own ending

# Run a command and add the seconds it took to the list.
clock() {
    LC_ALL=C /usr/bin/time -p sh -c '"$@" >/dev/null 2>&1' sh "$@" 2> "$work/clock" ||
        { echo "FAIL $*" >&2; exit 1; }
    awk '$1 == "real" { print $2 }' "$work/clock" >> "$work/seconds"
}

raw=0
for f in "$@"; do raw=$((raw + $(wc -c < "$f"))); done

for tool in pith 'pith -s' zpaq paq8px; do
    have "$tool" || case $tool in pith*) ;; *) continue ;; esac
    : > "$work/seconds"
    bytes=0
    for f in "$@"; do
        rm -f "$out"
        case $tool in
            pith)      clock "$pith" c -t 1 "$f" "$out" ;;
            'pith -s') clock "$pith" c -s -t 1 "$f" "$out" ;;
            zpaq)      clock zpaq a "$out" "$f" -m5 -t1 ;;
            paq8px)    clock paq8px -8 "$f" "$out" ;;
        esac
        case $tool in pith*)
            "$pith" d "$out" "$work/back" >/dev/null
            cmp -s "$f" "$work/back" || { echo "FAIL $f did not come back the same" >&2; exit 1; } ;;
        esac
        bytes=$((bytes + $(wc -c < "$out")))
    done
    awk -v tool="$tool" -v bytes="$bytes" '{ s += $1 } END { printf "%s|%d|%.2f\n", tool, bytes, (s < 0.01 ? 0.01 : s) }' "$work/seconds" >> "$work/rows"
done

awk -F '|' -v raw="$raw" '
    BEGIN { printf "%-10s %12s %10s %10s\n%-10s %12d\n", "", "bytes", "seconds", "KB a sec", "original", raw }
    {
        printf "%-10s %12d %10.2f %10.0f\n", $1, $2, $3, raw / 1000 / $3
        name[NR] = $1; bytes[NR] = $2; seconds[NR] = $3
    }
    END {
        print "\nthe goal is no bigger, and 100 times as fast"
        for (i = 3; i <= NR; i++)
            for (j = 1; j <= 2; j++) {
                more = 100 * (bytes[j] / bytes[i] - 1)
                printf "%s against %s: %.1f%% %s, %.1f times as fast\n", name[j], name[i], (more < 0 ? -more : more), (more < 0 ? "smaller" : "bigger"), seconds[i] / seconds[j]
            }
    }' "$work/rows"
