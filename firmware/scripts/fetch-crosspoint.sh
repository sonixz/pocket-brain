#!/usr/bin/env bash
# Fetches CrossPoint at the pinned commit (and its FreeInk SDK submodule) into
# $1, or checks that an existing checkout is exactly that commit.
# Refuses to continue on any other commit. Network: GitHub, read-only.
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
# shellcheck disable=SC1091
source "$HERE/crosspoint.lock"
DEST=${1:?usage: fetch-crosspoint.sh <dir>}

if [ ! -d "$DEST/.git" ]; then
  mkdir -p "$DEST"
  git -C "$DEST" init -q
  git -C "$DEST" remote add origin "$CROSSPOINT_URL"
fi
if [ "$(git -C "$DEST" rev-parse -q --verify HEAD 2>/dev/null || true)" != "$CROSSPOINT_COMMIT" ]; then
  git -C "$DEST" fetch -q --depth 1 origin "$CROSSPOINT_COMMIT"
  git -C "$DEST" checkout -q -f --detach FETCH_HEAD
fi
# Back to the pristine pinned tree: drops earlier patches and overlay files,
# keeps ignored build caches (.pio).
git -C "$DEST" checkout -q -f "$CROSSPOINT_COMMIT"
git -C "$DEST" clean -q -fd
git -C "$DEST" submodule update -q --init --depth 1 freeink-sdk
git -C "$DEST/freeink-sdk" checkout -q -f "$FREEINK_SDK_COMMIT" 2>/dev/null || {
  git -C "$DEST/freeink-sdk" fetch -q --depth 1 origin "$FREEINK_SDK_COMMIT"
  git -C "$DEST/freeink-sdk" checkout -q -f FETCH_HEAD
}
git -C "$DEST/freeink-sdk" clean -q -fd

actual=$(git -C "$DEST" rev-parse HEAD)
sdk=$(git -C "$DEST/freeink-sdk" rev-parse HEAD)
if [ "$actual" != "$CROSSPOINT_COMMIT" ] || [ "$sdk" != "$FREEINK_SDK_COMMIT" ]; then
  echo "fetch-crosspoint: refusing: got CrossPoint $actual / SDK $sdk, pinned $CROSSPOINT_COMMIT / $FREEINK_SDK_COMMIT" >&2
  exit 1
fi
echo "fetch-crosspoint: CrossPoint $actual, FreeInk SDK $sdk"
