#!/usr/bin/env bash
# End-to-end smoke test: starts pbsim and drives it with curl like a coding agent.
# Everything goes over HTTPS pinned to the simulator's certificate.
# The script plays the device owner by writing commands to pbsim's stdin.
# Usage: bash test/e2e/pbsim_e2e.sh [path-to-pbsim]
set -euo pipefail
PBSIM=${1:-build/host/pbsim}
WORK=$(mktemp -d)
PORT=${PBSIM_PORT:-18765}
BASE="https://localhost:$PORT"
mkfifo "$WORK/device"
# A small synthetic card, like the one an owner would have (no real notes).
mkdir -p "$WORK/card/Projects" "$WORK/card/Areas" "$WORK/card/Resources"
printf -- '---\ntitle: "Pocket Brain"\ntags: [esp32, mcp]\n---\nA notebook on the X4 Pro e-ink reader with an MCP server for coding agents.\n' > "$WORK/card/Projects/pocket-brain.md"
printf '# Garden\nWater the tomatoes every morning.\n' > "$WORK/card/Areas/garden.md"
printf 'ESP32-S3 has 8 MB of PSRAM on the X4 Pro.\n' > "$WORK/card/Resources/esp32.md"
"$PBSIM" --port "$PORT" --card "$WORK/card" --state "$WORK/tokens.json" < "$WORK/device" > "$WORK/pbsim.log" 2>&1 &
PID=$!
exec 3> "$WORK/device"
cleanup() { exec 3>&- || true; kill "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true; rm -rf "$WORK"; }
trap cleanup EXIT
fail() { echo "E2E FAIL: $*"; echo "--- pbsim log"; cat "$WORK/pbsim.log"; exit 1; }
step() { echo "== $*"; }

PIN=""
for _ in $(seq 100); do PIN=$(sed -n 's/.*certificate pin \(sha256\/\/[A-Za-z0-9+\/=]*\).*/\1/p' "$WORK/pbsim.log"); [ -n "$PIN" ] && break; sleep 0.1; done
[ -n "$PIN" ] || fail "pbsim printed no certificate pin"
for _ in $(seq 50); do command curl -sk --pinnedpubkey "$PIN" -o /dev/null "$BASE/.well-known/pocket-brain" && break; sleep 0.1; done

step "0. TLS: pinned HTTPS works; wrong pin, no pin and plain HTTP do not"
command curl -sk --pinnedpubkey "$PIN" "$BASE/.well-known/pocket-brain" | tee "$WORK/r"; echo
grep -q "\"tls_pin\":\"$PIN\"" "$WORK/r" || fail "discovery does not announce the pin"
rc=0; command curl -sk --pinnedpubkey "sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=" -o /dev/null "$BASE/.well-known/pocket-brain" || rc=$?
[ "$rc" = 90 ] || fail "a wrong pin was not refused by curl (exit $rc)"
rc=0; command curl -s -o /dev/null "$BASE/.well-known/pocket-brain" || rc=$?
[ "$rc" = 60 ] || fail "an unpinned, unverified connection was not refused (exit $rc)"
rc=0; command curl -s -m 5 -o /dev/null "http://localhost:$PORT/mcp" -d '{}' || rc=$?
[ "$rc" != 0 ] || fail "plain HTTP got an answer"
echo "wrong pin: curl exit 90; no pin: exit 60; plain HTTP: exit $rc (no answer)"

# From here on, every curl call is pinned to the simulator's certificate.
curl() { command curl -k --pinnedpubkey "$PIN" "$@"; }

MCP_HEADERS=(-H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream')
META='"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{},"io.modelcontextprotocol/clientInfo":{"name":"e2e","version":"1"}}'

step "1. no token -> 401 with pairing hint"
code=$(curl -s -o "$WORK/r" -w '%{http_code}' "${MCP_HEADERS[@]}" -d '{"jsonrpc":"2.0","id":1,"method":"ping"}' "$BASE/mcp")
[ "$code" = 401 ] || fail "expected 401, got $code"
grep -q '/pair' "$WORK/r" || fail "401 body has no pairing hint"
cat "$WORK/r"; echo

pair_agent() { # $1 client name, $2 scopes JSON, $3 device answer
  echo "pair" >&3
  local pair_code=""
  for _ in $(seq 50); do pair_code=$(sed -n 's/.*Code: \([A-Z2-7]\{8\}\).*/\1/p' "$WORK/pbsim.log" | tail -1); [ -n "$pair_code" ] && [ "$pair_code" != "$(cat "$WORK/last-code" 2>/dev/null)" ] && break; sleep 0.1; done
  echo "$pair_code" > "$WORK/last-code"
  [ -n "$pair_code" ] || fail "no pairing code shown on the device"
  local poll
  poll=$(curl -s -H 'Content-Type: application/json' -d "{\"code\":\"$pair_code\",\"client_name\":\"$1\",\"scopes\":$2}" "$BASE/pair" | sed -n 's/.*"poll":"\([^"]*\)".*/\1/p')
  [ -n "$poll" ] || fail "pairing request refused"
  [ "$(curl -s "$BASE$poll" | sed -n 's/.*"status":"\([a-z]*\)".*/\1/p')" = pending ] || fail "not pending before approval"
  echo "$3" >&3
  local answer=""
  for _ in $(seq 50); do answer=$(curl -s "$BASE$poll"); echo "$answer" | grep -q '"pending"' || break; sleep 0.1; done
  echo "$answer" > "$WORK/pair-answer"
  if echo "$answer" | grep -q '"approved"'; then
    echo "$answer" | grep -q '"mcp_url":"https://' || fail "approved answer does not point at https"
  fi
  sed -n 's/.*"token":"\(pbt_[A-Za-z0-9_-]*\)".*/\1/p' "$WORK/pair-answer"
  echo "$poll" > "$WORK/poll-path"
}

step "2. pair a read-only agent; the device owner approves"
READ_TOKEN=$(pair_agent "E2E reader" '["read"]' "approve")
[ -n "$READ_TOKEN" ] || fail "no token after approval"
sed 's/pbt_[A-Za-z0-9_-]*/pbt_<redacted>/' "$WORK/pair-answer"; echo
[ "$(curl -s -o /dev/null -w '%{http_code}' "$BASE$(cat "$WORK/poll-path")")" = 404 ] || fail "token delivered twice"
grep -q "$READ_TOKEN" "$WORK/pbsim.log" && fail "token appears in the device log"

step "3. legacy ping with the token"
curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $READ_TOKEN" -H 'MCP-Protocol-Version: 2025-11-25' \
  -d '{"jsonrpc":"2.0","id":2,"method":"ping"}' "$BASE/mcp" | tee "$WORK/r"; echo
grep -q '"result":{}' "$WORK/r" || fail "ping failed"

step "3b. initialize says when the server stops by itself; the owner's setting changes the sentence at once (D-054)"
initialize() {
  curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $READ_TOKEN" -H 'MCP-Protocol-Version: 2025-11-25' \
    -d '{"jsonrpc":"2.0","id":20,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"e2e","version":"1"}}}' "$BASE/mcp" > "$WORK/r"
}
owner_sets() { # $1 what the owner types on the device, $2 what its screen must then show
  local before
  before=$(grep -c '^\[device\] Automatic stop: ' "$WORK/pbsim.log" || true)
  echo "idle $1" >&3
  for _ in $(seq 50); do [ "$(grep -c '^\[device\] Automatic stop: ' "$WORK/pbsim.log" || true)" -gt "$before" ] && break; sleep 0.1; done
  [ "$(grep '^\[device\] Automatic stop: ' "$WORK/pbsim.log" | tail -1)" = "[device] Automatic stop: $2." ] || fail "after 'idle $1' the device does not show '$2'"
}
grep -q '^pbsim: automatic stop: none\.$' "$WORK/pbsim.log" || fail "the simulator does not start without an automatic stop"
initialize
grep -q 'This server runs until the owner leaves the Pocket Brain screen' "$WORK/r" || fail "no automatic stop, and initialize does not say so"
grep -q 'ask the owner to open Pocket Brain on the reader again' "$WORK/r" || fail "initialize does not say what to do when the server is silent"
owner_sets 15 "15 min"
initialize
grep -q 'stops by itself after 15 minutes without an authenticated request' "$WORK/r" || fail "15 minutes chosen, and initialize does not say so"
owner_sets 120 "2 h"
initialize
grep -q 'stops by itself after 120 minutes without an authenticated request' "$WORK/r" || fail "2 hours chosen, and initialize does not say so"
owner_sets 7 "15 min"   # not one of the choices: the safe default
initialize
grep -q 'stops by itself after 15 minutes without an authenticated request' "$WORK/r" || fail "a time that is not offered did not give 15 minutes"
owner_sets 0 "none"     # the rest of this script must not be cut short
initialize
grep -q 'This server runs until the owner leaves the Pocket Brain screen' "$WORK/r" || fail "back to no automatic stop, and initialize does not say so"
sed -n 's/.*"instructions":"\([^"]*\)".*/instructions: \1/p' "$WORK/r"

step "4. 2026-07-28 tools/list with the read token lists only read tools"
curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $READ_TOKEN" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/list' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\",\"params\":{$META}}" "$BASE/mcp" | tee "$WORK/r"; echo
grep -q 'pb_list_places' "$WORK/r" || fail "read tool missing"
grep -q 'pb_capture_note' "$WORK/r" && fail "write tool visible to a read token"

step "5. write tool refused for the read token"
curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $READ_TOKEN" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/call' -H 'Mcp-Name: pb_capture_note' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"pb_capture_note\",\"arguments\":{\"text\":\"hello\"},$META}}" "$BASE/mcp" | tee "$WORK/r"; echo
grep -q '"isError":true' "$WORK/r" || fail "write was not refused"
[ -z "$(ls -A "$WORK/card/Inbox" 2>/dev/null)" ] || fail "a note was written with a read token"

step "6. pair a writer; capture lands in Inbox"
WRITE_TOKEN=$(pair_agent "E2E writer" '["read","write"]' "approve")
[ -n "$WRITE_TOKEN" ] || fail "no writer token"
curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $WRITE_TOKEN" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/call' -H 'Mcp-Name: pb_capture_note' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"pb_capture_note\",\"arguments\":{\"text\":\"Idea from the e2e test\",\"title\":\"E2E\"},$META}}" "$BASE/mcp" | tee "$WORK/r"; echo
grep -q '"isError":false' "$WORK/r" || fail "capture failed"
ls "$WORK/card/Inbox"/e2e-*.md > /dev/null || fail "no capture file"
cat "$WORK/card/Inbox"/e2e-*.md

call_tool() { # $1 token, $2 tool name, $3 arguments JSON
  curl -s "${MCP_HEADERS[@]}" -H "Authorization: Bearer $1" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/call' -H "Mcp-Name: $2" \
    -d "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"$2\",\"arguments\":$3,$META}}" "$BASE/mcp"
}

step "6b. memory: the read token searches, reads and lists the card"
call_tool "$READ_TOKEN" pb_memory_search '{"query":"what do I know about the X4 Pro"}' | tee "$WORK/r"; echo
grep -q '"path":"Projects/pocket-brain.md"' "$WORK/r" || fail "search did not find the project note"
grep -q 'Resources/esp32.md' "$WORK/r" || fail "search did not find the PSRAM note"
call_tool "$READ_TOKEN" pb_read_note '{"path":"Areas/garden.md"}' | tee "$WORK/r"; echo
grep -q 'tomatoes' "$WORK/r" || fail "read_note failed"
call_tool "$READ_TOKEN" pb_read_note '{"path":"../../etc/passwd"}' | tee "$WORK/r"; echo
grep -q '"isError":true' "$WORK/r" || fail "path traversal not refused"
call_tool "$READ_TOKEN" pb_list_notes '{}' | tee "$WORK/r"; echo
grep -q 'Inbox/' "$WORK/r" || fail "list does not show the captured note"

step "6c. memory: the note captured by the writer is found by search"
call_tool "$READ_TOKEN" pb_memory_search '{"query":"idea e2e"}' | tee "$WORK/r"; echo
grep -q '"path":"Inbox/e2e-' "$WORK/r" || fail "captured note not searchable"

step "7. the owner revokes the read token -> 401"
echo "tokens" >&3; sleep 0.3
TOKEN_ID=$(grep -o 'tk_[A-Z2-7]*  E2E reader' "$WORK/pbsim.log" | tail -1 | cut -d' ' -f1)
[ -n "$TOKEN_ID" ] || fail "token id not listed"
echo "revoke $TOKEN_ID" >&3; sleep 0.3
code=$(curl -s -o /dev/null -w '%{http_code}' "${MCP_HEADERS[@]}" -H "Authorization: Bearer $READ_TOKEN" -d '{"jsonrpc":"2.0","id":6,"method":"ping"}' "$BASE/mcp")
[ "$code" = 401 ] || fail "revoked token still works ($code)"

step "8. browser origin refused, state file has no plaintext token"
code=$(curl -s -o /dev/null -w '%{http_code}' "${MCP_HEADERS[@]}" -H 'Origin: http://evil.example' -H "Authorization: Bearer $WRITE_TOKEN" -d '{"jsonrpc":"2.0","id":7,"method":"ping"}' "$BASE/mcp")
[ "$code" = 403 ] || fail "origin not refused ($code)"
grep -q pbt_ "$WORK/tokens.json" && fail "plaintext token in state file"
[ "$(stat -c %a "$WORK/tokens.json")" = 600 ] || fail "state file permissions"
[ "$(stat -c %a "$WORK/identity.pem")" = 600 ] || fail "identity file permissions"
grep -q "PRIVATE KEY" "$WORK/pbsim.log" && fail "private key in the device log"
grep -q "$WRITE_TOKEN" "$WORK/pbsim.log" && fail "token in the device log"

step "8b. one-command pairing with tools/pb-pair.sh, as written in the README"
echo "pair" >&3
for _ in $(seq 50); do QR=$(sed -n 's/.*QR payload: \(pocketbrain:[^ ]*\).*/\1/p' "$WORK/pbsim.log" | tail -1); [ -n "$QR" ] && [ "$QR" != "$(cat "$WORK/last-qr" 2>/dev/null)" ] && grep -q "code=$(sed -n 's/.*Code: \([A-Z2-7]\{8\}\).*/\1/p' "$WORK/pbsim.log" | tail -1)" <<< "$QR" && break; sleep 0.1; done
echo "$QR" > "$WORK/last-qr"
bash tools/pb-pair.sh "$QR" --name "E2E pb-pair" --out "$WORK/agent" > "$WORK/pb-pair.out" 2>&1 &
PAIR_PID=$!
for _ in $(seq 50); do grep -q '"E2E pb-pair" asks' "$WORK/pbsim.log" && break; sleep 0.1; done
echo "approve" >&3
wait "$PAIR_PID" || { cat "$WORK/pb-pair.out"; fail "pb-pair failed"; }
cat "$WORK/pb-pair.out"
grep -q pbt_ "$WORK/pb-pair.out" && fail "pb-pair printed the token"
[ "$(stat -c %a "$WORK/agent/localhost.token")" = 600 ] || fail "token file permissions"
PAIRED=$(cat "$WORK/agent/localhost.token")
# The saved certificate works as a trust anchor by name (how Node-based MCP clients trust it).
command curl -s --cacert "$WORK/agent/localhost.pem" "${MCP_HEADERS[@]}" -H "Authorization: Bearer $PAIRED" \
  -H 'MCP-Protocol-Version: 2025-11-25' -d '{"jsonrpc":"2.0","id":10,"method":"ping"}' "$BASE/mcp" | tee "$WORK/r"; echo
grep -q '"result":{}' "$WORK/r" || fail "the saved certificate and token do not work"

step "9. repeated bad tokens are slowed down (429 with Retry-After)"
for _ in 1 2 3 4 5; do curl -s -o /dev/null "${MCP_HEADERS[@]}" -H "Authorization: Bearer pbt_wrong" -d '{"jsonrpc":"2.0","id":8,"method":"ping"}' "$BASE/mcp"; done
code=$(curl -s -D "$WORK/h" -o /dev/null -w '%{http_code}' "${MCP_HEADERS[@]}" -H "Authorization: Bearer $WRITE_TOKEN" -d '{"jsonrpc":"2.0","id":9,"method":"ping"}' "$BASE/mcp")
[ "$code" = 429 ] || fail "no back-off after bad tokens ($code)"
grep -qi '^retry-after: 1' "$WORK/h" || fail "no Retry-After"
echo "after 5 bad tokens: $code, $(grep -i '^retry-after' "$WORK/h" | tr -d '\r')"

echo "--- device log"
cat "$WORK/pbsim.log"
echo "E2E PASS"
