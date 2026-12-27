#!/bin/sh
# Runs build/Pith.app in the App Store's sandbox, in the background, and packs
# and unpacks a file and a folder through it. Uses, then clears, its own names in Downloads.
set -u
cd "$(dirname "$0")/.."
work=$(mktemp -d); app="$work/Pith.app"; d="$HOME/Downloads"; n="pith-qa-$$"; failures=0
trap 'pkill -f "$app/Contents/MacOS/Pith"; rm -rf "${work:?}" "$d/$n.txt" "$d/$n.txt.pith" "$d/$n-folder" "$d/$n-folder.pith"' EXIT
check() { if [ "$1" = 0 ]; then echo "PASS $2"; else echo "FAIL $2"; failures=1; fi; }
wait_for() { i=0; while [ ! -e "$1" ] && [ $i -lt 30 ]; do sleep 1; i=$((i + 1)); done; [ -e "$1" ]; }
ditto build/Pith.app "$app"
codesign --force -s - --entitlements mac/Pith.entitlements "$app" 2> /dev/null
mkdir -p "$work/$n-folder/inner"
cp docs/whitepaper.md "$work/$n.txt"; cp docs/whitepaper.md "$work/$n-folder/inner/a.txt"
open -g -n -a "$app" "$work/$n.txt" "$work/$n-folder"
wait_for "$d/$n.txt.pith" && wait_for "$d/$n-folder.pith"; check $? "packs a file and a folder into Downloads"
open -g -a "$app" "$d/$n.txt.pith" "$d/$n-folder.pith"
wait_for "$d/$n.txt" && cmp "$d/$n.txt" docs/whitepaper.md; check $? "unpacks the file, byte for byte"
wait_for "$d/$n-folder" && cmp "$d/$n-folder/inner/a.txt" docs/whitepaper.md; check $? "unpacks the folder"
xattr -p com.apple.quarantine "$d/$n.txt" > /dev/null 2>&1; check $? "what it unpacks still carries the download mark"
exit $failures
