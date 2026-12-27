#!/bin/sh
# Tries to break the Mac app with files made to do harm, offscreen. A frame of the
# window after every attack goes to build/attack, for a film. Needs ./pith (make).
set -eu
cd "$(dirname "$0")/.."
arch=$(uname -m)
rm -rf build/attack && mkdir -p build/attack
c++ -O2 -std=c++17 -mmacosx-version-min=13.0 -c -o build/attack/bridge.o mac/Bridge.cpp
swiftc -swift-version 5 -target "$arch-apple-macos13.0" -import-objc-header mac/Bridge.h -parse-as-library \
    mac/Model.swift mac/Views.swift mac/attack.swift build/attack/bridge.o -lc++ -o build/attack/attack
top=$(mktemp -d)
disk=$(hdiutil attach -nomount ram://16384 | awk '{print $1}')   # an 8 MB disk, to run out of room on
trap 'hdiutil detach "$disk" -force >/dev/null 2>&1; chmod -R u+rwx "${top:?}"; rm -rf "${top:?}"' EXIT
diskutil erasevolume HFS+ "pith-tiny-$$" "$disk" >/dev/null
mkdir "$top/work" "$top/outside"
python3 tools/gen-attacks.py ./pith "$top/work" "$top/outside"
./build/attack/attack "$top/work" build/attack "/Volumes/pith-tiny-$$" "$top/outside"
