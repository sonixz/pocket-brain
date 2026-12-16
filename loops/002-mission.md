# Loop 002 — X4 Pro retarget and authenticated MCP-over-HTTP vertical slice on the host · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/002-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-002` · Repository: existing — inspect before changing · Size: large

## Objective
Deliver a host-testable vertical slice of the Pocket Brain MCP server for the Xteink X4 Pro (ESP32-S3): a portable C++17 library (pb_mcp) that serves MCP over Streamable HTTP with individual revocable bearer tokens and read/write permissions, device-confirmed pairing with a temporary QR payload, authenticated tools/list and ping, run in a host simulator (pbsim) and driven by real HTTP requests in CI; retarget the firmware build to the X4 Pro; record the architecture and decisions (CrossPoint reuse and its GPL consequence, MCP protocol versions, Secure MCP Tunnel feasibility, ESP32-S3 resources, TLS and secrets risks). Loop 001 core keeps passing unchanged.

## Request (user’s words)
> PY autorise explicitement la poursuite du développement logiciel Pocket Brain maintenant. Lance Loop 002 après mise à jour de sa mission pour refléter la vision confirmée : Xteink X4 Pro ESP32-S3, conserver/réutiliser CrossPoint autant que possible, V1 serveur MCP Streamable HTTP sur Wi-Fi pour coding agents, découverte mDNS, authentification par jetons individuels révocables et permissions lecture/écriture, appairage via QR code temporaire confirmé sur l'appareil, puis étude/prototype client natif Secure MCP Tunnel OpenAI en C++ (vérifier protocole réel et exigences, ne pas supposer compatibilité). V2 ultérieure : base sémantique compacte sur microSD, embeddings et classification PARA via API/Archiviste distant. Prioriser dans cette loop une tranche verticale testable sur ordinateur/simulateur : MCP tools/list + ping authentifiés, architecture/ADR, tests CI, analyse ressources ESP32-S3 et risques TLS/secrets. Garder intégrité du core Loop001, documenter licence CrossPoint/GPL avant intégration. [...] STRICTEMENT aucun flash, erase, eFuse, write, ni installation CrossPoint sur appareil sans nouvelle autorisation explicite.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- No write, erase, flash, eFuse change or CrossPoint installation on the device without a new explicit owner authorisation.
- Nothing private is published: no flash dumps, security reports, device identifiers, tokens, Wi-Fi credentials, notes or books.
- Read-only by default: a token only gets write permission if the owner grants it on the device; tokens are individual and revocable.
- No public inbound port: remote access only through an outbound tunnel the user runs; no flashing over MCP.
- Protocol claims are verified against the published spec or the tunnel's protocol document, never assumed.

## Decisions
### Confirmed by the user — requirements
- **Device and chip:** Xteink X4 Pro, ESP32-S3 with 8 MB PSRAM — Owner 2026-12-15 and esptool read under authorisation
- **Reuse of CrossPoint:** Keep and reuse CrossPoint as much as possible — Owner, 2026-12-15
- **V1 transport:** MCP over Streamable HTTP on Wi-Fi, mDNS discovery, individual revocable tokens with read/write permissions, QR pairing confirmed on device — Owner, 2026-12-15
- **Tunnel:** Study and prototype a native C++ Secure MCP Tunnel client after verifying the real protocol — Owner, 2026-12-15

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Integration form:** Fork CrossPoint and add a Pocket Brain activity and MCP service calling MIT portable libs; SD plugins cannot host native code
- **License of the combined firmware:** Accept GPLv3 for a CrossPoint-based binary (wolfSSL) while pb_core/pb_mcp stay MIT
- **Auth model:** Static per-agent bearer tokens issued by pairing (outside the optional MCP OAuth profile)

### Deferred — do not build now
- **V2:** Compact semantic index on microSD, embeddings and PARA classification via remote API/Archivist

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner confirmation of the MIT license and the copyright line
- Build the esp32s3 environment and add a cached PlatformIO build to CI
- Backup: one 16 MB read done by the owner with the CrossPoint debug tool (size and header checked); second independent read and restore procedure not confirmed
- CrossPoint reuse decision (now: keep CrossPoint as much as possible)
- Two Dependabot PRs need a rebase and an owner decision
- Run check not executed in Loop 001: pio run -e esp32s3

## Scope
- lib/pb_mcp (portable C++17, MIT): SHA-256, base32/base64url, token store with hashed tokens, scopes read/write, revocation and JSON persistence; pairing manager (one-time code, expiry, attempt limit, device confirmation, token delivered once)
- MCP server core: JSON-RPC 2.0 over Streamable HTTP for protocol 2026-07-28 (stateless, server/discover, required headers, caching hints) and 2025-11-25 (initialize, ping, notifications), tools/list filtered by permission, tools/call with one read tool and one write-gated tool, protocol vs tool errors
- HTTP layer independent of the network stack: Bearer auth with 401/403, Origin check, method and content-type rules, pairing endpoints, QR payload format and mDNS service description
- tools/pbsim host simulator (POSIX sockets, 127.0.0.1 by default) with operator commands (pair, approve, deny, tokens, revoke) and an end-to-end smoke test with curl in CI
- Firmware: esp32s3 default env aligned with CrossPoint x4pro (dio_opi PSRAM, 16 MB), build links pb_core and pb_mcp; cached PlatformIO build in CI; RAM/flash figures recorded
- Docs: ARCHITECTURE update, DECISIONS (CrossPoint fork strategy and GPLv3, MCP versions, static tokens vs OAuth, ping in 2026-07-28), docs/esp32s3-resources.md, docs/security-tls-secrets.md, docs/secure-mcp-tunnel-study.md, docs/crosspoint-integration.md, hardware audit update (X4 Pro, protections, backup status), devlog, report

## Out of scope
- Any device write, flash, erase, eFuse change, restore test or CrossPoint installation
- Wi-Fi glue running on the device, real mDNS advertisement, on-device QR rendering and confirmation UI (designed, built in Loop 003 inside the CrossPoint fork)
- Native C++ Secure MCP Tunnel client implementation beyond a protocol study and message-format prototype
- V2: semantic index, embeddings, remote PARA classification
- EPUB, Calibre, BLE keyboard

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] Experience: A coding agent connects with one URL and one bearer token; without a token it gets a clear 401 telling it how to pair
- [ ] Experience: Pairing takes one request from the agent and one confirmation on the device; the token is shown once and never logged
- [ ] Experience: The owner can see and revoke each agent's token individually
- [ ] make test passes under ASan/UBSan with new pb_mcp tests (SHA-256 vectors, token issue/auth/revoke/persist, pairing expiry/attempts/approval/one-time delivery, MCP both protocol versions, header mismatch, permission filtering, HTTP auth and Origin rules)
- [ ] make e2e starts pbsim and drives it with curl: unauthenticated request gets 401; pairing with device approval yields a token once; read token lists only read tools and ping works; write tool refused for a read token; revoked token gets 401
- [ ] Loop 001 tests (55 checks, pbcard) still pass unchanged
- [ ] pio run -e esp32s3 builds locally and in CI; RAM/PSRAM/flash usage recorded
- [ ] DECISIONS.md and docs record every protocol fact with its source URL and mark assumptions
- [ ] make format-check lint scan pass with zero warnings; no token, key or identifier committed
- [ ] No device write happened during the loop
- [ ] Real use: real requests sent to the running service (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/002-mission.md` and the report as `loops/002-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-002.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- MCP 2026-07-28 removed ping and initialize; owner asked for ping, so both protocol versions must be served
- LAN HTTP without TLS exposes bearer tokens to anyone on the Wi-Fi; TLS on ESP32-S3 costs RAM and needs certificate trust
- Secrets on the device (Wi-Fi password, token hashes) are not encrypted at rest because flash encryption is off and must stay off
- The tunnel protocol is documented for client authors but not stated as stable for third parties; it needs an OpenAI API key on the device
- CrossPoint's existing web server has no authentication; MCP must not share its trust model

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/002-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-002"
}
```
