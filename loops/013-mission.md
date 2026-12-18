# Loop 013 — Desktop Hub, first runnable base (simulated USB, no hardware action) · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/013-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-013` · Repository: existing — inspect before changing · Size: medium

## Objective
Give Pocket Brain a Desktop Hub that runs on Windows and Linux from the monorepo: a local web server bound to 127.0.0.1 only, a minimal page that shows a simulated USB device list and status, and a deterministic operations layer (plan, digest, typed confirmation, hash-chained journal) whose only executor is a dry run. No path in the code can reach real hardware.

## Context
- Scoping of 2026-12-17 (session f742e9aa): eight missions M1-M8; the owner asked for the Hub first.
- Brain decision 2026-12-17: one repository (monorepo); the Hub is part of Pocket Brain; phases: scoping, secure Device Manager, MCP chatbot.
- RC5 (0.6.0) is installed on the X4 Pro since 2026-12-17 12:12 and works well according to the owner (commit 1577052, PR #8 open). This loop branches from loop-012a so it carries that state.
- Existing tools: tools/flashimg/flashimg.py (Python), tools/windows-usb-inventory.ps1 (read-only PnP listing, VID 303A).
- Windows Python 3.13 and WSL Python 3.12 are available on the owner's workstation.

## Request (user’s words)
> Feu vert explicite du propriétaire pour démarrer les travaux RC6 et Pocket Hub dans le monorepo sonixz/pocket-brain. RC5 est désormais installée et fonctionne bien selon le propriétaire; ne plus la décrire comme non installée. Priorité: première loop de développement du Desktop Hub, limitée à une base exécutable Windows/Linux avec serveur local lié à 127.0.0.1, UI minimale de détection et statut USB simulé, architecture et tests, sans flash réel, sans effacement, sans lecture/écriture eFuse, sans élévation de privilèges, sans restauration ni manipulation du périphérique. Préparer la couche d'opérations déterministes avec confirmations explicites mais NE PAS implémenter de déclenchement matériel effectif à ce stade. Utiliser les huit missions du cadrage comme référence, confirmer leur ordre et n'exécuter que cette première loop autorisée. Conserver portail ESP32 et chatbot MCP comme missions ultérieures, aucune clé API dans le frontend. Examiner et noter les anomalies RC5 encore ouvertes, notamment réinitialisation quotidienne, sans toucher à l'appareil. Documenter mission, tests et preuves selon Loop0 et proposer la consignation dans Second Brain. Ne pas fusionner ni publier sans nouvelle autorisation. Respecter AUTO local, Remote Control, Brain, Document et Loop0. Si une décision technique bloquante surgit, s'arrêter et la rapporter.

## Decisions
### Confirmed by the user — requirements
- **Hardware:** No executor that touches hardware exists in this loop; the only executor is the dry run. — Owner's words of 2026-12-17.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Mission order:** L013 Hub base (M6 + operations groundwork of M7 + Hub part of M1); then M7 against a fake esptool, M2, M3, M4, M5 build-only, M8 assistant last; RC5 anomaly fixes as a separate firmware loop when the owner picks it. — Owner set the Hub first on 2026-12-17.
- **Hub stack:** Python standard library server and vanilla HTML/JS page, no runtime dependency. — esptool and flashimg are Python; no dependency to audit; runs as is on Windows and Linux.

## Scope
- hub/: Python package pocket_hub, standard library only at run time, Python 3.10+.
- Local server: ThreadingHTTPServer on 127.0.0.1 only (no option to listen elsewhere), random token per launch, HttpOnly SameSite=Strict cookie, Host and Origin checks, strict CSP, no request to another host.
- Simulated device source with named scenarios (no device, X4 Pro running, download mode, two devices, port busy); no real USB enumeration in this loop.
- Operations layer: plan builder for backup, restore and app flash; canonical JSON and SHA-256 plan id; confirmation phrase derived from the plan; expiry; preconditions (fresh backup before any write, image digest, same device); erase and eFuse operations are not representable; hash-chained in-memory journal; dry-run executor only.
- Minimal UI: status, scenario picker, device list, plan a dry-run operation, type the phrase, see the refusal of any hardware execution and the journal.
- Make targets hub-test, hub-lint, hub-format, hub-format-check; CI job on Linux and Windows.
- Documents: ARCHITECTURE (Hub section and diagram), DECISIONS (D-034 mission order, D-035 Hub stack), INFRASTRUCTURE, README, STATUS, BACKLOG (with the open RC5 anomalies), devlog.

## Out of scope
- Any action on the device: flash, erase, eFuse read or write, restore, reset, serial port opening, real USB enumeration.
- Privilege elevation, drivers, usbipd.
- ESP32 web portal (RC6) and the MCP chatbot; no API key anywhere in the frontend.
- Fixing the RC5 anomalies (recorded only).
- Merge, push to main, release or site publication without a new go.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Validate:** Launch the Hub on WSL and on native Windows; drive the page in a headless browser and keep screenshots. curl transcripts of the 401, Host and Origin refusals.

## Acceptance criteria
- [ ] Experience: One command and one link: the terminal prints a single 127.0.0.1 address with the token; opening it shows the device status without any other step.
- [ ] Experience: The page says plainly that hardware actions are disabled in this version.
- [ ] Experience: The confirmation phrase is short enough to type and names the action and the target.
- [ ] python -m pocket_hub serve starts on Linux (WSL) and on native Windows and listens on 127.0.0.1 only.
- [ ] Without the launch token every /api request gets 401; a wrong Host header gets 421/400; a cross-origin POST is refused.
- [ ] The page loads with no request to another host and shows the simulated devices of each scenario.
- [ ] Two plans built from the same inputs have the same id and phrase; any change of input changes both.
- [ ] Execution is refused without the exact phrase, after expiry, without a fresh backup step for write operations, and always refused by the dry-run executor with a clear message; each refusal is a journal entry whose chain verifies.
- [ ] A static test fails if the package imports subprocess, serial, esptool, ctypes or socket-level binding to another address.
- [ ] make hub-test, hub-lint (ruff, mypy --strict) and hub-format-check pass; make test, make scan still pass.
- [ ] Open RC5 anomalies listed in BACKLOG.md with their source; nothing on the device touched.
- [ ] Real use: the application launched and its main flows used through its window (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/013-mission.md` and the report as `loops/013-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-013.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Windows and Linux path and socket differences: covered by running the tests natively on both.
- DNS rebinding or a local web page calling the Hub: Host and Origin checks plus a per-launch token.
- Scope creep toward real hardware: static import test and dry-run-only executor.
- Branch stacks on PR #8 (loop-012a), still open.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/013-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-013"
}
```
