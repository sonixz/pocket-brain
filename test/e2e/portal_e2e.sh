#!/usr/bin/env bash
# End-to-end smoke test of the web portal: starts pbsim and drives /portal with
# curl, once as a browser would (cookie, CSRF token, Origin) and once as a
# program would (the Desktop Hub: a bearer token). Everything goes over HTTPS
# pinned to the simulator's certificate; the card is a real folder.
# The script plays the device owner by writing commands to pbsim's stdin.
# No session token is ever printed.
# Usage: bash test/e2e/portal_e2e.sh [path-to-pbsim]
set -euo pipefail
PBSIM=${1:-build/host/pbsim}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
PORT=${PBSIM_PORTAL_PORT:-18775}
PORT2=$((PORT + 1))
PORT3=$((PORT + 2))
BASE="https://localhost:$PORT"
API="$BASE/portal/api/v1"
mkfifo "$WORK/device" "$WORK/device2" "$WORK/device3"
# A small synthetic card (no real notes).
mkdir -p "$WORK/card/Projects" "$WORK/card/Areas" "$WORK/card/Inbox"
printf '# Plan\nShip the portal.\n' > "$WORK/card/Projects/plan.md"
printf -- '---\ntitle: Garden\ntags: [home]\n---\nWater the tomatoes every morning.\n' > "$WORK/card/Areas/garden.md"
"$PBSIM" --port "$PORT" --card "$WORK/card" --state "$WORK/tokens.json" \
  --portal-page "$HERE/portal_probe.html" < "$WORK/device" > "$WORK/pbsim.log" 2>&1 &
PID=$!
PID2=""
PID3=""
exec 3> "$WORK/device"
cleanup() {
  exec 3>&- || true
  exec 4>&- 2>/dev/null || true
  exec 5>&- 2>/dev/null || true
  kill "$PID" 2>/dev/null || true
  [ -n "$PID2" ] && kill "$PID2" 2>/dev/null || true
  [ -n "$PID3" ] && kill "$PID3" 2>/dev/null || true
  wait 2>/dev/null || true
  rm -rf "$WORK"
}
trap cleanup EXIT
redact() { sed -e 's/pbs_[A-Za-z0-9_-]*/pbs_<redacted>/g' -e 's/pbt_[A-Za-z0-9_-]*/pbt_<redacted>/g' -e 's/"csrf":"[^"]*"/"csrf":"<redacted>"/g' "$@"; }
fail() { echo "E2E FAIL: $*"; echo "--- pbsim log"; redact "$WORK/pbsim.log"; exit 1; }
step() { echo "== $*"; }
field() { sed -n "s/.*\"$1\":\"\([^\"]*\)\".*/\1/p" "$2"; }

PIN=""
for _ in $(seq 100); do PIN=$(sed -n 's/.*certificate pin \(sha256\/\/[A-Za-z0-9+\/=]*\).*/\1/p' "$WORK/pbsim.log"); [ -n "$PIN" ] && break; sleep 0.1; done
[ -n "$PIN" ] || fail "pbsim printed no certificate pin"
curl() { command curl -k --pinnedpubkey "$PIN" "$@"; }
for _ in $(seq 50); do curl -s -o /dev/null "$BASE/.well-known/pocket-brain" && break; sleep 0.1; done
JSON=(-H 'Content-Type: application/json')
BROWSER=(-H "Origin: $BASE" -H 'Sec-Fetch-Site: same-origin' -b "$WORK/jar" -c "$WORK/jar")
# POST as a program: $1 route, $2 body, $3 token. Prints the status; the body goes to $WORK/r.
post() { curl -s -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" ${3:+-H "Authorization: Bearer $3"} -d "$2" "$API/$1"; }

portal_code() { # asks the device for a sign-in code and prints it
  echo "portal" >&3
  local code=""
  for _ in $(seq 50); do
    code=$(sed -n 's/.*Portal sign-in open.*Code: \([A-Z2-7]\{4\}-[A-Z2-7]\{4\}\).*/\1/p' "$WORK/pbsim.log" | tail -1)
    [ -n "$code" ] && [ "$code" != "$(cat "$WORK/last-code" 2>/dev/null)" ] && break
    sleep 0.1
  done
  [ -n "$code" ] || fail "no portal code shown on the device"
  echo "$code" > "$WORK/last-code"
  echo "$code"
}

step "1. the page: one HTML file, a policy that names its script and style, never cached"
code=$(curl -s -D "$WORK/h" -o "$WORK/page" -w '%{http_code}' -H 'Sec-Fetch-Site: none' "$BASE/portal")
[ "$code" = 200 ] || fail "page: expected 200, got $code"
cmp -s "$WORK/page" "$HERE/portal_probe.html" || fail "the page served is not the page given"
grep -i '^content-security-policy' "$WORK/h" | tr -d '\r'
grep -qi "^content-security-policy: default-src 'none'; script-src 'sha256-[A-Za-z0-9+/]*='; style-src 'sha256-[A-Za-z0-9+/]*='; img-src data:; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'" "$WORK/h" || fail "unexpected page policy"
grep -qi '^cache-control: no-store' "$WORK/h" || fail "the page may be cached"
grep -qi '^x-content-type-options: nosniff' "$WORK/h" || fail "no nosniff"
grep -qi '^referrer-policy: no-referrer' "$WORK/h" || fail "no referrer policy"

step "2. signed out: no notes, and no code can be typed until the device shows one"
curl -s "$API/session" | tee "$WORK/r"; echo
grep -q '"authenticated":false' "$WORK/r" && grep -q '"login_open":false' "$WORK/r" || fail "unexpected session status"
[ "$(post notes/list '{}')" = 401 ] || fail "notes listed without a session"
[ "$(post session/login '{"code":"AAAAAAAA"}')" = 409 ] || fail "a code was tried while the device shows none"
cat "$WORK/r"; echo

step "3. the owner starts the portal on the device; a wrong code is counted"
CODE=$(portal_code)
[ "$(post session/login '{"code":"ZZZZ-ZZZZ"}')" = 403 ] || fail "wrong code was not refused"
cat "$WORK/r"; echo
grep -q '"attempts_left":4' "$WORK/r" || fail "the wrong code was not counted"

step "4. a browser signs in: the session is a cookie the page cannot read"
lower=$(echo "$CODE" | tr 'A-Z' 'a-z')
code=$(curl -s -D "$WORK/h" -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" "${BROWSER[@]}" -d "{\"code\":\"$lower\"}" "$API/session/login")
[ "$code" = 200 ] || fail "sign-in with the code typed in lower case: $code"
redact "$WORK/r"; echo
grep -q 'pbs_' "$WORK/r" && fail "the session token is in the answer's body"
grep -i '^set-cookie' "$WORK/h" | tr -d '\r' | redact
grep -qi '^set-cookie: __Host-pb_session=pbs_[A-Za-z0-9_-]\{43\}; Path=/; Secure; HttpOnly; SameSite=Strict' "$WORK/h" || fail "unexpected session cookie"
grep -q '__Host-pb_session' "$WORK/jar" || fail "curl did not keep the cookie"
CSRF=$(field csrf "$WORK/r")
[ -n "$CSRF" ] || fail "no CSRF token at sign-in"
[ "$(post session/login "{\"code\":\"$CODE\"}")" = 409 ] || fail "the code worked twice"

step "5. the cookie alone does not act; with the CSRF token it does"
code=$(curl -s -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" "${BROWSER[@]}" -d '{}' "$API/notes/list")
[ "$code" = 403 ] || fail "a request without CSRF token was answered ($code)"
cat "$WORK/r"; echo
code=$(curl -s -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" "${BROWSER[@]}" -H "X-PB-CSRF: $CSRF" -d '{}' "$API/notes/list")
[ "$code" = 200 ] || fail "list with cookie and CSRF token: $code"
cat "$WORK/r"; echo
grep -q '"total":2' "$WORK/r" || fail "unexpected list"
curl -s "${BROWSER[@]}" "$API/session" > "$WORK/r"
redact "$WORK/r"; echo
[ "$(field csrf "$WORK/r")" = "$CSRF" ] || fail "a reloaded page does not get its CSRF token back"

step "6. another site cannot use the session; neither can another name for the device"
code=$(curl -s -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" -b "$WORK/jar" -H 'Origin: https://evil.example' -H "X-PB-CSRF: $CSRF" -d '{}' "$API/notes/list")
[ "$code" = 403 ] || fail "a foreign Origin was answered ($code)"
cat "$WORK/r"; echo
code=$(curl -s -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" -b "$WORK/jar" -H 'Sec-Fetch-Site: cross-site' -H "X-PB-CSRF: $CSRF" -d '{}' "$API/notes/list")
[ "$code" = 403 ] || fail "a cross-site request was answered ($code)"
code=$(curl -s -o "$WORK/r" -w '%{http_code}' -H "Host: evil.example:$PORT" "$BASE/portal")
[ "$code" = 421 ] || fail "a foreign Host was answered ($code)"
cat "$WORK/r"; echo
code=$(curl -s -o "$WORK/r" -w '%{http_code}' -b "$WORK/jar" -H "X-PB-CSRF: $CSRF" -H 'Content-Type: text/plain' -d '{}' "$API/notes/list")
[ "$code" = 415 ] || fail "a text/plain body was read ($code)"

step "7. signing out clears the cookie"
code=$(curl -s -D "$WORK/h" -o "$WORK/r" -w '%{http_code}' "${JSON[@]}" "${BROWSER[@]}" -H "X-PB-CSRF: $CSRF" -d '{}' "$API/session/logout")
[ "$code" = 200 ] || fail "logout: $code"
grep -qi '^set-cookie: __Host-pb_session=; .*Max-Age=0' "$WORK/h" || fail "the cookie was not cleared"
grep -q 'pbs_' "$WORK/jar" && fail "curl still holds the session cookie"
echo "cookie cleared"

step "8. a program signs in with the same kind of code and gets a bearer token"
CODE=$(portal_code)
[ "$(post session/login "{\"code\":\"$CODE\",\"transport\":\"bearer\"}")" = 200 ] || fail "bearer sign-in refused"
redact "$WORK/r"; echo
TOKEN=$(field token "$WORK/r")
[ -n "$TOKEN" ] || fail "no token in the answer"
[ "$(post notes/list '{}' "$TOKEN")" = 200 ] || fail "the bearer token does not open the notes"

step "9. read a note: its revision is the SHA-256 of the file"
[ "$(post notes/read '{"path":"Projects/plan.md"}' "$TOKEN")" = 200 ] || fail "read failed"
cat "$WORK/r"; echo
REV=$(field revision "$WORK/r")
[ "$REV" = "$(sha256sum < "$WORK/card/Projects/plan.md" | cut -d' ' -f1)" ] || fail "revision is not the file's SHA-256"

step "10. create a note; it is a file on the card"
[ "$(post notes/write '{"path":"Inbox/from-portal.md","content":"---\ntitle: From the portal\n---\nWritten over HTTPS by the e2e test: zucchini.\n"}' "$TOKEN")" = 200 ] || fail "create failed"
cat "$WORK/r"; echo
grep -q '"created":true' "$WORK/r" || fail "not reported as created"
cat "$WORK/card/Inbox/from-portal.md"
[ "$(field revision "$WORK/r")" = "$(sha256sum < "$WORK/card/Inbox/from-portal.md" | cut -d' ' -f1)" ] || fail "written file differs from what was sent"
[ "$(post notes/write '{"path":"Inbox/from-portal.md","content":"other\n"}' "$TOKEN")" = 409 ] || fail "a create overwrote a note"

step "11. update: only the revision that was read; the replaced version is kept aside"
[ "$(post notes/write '{"path":"Projects/plan.md","content":"# Plan\nShip the portal, after the tests.\n","base_revision":"0000000000000000000000000000000000000000000000000000000000000000"}' "$TOKEN")" = 409 ] || fail "a stale update was accepted"
cat "$WORK/r"; echo
grep -q 'Ship the portal\.$' "$WORK/card/Projects/plan.md" || fail "the note changed on a refused update"
UPDATE="{\"path\":\"Projects/plan.md\",\"content\":\"# Plan\\nShip the portal, after the tests.\\n\",\"base_revision\":\"$REV\"}"
[ "$(post notes/write "$UPDATE" "$TOKEN")" = 200 ] || fail "update refused"
cat "$WORK/r"; echo
grep -q '"previous_kept":true' "$WORK/r" || fail "the previous version was not kept"
grep -q 'after the tests' "$WORK/card/Projects/plan.md" || fail "the note was not replaced"
KEPT="$WORK/card/.pocketbrain/history/Projects/plan.${REV:0:12}.md"
[ "$(cat "$KEPT")" = "$(printf '# Plan\nShip the portal.\n')" ] || fail "no copy of the replaced version"
echo "kept: .pocketbrain/history/Projects/plan.${REV:0:12}.md"
[ -z "$(ls "$WORK/card/Projects" | grep -v '^plan.md$' || true)" ] || fail "a temporary file was left behind"
[ "$(post notes/write "$UPDATE" "$TOKEN")" = 200 ] || fail "the same update sent again was refused"
grep -q '"unchanged":true' "$WORK/r" || fail "a repeated update wrote again"
[ "$(ls "$WORK/card/.pocketbrain/history/Projects" | wc -l)" = 1 ] || fail "a repeated update kept a second copy"

step "12. what is refused writes nothing; an import can be checked first"
[ "$(post notes/write '{"path":"../outside.md","content":"x"}' "$TOKEN")" = 422 ] || fail "a path outside the notebook was accepted"
cat "$WORK/r"; echo
[ "$(post notes/write '{"path":"Areas/Habits/2026-12/2026-12-16-day.md","content":"# not a day note\n"}' "$TOKEN")" = 422 ] || fail "free text was accepted as a day note"
[ ! -e "$WORK/card/Areas/Habits" ] || fail "a refused habit note left a folder"
[ ! -e "$WORK/outside.md" ] || fail "a file was written outside the card"
[ "$(post import/check '{"path":"Areas/Habits/2026-12/2026-12-14-0742.md","content":"---\ntitle: Check-in 2026-12-14 07:42\ntype: checkin\ndate: 2026-12-14\ntime: \"07:42\"\nenergy: 7\nmood: 8\ntags: [checkin, habits]\n---\n"}' "$TOKEN")" = 200 ] || fail "import check failed"
cat "$WORK/r"; echo
grep -q '"ok":true' "$WORK/r" && grep -q '"kind":"habit-checkin"' "$WORK/r" || fail "a valid check-in was not recognised"
[ ! -e "$WORK/card/Areas/Habits" ] || fail "an import check wrote to the card"

step "13. the two doors stay apart: portal session on /mcp, agent token on the portal"
MCP=(-H 'Content-Type: application/json' -H 'Accept: application/json, text/event-stream')
code=$(curl -s -o /dev/null -w '%{http_code}' "${MCP[@]}" -H "Authorization: Bearer $TOKEN" -d '{"jsonrpc":"2.0","id":1,"method":"ping"}' "$BASE/mcp")
[ "$code" = 401 ] || fail "a portal session opened /mcp ($code)"
echo "pair" >&3
PAIR=""
for _ in $(seq 50); do PAIR=$(sed -n 's/.*Pairing open.*Code: \([A-Z2-7]\{8\}\).*/\1/p' "$WORK/pbsim.log" | tail -1); [ -n "$PAIR" ] && break; sleep 0.1; done
[ -n "$PAIR" ] || fail "no pairing code"
POLL=$(curl -s "${JSON[@]}" -d "{\"code\":\"$PAIR\",\"client_name\":\"E2E agent\",\"scopes\":[\"read\",\"write\"]}" "$BASE/pair" | sed -n 's/.*"poll":"\([^"]*\)".*/\1/p')
[ -n "$POLL" ] || fail "pairing request refused"
echo "approve" >&3
AGENT=""
for _ in $(seq 50); do AGENT=$(curl -s "$BASE$POLL" | sed -n 's/.*"token":"\(pbt_[A-Za-z0-9_-]*\)".*/\1/p'); [ -n "$AGENT" ] && break; sleep 0.1; done
[ -n "$AGENT" ] || fail "no agent token"
[ "$(post notes/list '{}' "$AGENT")" = 401 ] || fail "an agent token opened the portal"
cat "$WORK/r"; echo
META='"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{},"io.modelcontextprotocol/clientInfo":{"name":"e2e","version":"1"}}'
curl -s "${MCP[@]}" -H "Authorization: Bearer $AGENT" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/call' -H 'Mcp-Name: pb_memory_search' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"pb_memory_search\",\"arguments\":{\"query\":\"zucchini\"},$META}}" "$BASE/mcp" > "$WORK/r"
grep -q 'Inbox/from-portal.md' "$WORK/r" || fail "the agent's search does not find the note the portal wrote"
echo "the agent's search finds Inbox/from-portal.md"
code=$(curl -s -o /dev/null -w '%{http_code}' "${MCP[@]}" -H "Origin: $BASE" -H "Authorization: Bearer $AGENT" -d '{"jsonrpc":"2.0","id":3,"method":"ping"}' "$BASE/mcp")
[ "$code" = 403 ] || fail "/mcp answered the portal page's origin ($code)"

step "14. Pocket Habit: the history, one day, and a correction written by the reader's own writer"
TODAY=$(date +%F)
DAY="Areas/Habits/${TODAY:0:7}/$TODAY-day.md"
mkdir -p "$WORK/card/Areas/Habits/${TODAY:0:7}"
printf -- '---\ntitle: Day %s\ntype: habit-day\ndate: %s\ntime: "21:04"\nsleep_hours: 7\nexercise: 30\nalcohol: 7\nsource: device\ntags: [habits, day]\n---\n# Day %s\n' "$TODAY" "$TODAY" "$TODAY" > "$WORK/card/$DAY"
[ "$(post habits/summary '{"days":2}' "$TOKEN")" = 200 ] || fail "no habit history"
grep -q "\"date\":\"$TODAY\"" "$WORK/r" && grep -q '"alcohol":7' "$WORK/r" || fail "the history does not show the day note"
[ "$(post habits/day "{\"date\":\"$TODAY\"}" "$TOKEN")" = 200 ] || fail "no day view"
DAYREV=$(field revision "$WORK/r")
[ "$DAYREV" = "$(sha256sum < "$WORK/card/$DAY" | cut -d' ' -f1)" ] || fail "the day view names another revision than the file's"
RENDER="{\"date\":\"$TODAY\",\"base_revision\":\"$DAYREV\",\"fields\":{\"values\":{\"exercise\":30,\"alcohol\":0},\"sleep_hours\":7}}"
[ "$(post habits/day/render "$RENDER" "$TOKEN")" = 200 ] || fail "the correction was not rendered"
grep -q 'alcohol: 7' "$WORK/card/$DAY" || fail "rendering a correction changed the card"
# The note's text, still as a JSON string, goes back unchanged into the write.
TEXT=$(sed -n 's/.*"content":"\(\(\\.\|[^"\\]\)*\)".*/\1/p' "$WORK/r")
[ -n "$TEXT" ] || fail "no note text in the rendered correction"
[ "$(post notes/write "{\"path\":\"$DAY\",\"content\":\"$TEXT\",\"base_revision\":\"$DAYREV\"}" "$TOKEN")" = 200 ] || fail "the correction was not saved"
grep -q '"kind":"habit-day"' "$WORK/r" && grep -q '"previous_kept":true' "$WORK/r" || fail "the day note was not replaced as a day note"
grep -q 'alcohol: 0' "$WORK/card/$DAY" && grep -q 'source: device' "$WORK/card/$DAY" || fail "the card does not hold the corrected day note"
grep -q 'alcohol: 7' "$WORK/card/.pocketbrain/history/Areas/Habits/${TODAY:0:7}/$TODAY-day.${DAYREV:0:12}.md" || fail "the replaced day note was not kept"
[ "$(post habits/day/render "$RENDER" "$TOKEN")" = 409 ] || fail "a correction made from the old version was rendered"
[ "$(post habits/day/render "{\"date\":\"$TODAY\",\"base_revision\":\"$(sha256sum < "$WORK/card/$DAY" | cut -d' ' -f1)\",\"fields\":{\"values\":{\"alcohol\":100}}}" "$TOKEN")" = 422 ] || fail "a value out of range was rendered"
echo "day note corrected: alcohol 7 -> 0, previous version kept"

step "15. removing a note moves it to the trash; nothing is erased"
NOTE="Inbox/from-portal.md"
NOTEREV=$(sha256sum < "$WORK/card/$NOTE" | cut -d' ' -f1)
[ "$(post notes/delete "{\"path\":\"$NOTE\"}" "$TOKEN")" = 400 ] || fail "a delete without a revision was accepted"
[ "$(post notes/delete "{\"path\":\"$NOTE\",\"base_revision\":\"$REV\"}" "$TOKEN")" = 409 ] || fail "a delete of another revision was accepted"
[ -e "$WORK/card/$NOTE" ] || fail "a refused delete removed the note"
[ "$(post notes/delete "{\"path\":\"$NOTE\",\"base_revision\":\"$NOTEREV\"}" "$TOKEN")" = 200 ] || fail "delete refused"
cat "$WORK/r"; echo
[ ! -e "$WORK/card/$NOTE" ] || fail "the note is still in the notebook"
TRASHED="$WORK/card/.pocketbrain/trash/Inbox/from-portal.${NOTEREV:0:12}.md"
[ "$(sha256sum < "$TRASHED" | cut -d' ' -f1)" = "$NOTEREV" ] || fail "the trash does not hold the note, byte for byte"
[ "$(post notes/delete "{\"path\":\"$NOTE\",\"base_revision\":\"$NOTEREV\"}" "$TOKEN")" = 200 ] || fail "the same delete sent again was refused"
grep -q '"already":true' "$WORK/r" || fail "a repeated delete did not say so"
search() { curl -s "${MCP[@]}" -H "Authorization: Bearer $AGENT" -H 'MCP-Protocol-Version: 2026-07-28' -H 'Mcp-Method: tools/call' -H 'Mcp-Name: pb_memory_search' \
  -d "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"pb_memory_search\",\"arguments\":{\"query\":\"zucchini\"},$META}}" "$BASE/mcp"; }
search > "$WORK/r"
grep -q 'from-portal' "$WORK/r" && fail "an agent still finds the removed note"
grep -q 'pocketbrain' "$WORK/r" && fail "an agent sees the trash"
echo "the agent's search no longer finds it, and does not see the trash"

step "16. the kept versions: listed, read, and restored by an ordinary write"
[ "$(post history/list '{}' "$TOKEN")" = 200 ] || fail "no list of kept versions"
cat "$WORK/r"; echo
grep -q "\"id\":\"deleted/Inbox/from-portal.${NOTEREV:0:12}.md\"" "$WORK/r" || fail "the removed note is not listed"
grep -q "\"id\":\"replaced/Projects/plan.${REV:0:12}.md\"" "$WORK/r" || fail "the replaced note is not listed"
grep -q '"total":3' "$WORK/r" || fail "not exactly the three versions set aside so far"
[ "$(post history/read '{"id":"replaced/../../Projects/plan.md"}' "$TOKEN")" = 400 ] || fail "an id outside the kept versions was accepted"
[ "$(post history/read '{"id":"replaced/Projects/plan.000000000000.md"}' "$TOKEN")" = 404 ] || fail "an unknown kept version was found"
[ "$(post history/read "{\"id\":\"deleted/Inbox/from-portal.${NOTEREV:0:12}.md\"}" "$TOKEN")" = 200 ] || fail "the kept version cannot be read"
grep -q "\"revision\":\"$NOTEREV\"" "$WORK/r" && grep -q '"intact":true' "$WORK/r" || fail "the kept version is not the note that was removed"
TEXT=$(sed -n 's/.*"content":"\(\(\\.\|[^"\\]\)*\)".*/\1/p' "$WORK/r")
[ "$(post notes/write "{\"path\":\"$NOTE\",\"content\":\"$TEXT\"}" "$TOKEN")" = 200 ] || fail "restore refused"
[ "$(sha256sum < "$WORK/card/$NOTE" | cut -d' ' -f1)" = "$NOTEREV" ] || fail "the restored note is not the one that was removed"
[ -e "$TRASHED" ] || fail "restoring erased the kept version"
search > "$WORK/r"
grep -q 'Inbox/from-portal.md' "$WORK/r" || fail "the agent's search does not find the restored note"
[ "$(post history/list '{}' "$AGENT")" = 401 ] || fail "an agent token listed the kept versions"
echo "restored, byte for byte; the kept version is still there"

step "17. the owner disconnects the portal on the device"
echo "portal-off" >&3
for _ in $(seq 50); do grep -q 'Portal disconnected' "$WORK/pbsim.log" && break; sleep 0.1; done
[ "$(post notes/list '{}' "$TOKEN")" = 401 ] || fail "the session survived the device's disconnect"
echo "session ended"

step "18. the real page, the reader's header limit and its idle stop, simulated"
PAGE="$HERE/../../lib/pb_portal/web/portal.html"
"$PBSIM" --port "$PORT2" --card "$WORK/card" --state "$WORK/tokens2.json" --portal-page "$PAGE" --max-header-bytes 1024 --idle-stop-s 4 \
  < "$WORK/device2" > "$WORK/pbsim2.log" 2>&1 &
PID2=$!
exec 4> "$WORK/device2"
PIN2=""
for _ in $(seq 100); do PIN2=$(sed -n 's/.*certificate pin \(sha256\/\/[A-Za-z0-9+\/=]*\).*/\1/p' "$WORK/pbsim2.log"); [ -n "$PIN2" ] && break; sleep 0.1; done
[ -n "$PIN2" ] || fail "second pbsim printed no pin"
code=000
for _ in $(seq 50); do code=$(command curl -sk --pinnedpubkey "$PIN2" -o /dev/null -w '%{http_code}' "https://localhost:$PORT2/portal/api/v1/session" || true); [ "$code" = 200 ] && break; sleep 0.1; done
[ "$code" = 200 ] || fail "second pbsim does not answer ($code)"
command curl -sk --pinnedpubkey "$PIN2" -D "$WORK/h2" -o "$WORK/page" "https://localhost:$PORT2/portal"
cmp -s "$WORK/page" "$PAGE" || fail "the page served is not lib/pb_portal/web/portal.html, byte for byte"
# The policy names exactly this page's script and style: nothing else may run.
HASHES=$(python3 -I -c 'import base64, hashlib, sys
page = open(sys.argv[1], encoding="utf-8").read()
for tag in ("script", "style"):
    text = page.split("<" + tag + ">", 1)[1].split("</" + tag + ">", 1)[0]
    print(tag + "-src \x27sha256-" + base64.b64encode(hashlib.sha256(text.encode()).digest()).decode() + "\x27")' "$PAGE")
while IFS= read -r want; do grep -i '^content-security-policy:' "$WORK/h2" | grep -qF "$want" || fail "the policy does not name the page's own $want"; done <<< "$HASHES"
grep -i '^content-security-policy:' "$WORK/h2" | grep -q "unsafe" && fail "the page's policy allows something unsafe"
echo "the real page is served as it is ($(wc -c < "$PAGE") bytes), under a policy that names its script and its style"
PADDING=$(printf 'x%.0s' $(seq 1100))
code=$(command curl -sk --pinnedpubkey "$PIN2" -o /dev/null -w '%{http_code}' -H "X-Padding: $PADDING" "https://localhost:$PORT2/portal/api/v1/session")
[ "$code" = 431 ] || fail "headers above the limit were accepted ($code)"
grep '\[portal\] request headers' "$WORK/pbsim2.log" | head -1
echo "headers above 1024 bytes: 431"
stopped=no
for _ in $(seq 120); do kill -0 "$PID2" 2>/dev/null || { stopped=yes; break; }; sleep 0.1; done
[ "$stopped" = yes ] || fail "the simulator did not stop after 4 s without activity"
grep 'the server and Wi-Fi stop' "$WORK/pbsim2.log" || fail "no idle stop message"
PID2=""

step "19. the page as the firmware carries it: gzip bytes and policy hashes from the build"
"$PBSIM" --port "$PORT3" --card "$WORK/card" --state "$WORK/tokens3.json" --portal-page @firmware \
  < "$WORK/device3" > "$WORK/pbsim3.log" 2>&1 &
PID3=$!
exec 5> "$WORK/device3"
PIN3=""
for _ in $(seq 100); do PIN3=$(sed -n 's/.*certificate pin \(sha256\/\/[A-Za-z0-9+\/=]*\).*/\1/p' "$WORK/pbsim3.log"); [ -n "$PIN3" ] && break; sleep 0.1; done
[ -n "$PIN3" ] || fail "third pbsim printed no pin"
code=000
for _ in $(seq 50); do code=$(command curl -sk --pinnedpubkey "$PIN3" -o /dev/null -w '%{http_code}' "https://localhost:$PORT3/portal/api/v1/session" || true); [ "$code" = 200 ] && break; sleep 0.1; done
[ "$code" = 200 ] || fail "third pbsim does not answer ($code)"
# As sent: gzip, and declared so.
command curl -sk --pinnedpubkey "$PIN3" -D "$WORK/h3" -o "$WORK/page.gz" "https://localhost:$PORT3/portal"
grep -qi '^content-encoding: gzip' "$WORK/h3" || fail "the embedded page is not declared gzip"
grep -qi '^content-type: text/html; charset=utf-8' "$WORK/h3" || fail "the embedded page is not declared HTML"
cmp -s "$WORK/page.gz" "$HERE/../../lib/pb_portal/web/portal.html.gz" || fail "the bytes served are not the committed gzip file"
python3 -I -c 'import gzip, sys
sys.exit(0 if gzip.decompress(open(sys.argv[1], "rb").read()) == open(sys.argv[2], "rb").read() else 1)' \
  "$WORK/page.gz" "$PAGE" || fail "the embedded page does not unpack to lib/pb_portal/web/portal.html"
# As a browser receives it: unpacked by the client, the same page byte for byte.
command curl -sk --compressed --pinnedpubkey "$PIN3" -o "$WORK/page3" "https://localhost:$PORT3/portal"
cmp -s "$WORK/page3" "$PAGE" || fail "the embedded page, unpacked by the client, is not the page"
# The policy made from the two embedded hashes is the one made from the page's text.
[ "$(grep -i '^content-security-policy:' "$WORK/h3")" = "$(grep -i '^content-security-policy:' "$WORK/h2")" ] \
  || fail "the embedded page's policy differs from the text page's"
echo "the embedded page: $(wc -c < "$WORK/page.gz") bytes sent, $(wc -c < "$WORK/page3") after unpacking, same policy as the text page"
kill "$PID3" 2>/dev/null || true
PID3=""

step "20. the certificate fingerprint the device shows is the one a browser sees"
SHOWN=$(sed -n '/certificate SHA-256 fingerprint/{n;p;n;p;}' "$WORK/pbsim.log" | sed 's/^pbsim: *//' | tr -d ' \n')
[ "${#SHOWN}" = 64 ] || fail "the device shows no 64-character fingerprint (${#SHOWN} characters)"
if command -v openssl > /dev/null; then
  SERVED=$(openssl s_client -connect "localhost:$PORT" -servername pocketbrain.local < /dev/null 2> /dev/null \
    | openssl x509 -noout -fingerprint -sha256 | sed 's/.*=//' | tr -d ':\n')
  [ "${#SERVED}" = 64 ] || fail "openssl read no certificate from the device"
  [ "$SHOWN" = "$SERVED" ] || fail "the fingerprint shown is not the served certificate's"
  echo "the fingerprint shown equals the one OpenSSL computes from the served certificate"
else
  [ -z "${CI:-}" ] || fail "openssl is missing in CI"
  echo "note: openssl CLI not found, fingerprint comparison skipped"
fi

grep -q 'pbs_' "$WORK/pbsim.log" "$WORK/pbsim2.log" && fail "a session token appears in the device log"
grep -q "$CSRF" "$WORK/pbsim.log" && fail "a CSRF token appears in the device log"
grep -q 'Projects/plan.md\|from-portal' "$WORK/pbsim.log" && fail "a note path appears in the device log"
echo "--- device log"
cat "$WORK/pbsim.log"
echo "PORTAL E2E PASS"
