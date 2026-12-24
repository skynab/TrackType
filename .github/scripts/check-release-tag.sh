#!/usr/bin/env bash
# check-release-tag.sh <tag>: fails unless the tag is "v" and the version in
# CMakeLists.txt.  Otherwise the packages would carry another version than their
# release, and the app would go on announcing the update it already is.
set -euo pipefail

tag=$1
version=$(sed -nE 's/^project\(TrackType VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt)
if [ -z "$version" ]; then
  echo "::error::no version found in CMakeLists.txt"
  exit 1
fi
if [ "$tag" != "v$version" ]; then
  echo "::error::tag $tag does not match version $version in CMakeLists.txt (expected v$version)"
  exit 1
fi
echo "Releasing $version"
