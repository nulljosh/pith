#!/bin/bash
# Signs build/Pith.app for the Mac App Store, in its sandbox, and makes the package to upload:
#   mac/build.sh && mac/appstore.sh
# Needs the Apple Distribution and installer certificates and the profile (folders below). It uploads nothing.
# The same recipe as flamingo/scripts/appstore-mac.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
KEYS=${KEYS:-$HOME/.appstoreconnect}; OUT=build/appstore; mkdir -p "$OUT"
[ "$(lipo -archs build/Pith.app/Contents/MacOS/Pith | wc -w | tr -d ' ')" = 2 ] || { echo "error: run mac/build.sh first, for both chips" >&2; exit 1; }
WORK=$(mktemp -d); KC="$WORK/sign.keychain-db"; KP=$(uuidgen); PASS="$KEYS/ios/dist.p12.pass"
BEFORE=$(security list-keychains -d user | tr -d '" ')
# shellcheck disable=SC2086 # one path per word
cleanup() { security list-keychains -d user -s $BEFORE; security delete-keychain "$KC" 2>/dev/null || true; rm -rf "${WORK:?}"; }
trap cleanup EXIT

# On macOS 13 a new keychain sometimes cannot find Apple's chain, so each one is tried on a small file first.
keys() {
  # shellcheck disable=SC2086
  security list-keychains -d user -s $BEFORE; security delete-keychain "$KC" 2>/dev/null || true
  KC="$WORK/sign$(uuidgen).keychain-db"   # a new name each time: a bad one is remembered by its path
  security create-keychain -p "$KP" "$KC"; security unlock-keychain -p "$KP" "$KC"; security set-keychain-settings "$KC"
  security import "$KEYS/ios/dist.p12" -k "$KC" -P "$(cat "$PASS")" -T /usr/bin/codesign > /dev/null
  security import "$KEYS/temida/installer.p12" -k "$KC" -P "$(cat "$PASS")" -T /usr/bin/productbuild -T /usr/bin/productsign > /dev/null
  security import "$KEYS/wwdr-g3.cer" -k "$KC" > /dev/null   # Apple's own, which the certificates hang from
  security set-key-partition-list -S apple-tool:,apple: -s -k "$KP" "$KC" > /dev/null
  # shellcheck disable=SC2086
  security list-keychains -d user -s "$KC" $BEFORE
  WHO=$(security find-identity -v -p codesigning "$KC" | awk '/Apple Distribution/ {print $2; exit}')
  INST=$(security find-identity -v "$KC" | awk -F'"' '/Mac Developer Installer/ {print $2; exit}')
  [ -n "$WHO" ] && [ -n "$INST" ] || { echo "a signing certificate is missing"; exit 1; }
  cp /bin/ls "$WORK/try"; codesign --force -s "$WHO" "$WORK/try" 2> /dev/null && echo "keychain ready after $n"
}
for n in 1 2 3 4 5 6 7 8 9 10; do keys && break; [ "$n" = 10 ] && { echo "codesign cannot use the certificate"; exit 1; }; sleep 15; done

APP="$WORK/Pith.app"; ditto build/Pith.app "$APP"
VERSION=$(defaults read "$APP/Contents/Info.plist" CFBundleShortVersionString)
echo "sign $VERSION"
cp "$KEYS/pith/MAC.profile" "$APP/Contents/embedded.provisionprofile"; xattr -cr "$APP"; chmod -R a+rX "$APP"   # the store refuses files only we can read
# the store needs the app and team ids in the signature, as the profile has them
security cms -D -i "$KEYS/pith/MAC.profile" > "$WORK/p.plist"; cp mac/Pith.entitlements "$WORK/e.plist"
TEAM=$(plutil -extract TeamIdentifier.0 raw "$WORK/p.plist")
/usr/libexec/PlistBuddy -c "Add :com.apple.application-identifier string $TEAM.com.nulljosh.pith" -c "Add :com.apple.developer.team-identifier string $TEAM" "$WORK/e.plist"
codesign --force --options runtime --timestamp --entitlements "$WORK/e.plist" -s "$WHO" "$APP"
codesign --verify --strict "$APP"

productbuild --component "$APP" /Applications --sign "$INST" --keychain "$KC" "$OUT/Pith-$VERSION.pkg" > /dev/null
pkgutil --check-signature "$OUT/Pith-$VERSION.pkg" | sed -n 2,3p
echo "ready: $OUT/Pith-$VERSION.pkg"
