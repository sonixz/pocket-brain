# Loop 014 — RC6 web portal on the reader: specification, API contract and a host-tested core (no device) · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/014-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-014` · Repository: existing — inspect before changing · Size: large

## Objective
Frame the RC6 web portal that the reader itself serves on the local Wi-Fi. Deliver a specification of the interface and the API, the security architecture, the flash, RAM, TLS and card limits read from the code and the SDK, and the Markdown and Pocket Habit data contract. Build only what can be proven on a computer: a portable library (lib/pb_portal) with the login code, the session, the request guard, note revisions and the import check, driven by simulated HTTP requests and by real HTTPS requests against the simulator. Nothing is installed, the firmware build is not changed and the device is not touched.

## Context
- Owner decision of 2026-12-17 (Second Brain note « RC6 : portail Web local et import/export »): a light local web portal served by the X4 Pro's ESP32, started on demand from the network menu, reachable from a browser on the same Wi-Fi; reading AND writing Markdown notes, Pocket Habit, charts in the browser, import, export and backup; no cloud; automatic stop after inactivity (about 15 minutes, to evaluate); login by a temporary code; strict import validation; coordinated writes between MCP, web and device; web files from the card if possible because the app slot is 87.6 % full.
- Owner decision of 2026-12-17 (Second Brain note « décision d'architecture RC6 : monorepo et Desktop Hub »): one repository; the Desktop Hub is a separate component. Agent A (session f742e9aa) builds it as Loop 013 in hub/, with decisions D-034 and D-035.
- RC5 (0.6.0) is on the reader since 2026-12-17 and works well according to the owner. firmware.bin is 5 738 624 bytes for a gate of 6 553 600.
- The device server today (firmware/overlay PocketBrainService.cpp): esp_https_server on port 8765, one TLS session at a time, mbedTLS in internal RAM only (88 KB free and a largest block of 47 KB measured under RC2.1), every browser Origin refused on /mcp and /pair, no idle stop.
- D-032: an agent can only add notes; only the device's own screens hold a NoteReplacer.
- This branch starts from loop-012a (pull request #8, still open).

## Request (user’s words)
> Tu es l'Agent B du projet Pocket Brain RC6, distinct de l'Agent A f742e9aa qui développe le Desktop Hub dans son propre worktree. Le propriétaire autorise le démarrage du chantier portail Web embarqué ESP32. Première mission uniquement : analyser le code actuel et construire une spécification d'interface/API, architecture sécurité, contraintes flash/RAM/TLS/SD, contrat de données Markdown/Pocket Habit et tests host simulés; implémenter seulement des composants isolés sans interaction avec l'appareil, si sûrs et compatibles avec le plan Loop0. Coordination obligatoire avec l'Agent A via contrat d'API et fichiers distincts; ne pas modifier hub/ ni ses branches. Garder une branche/worktree séparés, proposer PR uniquement après tests et rapport, pas de merge ni publication. AUCUN flash, effacement, eFuse, déverrouillage, opération privilégiée, changement matériel ou système. Ne pas divulguer secrets, dumps ni données personnelles. RC5 est physiquement installée et fonctionne selon le propriétaire. Second Brain et Loop0 pour consulter décisions et documenter les preuves; ne pas démarrer d'autres agents. AUTO local WSL, Remote Control, Brain, Document, Loop0 obligatoires. Signaler les vrais blocages et demander décision si nécessaire.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Reachable only when you allow it: the portal exists only while the owner has started it on the reader, and a session needs the code shown on its screen.
- Your own AI only: an agent's MCP token gives no access to the portal, and the portal gives no access to MCP.
- No cloud: the page loads nothing from another host.
- Not a flashing tool: the portal API has no route that touches firmware, and never will.

## Decisions
### Confirmed by the user — requirements
- **Device safety:** No action on the device in this loop: no flash, erase, eFuse, unlock, reset, serial port or privileged operation. — Owner's words of 2026-12-17, in the request below.
- **Separation from the Desktop Hub:** Own branch and worktree; hub/ and Agent A's branch are never modified; coordination through an API contract and distinct files; no merge and no publication; a pull request only after tests and report. — Owner's words of 2026-12-17.
- **What the portal is:** Local, on demand, temporary-code login, read and write of Markdown notes, Pocket Habit, import and export, automatic stop after inactivity, no cloud. — Owner decision of 2026-12-17 recorded in the Second Brain.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Transport:** HTTPS only, with the identity the device already has, on the server it already runs; plain HTTP is refused. — The owner asked that no token travel in clear (D-018). A browser cannot pin a self-signed certificate: the trust model is an owner decision, documented with its options.
- **One API for two clients:** The embedded page and the Desktop Hub use the same /portal/api/v1, JSON over POST, with note paths in the body and never in the URL. — One contract to test; the device logs method, path and status, so a note path in a URL would reach the log.
- **A third door for writes:** A portal session may replace a note, only with the revision it read; an agent token never opens the portal, and a portal session never opens /mcp. — The owner asked for reading and writing; D-032's guarantee for agents is kept.
- **Thin device, smart browser:** Archives, CSV files and charts are made in the browser from list and read calls; the device validates one note at a time. — Flash and internal RAM are the scarce resources.
- **Where the page lives:** One gzip file inside the firmware, under a size budget, served from flash; the card is the fallback. — Versioned with the API, checked by the reproducible build, no install step. The owner leaned to the card: his call.

### Assumed — revisit if the environment says otherwise
- **Loop number and decision ids:** This loop is 014 and its decisions start at D-040; 013, D-034 and D-035 belong to the Hub loop that runs in parallel. — Two agents work at the same time; fixed ranges avoid a collision.
- **Login code:** Same form as the pairing code: 8 base32 characters, 2 minutes, 5 tries, single use. — Already built, tested and shown as a QR code.

## Scope
- docs/web-portal.md: what the portal is, its screens, architecture, constraints (flash, RAM, TLS, card, power) with their sources, phasing and the decisions that wait for the owner.
- docs/web-portal-api.md: the API contract v1 (routes, requests, responses, errors, limits, versioning) and the rules for the Desktop Hub as a client.
- docs/web-portal-security.md: threat model, login code, session, CSRF, Host and Origin checks, isolation from MCP, the browser trust options for a self-signed certificate.
- docs/web-portal-data.md: the Markdown and Pocket Habit data contract for reading, writing, import and export, with RC4 and RC5 compatibility.
- lib/pb_portal (MIT, C++17, no Arduino dependency): login code and session, idle stop, request guard and security headers, note revision, import check, and a PortalService with the session routes, notes list, read and write, and the import check.
- test/host/test_portal.cpp driven by simulated HTTP requests on a card held in memory, and test/fixtures/portal-api: contract exchanges replayed by the test, without any token, usable by the Hub's tests.
- tools/pbsim: a portal option so real HTTPS requests can be made on 127.0.0.1; an end-to-end script with curl; a headless-browser probe of the cookie, Origin and header-size behaviour.
- Makefile wiring so make test, lint, tidy and format cover the new code.
- Shared documents, by additions only: ARCHITECTURE (portal section and diagram), DECISIONS (D-040 and following), STATUS, BACKLOG, loops/TRACKER, devlog.

## Out of scope
- Any action on the device: flash, erase, eFuse, unlock, reset, bootloader, serial port, USB.
- firmware/ (overlay, patches, build.sh): unchanged. lib/pb_portal is not copied into the firmware build in this loop.
- hub/ and Agent A's branch and files.
- The product web page itself (mockup, charts, editor) and the portal's screen on the reader: later missions.
- Habit summary, search, delete and move routes: specified, not built.
- Merge, release, GitHub settings, site publication.
- Starting other agents.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the SDK's own configuration in the local PlatformIO package (ESP-IDF 5.5.5 sdkconfig and esp_https_server.h) instead of quoting limits from memory. Read Agent A's mission in its worktree, read-only, to align file ownership and identifiers.
- **Validate:** Run the full host targets with BUILD on a Linux folder. Start the simulator with the portal option and use it with curl exactly as the contract says; keep the transcript. Drive a headless browser against the simulator; record what it sends.
- **Document:** Propose to the Second Brain: the directive, each proposed decision, the journal and the card update.

## Acceptance criteria
- [ ] Experience: A reader of docs/web-portal.md knows within one screen what the portal does, what it never does and which decisions wait for the owner.
- [ ] Experience: The owner gets at most five questions at the end, each with a recommended answer and its reason.
- [ ] Experience: Agent A finds in one file how the Hub talks to the reader, with examples that a test replays.
- [ ] The four documents exist. Each claim is marked established (with its file, measure or SDK source), proposed, hypothesis or unknown. Their diagrams pass lint_diagrams.
- [ ] The API contract lists every route with its request, response, errors and limits, says which routes are built in this loop, and has a section for the Desktop Hub.
- [ ] make test passes with the new test_portal under ASan and UBSan; the existing test programs still pass.
- [ ] Tests prove the login rules: five wrong codes close the window, a code works once, a cookie session needs the CSRF header, idle and absolute expiry, logout, and a new login replaces the session.
- [ ] Tests prove isolation: an MCP bearer token is refused by the portal API, a portal session is refused by /mcp, a foreign Origin or Host is refused, and /mcp answers as before.
- [ ] Tests prove the write rules: the path guard on every path, create refuses an existing note, an update needs the current revision and gets 409 otherwise, the previous version is kept, a habit note that does not parse is refused, an oversized note or invalid UTF-8 is refused.
- [ ] The contract fixtures replay green and hold no token.
- [ ] make lint, make format-check, make tidy, make e2e and make scan pass.
- [ ] Real requests: the simulator with the portal option answers curl over HTTPS for login, list, read, write, conflict, logout and the refusals; the transcript is in the devlog.
- [ ] A real browser (headless) logs in against the simulator, and the size of its request headers is recorded against the SDK's 1024-byte default. If it cannot run here it is not_run and carried over.
- [ ] git diff against the starting commit shows no change under firmware/ and hub/.
- [ ] The Second Brain holds the owner's directive, the proposed decisions, the session journal and a project card update.
- [ ] Real use: real requests sent to the running service (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/014-mission.md` and the report as `loops/014-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-014.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- A browser cannot pin a self-signed certificate: the first visit shows a warning. No code removes that; the options and a recommendation go to the owner.
- One TLS session at a time on the reader while browsers open several connections: the design is written for it, but the behaviour on the device cannot be measured in this loop.
- Loop 013 edits the same shared documents in parallel: edits here are additions only, and the second pull request to merge rebases.
- The specification runs ahead of the owner's decisions: the built parts are those that do not depend on them or are cheap to change.
- Figures measured under RC2.1 (internal RAM) may differ under RC5; they are marked as such.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/014-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-014"
}
```
