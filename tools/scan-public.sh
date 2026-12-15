#!/usr/bin/env bash
# Public-safety scan of the files git tracks or is about to track.
# Fails when it finds something that looks like a secret or a hardware identifier.
# Complements gitleaks (secrets) with identifiers gitleaks does not look for:
# MAC addresses, USB serial numbers, Windows device instance paths, COM ports.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

mapfile -t files < <(git ls-files --cached --others --exclude-standard | grep -v '^tools/scan-public.sh$' || true)
[ "${#files[@]}" -eq 0 ] && { echo "scan: no files"; exit 0; }

patterns=(
  '([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}'               # MAC address
  'USB\\VID_[0-9A-F]{4}&PID_[0-9A-F]{4}\\[^ &]+'         # Windows instance path with serial
  '[0-9]&[0-9A-F]{6,8}&[0-9]&[0-9]{4}'                  # Windows container/instance ids
  '-----BEGIN [A-Z ]*PRIVATE KEY-----'
  'gh[pousr]_[A-Za-z0-9]{30,}'                          # GitHub tokens
  'sk-[A-Za-z0-9_-]{20,}'                               # API keys (OpenAI/Anthropic style)
  'AKIA[0-9A-Z]{16}'                                    # AWS access key
  'xox[abpr]-[A-Za-z0-9-]{10,}'                         # Slack tokens
  '(password|passwd|wifi_pass|psk)[[:space:]]*[:=][[:space:]]*["'"'"'][^"'"'"']{4,}'
)
status=0
for p in "${patterns[@]}"; do
  if grep -nIE -- "$p" "${files[@]}" 2>/dev/null; then
    echo "scan: pattern matched: $p" >&2
    status=1
  fi
done

# Binary dumps and private data must never be tracked.
if printf '%s\n' "${files[@]}" | grep -iE '\.(bin|img|elf|dump|epub|mobi|azw3?|pdf|sqlite|db|log|key|pem|p12)$'; then
  echo "scan: forbidden file type tracked" >&2
  status=1
fi
[ "$status" -eq 0 ] && echo "scan: ${#files[@]} files clean"
exit "$status"
