#!/bin/sh
# Songs: the first minute of four public domain recordings as 16-bit WAV, packed
# by pith, FLAC, xz and gzip. Run from the root after `make`. Needs curl, ffmpeg,
# flac and xz, and fetches about 80 MB the first time.
set -e
dir=build/songs
base=https://archive.org/download/MusopenCollectionAsFlac
mkdir -p "$dir"
i=0
for f in \
    Bach_GoldbergVariations/JohannSebastianBach-04-GoldbergVariationsBwv.988-Variation3.CanonOnTheUnison.flac \
    Haydn_StringQuartetInDMajorOp.64/JosephHaydn-StringQuartetInDOp.645H363Lark-04-FinaleVivace.flac \
    Greig_PeerGynt/EdvardGrieg-PeerGyntSuiteNo.1Op.46-04-InTheHallOfTheMountainKing.flac \
    Brahms_SymphonyNo.2inDMajor/JohannesBrahms-SymphonyNo.2InDMajorOp.73-03-AllegrettoGraziosotake2.flac; do
    i=$((i + 1))
    [ -f "$dir/$i.wav" ] && continue
    curl -fsSL "$base/$f" -o "$dir/$i.flac"
    ffmpeg -v error -y -t 60 -i "$dir/$i.flac" -map_metadata -1 -fflags +bitexact -c:a pcm_s16le "$dir/$i.wav"
done

raw=0 pith=0 flac=0 xz=0 gzip=0
for f in "$dir"/?.wav; do
    ./pith c "$f" "$dir/t.pith" >/dev/null
    ./pith d "$dir/t.pith" "$dir/t.back" >/dev/null
    cmp "$dir/t.back" "$f"
    raw=$((raw + $(wc -c <"$f")))
    pith=$((pith + $(wc -c <"$dir/t.pith")))
    flac=$((flac + $(flac -8 -e -p -s -c "$f" | wc -c)))
    xz=$((xz + $(xz -9 -c "$f" | wc -c)))
    gzip=$((gzip + $(gzip -9 -c "$f" | wc -c)))
    rm "$dir/t.pith" "$dir/t.back"
done
echo "$raw bytes of sound"
for name in pith flac xz gzip; do
    eval "n=\$$name"
    awk -v name="$name" -v n="$n" -v raw="$raw" 'BEGIN { printf "%-5s %9d  %.1f%% smaller\n", name, n, 100 - 100 * n / raw }'
done
