# Loop 007 — Hardware Preflight (read-only) for the Xteink X4 Pro · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/007-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-007` · Repository: existing — inspect before changing · Size: small

## Objective
Give a documented GO/NO-GO verdict for the hardware preflight of the X4 Pro, then a separate recommendation about the first flash, without flashing. Check the four Agent Manager launch parameters, the tools on Windows, the USB/COM state, the two stable backups, RC1 and the partition compatibility. If every safety and access condition holds, run only esptool's non-destructive identification (flash-id) and verification (verify-flash, digest only) against the device.

## Request (user’s words)
> Mandat confirmé par PY le 16 décembre 2026 : « J'autorise la Loop 007 Hardware Preflight, exclusivement en lecture seule, avec les quatre paramètres Agent Manager obligatoires. Aucun flash ni changement privilégié. » […] Objectif: verdict GO/NO-GO documenté pour le préflight, puis recommandation séparée concernant le premier flash, PAS de flash. […] Si les conditions de sécurité et d'accès sont satisfaites, effectuer uniquement les opérations esptool officiellement non destructives de lecture/identification et de vérification (pas d'extraction/dump supplémentaire, pas de données brutes affichées). Vérifie la documentation et les options de l'outil avant exécution. Si la communication exige un bouton, un mode boot particulier, un reset non nécessairement sûr, un changement USB/IP, un pilote, une intervention manuelle, une modification privilégiée ou des conditions préalables non remplies, STOP et explique l'action précise au propriétaire. Aucun changement matériel, configuration persistante, write-flash (même restauration), erase-flash/erase-region, eFuse (tout accès eFuse exclus), déverrouillage, flash de bootloader, patch système, sudo, changement ACL, bypass d'exécution, manipulation de secret, transfert du dump ou publication de données personnelles. […] L'autorisation porte sur la mission de lecture seule et non sur l'acceptation implicite des décisions D-015 à D-026, ni sur les étapes 1/2. […] Ne pas poursuivre automatiquement vers Loop 008 ni tester la restauration.

## Decisions
### Assumed — revisit if the environment says otherwise
- **esptool on Windows:** Isolated venv in the user profile with esptool==5.3.0, the version PlatformIO pins; nothing installed system-wide — The mandate allows isolated preparation in the user profile when nothing exists
- **Reset behaviour:** Default reset into download mode over USB-Serial/JTAG, the same path the backups and the Loop 002 query used; hard reset after the last command to return to the stock reader — No button or manual step; leaves the device as the owner found it

### Deferred — do not build now
- **D-015 to D-026:** Stay proposed — The mandate does not confirm them

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- After authorisations: gate 0, restore test, RC1 install, first-run measures (TLS heap, key generation time, index time, screens)
- Whether the ESP-IDF 6.1 stock bootloader starts the ESP-IDF 5.5 app: hypothesis until gate 2
- Static analysis of the firmware-only files
- Later loops: semantic index, OpenAI tunnel
- Dependabot PRs #1 and #2
- Owner: copy x4-third.bin to another disk, confirm D-015 to D-026; restricting C:\Backup is recommended
- Loop 006 report not yet accepted by the owner

## Scope
- Evidence that the launch parameters remote, brain, document and loop0 are applied
- Loop0: next/review guides, validation of the Loop 006 report, this mission
- Windows tools: existing esptool first; otherwise an isolated venv in the user profile with esptool 5.3.0 pinned, no system change
- Passive USB/COM detection and usbipd state; no USB/IP change
- Private local check of the two stable backups (hash comparison, values never published) and of an independent copy if one is reachable
- Backup folder ACL read only; risks noted, permissions untouched
- RC1 integrity and offline compatibility, as already documented
- Review of esptool 5.3.0 documentation and options before any device command
- If all conditions hold: esptool flash-id and verify-flash of x4-third.bin at 0x0 (digest comparison only), with MAC and identifiers redacted from every log
- GO/NO-GO for the preflight and a separate recommendation for the first flash; report, devlog, STATUS and DECISIONS for established facts only, Second Brain summary

## Out of scope
- write-flash (including the restore), erase-flash, erase-region, any eFuse command (espefuse), unlock, bootloader flash
- read-flash or any other dump or extraction; displaying raw flash data
- Buttons, special boot modes, unsafe resets, USB/IP attach or detach, drivers, manual intervention, sudo, ACL changes, execution-policy bypass, system patches
- Transferring or publishing backups, dumps, firmware artifacts, MAC, keys, NVS content or personal paths
- Confirming decisions D-015 to D-026 on the owner's behalf; gates 1 and 2; Loop 008

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] The four launch parameters are checked, each with its evidence and state
- [ ] Each check has an honest passed, failed or not_run status; offline checks are never reported as physical tests
- [ ] Any device command is preceded by a documented review of the tool's options and runs only if every precondition holds; otherwise the exact owner action is given
- [ ] No MAC, USB serial, backup hash, NVS content, key or personal path is in any tracked file or public report
- [ ] The preflight GO/NO-GO is written separately from the first-flash recommendation, which stays an owner decision
- [ ] loops/007-report.json validates with loop0; STATUS, DECISIONS and the devlog record only established facts
- [ ] make test and make scan pass; CI is green on the pushed documentation commit
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/007-mission.md` and the report as `loops/007-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-007.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- esptool's automatic reset into download mode over USB-Serial/JTAG could fail or leave the device in download mode until it is power-cycled
- esptool reads eFuse registers to identify the chip (read-only); no eFuse command is run
- The stock firmware may have run since the backups, so verify-flash may mismatch in nvs or littlefs; that is a finding, not a failure of the device
- A browser tab with Web Serial open could hold COM7

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/007-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-007"
}
```
