# Loop 004 — Agent server over HTTPS with a pinned certificate, pairing screen and tokens kept safe · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/004-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-004` · Repository: existing — inspect before changing · Size: large

## Objective
Let coding agents reach the notebook on the X4 Pro without any token or note crossing the network in clear. The device gets its own P-256 key and self-signed certificate, generated on first use and kept in NVS; the pairing QR code carries the certificate's SPKI SHA-256 pin so the agent can trust exactly that device. The CrossPoint-based firmware gains the Pocket Brain agent server over HTTPS (ESP-IDF esp_https_server with mbedTLS), the pairing screen (code and QR, approve/deny, token list, revoke), tokens persisted in NVS as hashes only, and a failed-authentication rate limit. pbsim serves the same HTTPS with the same identity code so the end-to-end test proves pinning with curl. CrossPoint's own unauthenticated web server is never running while the agent server runs.

## Context
- Loop 003 delivered pb_memory, the CrossPoint firmware build (firmware/), and the flash map; CI green on a469026 and 31dd151
- D-018: the device agent server ships only with TLS; D-012 per-agent bearer tokens with device-confirmed pairing
- ESP-IDF 5.5.5 libs used by the platform include esp_https_server and mbedTLS 3.6.6 with X.509 writing, ECDSA P-256 and TLS 1.2
- The host has no OpenSSL or mbedTLS development headers and no sudo; curl 8.5 supports --pinnedpubkey; CI runners can install packages
- CrossPoint links wolfSSL for its own HTTPS client; its file-transfer web server is plain HTTP without authentication

## Request (user’s words)
> « Examiner en particulier vrai mapping carte X4 Pro, flash 16MB, partitions/PSRAM, compatibilité bootloader, TLS local (NE PAS exposer de jetons en clair), récupération et sécurité des secrets. […] Priorité produit : moteur de mémoire sémantique ESP32 exposé MCP local aux coding agents, jetons individuels permissions et appairage […] »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- No token or note in clear on the network: every agent request is HTTPS
- Local-first: no cloud service, no certificate authority, no account
- Tokens are revocable on the device and stored only as hashes

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Device TLS stack:** ESP-IDF esp_https_server with mbedTLS (already in the framework), not wolfSSL — Ships with the platform, supports EC P-256 and X.509 writing; avoids touching CrossPoint's wolfSSL configuration
- **Trust model:** Self-signed P-256 certificate per device; SPKI SHA-256 pin in the pairing QR and in /.well-known; agents pin it — No CA, works offline on a LAN; the owner sees the pin on the device screen
- **Host crypto for pbsim and tests:** mbedTLS source fetched at a pinned release and verified by SHA-256, built locally as a static library; CI the same — Same library as the device, no system packages or sudo
- **Secrets at rest:** Device key, certificate and token hashes in an NVS namespace of their own; the private key never leaves the device and is never logged — Flash encryption is off (D-007), so this protects against network attackers, not against someone holding the device; documented as a known limit

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: second backup read and SHA-256 comparison; tested restore
- Owner: confirm D-002, D-009, D-011 to D-018
- Pocket Brain screen on the real X4 Pro not run (no device action)
- Measure index size and time for 1 000 synthetic notes on the host
- Loop 005: reproducible firmware build (CI and local images differ by 128 bytes)
- Dependabot PRs #1 and #2

## Scope
- pb_tls (MIT): device identity: generate EC P-256 key and self-signed X.509 certificate (CN and SAN pocketbrain.local, 10-year validity), PEM/DER export, SPKI SHA-256 pin (base64, the form curl --pinnedpubkey uses); RandomSource-driven DRBG
- Pairing QR payload and /.well-known/pocket-brain carry the pin and the https scheme
- pbsim over HTTPS on 127.0.0.1 with the same identity code (identity persisted 0600 next to the state file); plain HTTP removed from pbsim
- e2e over HTTPS: curl with --pinnedpubkey succeeds, a wrong pin fails, plain HTTP gets no answer
- Failed-authentication rate limit in pb_mcp (per client address, bounded table, exponential back-off), unit-tested
- Firmware: PocketBrainActivity gains Wi-Fi join, the agent server over esp_https_server, mDNS _pocketbrain._tcp, the pairing screen (code, QR with pin, approve/deny with buttons) and the token list with revoke
- Firmware: tokens (hashes) and the device identity persisted in NVS namespace pocketbrain; Settings-free reset path documented
- CrossPoint's file-transfer web server is not started while the Pocket Brain screen is open; documented in the security doc
- docs/security-tls-secrets.md rewritten with the threat model, what is protected and what is not (flash encryption off)

## Out of scope
- Any device write, erase, eFuse, bootloader change or serial port use
- Release candidate packaging, flash procedure and pre-flash checklist (Loop 005)
- Tunnel client and embeddings
- Flash encryption or secure boot (eFuse changes)

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Check that the mbedTLS headers and esp_https_server are usable from the CrossPoint build (no symbol clash with wolfSSL) Measure TLS handshake memory needs from the ESP-IDF docs and the pinned mbedTLS config
- **Validate:** Run the README HTTPS walkthrough exactly as written, with the pin Build the firmware twice from a clean work directory
- **Document:** Security doc, flash map memory budget, tracker, devlog, report

## Acceptance criteria
- [ ] Experience: An agent pairs in one command that it copies from the device screen or the QR payload, and from then on every call is pinned HTTPS without any certificate warning or manual trust step
- [ ] Experience: On the device, the owner approves or denies a pairing request with one button press and sees the agent's name before approving
- [ ] make test passes with pb_tls tests: key and certificate generation, SAN, validity, pin stable across reloads, pin matches the one OpenSSL CLI computes from the PEM
- [ ] make e2e runs entirely over HTTPS: pairing and MCP calls with --pinnedpubkey pass, a wrong pin is refused by curl, plain HTTP to the port gets no MCP answer
- [ ] The rate limit blocks a client after repeated bad tokens and is covered by unit tests
- [ ] The firmware builds with the agent server, pairing screen and NVS persistence; RAM, flash and image size are recorded and under the size gate
- [ ] No token, private key or note appears in any log line of pbsim or the firmware sources (checked by a test or a grep in CI)
- [ ] Security doc states the threat model and the limits (flash encryption off, physical access) as established or hypothesis
- [ ] make format-check lint scan pass; CI green
- [ ] No device action of any kind happened
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/004-mission.md` and the report as `loops/004-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-004.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- mbedTLS and wolfSSL symbol or header clashes in the CrossPoint build
- TLS handshake heap on the ESP32-S3 with CrossPoint's existing memory use
- mbedTLS source download in CI must be pinned and verified
- Agents' MCP clients may not support certificate pinning: the walkthrough must show a working client path (curl, and a local proxy if needed)

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/004-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-004"
}
```
