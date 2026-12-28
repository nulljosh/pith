#!/bin/sh
# JPEG: the 24 photos of the Kodak test set saved as JPEG (quality 85), packed
# by pith, JPEG XL and gzip. Every one must come back as it was. Run from the
# root after `make`. Needs curl, ffmpeg, cjpeg, cjxl and djxl. The photos are
# free to use: https://r0k.us/graphics/kodak/
set -e
dir=build/pictures
base=https://r0k.us/graphics/kodak/kodak
mkdir -p "$dir"
jpg=0 pith=0 jxl=0 gzip=0 i=0
while [ $i -lt 24 ]; do
    i=$((i + 1))
    n=$(printf '%02d' $i)
    [ -f "$dir/$n.png" ] || curl -fsSL "$base/kodim$n.png" -o "$dir/$n.png"
    [ -f "$dir/$n.bmp" ] || ffmpeg -v error -y -i "$dir/$n.png" -pix_fmt bgr24 -map_metadata -1 -fflags +bitexact "$dir/$n.bmp"
    cjpeg -quality 85 -outfile "$dir/t.jpg" "$dir/$n.bmp"
    ./pith c "$dir/t.jpg" "$dir/t.pith" >/dev/null
    ./pith d "$dir/t.pith" "$dir/t.back" >/dev/null
    cmp "$dir/t.back" "$dir/t.jpg"
    cjxl "$dir/t.jpg" "$dir/t.jxl" -e 9 --quiet
    djxl "$dir/t.jxl" "$dir/t.out.jpg" --quiet
    cmp "$dir/t.out.jpg" "$dir/t.jpg"
    jpg=$((jpg + $(wc -c <"$dir/t.jpg")))
    pith=$((pith + $(wc -c <"$dir/t.pith")))
    jxl=$((jxl + $(wc -c <"$dir/t.jxl")))
    gzip=$((gzip + $(gzip -9 -c "$dir/t.jpg" | wc -c)))
    rm "$dir/t.jpg" "$dir/t.pith" "$dir/t.back" "$dir/t.jxl" "$dir/t.out.jpg"
done
echo "$jpg bytes of JPEG"
for name in pith jxl gzip; do
    eval "n=\$$name"
    awk -v name="$name" -v n="$n" -v raw="$jpg" 'BEGIN { printf "%-5s %9d  %.1f%% smaller\n", name, n, 100 - 100 * n / raw }'
done
