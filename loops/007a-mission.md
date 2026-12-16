# Loop 007a — Hardware Preflight resume: flash-id and verify-flash (read-only) · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/007a-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-007a` · Repository: existing — inspect before changing · Size: small

## Objective
Resume the Loop 007 preflight: review the exact esptool 5.3.0 commands and their implicit operations, confirm the port and prerequisites, and if safe run only flash-id and verify-flash of x4-third.bin from WSL, with redacted evidence. Stop on any unauthorised access or change.

## Request (user’s words)
> « J'autorise uniquement la lecture des registres eFuse nécessaire aux commandes flash-id et verify-flash dans WSL. Aucune programmation eFuse, aucun flash, aucun effacement ni changement privilégié. Vérifier les commandes avant exécution. » […] Confirme le port et les prérequis; si un autre accès ou changement non autorisé est nécessaire, STOP. Exécute uniquement flash-id et verify-flash de la sauvegarde stable locale si sûrs et prérequis satisfaits; aucun dump supplémentaire, aucun secret ni identifiant matériel affiché ou publié. […] Ne lance pas Loop 008, ni restauration, ni flash. Les décisions D-015 à D-026 ne sont pas implicitement acceptées. Signale la copie indépendante manquante et les ACL sans les modifier.

## Decisions
### Confirmed by the user — requirements
- **eFuse register reads for flash-id and verify-flash:** Allowed read-only, only for these two commands in WSL — Owner's words in this request

### Deferred — do not build now
- **D-015 to D-026:** Stay proposed — Not implicitly accepted, per the owner

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: copy x4-third.bin to another disk; confirm D-015 to D-026; restricting C:\Backup recommended
- Gates 1 and 2 need separate authorisations
- Whether the ESP-IDF 6.1 stock bootloader starts the ESP-IDF 5.5 app
- BACKLOG.md out of date
- Dependabot PRs #1 and #2

## Scope
- Launch parameters re-checked
- esptool 5.3.0 code review of flash-id and verify-flash, including implicit operations (connect, stub, attach, reset)
- Port and prerequisite check, passive
- If safe and present: flash-id and verify-flash 0x0 x4-third.bin, output redacted
- Report, devlog, readiness doc, Second Brain

## Out of scope
- eFuse programming, flash, erase, restore, any dump
- USB/IP attach or detach, plugging or waking the device, drivers, privileged changes
- Loop 008; confirming D-015 to D-026
- Changing ACLs or copying backups

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] The code review lists every implicit operation and shows none writes flash, flash status or eFuse
- [ ] Port and prerequisites are confirmed before any command, or the stop is explained with the exact owner action
- [ ] Device results, if any, are reported with MAC and identifiers redacted
- [ ] Missing independent copy and open ACLs are reported, unchanged
- [ ] loops/007a-report.json validates; no sensitive data in tracked files
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/007a-mission.md` and the report as `loops/007a-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-007a.html` tells this loop and is linked from `devlog/index.html`.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/007a-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-007a"
}
```
