#!/bin/sh
# Pack one big file, unpack it, and write down the time and memory each took.
# Usage: sh examples/scan.sh <file>
# The packed file goes in a scratch folder in TMPDIR, so leave as much room there
# as the file takes, or set PITH_WORK to a folder on a disk that has it.
# What is unpacked is compared with the original as it comes, and never saved.
# Set PITH_OPTIONS=-s for the small mode.
set -eu
[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: sh examples/scan.sh <file>" >&2; exit 2; }
f=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
base=$(cd "${PITH_WORK:-${TMPDIR:-/tmp}}" && pwd)
cd "$(dirname "$0")/.."
make -s pith

# the system's time command says how much memory a run took
if /usr/bin/time -l true >/dev/null 2>&1; then
    flag=-l unit=1      # macOS, in bytes
elif /usr/bin/time -v true >/dev/null 2>&1; then
    flag=-v unit=1024   # GNU time, in KiB
else
    echo "scan.sh needs /usr/bin/time (on Linux, install the time package)" >&2
    exit 1
fi

work=$(mktemp -d "$base/pith-scan.XXXXXX")
trap 'rm -rf "${work:?}"' EXIT
trap 'exit 1' INT TERM

size() { wc -c < "$1" | tr -d ' '; }
peak() {
    awk -v unit="$unit" 'tolower($0) ~ /maximum resident set size/ {
        for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+$/) printf "%.0f", $i * unit / 1000000 }' "$1"
}
fail() { cat "$work/pack" "$work/unpack" >&2 2>/dev/null; echo "FAIL $1" >&2; exit 1; }

: > "$work/unpack"
start=$(date +%s)
# shellcheck disable=SC2086 # options, one per word
/usr/bin/time $flag ./pith c ${PITH_OPTIONS:-} "$f" "$work/packed" 2> "$work/pack" || fail "could not pack"
middle=$(date +%s)
{ /usr/bin/time $flag ./pith d "$work/packed" - 2> "$work/unpack" || : > "$work/bad"; } |
    cmp - "$f" || fail "did not come back the same"
end=$(date +%s)
[ ! -e "$work/bad" ] || fail "could not unpack"

echo "file:   $(basename "$f"), $(size "$f") bytes"
echo "packed: $(size "$work/packed") bytes"
echo "pack:   $((middle - start)) seconds, $(peak "$work/pack") MB of memory at most"
echo "unpack: $((end - middle)) seconds, $(peak "$work/unpack") MB of memory at most"
echo "it came back the same"
