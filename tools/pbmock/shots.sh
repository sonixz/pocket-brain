#!/usr/bin/env bash
# Regenerates the Pocket Habit UI screenshots from the simulator.
# Usage: CHROME=/path/to/chrome tools/pbmock/shots.sh [output-dir] [lang]
# CHROME must be a Chromium-based browser that supports --headless (Chrome, Edge, chrome-headless-shell).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
out="${1:-$here/../../docs/img/pocket-habit-ui}"
lang="${2:-en}"
chrome="${CHROME:-}"
if [[ -z "$chrome" ]]; then
  for c in chrome-headless-shell chromium chromium-browser google-chrome; do
    if command -v "$c" >/dev/null 2>&1; then chrome="$c"; break; fi
  done
fi
[[ -n "$chrome" ]] || { echo "Set CHROME to a Chromium-based browser." >&2; exit 1; }

mkdir -p "$out"
page="file://$here/index.html"
shoot() { # name, query, width, height
  "$chrome" --headless --no-sandbox --hide-scrollbars --force-device-scale-factor=1 \
    --virtual-time-budget=6000 --window-size="$3,$4" --screenshot="$out/$1.png" "$page?$2&lang=$lang" >/dev/null 2>&1
  echo "$out/$1.png"
}
for s in today tiles4 tiles6 tiles8 morning routine painq painlevel question summary evening kept eveningq minutes scroll timer unwind rate checkin trends habits bad dots dotsbad detail pain guide guidedid guidebad journal entry sleep; do
  shoot "$s" "shot=1&screen=$s" 480 800
done
shoot "trends-90" "shot=1&screen=trends&period=90" 480 800
shoot "all-screens" "sheet=1" 3064 5220
