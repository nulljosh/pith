#!/bin/sh
# Builds build/ios/Pith.app for the iPhone and iPad simulator. Needs Xcode. It signs and uploads nothing.
#   sh ios/build.sh && xcrun simctl install booted build/ios/Pith.app
# SDK=iphoneos sh ios/build.sh builds for a real device, unsigned.
set -eu
cd "$(dirname "$0")/.."
sdk=${SDK:-iphonesimulator}
if [ "$sdk" = iphoneos ]; then target=arm64-apple-ios16.0; else target="$(uname -m)-apple-ios16.0-simulator"; fi
root=$(xcrun --sdk "$sdk" --show-sdk-path)
app=build/ios/Pith.app
rm -rf build/ios
mkdir -p "$app"
xcrun --sdk "$sdk" clang++ -O2 -std=c++17 -target "$target" -isysroot "$root" -c -o build/ios/bridge.o mac/Bridge.cpp
xcrun --sdk "$sdk" swiftc -O -swift-version 5 -target "$target" -sdk "$root" -import-objc-header mac/Bridge.h \
    mac/Model.swift mac/Views.swift ios/App.swift build/ios/bridge.o -lc++ -o "$app/Pith"
cp ios/Info.plist "$app/Info.plist"
cp site/icon-180.png "$app/icon-180.png"
echo "built $app ($target)"
