# Loop 003 — CrossPoint integration, X4 Pro flash map and the first memory engine · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/003-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-003` · Repository: existing — inspect before changing · Size: large

## Objective
Build a CrossPoint-based X4 Pro firmware that keeps every CrossPoint feature and adds a Pocket Brain activity, from a pinned CrossPoint commit plus small patches, in CI; document the real X4 Pro flash map, pins, PSRAM and bootloader compatibility from the owner's backup file and the FreeInk SDK; and give agents a first on-device memory engine (bounded lexical search over the PARA notes) through MCP tools, tested on the host and in pbsim. The network listener stays off in firmware until Loop 004 adds TLS, so no token ever travels in clear.

## Context
- Loop 002 accepted by default under the owner's autonomy directive; its open items are carried
- Backup analysis (offline, owner's file): stock table nvs 0x9000, otadata 0xE000, app0 0x10000 size 0x7E0000, app1 0x7F0000 (erased), littlefs 0xFD0000, coredump 0xFE4000; bootloader ESP-IDF v6.1; otadata selects app0; partition table MD5, bootloader and app0 checksum and SHA-256 valid
- CrossPoint README: X4 Pro command-line install writes only firmware.bin at 0x10000, keeping the vendor bootloader and partition table
- ESP-IDF 5.5.5 libs of the platform include esp_https_server and mbedTLS 3.6.6 with X.509 writing and ECDSA P-256 (for Loop 004)
- FreeInk SDK documents the X4 Pro pins and notes that BOE panel variants are pending hardware validation

## Request (user’s words)
> « PY demande explicitement de cadencer les travaux de développement de Pocket Brain jusqu'à un firmware Xteink X4 Pro prêt pour premier upload, en avançant de façon autonome sans approbation pour chaque loop logicielle. Lance maintenant Loop 003, puis enchaîne les loops nécessaires (CrossPoint integration; MCP/auth/TLS sécurité; release candidate build/test) avec critères d'acceptation, rapports Loop0, commits, CI et documentation. Conserver fonctions CrossPoint écran/boutons/EPUB/Wi-Fi, respecter licence GPLv3 du firmware combiné, sources Pocket Brain selon licence documentée. Priorité produit : moteur de mémoire sémantique ESP32 exposé MCP local aux coding agents, jetons individuels permissions et appairage; tunnel OpenAI natif et base sémantique en étapes ultérieures, ne pas bloquer premier firmware si non prêts. Examiner en particulier vrai mapping carte X4 Pro, flash 16MB, partitions/PSRAM, compatibilité bootloader, TLS local (NE PAS exposer de jetons en clair), récupération et sécurité des secrets. […] HARD STOP avant toute écriture physique sur X4 Pro […] »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Local-first: search runs on the device, no note leaves it unless an authorised agent asks
- No token in clear on the network: the firmware does not listen until TLS exists
- CrossPoint features keep working

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Integration form:** Pinned CrossPoint commit + patch series + overlay inside this repository's firmware/ folder, GPLv3; no GitHub fork repository — Keeps one repository and one deploy key, makes every change to CrossPoint reviewable as a small patch, and keeps rebasing on upstream simple
- **Install method for the first upload:** App-only image at 0x10000, vendor bootloader and partition table kept, as CrossPoint documents for the X4 Pro — The owner's otadata selects app0; no bootloader or partition change is needed
- **Memory engine V1:** Bounded BM25 lexical search on the device; embeddings later through a remote API — Works offline with no model on the device; the owner allowed semantic search to come later without blocking the first firmware

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: second backup read and SHA-256 comparison; restore procedure confirmation
- Owner: confirm D-002 (MIT), D-009 (GPLv3 fork binary), D-011 to D-014
- Protect CrossPoint's unauthenticated web routes while the MCP server runs
- TLS with pinned certificate, failed-auth rate limit, token persistence in NVS
- Tunnel: fixtures vs openapi.json in CI; official tunnel-client trial; native client needs owner tunnel and key
- Dependabot PRs #1 and #2 open

## Scope
- firmware/: GPLv3-licensed integration folder: pinned CrossPoint commit (crosspoint.lock), fetch script that verifies the commit, patch series, overlay sources, build script that links pb_core and pb_mcp and runs pio run -e x4pro
- Patches kept minimal: a Pocket Brain row in CrossPoint's network mode list, its dispatch, i18n strings (English and French); all CrossPoint screens, buttons, EPUB and Wi-Fi features untouched
- PocketBrainActivity overlay: joins Wi-Fi with CrossPoint's WifiSelectionActivity, shows device status, the pairing code and QR payload, pending requests (approve/deny), the token list and revoke; MCP listener compiled out until TLS (Loop 004)
- Notes on the microSD through a NoteStore interface: host folder implementation and a CrossPoint HalStorage implementation, path guard from Loop 001 on every path
- pb_memory: bounded BM25 lexical index over PARA notes (title, tags, body), incremental update on capture, limits on notes, terms and memory; MCP tools pb_memory_search, pb_read_note, pb_list_notes (read) and pb_capture_note (write) re-based on NoteStore
- docs/x4pro-flash-map.md: stock partition table, bootloader IDF version, active OTA slot and image integrity checks read offline from the owner's backup file (no identifiers), CrossPoint app-only install at 0x10000, pins and peripherals from the FreeInk SDK, PSRAM mode, app size limits
- CI firmware job builds the CrossPoint integration with caching; size gate: app image must fit both the CrossPoint 6.25 MB slot and the stock 7.875 MB slot
- Loop tracker for Loops 003 to 005 (what is done, what is next) and Brain journaling

## Out of scope
- Any write, erase, eFuse, bootloader or partition change on the physical X4 Pro, and opening its serial port
- TLS, token persistence in NVS and rate limiting (Loop 004)
- Release candidate packaging and the pre-flash checklist (Loop 005)
- Embeddings, vector search and the native OpenAI tunnel client (later loops)
- Creating a fork repository on GitHub or contributing upstream

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Measure the unmodified CrossPoint x4pro build Read CrossPoint's activity, Wi-Fi, storage HAL and QR helpers
- **Validate:** Build the integration twice from a clean work directory Run pbsim with the memory tools through curl
- **Document:** Flash map, integration plan, licenses, tracker, devlog

## Acceptance criteria
- [ ] Experience: A coding agent asks 'what do I know about X' and gets ranked note paths with short excerpts in one tool call
- [ ] Experience: On the device, the owner reaches Pocket Brain from File Transfer in two presses and sees the pairing code large enough to read
- [ ] firmware/build.sh fetches CrossPoint at the pinned commit, refuses any other commit, applies the patches cleanly and builds x4pro locally and in CI
- [ ] The integrated firmware links pb_core, pb_mcp and pb_memory; RAM and flash usage are recorded; the app image is smaller than 0x640000 bytes (CI fails otherwise)
- [ ] An unmodified CrossPoint x4pro baseline build is measured so the cost of Pocket Brain is known
- [ ] Patches touch only the network mode list, its dispatch and i18n; a test script checks that the patch series lists no other CrossPoint file
- [ ] make test passes with new pb_memory tests: tokenizer, BM25 ranking, limits, incremental capture, path guard on every note path, read/list of PARA folders
- [ ] make e2e passes with search, read and list over the simulated card, including a read token searching and a write token capturing a note that search then finds
- [ ] docs/x4pro-flash-map.md states every fact as established (with its source: backup file analysis, FreeInk SDK doc, CrossPoint README) or hypothesis, and publishes no device identifier or private checksum
- [ ] firmware/LICENSE is GPLv3; README, third-party-licenses and crosspoint-integration explain which parts are MIT and why the binary is GPLv3
- [ ] make format-check lint scan pass; Loop 001 and 002 tests still pass
- [ ] No device action of any kind happened
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/003-mission.md` and the report as `loops/003-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-003.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- CrossPoint build time and size in CI (tens of minutes without cache)
- Patches can break when CrossPoint moves: pinned commit, rebase is a deliberate step
- The owner's unit may carry a newer panel variant (BOE) whose grayscale tuning is still pending in the SDK
- The stock bootloader is built with ESP-IDF 6.1 while CrossPoint uses 5.5: compatibility is established by CrossPoint's documented install, not tested by this project

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/003-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-003"
}
```
