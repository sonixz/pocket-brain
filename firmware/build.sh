#!/usr/bin/env bash
# Builds the Pocket Brain firmware for the Xteink X4 Pro:
#   pinned CrossPoint + patches/ + overlay/ + Pocket Brain libraries -> pio run -e x4pro
# Usage: firmware/build.sh [work-dir]    (default: build/crosspoint)
# Never uploads, never opens a serial port: it only compiles.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
# shellcheck disable=SC1091
source "$HERE/crosspoint.lock"
WORK=${1:-${PB_FIRMWARE_WORK:-$ROOT/build/crosspoint}}
ENV=${PB_FIRMWARE_ENV:-x4pro}

"$HERE/scripts/check-patches.sh"
"$HERE/scripts/fetch-crosspoint.sh" "$WORK"

for patch in "$HERE"/patches/*.patch; do
  git -C "$WORK" apply --whitespace=nowarn --check "$patch"
  git -C "$WORK" apply --whitespace=nowarn "$patch"
  echo "build: applied $(basename "$patch")"
done

# Overlay: new files only. Refuse to overwrite anything CrossPoint ships.
(cd "$HERE/overlay" && find . -type f) | while read -r file; do
  if git -C "$WORK" cat-file -e "HEAD:${file#./}" 2>/dev/null; then
    echo "build: overlay file ${file#./} would replace a CrossPoint file" >&2
    exit 1
  fi
done
cp -R "$HERE/overlay/." "$WORK/"

# Pocket Brain libraries (MIT), without host-only code. pb_tls uses the
# mbedTLS that ESP-IDF ships.
for lib in pb_core pb_mcp pb_memory pb_tls; do
  rm -rf "${WORK:?}/lib/$lib"
  mkdir -p "$WORK/lib/$lib"
  cp -R "$ROOT/lib/$lib/include" "$ROOT/lib/$lib/src" "$WORK/lib/$lib/"
  if [ -f "$ROOT/lib/$lib/library.json" ]; then cp "$ROOT/lib/$lib/library.json" "$WORK/lib/$lib/"; fi
done

(cd "$WORK" && pio run -e "$ENV")

BIN="$WORK/.pio/build/$ENV/firmware.bin"
SIZE=$(stat -c %s "$BIN")
echo "build: firmware.bin $SIZE bytes (limit $MAX_APP_BYTES)"
if [ "$SIZE" -ge "$MAX_APP_BYTES" ]; then
  echo "build: firmware.bin does not fit the 0x640000 app slot" >&2
  exit 1
fi
sha256sum "$BIN"
