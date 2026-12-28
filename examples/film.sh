#!/bin/sh
# Film: four standard test clips as raw YUV4MPEG2, packed by pith and by the
# video coders FFV1, H.264 and H.265 set to lose nothing, at slow settings,
# with gzip beside them. Every rival's frames are checked
# against the original. Run from the root after `make`. Needs curl and ffmpeg
# (with libx264 and libx265), and fetches about 47 MB the first time. The clips
# are the ones video coders are measured on: https://media.xiph.org/video/derf/
set -e
dir=build/film
base=https://media.xiph.org/video/derf/y4m
clips="akiyo foreman coastguard carphone"
mkdir -p "$dir"
for clip in $clips; do
    f="$dir/${clip}_qcif.y4m"
    [ -f "$f" ] && continue
    curl -fsSL -A pith-test/1.0 "$base/${clip}_qcif.y4m" -o "$f.part"
    mv "$f.part" "$f"
done

# pack a clip with one rival, check nothing was lost, and print the size
rival() {
    out="$dir/t.$1"
    shift
    ffmpeg -v error -y -i "$f" "$@" "$out"
    [ "$(ffmpeg -v error -i "$out" -pix_fmt yuv420p -f md5 -)" = "$whole" ] || { echo "not lossless: $*" >&2; exit 1; }
    wc -c <"$out"
    rm "$out"
}

raw=0 pith=0 ffv1=0 h264=0 h265=0 gzip=0
for clip in $clips; do
    f="$dir/${clip}_qcif.y4m"
    ./pith c "$f" "$dir/t.pith" >/dev/null
    ./pith d "$dir/t.pith" "$dir/t.back" >/dev/null
    cmp "$dir/t.back" "$f"
    whole=$(ffmpeg -v error -i "$f" -pix_fmt yuv420p -f md5 -)
    raw=$((raw + $(wc -c <"$f")))
    pith=$((pith + $(wc -c <"$dir/t.pith")))
    n=$(rival mkv -c:v ffv1 -level 3 -coder 1 -context 1 -g 600 -slices 4); ffv1=$((ffv1 + n))
    n=$(rival 264 -c:v libx264 -preset veryslow -qp 0 -f h264); h264=$((h264 + n))
    n=$(rival 265 -c:v libx265 -preset slow -x265-params lossless=1:log-level=none -f hevc); h265=$((h265 + n))
    gzip=$((gzip + $(gzip -9 -c "$f" | wc -c)))
    echo "$clip done" >&2
    rm "$dir/t.pith" "$dir/t.back"
done
echo "$raw bytes of film"
for name in pith ffv1 h264 h265 gzip; do
    eval "n=\$$name"
    awk -v name="$name" -v n="$n" -v raw="$raw" 'BEGIN { printf "%-5s %9d  %.1f%% smaller\n", name, n, 100 - 100 * n / raw }'
done
