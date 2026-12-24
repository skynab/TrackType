#!/usr/bin/env bash
# draft-release.sh <tag> <folder>: puts the packages in <folder> (and its
# subfolders), with their SHA-256 checksums, in a draft release for the tag.
# Run again, it replaces the draft's files; it never touches a published release.
# Needs gh, with GH_TOKEN and GH_REPO set.
set -euo pipefail

tag=$1
folder=$2

files=()
for pattern in 'TrackType-Windows-Setup.exe' 'TrackType-macOS.dmg' \
               'TrackType-Linux.AppImage' 'tracktype*.deb'; do
  found=$(find "$folder" -type f -name "$pattern")
  if [ -z "$found" ] || [ "$(printf '%s\n' "$found" | wc -l)" -ne 1 ]; then
    echo "::error::expected one $pattern, found: ${found:-none}"
    exit 1
  fi
  files+=("$found")
done

# Names without folders, so that "sha256sum -c" works next to the downloads.
sums="$folder/SHA256SUMS.txt"
: > "$sums"
for file in "${files[@]}"; do
  (cd "$(dirname "$file")" && sha256sum "$(basename "$file")") >> "$sums"
done
cat "$sums"

# "missing" only when gh says so: another failure must not look like it.
if draft=$(gh release view "$tag" --json isDraft --jq .isDraft 2>&1); then
  if [ "$draft" != true ]; then
    echo "::error::$tag is already published"
    exit 1
  fi
elif [[ "$draft" == *"release not found"* ]]; then
  gh release create "$tag" --draft --verify-tag --title "TrackType ${tag#v}" --generate-notes
else
  echo "::error::could not look up the release: $draft"
  exit 1
fi
gh release upload "$tag" --clobber "${files[@]}" "$sums"
