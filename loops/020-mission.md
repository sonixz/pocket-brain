# Loop 020 — Pocket Hub's page takes a backup, end to end, in simulation · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 (loop0's clock; local date 2026-12-17) · saved as `loops/020-mission.md`
> Project: `pocket-brain` · Loop: `loop-020` · Repository: existing — inspect before changing · Size: medium
>
> The go: the owner's directive of 2026-12-17 (below), which also replaces the pending real backup on COM7. loop0's warnings: the experience criteria are below (loop0 did not keep them); leaving the real reader and other agents out of scope is what keeps the promise.

## Objective
From the Hub's local page, a backup workflow with state, prechecks, explicit confirmation, journal, error handling and protected output files, wired UI→backend through the real plan/executor path with a simulated reader and a simulated esptool.

## Context
- Loop 019 (PR #15) built esptool_exec.py and the terminal command; identify ran once on the owner's reader on 2026-12-17.
- The owner's new directive replaces the pending real backup on COM7: no COM port, no real read before a separate go.

## Request (user’s words)
> « UN SEUL chantier actif, Pocket Hub matériel. Priorité immédiate : permettre depuis l'interface Web locale du Hub de lancer un workflow de SAUVEGARDE firmware, avec état, précontrôles, confirmation explicite, journal, gestion des erreurs et fichiers de sortie protégés. Développe d'abord le branchement UI→backend en mode simulation/mocks, tests Windows/WSL et documentation, sans ouvrir COM ni effectuer de lecture matérielle réelle avant autorisation séparée. Prévoir plus tard sélection et installation des RC GitHub Releases, mais ne pas disperser l'effort. »

## The promise — mandatory
- Nothing from the page reaches a real reader in this loop
- A backup starts only after its exact phrase
- Kept files are read-only, apart from real ones, never overwritten, never served
- Every refusal and failure is journaled and explained in the page

## Decisions
### Confirmed by the user — requirements
- **Real reader from the page:** Not in this loop; needs a separate go

### Proposed — recommendations, not confirmed
- **Simulation in product code:** SimulatedEsptool runner in backup_flow.py, real plan/executor path (D-067)
- **Where simulated files go:** <data>/simulated/backups, never <data>/backups

## Carried over — not finished
- Server's found words English in the French page (Loop 018)
- Linux read-only USB list (Loop 017)
- Backup and flash phases on the real reader (Loop 019), each on the owner's go

## Scope
- backup_flow.py: SimulatedEsptool (no program, no port; five outcomes), prechecks, plan, one job at a time in a thread with stages, records
- Server routes: POST /api/backup/prepare, POST /api/backup/start, GET /api/backup/jobs/<id>, GET /api/backups
- Executor: progress callback, read-only kept files, no file after an unfinished read, no path in messages
- Page: Take a backup panel (checks, plan, phrase, progress, result, every error) and the list of backups, English and French
- Tests: flow, HTTP, Node logic, Chromium; WSL and native Windows; docs, D-067

## Experience
- From Backups: choose the reader, Check, type the phrase, Start: four stages move, then a result and the new backup in the list
- Each simulated problem (unplugged, reads differ, other flash, other slot) shows a plain sentence of what happened and what is kept
- The page works in French and English, light and dark, at 390 px

## Out of scope
- Opening any COM port or reading the real reader
- Selecting and installing RC releases from the page
- MCP, Pocket Habit, the RC6 portal
- Starting other agents
- Merging, publishing a release, flashing, erasing, reset, eFuse, privileged operations

## Loop contract
Follow `LOOP.md`: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**.

## Acceptance criteria
- [ ] Seven prechecks; no plan unless all pass; refusals journaled
- [ ] Wrong phrase starts nothing; one job at a time
- [ ] Kept files read-only on Linux and Windows; unfinished reads leave no file; simulated files never in the real backups folder; no path reaches the page
- [ ] Safety test: the page's path never builds the real esptool runner
- [ ] All hub tests on WSL (Chromium) and native Windows; ruff, mypy, scan clean; CI green on a draft PR
- [ ] Real use: Hub started with the README command on Windows, backup taken in Chromium, screenshots in the devlog; anything that cannot run here is `not_run`, carried over and named in the summary
- [ ] This mission is saved as `loops/020-mission.md` and the report as `loops/020-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] `devlog/loop-020.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- A thread per job inside the HTTP server
- Read-only files and cleanup on Windows

## Honest reporting
A test is `passed` only if it ran and passed; anything not executed is `not_run`. Only the user accepts a loop.

## Report
`loops/020-report.json`, starting from:

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-020"
}
```
