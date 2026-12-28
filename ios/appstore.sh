#!/bin/bash
# Signs the iPhone app that GitHub built (artifact "ios-store" of the ios workflow) and makes the .ipa to upload:
#   ios/appstore.sh <Pith-unsigned.zip> [out folder]
# GitHub builds it because the store wants the newest Xcode; the certificate never leaves this Mac. It doesn't upload or submit.
set -euo pipefail
KEYS=${KEYS:-$HOME/.appstoreconnect}; ZIP=$1; OUT=$(mkdir -p "${2:-build/appstore}" && cd "${2:-build/appstore}" && pwd)
PROFILE=$KEYS/pith/IOS.mobileprovision
WORK=$(mktemp -d); KC="$WORK/sign.keychain-db"; KP=$(uuidgen)
BEFORE=$(security list-keychains -d user | tr -d '" ')
cleanup() { security list-keychains -d user -s $BEFORE; security delete-keychain "$KC" 2>/dev/null || true; rm -rf "${WORK:?}"; }
trap cleanup EXIT

mkdir "$WORK/Payload"; ditto -x -k "$ZIP" "$WORK/Payload"; APP="$WORK/Payload/Pith.app"
[ "$(defaults read "$APP/Info.plist" CFBundleIdentifier)" = com.nulljosh.pith ] || { echo "not Pith"; exit 1; }
VERSION=$(defaults read "$APP/Info.plist" CFBundleShortVersionString)
# On macOS 13 a new keychain sometimes can't find Apple's chain, however long you wait, so each one is tried on a small file first
keys() {
  security list-keychains -d user -s $BEFORE; security delete-keychain "$KC" 2>/dev/null || true
  KC="$WORK/sign$(uuidgen).keychain-db"   # a new name each time: a bad one is remembered by its path
  security create-keychain -p "$KP" "$KC"; security unlock-keychain -p "$KP" "$KC"; security set-keychain-settings "$KC"
  security import "$KEYS/ios/dist.p12" -k "$KC" -P "$(cat "$KEYS/ios/dist.p12.pass")" -T /usr/bin/codesign > /dev/null
  security import "$KEYS/wwdr-g3.cer" -k "$KC" > /dev/null
  security set-key-partition-list -S apple-tool:,apple: -s -k "$KP" "$KC" > /dev/null
  security list-keychains -d user -s "$KC" $BEFORE
  WHO=$(security find-identity -v -p codesigning "$KC" | awk '/Apple Distribution/ {print $2; exit}')
  [ -n "$WHO" ] || return 1
  cp /bin/ls "$WORK/try"; codesign --force -s "$WHO" "$WORK/try" 2> /dev/null
}
for n in 1 2 3 4 5 6 7 8 9 10; do keys && break; [ $n = 10 ] && { echo "codesign can't use the certificate"; exit 1; }; sleep 15; done
cp "$PROFILE" "$APP/embedded.mobileprovision"; xattr -cr "$APP"; chmod -R a+rX "$APP"   # the store refuses files only we can read
security cms -D -i "$PROFILE" > "$WORK/p.plist"; plutil -extract Entitlements xml1 -o "$WORK/e.plist" "$WORK/p.plist"
codesign --force --timestamp --entitlements "$WORK/e.plist" -s "$WHO" "$APP"
codesign --verify --strict "$APP"
(cd "$WORK" && rm -f "$OUT/Pith-$VERSION.ipa" && zip -qry "$OUT/Pith-$VERSION.ipa" Payload)
echo "ready: $OUT/Pith-$VERSION.ipa"
