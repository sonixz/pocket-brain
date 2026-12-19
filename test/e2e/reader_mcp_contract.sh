#!/usr/bin/env bash
# The reader's MCP contract (contracts/reader-mcp/1/), replayed against pbsim over pinned HTTPS.
# Three runs: as a read-only client would (no writing tool is ever called), with the refused
# writes, and against a server already running, where a wrong pin must stop everything before
# a byte is sent.
# Usage: bash test/e2e/reader_mcp_contract.sh [path-to-pbsim]
set -euo pipefail
PBSIM=${1:-build/host/pbsim}
PROBE="python3 -I test/e2e/reader_mcp_contract.py"
WORK=$(mktemp -d)
PORT=${PB_CONTRACT_PORT:-18795}
PID=""
cleanup() { [ -n "$PID" ] && { kill "$PID" 2>/dev/null || true; wait "$PID" 2>/dev/null || true; }; rm -rf "$WORK"; }
trap cleanup EXIT
fail() { echo "MCP CONTRACT FAIL: $*"; exit 1; }
step() { echo "== $*"; }

step "1. as a read-only client: every exchange, no writing tool called"
$PROBE --pbsim "$PBSIM" --port "$PORT" | tee "$WORK/read-only.txt" | grep -v '^ok ' || true
grep -q '^READER MCP CONTRACT: [0-9]* matched, 0 failed, 3 skipped$' "$WORK/read-only.txt" || fail "the read-only run did not match"
grep -q 'pb_capture_note\|pb_habit_log\|pb_habit_setup' "$WORK/read-only.txt" && fail "the read-only run names a writing tool"
grep -q 'pbt_' "$WORK/read-only.txt" && fail "the probe printed a token"

step "2. with the refused writes: the reader itself refuses them"
$PROBE --pbsim "$PBSIM" --port "$PORT" --with-refused-writes | tee "$WORK/all.txt" | grep -v '^ok ' || true
grep -q '^READER MCP CONTRACT: [0-9]* matched, 0 failed, 0 skipped$' "$WORK/all.txt" || fail "the full run did not match"

step "3. a server already running: a wrong pin stops before anything is sent"
mkdir -p "$WORK/card/Inbox"
printf 'An idea, not sorted yet.\n' > "$WORK/card/Inbox/idea.md"
mkfifo "$WORK/device"
"$PBSIM" --port "$PORT" --card "$WORK/card" --state "$WORK/tokens.json" < "$WORK/device" > "$WORK/pbsim.log" 2>&1 &
PID=$!
exec 3> "$WORK/device"
PIN=""
for _ in $(seq 100); do PIN=$(sed -n 's/.*certificate pin \(sha256\/\/[A-Za-z0-9+\/=]*\).*/\1/p' "$WORK/pbsim.log"); [ -n "$PIN" ] && break; sleep 0.1; done
[ -n "$PIN" ] || fail "pbsim printed no certificate pin"
for _ in $(seq 50); do grep -q 'type `help`' "$WORK/pbsim.log" && break; sleep 0.1; done
rc=0; $PROBE --base "https://127.0.0.1:$PORT" --pin 'sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=' > "$WORK/wrong.txt" 2>&1 || rc=$?
[ "$rc" = 3 ] || fail "a wrong pin was not refused (exit $rc)"
grep -q 'nothing was sent' "$WORK/wrong.txt" || fail "the refusal does not say that nothing was sent"
# The simulator notes the connection that closed without a word as "[http]   -> 400":
# a request would carry its method and its path.
grep -q '^\[http\] [A-Z]' "$WORK/pbsim.log" && fail "a request reached the server although the pin was wrong"
echo "wrong pin: exit 3, no request in the server's log"

step "4. the same server with its real pin, and nobody to play the owner"
$PROBE --base "https://127.0.0.1:$PORT" --pin "$PIN" | tee "$WORK/base.txt" | grep -v '^ok ' || true
grep -q '^READER MCP CONTRACT: 8 matched, 0 failed, [0-9]* skipped$' "$WORK/base.txt" || fail "the run against a running server did not match"
grep -c '^skip .*needs the owner' "$WORK/base.txt" | grep -q '^5$' || fail "fixtures that need the owner were not all skipped"

step "5. the probe refuses a reader's address, and plain HTTP"
rc=0; $PROBE --base "https://192.168.1.20:8765" --pin "$PIN" > "$WORK/remote.txt" 2>&1 || rc=$?
[ "$rc" = 2 ] && grep -q 'only talks to this computer' "$WORK/remote.txt" || fail "an address outside this computer was accepted"
rc=0; $PROBE --base "http://127.0.0.1:$PORT" --pin "$PIN" > "$WORK/plain.txt" 2>&1 || rc=$?
[ "$rc" = 2 ] && grep -q 'no plain HTTP' "$WORK/plain.txt" || fail "plain HTTP was accepted"
echo "refused: an address outside this computer, and http://"

echo "MCP CONTRACT PASS"
