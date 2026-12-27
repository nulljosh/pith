#!/bin/sh
# Makes the App Store pictures in build/shots, from the files behind the site's demos.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d); trap 'rm -rf "${work:?}"' EXIT
mkdir -p build/shots; make pith > /dev/null
for f in alice.txt kennedy.xls hohohorde.wasm wrench.stl orange.stl; do ./pith d "site/demos/$f.pith" "$work/$f"; done
c++ -O2 -std=c++17 -mmacosx-version-min=13.0 -c -o build/shots/bridge.o mac/Bridge.cpp
swiftc -swift-version 5 -target "$(uname -m)-apple-macos13.0" -import-objc-header mac/Bridge.h -parse-as-library \
    mac/Model.swift mac/Views.swift mac/shots.swift build/shots/bridge.o -lc++ -o build/shots/shots
APP_SANDBOX_CONTAINER_ID=shots build/shots/shots "$work" build/shots
