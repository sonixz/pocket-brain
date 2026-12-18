# Loop 024 — Pocket Hub hardware integration: « My device », a real identify and a real backup from the page, on the owner's click · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/024-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-024` · Repository: existing — inspect before changing · Size: large

## Objective
The owner can identify and back up the real X4 Pro from Pocket Hub's page, without a terminal: choose the port, then each real action runs only after their click, its checks, its plan and its typed phrase. The page tells Simulation from Real without ambiguity. Restore and the RC6 flash get their interfaces and architecture for Loop 025, without being built.

## Context
- Pocket Hub 0.8.1 (Loop 023a, draft PR #21): the page never touches a device; the terminal command `hardware` runs identify, backup and flash, one phase per typed phrase, through esptool_exec.py (D-063 to D-065). Identify ran once on the owner's reader on COM7 (2026-12-17).
- The page lists real ports read-only from the Windows registry (usb.py, D-039); its backups, installs and rollbacks are simulated (backup_flow.py, D-067, D-068, D-069 proposed).
- Safety tests in tests/test_safety.py hold the rules: only esptool_exec.py starts a program, only fixed esptool commands, no erase or eFuse, the page's flows never get the real runner.

## Request (user’s words)
> FEU VERT utilisateur pour développement logiciel Loop 024 — Pocket Hub Hardware Integration, SANS opération physique. Réutilise cette session AUTO WSL, remote/brain/document/loop0 requis. Audit de l'architecture et des commandes hardware existantes; implémente UX 'Mon appareil' : sélection explicite COM7/autres ports, identification réelle déclenchée uniquement par clic utilisateur (mais NE PAS l'exécuter toi-même), parcours sauvegarde physique complet avec double lecture, SHA256, stockage sécurisé, confirmations, journal et états d'erreur, tests avec mocks/simulateurs. Distingue sans ambiguïté Simulation vs Réel. Prépare architecture et interfaces pour restauration réelle et flash RC6 en Loop 025, sans effectuer de sauvegarde réelle, restauration, flash, erase, eFuse, unlock, changement système privilégié. Aucun secret/dump publié. Pas de merge ni release. Vérifie tests Windows et WSL, rapport Loop0, documente Second Brain en propositions, PR draft, signale bloqueurs et décisions; ne lance pas de session doublon. Important: l'utilisateur veut une interface sans terminal.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Nothing reaches a reader without the owner's click, the checks, a plan and its typed phrase, every time.
- The page never lets a simulated action pass for a real one, or the reverse.
- A real backup is never overwritten or published; the page gets records, never bytes or paths.

(loop0 warned that « publishing a dump » is out of scope while the promise forbids publishing a backup. Both say the same thing: no dump is ever published; keeping it out of scope does not break the promise.)

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **D-070 real actions from the page:** The page may run a real identify and a real backup on the port the owner chose, each after checks, a plan and a typed phrase; restore and flash stay out until Loop 025. — The owner wants no terminal; the same executor and the same plan rules as the terminal command keep one path to the reader.
- **Identify before backup:** A real backup needs a successful real identify of the same port in the last 15 minutes.
- **Real actions on by default:** On Windows with the USB list on, unless `serve --no-hardware`.
- **D-069:** Unchanged: the Hub's rollback stays a rehearsal until the owner decides; Loop 025 prepares a real restore only as an interface.

## Scope
- Audit of the hardware path (hardware.py, esptool_exec.py, usb.py, operations.py, backup_flow.py, server.py) and of the safety tests.
- A module for the owner's real reader: an explicit port choice from the read-only list; prechecks, plan and phrase; a real identify; a real backup (two reads, the same SHA-256, dump checks, read-only files, private folder); one job at a time; its own journal kept in the data folder; every error state.
- API under /api/mydevice; status says whether real actions are offered; `serve --no-hardware` keeps the page simulation-only.
- Page: « My device » in Device, a port choice with no default, a RÉEL/REAL mark and a strip that says so while a real job runs; English and French.
- Tests with a fake USB list and the simulated esptool as runner: Python, the browser, Node; WSL and Windows.
- Loop 025 interfaces: restore and flash_app named but refused (not built), and docs/hub-hardware.md with the architecture and the open questions.
- Docs, D-070 (proposed), devlog, report, draft PR stacked on #21, Second Brain.

## Out of scope
- Running any real action: identify, backup, restore, flash, erase, eFuse, unlock (the owner clicks; this session never does).
- Building restore or flash in the page.
- A launcher that opens the page without a terminal (named as a decision).
- Merging, a release or a tag; publishing a dump.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] Experience: From the Device page: choose COM7, click Identify, type the phrase, see the flash id: no terminal.
- [ ] Experience: The real panel and the strip say REAL in words, not only in colour.
- [ ] Experience: A real backup's result shows its name, size, SHA-256 and checks, and where it is kept in plain words.
- [ ] No port is preselected; a real action needs a chosen port listed as possibly an X4 Pro, passing checks, a plan and its exact phrase.
- [ ] A real backup reads the flash twice, keeps one file only when both SHA-256 match and the dump checks pass, makes it read-only in a private folder, and never overwrites; an unfinished read keeps no file.
- [ ] Each error (no esptool, port gone, flash-id failure, wrong flash, read failure, reads differ, failing checks, wrong phrase, expired plan, a job running) has a test and a sentence in both languages.
- [ ] Restore and flash are refused from the page with a clear « Loop 025 » answer.
- [ ] The page shows SIMULATION and REAL apart; while a real job runs the strip says REAL.
- [ ] With `--no-hardware`, or off Windows, the page offers no real action.
- [ ] Safety tests updated deliberately; ruff, mypy, make scan clean; Hub suites green on WSL and Windows; Node 20 and 24; CI green.
- [ ] Real use: the application launched and its main flows used through its window (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/024-mission.md` and the report as `loops/024-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-024.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- A real backup takes minutes and holds the port: the page must show progress and refuse a second job.
- Windows may hold COM7 for another program: flash-id then fails and must say so.
- Nothing in this loop is run on the reader: the real path is shown by fakes only until the owner clicks.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/024-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-024"
}
```
