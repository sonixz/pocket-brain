#!/usr/bin/env bash
# Runs the tests of the portal page's logic (test/web/*.test.js) with Node's own
# test runner: no package to install. The page itself needs no Node; only its
# tests do. Without Node the tests are skipped with a visible line on a person's
# computer, and fail in CI, where a skipped test would pass for a tested page.
set -euo pipefail
cd "$(dirname "$0")/../.."
if ! command -v node > /dev/null 2>&1; then
  if [ -n "${CI:-}" ]; then
    echo "portal page logic: Node is not installed, and CI may not skip these tests" >&2
    exit 1
  fi
  echo "portal page logic: SKIPPED, Node is not installed (node --test test/web/)"
  exit 0
fi
major=$(node -p 'process.versions.node.split(".")[0]')
if [ "$major" -lt 20 ]; then
  if [ -n "${CI:-}" ]; then
    echo "portal page logic: Node $major is too old (20 or later), and CI may not skip these tests" >&2
    exit 1
  fi
  echo "portal page logic: SKIPPED, Node $major is too old (20 or later)"
  exit 0
fi
out=$(node --test test/web/ 2>&1) || { echo "$out"; exit 1; }
echo "portal page logic: $(echo "$out" | sed -n 's/^# pass \([0-9]*\)$/\1/p') tests passed with Node $(node -p process.versions.node)"
