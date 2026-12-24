#!/usr/bin/env bash
# check-macos-app.sh <TrackType.app>: fails unless the app can run on another Mac
# with the oldest macOS its Info.plist names.  Every binary in it must be built for
# that macOS or an older one, have the app's own architectures, and load nothing
# from outside the app but macOS's own libraries; and the signature must be intact
# (Apple silicon runs nothing without one; an ad-hoc one will do).
set -euo pipefail

app=${1%/}
plist="$app/Contents/Info.plist"
oldest=$(plutil -extract LSMinimumSystemVersion raw "$plist")
main="$app/Contents/MacOS/$(plutil -extract CFBundleExecutable raw "$plist")"
archs=$(lipo -archs "$main")

failed=0
fail() { echo "::error::$1"; failed=1; }

# Whether version $1 is newer than $2.
newer() { [ "$1" != "$2" ] && [ "$(printf '%s\n' "$1" "$2" | sort -V | tail -1)" = "$1" ]; }

count=0
while IFS= read -r -d '' file; do
  has=$(lipo -archs "$file" 2>/dev/null) || continue   # not a binary
  count=$((count + 1))
  name=${file#"$app/"}
  for arch in $archs; do
    if [[ " $has " != *" $arch "* ]]; then
      fail "$name has no $arch code (only $has)"
      continue
    fi
    # LC_BUILD_VERSION's minos, or "version" in the older LC_VERSION_MIN_MACOSX.
    minos=$(otool -arch "$arch" -l "$file" | awk '
      $1 == "cmd" { cmd = $2 }
      (cmd == "LC_BUILD_VERSION" && $1 == "minos") ||
      (cmd == "LC_VERSION_MIN_MACOSX" && $1 == "version") { v = $2 }
      END { print v }')
    if [ -z "$minos" ]; then
      fail "$name does not say which macOS it needs"
    elif newer "$minos" "$oldest"; then
      fail "$name needs macOS $minos, but the app says $oldest"
    fi
    while IFS= read -r lib; do
      case "$lib" in
        /usr/lib/*|/System/Library/*) continue ;;
        @rpath/*)           inside="$app/Contents/Frameworks/${lib#@rpath/}" ;;
        @executable_path/*) inside="$app/Contents/MacOS/${lib#@executable_path/}" ;;
        @loader_path/*)     inside="$(dirname "$file")/${lib#@loader_path/}" ;;
        *) fail "$name loads $lib, which other Macs do not have"; continue ;;
      esac
      [ -e "$inside" ] || fail "$name loads $lib, which is not in the app"
    done < <(otool -arch "$arch" -l "$file" | awk '
      $1 == "cmd" { cmd = $2 }
      cmd ~ /^LC_(LOAD|LOAD_WEAK|REEXPORT)_DYLIB$/ && $1 == "name" { print $2 }')
  done
done < <(find "$app" -type f -print0)

[ "$count" -gt 1 ] || fail "found $count binaries in $app: Qt is missing"
codesign --verify --deep --strict "$app" || fail "the signature of $app is broken"

[ "$failed" -eq 0 ] || exit 1
echo "$app: $count binaries, for macOS $oldest or later on $archs"
