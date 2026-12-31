#!/bin/sh
# App Store pictures of the iPhone and iPad app, from simulators (GitHub's Macs run this).
#   sh ios/shots.sh <out folder>
set -eu
cd "$(dirname "$0")/.."
out=$1 id=com.nulljosh.pith
sh ios/build.sh
make pith
files=$(mktemp -d)
for f in alice.txt march.wav orange.bmp gertie.y4m; do
    cp "site/demos/$f.pith" "$files/"
    ./pith d "$files/$f.pith" "$files/$f"
    rm "$files/$f.pith"
done
for name in iphone ipad; do
    want='iPhone .* Pro Max'
    [ $name = ipad ] && want='iPad Pro 13'
    d=$(xcrun simctl list devices available -j | WANT="$want" python3 -c '
import json, os, re, sys
ds = [(k, d) for k, v in json.load(sys.stdin)["devices"].items() if "iOS" in k for d in v if re.match(os.environ["WANT"], d["name"])]
print(sorted(ds, key=lambda x: ([int(n) for n in x[0].split("iOS-")[1].split("-")], x[1]["name"]))[-1][1]["udid"])')
    xcrun simctl boot "$d"
    xcrun simctl bootstatus "$d" -b >/dev/null
    xcrun simctl status_bar "$d" override --time 9:41 --batteryState charged --batteryLevel 100 --cellularBars 4 --wifiBars 3
    xcrun simctl install "$d" build/ios/Pith.app
    docs="$(xcrun simctl get_app_container "$d" $id data)/Documents"
    mkdir -p "$docs" "$out/$name"
    # picture <name> <light|dark> <seconds> [app arguments]
    picture() {
        shot=$1 look=$2 wait=$3
        shift 3
        rm -f "$docs"/*
        cp "$files"/* "$docs/"
        xcrun simctl ui "$d" appearance "$look"
        xcrun simctl launch "$d" $id "$@"
        sleep "$wait"
        xcrun simctl io "$d" screenshot --type=jpeg "$out/$name/$shot.jpg"   # the store refuses transparency
        xcrun simctl terminate "$d" $id
    }
    picture 1-empty light 8
    picture 2-packed light 45 -add alice.txt -add march.wav -add orange.bmp -add gertie.y4m
    picture 3-dark dark 45 -add alice.txt -add march.wav -add orange.bmp -add gertie.y4m
    picture 4-result light 30 -add orange.bmp
    xcrun simctl shutdown "$d"
done
ls -l "$out"/*
