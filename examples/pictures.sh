#!/bin/sh
# Pictures: the 24 photos of the Kodak test set as 24-bit BMP, packed by pith,
# JPEG XL, WebP, PNG and gzip. Run from the root after `make`. Needs curl,
# ffmpeg, cjxl and cwebp, and fetches about 15 MB the
# first time. The photos are free to use: https://r0k.us/graphics/kodak/
set -e
dir=build/pictures
base=https://r0k.us/graphics/kodak/kodak
mkdir -p "$dir"
i=0
while [ $i -lt 24 ]; do
    i=$((i + 1))
    n=$(printf '%02d' $i)
    [ -f "$dir/$n.bmp" ] && continue
    curl -fsSL "$base/kodim$n.png" -o "$dir/$n.png"
    ffmpeg -v error -y -i "$dir/$n.png" -pix_fmt bgr24 -map_metadata -1 -fflags +bitexact "$dir/$n.bmp"
done

raw=0 pith=0 jxl=0 webp=0 png=0 gzip=0
for f in "$dir"/??.bmp; do
    ./pith c "$f" "$dir/t.pith" >/dev/null
    ./pith d "$dir/t.pith" "$dir/t.back" >/dev/null
    cmp "$dir/t.back" "$f"
    raw=$((raw + $(wc -c <"$f")))
    pith=$((pith + $(wc -c <"$dir/t.pith")))
    cjxl "${f%.bmp}.png" "$dir/t.jxl" -d 0 -e 9 --quiet
    jxl=$((jxl + $(wc -c <"$dir/t.jxl")))
    cwebp -quiet -lossless -z 9 "${f%.bmp}.png" -o "$dir/t.webp"
    webp=$((webp + $(wc -c <"$dir/t.webp")))
    ffmpeg -v error -y -i "$f" -compression_level 100 -pred mixed "$dir/t.png"
    png=$((png + $(wc -c <"$dir/t.png")))
    gzip=$((gzip + $(gzip -9 -c "$f" | wc -c)))
    rm "$dir/t.pith" "$dir/t.back" "$dir/t.jxl" "$dir/t.webp" "$dir/t.png"
done
echo "$raw bytes of pictures"
for name in pith jxl webp png gzip; do
    eval "n=\$$name"
    awk -v name="$name" -v n="$n" -v raw="$raw" 'BEGIN { printf "%-5s %9d  %.1f%% smaller\n", name, n, 100 - 100 * n / raw }'
done
