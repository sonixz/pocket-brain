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
# mbedTLS that ESP-IDF ships. pb_ui holds the Pocket Habit screens, pb_portal
# the web portal for the owner's browser.
for lib in pb_core pb_mcp pb_memory pb_tls pb_ui pb_portal; do
  rm -rf "${WORK:?}/lib/$lib"
  mkdir -p "$WORK/lib/$lib"
  cp -R "$ROOT/lib/$lib/include" "$ROOT/lib/$lib/src" "$WORK/lib/$lib/"
  if [ -f "$ROOT/lib/$lib/library.json" ]; then cp "$ROOT/lib/$lib/library.json" "$WORK/lib/$lib/"; fi
done

# The portal's page goes into the image as data: the committed gzip file, which the
# tool first unpacks and compares with lib/pb_portal/web/portal.html byte for byte,
# and the two hashes the page's policy names. Nothing is compressed here, so the
# bytes do not depend on the zlib of the computer that builds. The host build makes
# the same source file with the same tool (Makefile, PORTAL_PAGE_SRC).
python3 -I "$ROOT/tools/pbportal/embed_page.py" source "$ROOT/lib/pb_portal/web/portal.html" \
  "$ROOT/lib/pb_portal/web/portal.html.gz" "$WORK/lib/pb_portal/src/portal_page_data.cpp"
echo "build: portal page embedded ($(stat -c %s "$ROOT/lib/pb_portal/web/portal.html.gz") bytes, gzip)"

# Reproducible: __DATE__/__TIME__ (used by CrossPoint and the Arduino core)
# come from crosspoint.lock, not the clock. GCC reads this.
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$PB_SOURCE_DATE_EPOCH}
export SOURCE_DATE_EPOCH
echo "build: SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH"
# Same bytes from any work directory and any home: assert messages and debug
# info would otherwise carry both paths.
PIO_CORE=${PLATFORMIO_CORE_DIR:-$HOME/.platformio}
WORK_ABS=$(cd "$WORK" && pwd -P)
export PLATFORMIO_BUILD_FLAGS="${PLATFORMIO_BUILD_FLAGS:-} -ffile-prefix-map=$WORK_ABS=/crosspoint -ffile-prefix-map=$PIO_CORE=/platformio"

(cd "$WORK" && pio run -e "$ENV")

BIN="$WORK/.pio/build/$ENV/firmware.bin"
SIZE=$(stat -c %s "$BIN")
echo "build: firmware.bin $SIZE bytes (limit $MAX_APP_BYTES)"
if [ "$SIZE" -ge "$MAX_APP_BYTES" ]; then
  echo "build: firmware.bin does not fit the 0x640000 app slot" >&2
  exit 1
fi
sha256sum "$BIN"
