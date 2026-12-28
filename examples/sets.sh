#!/bin/sh
# Programs, tables, 3D models and songs, on sets other people publish:
#   programs  the programs in the Canterbury and Silesia corpora
#   tables    the tables in the same two
#   scans     four scans from the Stanford 3D Scanning Repository, PLY
#   models    the first STL in each of the 95 folders of NASA's 3D print models
#   songs     the first minute of the first movement of each of the 37 works in
#             the Musopen collection at the Internet Archive
# Each file is packed, unpacked and compared, or the script stops.
# Usage: sh examples/sets.sh [programs|tables|scans|models|songs]...   (all of them if none is named)
# Needs curl, unzip, tar, xz, ffmpeg and flac, and fetches about 1.4 GB the first time.
set -eu
cd "$(dirname "$0")/.."
make -s pith
dir=build/sets
mkdir -p "$dir/silesia" "$dir/canterbury" "$dir/stanford" "$dir/nasa" "$dir/musopen"

if command -v sha256sum >/dev/null 2>&1; then sha=sha256sum; else sha='shasum -a 256'; fi
# get <address> <file> [sha256]
get() {
    [ -s "$2" ] || { curl -fsSL --retry 3 -A pith-bench/1.0 -o "$2.part" "$1" && mv "$2.part" "$2"; }
    [ $# -lt 3 ] || echo "$3  $2" | $sha -c - >/dev/null || { echo "$2 is not the file that was measured" >&2; exit 1; }
}
size() { wc -c < "$1" | tr -d ' '; }

start() { name=$1 other=$2 raw=0 ours=0 theirs=0; echo "$name"; }
one() {    # one <file> <name to print>
    ./pith c "$1" "$dir/t.pith" >/dev/null
    ./pith d "$dir/t.pith" - | cmp - "$1"
    $other -c "$1" > "$dir/t.other" 2> "$dir/t.said" || { cat "$dir/t.said" >&2; exit 1; }   # flac warns about every file
    n=$(size "$1") p=$(size "$dir/t.pith") x=$(size "$dir/t.other")
    rm "$dir/t.pith" "$dir/t.other" "$dir/t.said"
    raw=$((raw + n)) ours=$((ours + p)) theirs=$((theirs + x))
    line "$2" "$n" "$p" "$x"
}
total() { line total "$raw" "$ours" "$theirs"; }
line() {
    awk -v f="$1" -v n="$2" -v p="$3" -v x="$4" -v r="${other%% *}" 'BEGIN { printf "  %10d  pith %9d %5.1f%% smaller  %s %9d %5.1f%%  %s\n", n, p, 100 - 100 * p / n, r, x, 100 - 100 * x / n, f }'
}

silesia() {
    get https://mattmahoney.net/dc/silesia.zip "$dir/silesia.zip" 7d1dd71bfecda66a0ca30d863ed031809f67ecf12717a60fe72c1cc39e28434e
    unzip -oq "$dir/silesia.zip" "$@" -d "$dir/silesia"
}
canterbury() {
    get "https://raw.githubusercontent.com/pfalcon/canterbury-corpus/master/canterbury/$1" "$dir/canterbury/$1" "$2"
}

programs() {
    silesia mozilla ooffice
    canterbury sum ee5733cd76ecc2f9d8ff156adc3c02a7a851051dcf43a2d56ff4ee4ff606bdb3
    start programs "xz -9"
    for f in silesia/mozilla silesia/ooffice canterbury/sum; do one "$dir/$f" "${f#*/}"; done
    total
}

tables() {
    silesia nci osdb sao
    canterbury kennedy.xls 9af47239ca29dfe20e633f80bbbb9a4cc9783d0803d7b2b5626f42e4c3790420
    start tables "xz -9"
    for f in canterbury/kennedy.xls silesia/nci silesia/osdb silesia/sao; do one "$dir/$f" "${f#*/}"; done
    total
}

# Three of the four are written as text and the armadillo is big-endian binary, so none is a mesh to Pith.
scans() {
    s=https://graphics.stanford.edu/pub/3Dscanrep
    get $s/bunny.tar.gz "$dir/bunny.tar.gz" a5720bd96d158df403d153381b8411a727a1d73cff2f33dc9b212d6f75455b84
    get $s/armadillo/Armadillo.ply.gz "$dir/armadillo.ply.gz" 8b9b56cc36e66d54429b1e1e75bd89e833645bfe0dc7c1afd1205877a7356a3f
    get $s/dragon/dragon_recon.tar.gz "$dir/dragon.tar.gz" 74ac1d90989c9b1732edee82d57e9ce71452144cf4355f108d8c9c616d28d02f
    get $s/happy/happy_recon.tar.gz "$dir/happy.tar.gz" 409cd294efbfd8244e15a382b95a9423f153b7776e736c9b09f19ec9d3c10ed0
    tar -xzf "$dir/bunny.tar.gz" -C "$dir/stanford" bunny/reconstruction/bun_zipper.ply
    tar -xzf "$dir/dragon.tar.gz" -C "$dir/stanford" dragon_recon/dragon_vrip.ply
    tar -xzf "$dir/happy.tar.gz" -C "$dir/stanford" happy_recon/happy_vrip.ply
    gzip -dc "$dir/armadillo.ply.gz" > "$dir/stanford/armadillo.ply"
    start scans "xz -9"
    for f in bunny/reconstruction/bun_zipper.ply armadillo.ply dragon_recon/dragon_vrip.ply happy_recon/happy_vrip.ply; do
        one "$dir/stanford/$f" "$(basename "$f")"
    done
    total
}

# Binary STL, all of it, as it was on one day: the list and the files come from the same commit.
models() {
    at=11ebb4ee043715aefbba6aeec8a61746fad67fa7
    get "https://api.github.com/repos/nasa/NASA-3D-Resources/git/trees/$at?recursive=1" "$dir/nasa.json"
    grep -o '"path": *"3D Printing/[^"]*\.[sS][tT][lL]"' "$dir/nasa.json" | sed 's/^[^:]*: *"//; s/"$//' | awk -F/ '!seen[$2]++' > "$dir/nasa.txt"
    [ "$(wc -l < "$dir/nasa.txt")" -eq 95 ] || { echo "the list of NASA models is not whole" >&2; exit 1; }
    start models "xz -9"
    i=0
    while read -r w; do
        i=$((i + 1)); f=$dir/nasa/$(printf %02d $i).stl
        get "https://raw.githubusercontent.com/nasa/NASA-3D-Resources/$at/$(echo "$w" | sed 's/ /%20/g')" "$f"
        one "$f" "${w#*/}"
    done < "$dir/nasa.txt"
    total
}

songs() {
    start songs "flac -8 -e -p -s --no-padding --no-seektable"
    while read -r w; do
        f=$dir/musopen/${w%%/*}.wav
        if [ ! -s "$f" ]; then
            ffmpeg -nostdin -v error -y -t 60 -i "https://archive.org/download/MusopenCollectionAsFlac/$w" -map_metadata -1 -fflags +bitexact -c:a pcm_s16le -f wav "$f.part"
            mv "$f.part" "$f"
        fi
        # a minute of 16-bit stereo at 44,100 a second, so a download cut short is not measured
        [ "$(size "$f")" -ge 10584044 ] || { echo "$f is not a whole minute" >&2; exit 1; }
        one "$f" "${w%%/*}"
    done <<'END'
Bach_GoldbergVariations/JohannSebastianBach-01-GoldbergVariationsBwv.988-Aria.flac
Beethoven_CoriolanOverture/LudwigVanBeethoven-CoriolanOverture.flac
Beethoven_EgmontOvertureOp.84/LudwigVanBeethoven-EgmontOvertureOp.84.flac
Beethoven_StringQuartetNo.6inBFlatMajorOp.18/LudwigVanBeethoven-StringQuartetNo.6InBFlatMajorOp.18No.6-01-AllegroConBrio.flac
Beethoven_SymphonyNo.3Eroica/LudwigVanBeethoven-SymphonyNo.3InEFlatMajorEroicaOp.55-01-AllegroConBrio.flac
Borodin_InTheSteppesOfCentralAsia/AlexanderBorodin-InTheSteppesOfCentralAsia.flac
Borodin_StringQuartetNo.1inAMajor/AlexanderBorodin-StringQuartetNo.1InAMajor-01-Moderato-Allegro.flac
Borodin_StringQuartetNo.2inDMajor/AlexanderBorodin-StringQuartetNo.2InDMajor-01-AllegroModerato.flac
Brahms_SymphonyNo.1inCMinor/JohannesBrahms-SymphonyNo.1InCMinorOp.68-01-UnPocoSostenuto-Allegro.flac
Brahms_SymphonyNo.2inDMajor/JohannesBrahms-SymphonyNo.2InDMajorOp.73-01-AllegroNonTroppo.flac
Brahms_SymphonyNo.3inFMajor/JohannesBrahms-SymphonyNo.3InFMajorOp.90-01-AllegroConBrio.flac
Brahms_SymphonyNo.4inEMinor/JohannesBrahms-SymphonyNo.4InEMinorOp.98-01-AllegroNonTroppo.flac
Brahms_TragicOverture/JohannesBrahms-TragicOverture.flac
Dvorak_StringQuartetNo.10inEFlatOp.51/AntonnDvorak-StringQuartetNo.10InEFlatOp.51-01-AllegroMaNonTroppo.flac
Dvorak_StringQuartetNo.12inFMajorOp.96/AntonnDvorak-StringQuartetNo.12InFMajorOp.96American-01-AllegroMaNonTroppo.flac
Greig_PeerGynt/EdvardGrieg-PeerGyntSuiteNo.1Op.46-01-Morning.flac
Haydn_StringQuartetInDMajorOp.64/JosephHaydn-StringQuartetInDOp.645H363Lark-01-AllegroModerato.flac
Mendelssohn_Hebrides/FelixMendelssohn-HebridesOvertureFingalsCave.flac
Mendelssohn_ItalianSymphony/FelixMendelssohn-SymphonyNo.4InAMajorOp.90italian-01-AllegroVivace.flac
Mendelssohn_ScottishSymphony/FelixMendelssohn-SymphonyNo.3InAMinorscottishOp.56-01-AndanteConMoto.flac
Mendelssohn_StringQuartetNo.6inFMinorOp.80/FelixMendelssohn-StringQuartetNo.6InFMinorOp.80-01-AllegroVivaceAssai.flac
Mozart_MagicFluteOverture/WolfgangAmadeusMozart-MagicFluteOverture.flac
Mozart_MarriageOfFigaro/WolfgangAmadeusMozart-MarriageOfFigaro.flac
Mozart_StringQuartetNo.15inDMinorK421/WolfgangAmadeusMozart-StringQuartetNo.15InDMinorK421-01-AllegroModerato.flac
Mozart_StringQuartetNo.19inCMajorK465/WolfgangAmadeusMozart-StringQuartetNo.19InCK465Dissonance-01-AdagioAllegro.flac
Mozart_SymphonyNo.40inGMinor/WolfgangAmadeusMozart-SymphonyNo.40InGMinorK.550-01-MoltoAllegro.flac
Rimsky-Korsakov_RussianOverture/NikolaiRimsky-korsakov-RussianEasterFestivalOvertureOp.36.flac
Schubert_SonataInAMajorD.664/FranzSchubert-SonataInAMajorD.664-01-AllegroModerato.flac
Schubert_SonataInAMinorD.784/FranzSchubert-SonataInAMinorD.784-01-AllegroGiusto.flac
Schubert_SonataInAMinorD.845/FranzSchubert-SonataInAMinorD.845-01-Moderato.flac
Schubert_SonataInAMinorD.959/FranzSchubert-SonataInAMinorD.959-01-Allegro.flac
Schubert_SonataInCMinorD.958/FranzSchubert-SonataInCMinorD.958-01-Allegro.flac
Schubert_SonataInDMajorD.850/FranzSchubert-SonataInDMajorD.850-01-AllegroVivace.flac
Schubert_SonataInEFlatMajorD.568/FranzSchubert-SonataInEFlatMajorD.568-01-AllegroModerato.flac
Smetana_Vltava/BedichSmetana-MVlast-Vltava.flac
Suk_Meditation/JosefSuk-Meditation.flac
Tchaikovsky_SymphonyPathetique/PyotrIlyichTchaikovsky-SymphonyNo.6InBMinorOp.74pathtique-01-AdagioAllegroNonTroppo.flac
END
    total
}

[ $# -gt 0 ] || set -- programs tables scans models songs
for k in "$@"; do
    case $k in
        programs | tables | scans | models | songs) "$k" ;;
        *) echo "usage: sh examples/sets.sh [programs|tables|scans|models|songs]..." >&2; exit 2 ;;
    esac
done
