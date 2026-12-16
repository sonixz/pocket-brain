#!/usr/bin/env bash
# Pairs this computer's coding agent with a Pocket Brain device, in one command.
#
#   tools/pb-pair.sh 'pocketbrain://pair?host=…&port=…&code=…&pin=…' [--name NAME] [--write] [--habits] [--out DIR]
#
# The text comes from the device's pairing screen (QR code). Every request is
# HTTPS pinned to the device's certificate (the `pin` in the QR text), so no
# certificate authority is needed and nobody on the network can impersonate
# the device. After you approve on the device, the script stores:
#   DIR/<host>.token  the bearer token (mode 600; never printed)
#   DIR/<host>.pem    the device certificate (for MCP clients such as Claude Code)
# DIR defaults to ~/.config/pocket-brain. Needs curl 7.88+ and python3.
set -euo pipefail
URI=${1:?usage: pb-pair.sh '<pocketbrain://pair?...>' [--name NAME] [--write] [--habits] [--out DIR]}
shift
NAME="$(whoami)@$(hostname -s 2>/dev/null || echo computer) agent"
WRITE=0
HABITS=0
OUT="${XDG_CONFIG_HOME:-$HOME/.config}/pocket-brain"
while [ $# -gt 0 ]; do
  case "$1" in
    --name) NAME=${2:?}; shift 2 ;;
    --write) WRITE=1; shift ;;
    --habits) HABITS=1; shift ;;  # daily check-ins (health data): only if the agent needs them
    --out) OUT=${2:?}; shift 2 ;;
    *) echo "pb-pair: unknown option $1" >&2; exit 2 ;;
  esac
done

SCOPES='["read"'
SCOPE_TEXT=read
if [ "$WRITE" = 1 ]; then SCOPES+=',"write"'; SCOPE_TEXT+=", write"; fi
if [ "$HABITS" = 1 ]; then SCOPES+=',"habits"'; SCOPE_TEXT+=", habits"; fi
SCOPES+=']'

# Parse the QR text: host, port, code, pin (URL-safe base64) and optional ip.
read -r HOST PORT CODE PIN IP < <(python3 -I -c '
import sys, base64, urllib.parse as u
p = u.urlparse(sys.argv[1])
if p.scheme != "pocketbrain" or p.netloc != "pair":
    sys.exit("pb-pair: not a pocketbrain://pair link")
q = {k: v[0] for k, v in u.parse_qs(p.query).items()}
for key in ("host", "port", "code", "pin"):
    if not q.get(key):
        sys.exit("pb-pair: the link has no " + key)
pin = q["pin"].replace("-", "+").replace("_", "/")
pin += "=" * (-len(pin) % 4)
if len(base64.b64decode(pin)) != 32:
    sys.exit("pb-pair: the pin is not a SHA-256")
print(q["host"], int(q["port"]), q["code"], pin, q.get("ip", "-"))
' "$URI")

BASE="https://$HOST:$PORT"
CURL=(curl -sS --fail-with-body -k --pinnedpubkey "sha256//$PIN" -m 10)
# -k only skips the certificate-authority check: --pinnedpubkey still refuses
# any certificate whose public key is not the device's.
if [ "$IP" != "-" ]; then CURL+=(--resolve "$HOST:$PORT:$IP"); fi

BODY=$(python3 -I -c 'import json,sys; print(json.dumps({"code": sys.argv[1], "client_name": sys.argv[2], "scopes": json.loads(sys.argv[3])}))' "$CODE" "$NAME" "$SCOPES")
ANSWER=$("${CURL[@]}" -H 'Content-Type: application/json' -d "$BODY" "$BASE/pair") || {
  echo "pb-pair: the device refused the request: $ANSWER" >&2; exit 1; }
POLL=$(printf '%s' "$ANSWER" | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["poll"])')
echo "pb-pair: on the device, approve \"$NAME\" (2 minutes)."

TOKEN=""
FAILS=0
for _ in $(seq 120); do
  # A slow TLS handshake or a dropped Wi-Fi packet is not an answer: retry a few
  # times. An HTTP error (403 denied, 410 expired, 404 unknown) ends the loop.
  RC=0
  STATE=$("${CURL[@]}" "$BASE$POLL" 2>/dev/null) || RC=$?
  if [ "$RC" -ne 0 ]; then
    if [ "$RC" -ne 22 ] && [ $((FAILS += 1)) -le 5 ]; then sleep 2; continue; fi
    echo "pb-pair: the device ended the pairing (curl $RC): ${STATE:-no answer}" >&2
    exit 1
  fi
  FAILS=0
  STATUS=$(printf '%s' "$STATE" | python3 -I -c 'import json,sys; print(json.load(sys.stdin).get("status",""))')
  if [ "$STATUS" = approved ]; then
    TOKEN=$(printf '%s' "$STATE" | python3 -I -c 'import json,sys; print(json.load(sys.stdin)["token"])')
    break
  fi
  [ "$STATUS" = pending ] || { echo "pb-pair: pairing ended: $STATUS" >&2; exit 1; }
  sleep 1
done
[ -n "$TOKEN" ] || { echo "pb-pair: no answer from the device in time" >&2; exit 1; }

mkdir -p "$OUT"
( umask 077; printf '%s\n' "$TOKEN" > "$OUT/$HOST.token" )
"${CURL[@]}" -o /dev/null -w '%{certs}' "$BASE/.well-known/pocket-brain" | \
  sed -n '/-----BEGIN CERTIFICATE-----/,/-----END CERTIFICATE-----/p' > "$OUT/$HOST.pem"

cat <<DONE
pb-pair: paired with $SCOPE_TEXT permission.
  token:       $OUT/$HOST.token (mode 600)
  certificate: $OUT/$HOST.pem
  pin:         sha256//$PIN

Claude Code:
  NODE_EXTRA_CA_CERTS="$OUT/$HOST.pem" claude mcp add --transport http pocket-brain \\
    $BASE/mcp --header "Authorization: Bearer \$(cat '$OUT/$HOST.token')"

curl:
  curl -k --pinnedpubkey 'sha256//$PIN' -H "Authorization: Bearer \$(cat '$OUT/$HOST.token')" $BASE/mcp …
DONE
