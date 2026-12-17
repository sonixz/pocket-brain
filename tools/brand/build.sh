#!/usr/bin/env bash
# Rebuilds the brand images in docs/brand/.
#
#   tools/brand/build.sh [output folder]
#
#   PBSHOTS=<path to pbshots>  also redraws the demo screens (docs/brand/screens/) with the
#                              firmware's own screen code. `make brand` sets it.
#   CHROME=<path>              a Chromium-based browser that supports --headless.
#   BRAND_VARIANT=a|b          the identity direction to draw (default a).
#
# The page templates use the typeface in tools/pbmock/fonts/, so the images do not depend
# on the fonts installed. Another browser version may still draw a few pixels differently.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
out="${1:-$root/docs/brand}"
variant="${BRAND_VARIANT:-a}"
# The first five are used by the README and the site; the others replace the Loop 011 images
# in the devlog pages of the site (tools/site/build.sh).
screens="today question timer trends-30 summary undo painq minutes checkin"

python3 -I "$here/mark.py" "$root/docs/brand"

if [[ -n "${PBSHOTS:-}" ]]; then
  tmp="$(mktemp -d)"
  trap 'rm -rf "$tmp"' EXIT
  "$PBSHOTS" --demo "$tmp" en "${screens// /,}" >/dev/null
  mkdir -p "$root/docs/brand/screens"
  for s in $screens; do
    cp "$tmp/en/$s.png" "$root/docs/brand/screens/$s.png"
    echo "$root/docs/brand/screens/$s.png"
  done
  "$PBSHOTS" --demo "$tmp" fr today >/dev/null
  cp "$tmp/fr/today.png" "$root/docs/brand/screens/today-fr.png"
  echo "$root/docs/brand/screens/today-fr.png"
fi

chrome="${CHROME:-}"
if [[ -z "$chrome" ]]; then
  for c in chrome-headless-shell chromium chromium-browser google-chrome; do
    if command -v "$c" >/dev/null 2>&1; then chrome="$c"; break; fi
  done
fi
[[ -n "$chrome" ]] || { echo "Set CHROME to a Chromium-based browser." >&2; exit 1; }

mkdir -p "$out"
shoot() { # template, width, height, output name
  "$chrome" --headless --no-sandbox --hide-scrollbars --force-device-scale-factor=1 \
    --default-background-color=00000000 --virtual-time-budget=3000 --window-size="$2,$3" \
    --screenshot="$out/$4" "file://$here/$1?v=$variant" >/dev/null 2>&1
  echo "$out/$4"
}
shoot hero.html 1760 1040 hero.png
shoot social.html 1280 640 social-preview.png
