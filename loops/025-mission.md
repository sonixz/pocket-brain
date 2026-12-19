# Loop 025 — Pocket Hub: real restore and RC6 install behind guardrails, and « MCP / My device » over Wi-Fi · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/025-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-025` · Repository: existing — inspect before changing · Size: large

> **Note on loop0's warnings.** loop0 flagged that « Pairing with or querying the owner's real reader by this session » is out of scope while the promise mentions the reader. There is no conflict. The promise forbids writing to the reader and exposing the token. Leaving real pairing to the owner's own click is how the promise is kept. The real MCP path is built and tested against a local HTTPS server; it is never run against the reader by this session.

## Objective
Give Pocket Hub, on its page and without a terminal, the code paths for a real RC6 install and a real restore on the owner's X4 Pro, locked behind guardrails and never run in this loop. Add a « MCP / My device » panel that reaches the reader over the home Wi-Fi only: address, pinned TLS, pairing confirmed on the reader with read-only rights, the token kept protected on this computer and never shown, connection and auth status, the tool list and read-only queries with their answers. Real and simulated stay apart without ambiguity. Define, in documents only, where the Pocket Habit AI Builder will plug in. Write the contracts the reader stream (agent B) and the UX stream must keep.

## Context
- Loop 024 (draft PR #22) built « My device »: port chosen by the owner, real identify and backup through the terminal's EsptoolExecutor, on a phrase; restore and flash_app refused not_built; Hub 0.9.0. Nothing ran on the reader.
- The reader's MCP server exists in code since Loop 002/004 (lib/pb_mcp): HTTPS on port 8765 with a self-signed certificate pinned by SPKI SHA-256, pairing with an 8-character code shown on the reader and approved there, Bearer tokens with scopes read, write and habits, /.well-known/pocket-brain, mDNS pocketbrain.local. Tested on the simulator pbsim; whether RC5 on the reader serves it was never measured by the Hub, and RC6 never ran on a reader.
- Read-scope tools: pb_memory_search, pb_read_note, pb_list_notes, pb_list_places. Write: pb_capture_note. Habits: pb_habit_summary, pb_habit_checkins, pb_habit_log, pb_habit_setup.
- test_safety forbids ctypes, socket-level network outside releases.py, and any program but esptool; each relaxation is a decision.
- Earlier directive still in force: Build Your Own Pocket Habit is brainstorm only; « Ne pas présumer D-069 ni autres décisions confirmées ».

## Request (user’s words)
> « Mandat approuvé: terminer Loop 024 en priorité sans interrompre CI/rapport, puis préparer Loop 025 intégration Pocket Hub: interface réelle USB COM, backup vérifié, restauration et installation RC6 avec garde-fous. En parallèle, définir points d'intégration futurs pour sections Pocket Habit AI Builder (clé API locale protégée, objectifs, presets, prévisualisation, synchronisation de profils). Ne pas flasher, restaurer, écrire sur X4 Pro, fusionner ni publier. Coordonner contrats avec agents B/UX; branche isolée, tests, Loop0 et documentation. » — « prévoir section « MCP / Mon appareil » permettant découverte/configuration IP locale du X4 Pro, statut connexion, authentification jeton, inventaire des outils MCP, interrogation des données en lecture seule et affichage des réponses. Ne pas présumer que serveur MCP RC6 est déjà implémenté: intégrer mock + contrat réel avec agent B, distinguer clairement simulé/réel. Réseau LAN Wi-Fi privilégié, pas USB MCP. » — « clé API MCP propre au X4 Pro, DISTINCTE de la clé OpenAI pour AI Builder. UI de configuration adresse LAN, secret stocké localement de façon sécurisée, tester connexion, état auth, liste outils, requêtes lecture. Jamais afficher/loguer le jeton ni l'envoyer au fournisseur IA. Prévoir révocation/rotation et droits read-only en premier. Aucun accès physique non autorisé. »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- No write to the reader happens in this loop: every write path runs against the simulated esptool only.
- The reader's token stays on this computer, protected, and is never sent to any AI provider or shown.

## Decisions
### Confirmed by the user — requirements
- **Pocket Habit AI Builder:** Integration points in a document only; no code. — The owner's earlier directive: brainstorm only.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **D-072 real writes from My device:** flash_app and restore built behind a per-launch lock opened in the page, plus the guardrails listed in scope; never run in this loop. — The owner asked for restore and RC6 install with guardrails and no terminal; a lock that closes at every launch keeps a forgotten open Hub from writing.
- **D-073 same reader without keeping its MAC:** HMAC-SHA-256 of the chip's MAC with a random key kept in the Hub's data folder; only the HMAC goes in a backup record; restore requires equality. — Restoring another reader's backup would overwrite this one's identity and tokens; the MAC itself is a hardware identifier the repository must not hold.
- **D-074 MCP over Wi-Fi from the Hub:** A client in one module, LAN-only, pinned TLS, pairing with read scope first, read-scope tools only.
- **D-075 secrets on this computer:** DPAPI through ctypes in one module on Windows; a 0600 file elsewhere, said to be unencrypted; separate entries per secret. — The standard library has no secret store; DPAPI ties the secret to the Windows user without a dependency.

### Deferred — do not build now
- **D-069 rollback:** Not treated as confirmed; the restore path is built but locked and never run.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: D-070, D-071, D-069, D-051 to D-056, D-067, D-068.
- Owner: the first real identify and backup from My device.
- Watch the flaky browser test test_an_unplugged_reader_is_explained_and_leaves_no_file.

## Scope
- My device: flash_app (install a verified RC6 at 0x10000, then verify) and restore (write a kept backup at 0x0, then verify) built in the executor and the panel, tested with SimulatedEsptool and fake runners only.
- Guardrails for both writes: a per-launch « real writes » lock the owner opens in the page with a typed sentence (closed again at every launch); identify of the same port within 15 minutes; a real backup from this Hub, under 24 h, passing check_backup, read-only, of the same flash chip; for restore, the backup must come from this same reader (a keyed hash of the chip's MAC, never the MAC); the release verified on this computer; a plan, a « REAL WRITE » warning and a phrase; one job at a time.
- « MCP / My device » panel: Simulated reader (a mock that keeps the real contract) or Real reader at a LAN address; paste the pairing text from the reader or type address, port and pin; look up pocketbrain.local; pinned TLS; pairing with scopes [read]; status (address, pin, reachable, auth, server version, idle-stop rule); the tool list with each tool's scope; read-only calls with a form from the tool's schema; the answer shown as text; forget the token and pair again (rotation), with the owner told to revoke the old one on the reader.
- Secret store: the reader's MCP token, protected with Windows DPAPI for the current user (ctypes, crypt32 only, one module), or a 0600 file elsewhere that says it is not encrypted; one name per secret, the reader's token and a future OpenAI key never in the same entry; never in an answer, a log, the journal or the page.
- Network: only to private LAN addresses (RFC 1918, link-local) or a .local name, on HTTPS with the pin; no USB MCP; no other host.
- Documents: docs/hub-mcp.md (architecture, contract, limits), docs/hub-hardware.md updated for writes, docs/contracts/hub-reader.md (what the Hub expects of agent B), docs/contracts/hub-ux.md (panel structure and strings for the UX stream), docs/pocket-habit-ai-builder-integration.md (integration points only), decisions, README, STATUS, ARCHITECTURE, TRACKER, devlog, report.

## Out of scope
- Any flash, restore, erase, eFuse, unlock, reset, bootloader entry or port opening by this session.
- Pairing with or querying the owner's real reader by this session.
- Write or habits MCP tools from the Hub.
- USB MCP.
- An OpenAI client or any AI Builder code.
- Merging, releasing, publishing.
- Changing agent B's or the UX stream's worktrees.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the reader's MCP contract in lib/pb_mcp and docs/security-tls-secrets.md; list what the Hub needs that agent B has not built (a way for a client to revoke its own token, the scopes of each tool in tools/list).
- **Validate:** Run the page in Chromium against the mock and a local test HTTPS server; screenshots; a test that searches every answer, log and page for the token.
- **Document:** Contracts for agent B and the UX stream, ready to hand over through the owner.

## Acceptance criteria
- [ ] Experience: From Device › My device, the owner sees in one screen whether writes are locked, and why a button is disabled.
- [ ] Experience: Pairing takes: paste the text from the reader, click Pair, approve on the reader; the token is never shown and never asked for again.
- [ ] Experience: A read query takes: choose a tool, fill one field, Ask; the answer is readable text, with Simulated or Real above it.
- [ ] Experience: Nothing needs a terminal once the Hub is running.
- [ ] With the lock closed, a flash_app or restore plan is refused with words that say how to open it; opening it needs the typed sentence; it closes again when the Hub restarts.
- [ ] An install runs write-flash 0x10000 then verify-flash only after every guardrail passes, against the simulated esptool; each guardrail has a test that fails it.
- [ ] A restore is refused for a backup of another reader, an old or unchecked backup, a backup without a reader reference, or two reads that differed; it runs write-flash 0x0 then verify-flash against the simulated esptool.
- [ ] The MCP panel works end to end against the mock: pair (pending, approved, denied, expired), status, tool list, a read call; the real path is tested against a local HTTPS server with a test certificate made at test time, pin checked, wrong pin refused.
- [ ] A token never appears in any API answer, log line, journal entry, page or screenshot; a test searches for it.
- [ ] Only read-scope tools can be called from the Hub; a write or habits tool is refused before any request.
- [ ] An address outside private LAN ranges or .local is refused before any connection.
- [ ] The panel and every answer say Simulated or Real; the strip says REAL while a real job or real MCP call runs.
- [ ] Tests pass on WSL and native Windows, Node on 20 and 24; ruff, mypy, make scan clean; CI green on the draft PR; loop0 report valid.
- [ ] Real use: every form and main flow done in a real browser, as a user would (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/025-mission.md` and the report as `loops/025-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-025.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- The write paths are the first in the page able to brick the reader if a guardrail is wrong: every guardrail needs a failing test.
- Relaxing test_safety for ctypes and LAN sockets widens what the Hub can do; each relaxation is limited to one module and tested.
- The real MCP path is tested only against a local test server, not the reader; RC5's server on the reader was never queried by the Hub.
- Windows mDNS resolution of pocketbrain.local depends on the system.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/025-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-025"
}
```
