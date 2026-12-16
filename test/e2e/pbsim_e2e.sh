#!/usr/bin/env bash
# End-to-end smoke test: starts pbsim and drives it with curl like a coding agent.
# The script plays the device owner by writing commands to pbsim's stdin.
# Usage: bash test/e2e/pbsim_e2e.sh [path-to-pbsim]
set -euo pipefail
PBSIM=${1:-build/host/pbsim}
WORK=$(mktemp -d)
PORT=${PBSIM_PORT:-18765}
BASE="http://127.0.0.1:$PORT"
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

for _ in $(seq 50); do curl -s -o /dev/null "$BASE/.well-known/pocket-brain" && break; sleep 0.1; done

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

echo "--- device log"
cat "$WORK/pbsim.log"
echo "E2E PASS"
