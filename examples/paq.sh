#!/bin/sh
# How far pith is from item 600 of the roadmap: as small as PAQ-class
# compressors on text, and a hundred times as fast.
# Usage: sh examples/paq.sh            the four books and plays in the Canterbury corpus
#        sh examples/paq.sh <files>    your own text
# Needs zpaq or paq8px, or both. Each program gets one thread.
# Packing and unpacking are both timed, since each of these programs guesses
# everything again to unpack. What comes back is compared with the original.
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

# Run a command and add the seconds it took to a list: clock <list> <command>
clock() {
    list=$1
    shift
    LC_ALL=C /usr/bin/time -p sh -c '"$@" >/dev/null 2>&1' sh "$@" 2> "$work/clock" ||
        { echo "FAIL $*" >&2; exit 1; }
    awk '$1 == "real" { print $2 }' "$work/clock" >> "$work/$list"
}

# Add up a list. Never 0, since it is divided by.
total() { awk '{ s += $1 } END { printf "%.2f", (s < 0.01 ? 0.01 : s) }' "$work/$1"; }

raw=0
for f in "$@"; do raw=$((raw + $(wc -c < "$f"))); done

for tool in pith 'pith -s' zpaq paq8px; do
    have "$tool" || case $tool in pith*) ;; *) continue ;; esac
    : > "$work/pack"
    : > "$work/unpack"
    bytes=0
    for f in "$@"; do
        rm -f "$out" "$work/back"
        case $tool in
            pith)      clock pack "$pith" c -t 1 "$f" "$out" ;;
            'pith -s') clock pack "$pith" c -s -t 1 "$f" "$out" ;;
            zpaq)      clock pack zpaq a "$out" "$f" -m5 -t1 ;;
            paq8px)    clock pack paq8px -8 "$f" "$out" ;;
        esac
        case $tool in
            pith*)     clock unpack "$pith" d -t 1 "$out" "$work/back" ;;
            zpaq)      clock unpack zpaq x "$out" "$f" -to "$work/back" -t1 ;;
            paq8px)    clock unpack paq8px -d "$out" "$work/back" ;;
        esac
        cmp -s "$f" "$work/back" || { echo "FAIL $tool: $f did not come back the same" >&2; exit 1; }
        bytes=$((bytes + $(wc -c < "$out")))
    done
    echo "$tool|$bytes|$(total pack)|$(total unpack)" >> "$work/rows"
done

awk -F '|' -v raw="$raw" '
    BEGIN {
        printf "%-10s %12s %10s %10s %10s %10s\n", "", "", "pack", "pack", "unpack", "unpack"
        printf "%-10s %12s %10s %10s %10s %10s\n", "", "bytes", "seconds", "KB a sec", "seconds", "KB a sec"
        printf "%-10s %12d\n", "original", raw
    }
    {
        printf "%-10s %12d %10.2f %10.0f %10.2f %10.0f\n", $1, $2, $3, raw / 1000 / $3, $4, raw / 1000 / $4
        name[NR] = $1; bytes[NR] = $2; pack[NR] = $3; unpack[NR] = $4
    }
    END {
        print "\nthe goal is no bigger, and 100 times as fast both ways"
        for (i = 3; i <= NR; i++)
            for (j = 1; j <= 2; j++) {
                more = 100 * (bytes[j] / bytes[i] - 1)
                printf "%s against %s: %.1f%% %s, %.1f times as fast to pack, %.1f to unpack\n", name[j], name[i], (more < 0 ? -more : more), (more < 0 ? "smaller" : "bigger"), pack[i] / pack[j], unpack[i] / unpack[j]
            }
    }' "$work/rows"
