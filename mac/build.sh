#!/bin/sh
# Builds build/Pith.app for Intel and Apple silicon. Needs only the command line tools.
# ARCHS="x86_64" mac/build.sh builds one of them, faster.
set -eu
cd "$(dirname "$0")/.."
app=build/Pith.app
rm -rf build/mac "$app"
mkdir -p build/mac "$app/Contents/MacOS" "$app/Contents/Resources"
slices=
for arch in ${ARCHS:-x86_64 arm64}; do
    c++ -O2 -std=c++17 -arch "$arch" -mmacosx-version-min=13.0 -c -o "build/mac/$arch.o" mac/Bridge.cpp
    swiftc -O -swift-version 5 -target "$arch-apple-macos13.0" -import-objc-header mac/Bridge.h \
        mac/Model.swift mac/Views.swift mac/App.swift "build/mac/$arch.o" -lc++ -o "build/mac/Pith-$arch"
    slices="$slices build/mac/Pith-$arch"
done
# shellcheck disable=SC2086
lipo -create $slices -output "$app/Contents/MacOS/Pith"
cp mac/Info.plist "$app/Contents/Info.plist"
cp mac/Pith.icns "$app/Contents/Resources/Pith.icns"
codesign --force --sign "${SIGN:--}" --options runtime "$app"
codesign --verify --strict "$app"
echo "built $app ($(lipo -archs "$app/Contents/MacOS/Pith"))"
