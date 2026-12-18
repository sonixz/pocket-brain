#!/usr/bin/env bash
# Makes a release candidate folder for the X4 Pro:
#   build/release/pocket-brain-x4pro-<tag>/
#     firmware.bin         app image, the only file meant for the device (at 0x10000)
#     firmware.elf         same build with symbols (debugging, LGPL relinking)
#     build-info.json      commits, tool versions, sizes, hashes, install offset
#     <name>-source.tar.gz GPLv3 corresponding source (see SOURCE.md inside)
#     pocket-brain-firmware.json  manifest pocket-brain-firmware/1 (what the image is, what it may
#                          replace, what it may be written to), made and checked by Pocket Hub
#     SHA256SUMS           sha256sum -c SHA256SUMS
# Usage: firmware/release.sh [tag] [work-dir]   (defaults: rc5, build/release-work)
#   PB_RELEASE_VERSION      firmware version for the manifest (default: the one in pb_mcp's server.hpp)
#   PB_RELEASE_UPGRADE_FROM releases this one may replace, space-separated (for example "rc5")
#   PB_RELEASE_BUILT_BY     release.sh (default) or release-draft (the workflow); goes in the manifest
# Refuses a dirty Git tree unless PB_RELEASE_ALLOW_DIRTY=1 (then marked dirty).
# Never uploads, never opens a serial port: it only compiles and packs.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
# shellcheck disable=SC1091
source "$HERE/crosspoint.lock"
TAG=${1:-rc5}
WORK=${2:-$ROOT/build/release-work}
NAME="pocket-brain-x4pro-$TAG"
OUT="$ROOT/build/release/$NAME"
ENV=x4pro

DIRTY=false
if [ -n "$(git -C "$ROOT" status --porcelain)" ]; then
  if [ "${PB_RELEASE_ALLOW_DIRTY:-0}" != 1 ]; then
    echo "release: the Git tree has uncommitted changes; commit first (or PB_RELEASE_ALLOW_DIRTY=1 for a trial)" >&2
    exit 1
  fi
  DIRTY=true
fi
COMMIT=$(git -C "$ROOT" rev-parse HEAD)
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$PB_SOURCE_DATE_EPOCH}
export SOURCE_DATE_EPOCH

"$HERE/build.sh" "$WORK"
BUILD="$WORK/.pio/build/$ENV"

rm -rf "$OUT"
mkdir -p "$OUT"
cp "$BUILD/firmware.bin" "$BUILD/firmware.elf" "$OUT/"

# --- GPLv3 source bundle: deterministic tar (sorted, fixed times and owners).
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
SRC="$STAGE/$NAME-source"
mkdir -p "$SRC/pocket-brain" "$SRC/crosspoint" "$SRC/libdeps"
if [ "$DIRTY" = true ]; then
  # Trial only: the working tree as it is (tracked and new files, no ignored ones).
  git -C "$ROOT" ls-files -co --exclude-standard -z | (cd "$ROOT" && xargs -0 cp --parents -t "$SRC/pocket-brain")
else
  git -C "$ROOT" archive "$COMMIT" | tar -x -C "$SRC/pocket-brain"
fi
git -C "$WORK" archive "$CROSSPOINT_COMMIT" | tar -x -C "$SRC/crosspoint"
rm -rf "$SRC/crosspoint/freeink-sdk"
mkdir -p "$SRC/crosspoint/freeink-sdk"
git -C "$WORK/freeink-sdk" archive "$FREEINK_SDK_COMMIT" | tar -x -C "$SRC/crosspoint/freeink-sdk"
# Third-party PlatformIO libraries exactly as they were compiled (after
# CrossPoint's pre-build scripts), without their Git metadata. PlatformIO's
# *.pio-link files and integrity.dat are left out: they only point at
# crosspoint/freeink-sdk and hold the local work directory path.
(cd "$WORK/.pio/libdeps/$ENV" && tar --exclude=.git --exclude='*.pio-link' --exclude=integrity.dat -cf - .) |
  tar -x -C "$SRC/libdeps"

PIO_VERSION=$(pio --version | sed 's/.*version //')
PKGS=$(cd "$WORK" && pio pkg list -e "$ENV" 2>/dev/null | grep -E "Platform |framework-|toolchain-" | sed 's/^[^A-Za-z]*//; s/ (required: .*//' || true)

cat > "$SRC/SOURCE.md" <<MD
# Corresponding source for $NAME

The firmware image \`firmware.bin\` is CrossPoint Reader with the Pocket Brain
patches, files and libraries. It links wolfSSL (GPL-2.0-or-later), so the
combined image is distributed under the GNU GPL version 3 (pocket-brain/firmware/LICENSE).

| Folder | What | Version |
|---|---|---|
| pocket-brain/ | Pocket Brain: libraries (MIT), firmware patches, overlay and build scripts | $COMMIT$( [ "$DIRTY" = true ] && echo " plus uncommitted changes (trial build)") |
| crosspoint/ | CrossPoint Reader (MIT), unpatched | $CROSSPOINT_COMMIT |
| crosspoint/freeink-sdk/ | FreeInk SDK, CrossPoint's submodule | $FREEINK_SDK_COMMIT |
| libdeps/ | PlatformIO libraries as compiled (wolfSSL, ArduinoJson, NimBLE, SdFat, …), each with its own licence file | see each folder |

Not included, fetched by PlatformIO from their public release archives at the
versions below (tools and the Arduino/ESP-IDF framework, Apache-2.0 and LGPL-2.1):

\`\`\`
PlatformIO Core $PIO_VERSION
$PKGS
\`\`\`

## Rebuild

\`\`\`sh
cd pocket-brain
python3 -m venv ~/.venvs/pocket-brain && . ~/.venvs/pocket-brain/bin/activate
pip install platformio==$PIO_VERSION
SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH firmware/build.sh /tmp/crosspoint-work
\`\`\`

\`build.sh\` fetches CrossPoint from GitHub at the pinned commit (its files are
identical to crosspoint/ here), applies firmware/patches, copies
firmware/overlay and the Pocket Brain libraries, and compiles. The result
should match the SHA-256 of firmware.bin in SHA256SUMS: the build is
reproducible across work directories and home folders.
MD
tar --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner \
  --pax-option=exthdr.name=%d/PaxHeaders/%f,delete=atime,delete=ctime \
  -C "$STAGE" -cf - "$NAME-source" | gzip -n -9 > "$OUT/$NAME-source.tar.gz"

BIN_SIZE=$(stat -c %s "$OUT/firmware.bin")
BIN_SHA=$(sha256sum "$OUT/firmware.bin" | cut -d' ' -f1)
python3 -I - "$OUT/build-info.json" <<PY
import json, sys
info = {
    "name": "$NAME",
    "device": "Xteink X4 Pro (ESP32-S3, 16 MB flash, 8 MB PSRAM)",
    "pocket_brain_commit": "$COMMIT",
    "pocket_brain_dirty": $( [ "$DIRTY" = true ] && echo True || echo False ),
    "crosspoint_commit": "$CROSSPOINT_COMMIT",
    "freeink_sdk_commit": "$FREEINK_SDK_COMMIT",
    "platformio_env": "$ENV",
    "platformio_core": "$PIO_VERSION",
    "packages": """$PKGS""".strip().splitlines(),
    "source_date_epoch": $SOURCE_DATE_EPOCH,
    "firmware_bin": {"bytes": $BIN_SIZE, "sha256": "$BIN_SHA", "max_bytes": $MAX_APP_BYTES},
    "install": {
        "method": "app-only write at 0x10000 (vendor bootloader, partition table, NVS, otadata, littlefs kept)",
        "offset": "0x10000",
        "procedure": "docs/flash-procedure.md",
        "uploaded": False,
    },
    "licence": "GPL-3.0 for the combined image; Pocket Brain sources MIT",
}
json.dump(info, open(sys.argv[1], "w"), indent=2)
open(sys.argv[1], "a").write("\n")
PY

# The manifest: Pocket Hub (stdlib only) builds it from this folder's own files and refuses an image
# that is not an ESP32-S3 app fitting the X4 Pro's slot. A dirty trial gets no manifest.
FILES=(firmware.bin firmware.elf build-info.json "$NAME-source.tar.gz")
if [ "$DIRTY" = false ]; then
  VERSION=${PB_RELEASE_VERSION:-$(sed -n 's/.*std::string version = "\([0-9][^"]*\)".*/\1/p' "$ROOT/lib/pb_mcp/include/pb/mcp/server.hpp" | head -n 1)}
  UPGRADE=()
  for from in ${PB_RELEASE_UPGRADE_FROM:-}; do UPGRADE+=(--upgrade-from "$from"); done
  PYTHONPATH="$ROOT/hub" python3 -m pocket_hub release-manifest "$OUT" --tag "$TAG" --version "$VERSION" "${UPGRADE[@]}" \
    --built-by "${PB_RELEASE_BUILT_BY:-release.sh}"
  FILES+=(pocket-brain-firmware.json)
else
  echo "release: dirty trial, no manifest" >&2
fi
(cd "$OUT" && sha256sum "${FILES[@]}" > SHA256SUMS && sha256sum -c --quiet SHA256SUMS)
if [ "$DIRTY" = false ]; then
  PYTHONPATH="$ROOT/hub" python3 -m pocket_hub verify-release "$OUT"
fi
echo "release: $OUT"
cat "$OUT/SHA256SUMS"
