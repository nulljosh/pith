#!/bin/sh
# Compare pith with gzip, bzip2, xz, bzip3 and bsc.
# Usage: examples/bench.sh                fetch the Canterbury corpus, 2.8 MB
#        examples/bench.sh calgary        fetch the Calgary corpus, 14 files, 3.1 MB
#        examples/bench.sh silesia        fetch the Silesia corpus, 212 MB (takes minutes)
#        examples/bench.sh enwik8         fetch the first 100 MB of the Large Text Compression Benchmark's text
#        examples/bench.sh enwik9         the same, 1 GB, the file that benchmark ranks by (takes a long time)
#                                         also adds pith's zipped source, as the benchmark counts the program too,
#                                         and gives the times and memory an entry there needs
#        examples/bench.sh <folder>       your own files
# Set PITH_OPTIONS=-s for the small mode, or PITH_OPTIONS="-s -b 64" for its biggest blocks.
# Give it one kind of file at a time to see whether that kind gets to half.
# Every pith file is unpacked again and compared with the original.
# The last lines say whether pith's total is smaller than bzip2's, bzip3's and bsc's,
# and how fast pith packed and unpacked next to 10 MB a second, or 1 with -s, if the
# system has /usr/bin/time.
set -eu
cd "$(dirname "$0")/.."
make -s pith

dir=${1:-}
name=
if [ -z "$dir" ]; then
    dir=${TMPDIR:-/tmp}/pith-corpus
    mkdir -p "$dir"
    base=https://raw.githubusercontent.com/pfalcon/canterbury-corpus/master/canterbury
    for f in alice29.txt asyoulik.txt cp.html fields.c grammar.lsp kennedy.xls \
             lcet10.txt plrabn12.txt ptt5 sum xargs.1; do
        [ -s "$dir/$f" ] || curl -fsS -o "$dir/$f" "$base/$f"
    done
elif [ "$dir" = calgary ]; then
    dir=${TMPDIR:-/tmp}/pith-calgary
    if [ ! -s "$dir/trans" ]; then
        mkdir -p "$dir"
        curl -fsSL -o "$dir.tar.gz" https://corpus.canterbury.ac.nz/resources/calgary.tar.gz
        tar xzf "$dir.tar.gz" -C "$dir"
        rm -f "$dir.tar.gz"
    fi
    # the usual set is 14 files, without these four
    rm -f "$dir/paper3" "$dir/paper4" "$dir/paper5" "$dir/paper6"
elif [ "$dir" = silesia ]; then
    dir=${TMPDIR:-/tmp}/pith-silesia
    if [ ! -s "$dir/xml" ]; then
        mkdir -p "$dir"
        curl -fsSL -o "$dir.zip" https://mattmahoney.net/dc/silesia.zip
        unzip -qo "$dir.zip" -d "$dir"
        rm -f "$dir.zip"
    fi
elif [ "$dir" = enwik8 ] || [ "$dir" = enwik9 ]; then
    name=$dir
    dir=${TMPDIR:-/tmp}/pith-$name
    if [ ! -s "$dir/$name" ]; then
        mkdir -p "$dir"
        curl -fsSL -o "$dir.zip" "https://mattmahoney.net/dc/$name.zip"
        unzip -qo "$dir.zip" -d "$dir"
        rm -f "$dir.zip"
    fi
fi

work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT

have() { command -v "$1" >/dev/null 2>&1; }
size() { wc -c < "$1" | tr -d ' '; }
timer= unit=1
if /usr/bin/time -lp true >/dev/null 2>&1; then
    timer='/usr/bin/time -lp'  # macOS, memory in bytes
elif /usr/bin/time -f '%e' true >/dev/null 2>&1; then
    timer='/usr/bin/time -f real\t%e\n%M\tmaximum' unit=1024  # GNU time, memory in KiB
elif /usr/bin/time -p true >/dev/null 2>&1; then
    timer='/usr/bin/time -p'
fi
: > "$work/times"; : > "$work/untimes"

raw=0 gz=0 bz=0 x=0 b3=0 bs=0 pi=0
printf '%-14s %10s %10s %10s %10s %10s %10s %10s\n' file bytes gzip bzip2 xz bzip3 bsc pith
for f in "$dir"/*; do
    [ -f "$f" ] || continue
    # the other five at once, then pith with the machine to itself
    : > "$work/gzip"; : > "$work/bzip2"; : > "$work/xz"; : > "$work/bzip3"; : > "$work/bsc"
    have gzip  && gzip -6 -c "$f" > "$work/gzip" &
    have bzip2 && bzip2 -9 -c "$f" > "$work/bzip2" &
    have xz    && xz -6 -T1 -c "$f" > "$work/xz" &
    have bzip3 && bzip3 -e -c < "$f" > "$work/bzip3" &
    have bsc   && bsc e "$f" "$work/bsc" >/dev/null &
    wait
    a=$(size "$f") b=$(size "$work/gzip") c=$(size "$work/bzip2") d=$(size "$work/xz")
    g=$(size "$work/bzip3") h=$(size "$work/bsc")
    # shellcheck disable=SC2086 # options, one per word
    $timer ./pith c ${PITH_OPTIONS:-} "$f" "$work/packed" >/dev/null 2>>"$work/times" ||
        { cat "$work/times" >&2; exit 1; }
    # shellcheck disable=SC2086
    $timer ./pith d "$work/packed" "$work/back" >/dev/null 2>>"$work/untimes" ||
        { cat "$work/untimes" >&2; exit 1; }
    cmp -s "$f" "$work/back" || { echo "FAIL $f did not come back the same" >&2; exit 1; }
    e=$(size "$work/packed")
    printf '%-14s %10d %10d %10d %10d %10d %10d %10d\n' "$(basename "$f")" "$a" "$b" "$c" "$d" "$g" "$h" "$e"
    raw=$((raw + a)) gz=$((gz + b)) bz=$((bz + c)) x=$((x + d)) b3=$((b3 + g)) bs=$((bs + h)) pi=$((pi + e))
done
printf '%-14s %10d %10d %10d %10d %10d %10d %10d\n' total "$raw" "$gz" "$bz" "$x" "$b3" "$bs" "$pi"
# rounded down, so 50 really is half or better
[ "$raw" -eq 0 ] || echo "pith made the total $(((raw - pi) * 100 / raw))% smaller"
echo "every file came back the same (0 means that tool is not installed)"
# item 100 of the roadmap: smaller in total than every block-sorting compressor
for pair in "bzip2 $bz" "bzip3 $b3" "bsc $bs"; do
    tool=${pair% *} theirs=${pair#* }
    if ! have "$tool"; then
        echo "$tool is not installed, so pith was not compared with it"
    elif [ "$pi" -lt "$theirs" ]; then
        echo "pith is ahead of $tool by $((theirs - pi)) bytes"
    else
        echo "pith is not ahead of $tool: it is $((pi - theirs)) bytes bigger"
    fi
done
if [ "$name" = enwik9 ] && have zip; then
    zip -q -9 "$work/source.zip" Makefile src/main.cpp src/*.hpp
    s=$(size "$work/source.zip")
    echo "benchmark total: $pi packed + $s zipped source = $((pi + s)) bytes"
fi
if [ "$name" = enwik9 ]; then
    for way in pack unpack; do
        case $way in pack) log=$work/times ;; *) log=$work/untimes ;; esac
        awk -v way="$way" -v raw="$raw" -v unit="$unit" '
            $1 == "real" { s += $2 }
            $2 == "maximum" { m = $1 * unit / 1000000 }
            END {
                if (s > 0) printf "%s: %.0f nanoseconds a byte by the clock", way, s * 1000000000 / raw
                if (s > 0 && m > 0) printf ", %.0f MB of memory at most", m
                if (s > 0) print ""
            }' "$log"
    done
fi
# item 100 also asks for 10 MB a second, and item 40 for 1 with -s, on every core.
# Rounded down, so 10 really is 10 or more
case " ${PITH_OPTIONS:-} " in *' -s '*) item=40 goal=1 ;; *) item=100 goal=10 ;; esac
for way in packed unpacked; do
    case $way in packed) log=$work/times ;; *) log=$work/untimes ;; esac
    awk -v way="$way" -v raw="$raw" -v item="$item" -v goal="$goal" '$1 == "real" { s += $2 }
        END {
            if (s > 0) {
                v = int(raw / s / 10000) / 100
                printf "pith %s at %.2f MB a second, %s the %d that item %d asks for\n", way, v, (v >= goal ? "meeting" : "short of"), goal, item
            }
        }' "$log"
done
