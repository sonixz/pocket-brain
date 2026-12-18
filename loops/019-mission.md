# Loop 019 — Pocket Hub's real phases, from the terminal, one phrase each · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 (loop0's clock; local date 2026-12-17) · saved as `loops/019-mission.md`
> Project: `pocket-brain` · Loop: `loop-019` · Repository: existing — inspect before changing · Size: medium
>
> The go: the owner's answers of 2026-12-17 (below). loop0's warnings about « running a phase » and « running the workflow » being out of scope: leaving them out is what keeps the promise.

## Objective
Build the approved procedure's executor without running it: esptool's five commands from one module, one phase per plan and typed phrase from a terminal command, backup checks inside the Hub, and a workflow that makes draft pre-releases only.

## Context
- Loop 018 (PR #14) built the catalogue, the manifest and the dry-run update assistant; the owner approved D-063 on 2026-12-17.
- esptool 5.3.0 commands were established in docs/flash-procedure.md (Loop 007a); esptool is not installed on the owner's Windows.

## Request (user’s words)
> « oui » (the real procedure approved, phase by phase), then: esptool « Windows natif »; subprocess « Oui, un seul module » — « Je construis l'EsptoolExecutor et ses tests contre un faux esptool. Aucune commande n'est lancée sur la liseuse sans ton autorisation pour la phase exacte »; workflow « Oui, brouillon seulement ».

## The promise — mandatory
- No command reaches the reader without its phrase typed for that exact phase
- No erase or eFuse command can be expressed
- Nothing is published by a machine

## Decisions
### Confirmed by the user — requirements
- **esptool location:** Native Windows (D-064)
- **subprocess:** One module, five esptool commands (D-065)
- **Releases:** Draft pre-releases by workflow, published by hand (D-066)

### Proposed — recommendations, not confirmed
- **Real phases from the terminal only, page unchanged:** hardware command

## Carried over — not finished
- Server's found words English in the French page (Loop 018)
- Linux read-only list; devices without a COM port (Loop 017)

## Scope
- esptool_exec.py: the only module allowed subprocess; flash-id, read-flash, write-flash, verify-flash, version; no shell
- dump.py: backup checks (size, partition table MD5, app at 0x10000, boots 0x10000, ESP32-S3, new image fits)
- hardware.py and `python -m pocket_hub hardware identify|backup|flash <tag> --port COMn`; identify operation kind; journal file
- release-draft workflow: draft pre-release from main, by hand
- Safety tests, fake-esptool tests, docs, decisions D-064 to D-066

## Experience
- One command per phase; it prints every step and the phrase; typing anything else stops before the reader is touched
- A port that is not « possibly your X4 Pro », or a missing esptool, is refused with what to do, and nothing is opened
- The Windows console shows the messages without garbled characters

## Out of scope
- Running any phase on the reader
- Installing esptool on the owner's computer
- Running the release-draft workflow or publishing anything
- The page driving real phases
- Restore in the Hub
- Merging

## Loop contract
Follow `LOOP.md`: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**.

## Acceptance criteria
- [ ] Tests show each phase's exact argument lists and every stop (wrong flash id, reads differ, app1 boot, changed image, unknown backup, failed write)
- [ ] A wrong phrase runs nothing and is journaled; an unlisted port opens nothing
- [ ] Safety tests confine subprocess to one module and forbid erase, eFuse and shell
- [ ] All hub tests pass on WSL (with Chromium) and native Windows; ruff, mypy, scan clean; CI green on a draft PR
- [ ] Docs and decisions updated; nothing run on the reader
- [ ] Real use: the real commands run in a terminal, as a user would type them, with transcripts in the devlog; what is handed to the user is tried exactly as written; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/019-mission.md` and the report as `loops/019-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] `devlog/loop-019.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- esptool's real output wording may differ from the fake's; the first identify on the reader is the real test
- Windows console encoding

## Honest reporting
A test is `passed` only if it ran and passed; anything not executed is `not_run`. Only the user accepts a loop.

## Report
`loops/019-report.json`, starting from:

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-019"
}
```
