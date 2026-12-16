#!/usr/bin/env bash
# The patch series may only touch these CrossPoint files. Everything else
# Pocket Brain adds lives in overlay/ (new files) or in the MIT libraries.
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
ALLOWED=(
  src/activities/network/NetworkModeSelectionActivity.h
  src/activities/network/NetworkModeSelectionActivity.cpp
  src/activities/network/CrossPointWebServerActivity.cpp
  lib/I18n/translations/english.yaml
  lib/I18n/translations/french.yaml
)
status=0
for patch in "$HERE"/patches/*.patch; do
  while read -r file; do
    ok=0
    for allowed in "${ALLOWED[@]}"; do [ "$file" = "$allowed" ] && ok=1; done
    if [ $ok -eq 0 ]; then
      echo "check-patches: $(basename "$patch") touches $file, which is not on the allowed list" >&2
      status=1
    fi
  done < <(sed -n 's|^diff --git a/\([^ ]*\) b/.*|\1|p' "$patch")
done
[ $status -eq 0 ] && echo "check-patches: every patched file is on the allowed list"
exit $status
