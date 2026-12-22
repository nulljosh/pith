#!/bin/sh
# Checks the Mac app offscreen. Pictures go to build/qa.
set -eu
cd "$(dirname "$0")/.."
arch=$(uname -m)
mkdir -p build/qa
c++ -O2 -std=c++17 -mmacosx-version-min=13.0 -c -o build/qa/bridge.o mac/Bridge.cpp
swiftc -swift-version 5 -target "$arch-apple-macos13.0" -import-objc-header mac/Bridge.h -parse-as-library \
    mac/Model.swift mac/Views.swift mac/qa.swift build/qa/bridge.o -lc++ -o build/qa/qa
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
base=https://raw.githubusercontent.com/pfalcon/canterbury-corpus/master/canterbury
for f in alice29.txt kennedy.xls; do
    if [ -n "${CORPUS:-}" ]; then cp "$CORPUS/$f" "$work/$f"; else curl -fsS -o "$work/$f" "$base/$f"; fi
done
mkdir "$work/folder" "$work/odd.pith"
head -c 9000 /dev/zero > "$work/odd.pith/zeros"
printf "start in the middle\n" > "$work/folder/inside.txt"
: > "$work/empty.txt"
printf 'PITH\013\001nonsense' > "$work/broken.pith"
head -c 200000 /dev/urandom > "$work/noise.bin"
head -c 40000000 /dev/urandom > "$work/photos.bin"
./build/qa/qa "$work" build/qa
