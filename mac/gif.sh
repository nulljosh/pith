#!/bin/sh
# The moving picture of the app for the landing page, drawn offscreen into site/.
#   sh mac/gif.sh <folder with alice.txt, march.wav, orange.bmp and gertie.y4m>
set -eu
src=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
arch=$(uname -m)
mkdir -p build/gif
c++ -O2 -std=c++17 -mmacosx-version-min=13.0 -c -o build/gif/bridge.o mac/Bridge.cpp
swiftc -swift-version 5 -target "$arch-apple-macos13.0" -import-objc-header mac/Bridge.h -parse-as-library \
    mac/Model.swift mac/Views.swift mac/gif.swift build/gif/bridge.o -lc++ -o build/gif/gif
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
for f in alice.txt march.wav orange.bmp gertie.y4m; do cp "$src/$f" "$work/$f"; done
./build/gif/gif "$work" site
