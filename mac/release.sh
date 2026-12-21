#!/bin/sh
# Signs build/Pith.app with the Developer ID certificate, has Apple notarize it, and leaves build/Pith-mac.zip.
# Needs devid.p12 and devid.p12.pass in ~/.appstoreconnect/devid, and a signed-in `asc`.
# Same recipe as jmux/scripts/notarize.sh.
set -eu
cd "$(dirname "$0")/.."
app=build/Pith.app zip=build/Pith-mac.zip
[ "$(lipo -archs "$app/Contents/MacOS/Pith" | wc -w | tr -d ' ')" = 2 ] || { echo "error: run mac/build.sh first, for both chips" >&2; exit 1; }
cert=$HOME/.appstoreconnect/devid
work=$(mktemp -d) kc="" pass=$(uuidgen) id=""
before=$(security list-keychains -d user | tr -d '" ')
# shellcheck disable=SC2086 # one path per word
drop() { security list-keychains -d user -s $before; [ -z "$kc" ] || security delete-keychain "$kc" 2>/dev/null || true; }
trap 'drop; rm -rf "${work:?}"' EXIT
trap 'exit 130' INT TERM
# On macOS 13 many new keychains cannot find Apple's chain, and a bad one stays bad: try each on a small file.
n=0
until [ -n "$id" ] && cp /bin/ls "$work/try" && codesign --force -s "$id" "$work/try" 2>/dev/null; do
    n=$((n + 1)); [ $n -le 15 ] || { echo "error: codesign cannot use the certificate in $cert" >&2; exit 1; }
    [ $n = 1 ] || sleep 15
    drop
    kc="$work/sign$n.keychain-db"
    security create-keychain -p "$pass" "$kc"; security unlock-keychain -p "$pass" "$kc"; security set-keychain-settings "$kc"
    security import "$cert/devid.p12" -k "$kc" -P "$(cat "$cert/devid.p12.pass")" -T /usr/bin/codesign >/dev/null
    security set-key-partition-list -S apple-tool:,apple: -s -k "$pass" "$kc" >/dev/null
    # shellcheck disable=SC2086
    security list-keychains -d user -s "$kc" $before
    [ ! -f "$cert/g2.pem" ] || security verify-cert -c "$cert/devid.pem" -c "$cert/g2.pem" -p codeSign >/dev/null 2>&1 || true
    id=$(security find-identity -v -p codesigning "$kc" | awk '/Developer ID Application/ {print $2; exit}')
done
echo "signing keychain ready after $n"
codesign --force --timestamp --options runtime --sign "$id" "$app"
codesign --verify --strict "$app"
rm -f "$zip"; ditto -c -k --sequesterRsrc --keepParent "$app" "$zip"
asc notarization submit --file "$zip" --wait
xcrun stapler staple "$app"
rm -f "$zip"; ditto -c -k --sequesterRsrc --keepParent "$app" "$zip"
spctl -a -vv -t exec "$app"
echo "ready: $zip"
