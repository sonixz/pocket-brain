#!/usr/bin/env bash
# Fails when a log or print statement in the device or simulator code could
# write a secret or a note: tokens, the private key, request or response
# bodies, note text. A heuristic, run by `make test` and CI.
set -euo pipefail
FILES=$(git ls-files 'firmware/overlay/**/*.cpp' 'firmware/overlay/**/*.h' 'tools/pbsim/*.cpp' 'src/*.cpp' 'lib/**/*.cpp')
# Statements that print: CrossPoint LOG_*, printf family, puts, Serial, std::cout/cerr.
PRINT='(LOG_(DBG|INF|ERR|WRN)|printf|puts\(|Serial\.print|std::c(out|err))'
# What must never reach them.
SECRET='(key_pem|\.token\b|IssuedToken|bearer|\bAuthorization\b|\.body\b|markdown|note_text|->text|\.text\b)'
status=0
for f in $FILES; do
  if grep -nE "$PRINT" "$f" | grep -E "$SECRET" | grep -v 'log-secrets: allow'; then
    echo "check-log-secrets: $f prints something that may hold a secret or a note" >&2
    status=1
  fi
done
[ $status -eq 0 ] && echo "check-log-secrets: no secret or note in print statements ($(echo "$FILES" | wc -w) files)"
exit $status
