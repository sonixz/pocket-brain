# Loop 006 — Pre-Flash Readiness for the Xteink X4 Pro · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/006-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-006` · Repository: existing — inspect before changing · Size: small

## Objective
Decide, with evidence, whether the X4 Pro is ready for its first write. Explain the differences between the owner's three backups, take a read-only inventory of the tools and the device connection, check the RC1 against the stock bootloader and partition table, review decisions D-015 to D-025, and produce a GO/NO-GO checklist. Nothing is written to the device.

## Request (user’s words)
> Lance Loop 006 — Pre-Flash Readiness pour Pocket Brain Xteink X4 Pro, diagnostic et préparation uniquement. Le propriétaire a maintenant 3 dumps de flash 16MiB dans Windows C:\Backup : x4-original.bin, x4-second.bin et x4-third.bin identiques [hashes withheld from the public repository]. Original vs second : 7 blocs 4KiB différents à 0x00B000, 0xFD2000, 0xFD3000, 0xFD5000, 0xFD6000, 0xFDB000, 0xFDC000. Vérifier partition map et expliquer différences sans supposer. Inspecte depuis ton environnement WSL/Windows accessible, en lecture seule, ce qui est effectivement installé : esptool version, Python, drivers/port COM si device branché, présence et hashes des fichiers, et présence de RC1 firmware .bin avec taille, hash, CI et documentation. Ne prétends pas voir le port COM ou Windows si inaccessible; fournis alors une seule commande PowerShell de diagnostic courte. Vérifie décisions D-015..D-025 et risques flash 0x10000/bootloader/partitions, plan rollback. Prépare checklist GO/NO-GO, documente Loop0/Second Brain, commit/push rapport si pertinent. Tu peux préparer les outils dans le repo mais aucune écriture sur flash/device, aucun flash/erase/restore/eFuse, ni commande destructive, sans autorisation explicite distincte du propriétaire. Ne lance pas de test de restauration. Signale toute incertitude de sécurité ou matériel.

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Restore image:** Use x4-third.bin (equal to x4-second.bin) for the restore test, keep x4-original.bin as history — Two independent reads agree, and it is the device's latest known state
- **Read-only esptool check before any write:** Add an authorisation 0: flash-id and verify-flash against the backup from Windows, before the restore test — It proves the tool and connection with no write

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- First-run measures on the device: TLS heap, key generation time, index time, screens
- Static analysis of the firmware-only files
- Semantic index and OpenAI tunnel
- Dependabot PRs #1 and #2

## Scope
- Offline comparison of the three 16 MiB dumps: partition table, bootloader, apps, otadata, NVS key names (never values), littlefs file names and sizes
- Read-only inventory in WSL and Windows: Python, esptool, COM port from the PnP database, usbipd state, backup and RC1 file hashes
- RC1 compatibility with the stock bootloader and partition table, from image headers
- Review of D-015 to D-025 and of the flash procedure; fix inconsistencies
- Repository tools: offline dump inspector with tests, read-only Windows pre-flash check script
- GO/NO-GO checklist, Loop0 mission and report, devlog, Second Brain journal

## Out of scope
- Any write, erase, restore, eFuse change or bootloader change on the device
- Opening the COM port, esptool against the device, resetting the device or entering download mode
- Installing esptool on Windows or changing folder permissions (owner actions)
- Publishing backup hashes, NVS values or file contents

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] Each differing 4 KiB block is attributed to a partition and explained from the dumps' own content, with claims marked established or hypothesis
- [ ] The inventory says what was actually seen (tools, versions, COM port) and what could not be seen
- [ ] RC1 files are found, their SHA-256 match SHA256SUMS and the CI run of the documented commit
- [ ] An offline check shows whether RC1 matches the stock bootloader's chip, flash mode, flash size and boot slot
- [ ] D-015 to D-025 are each reviewed; inconsistencies in the docs are fixed
- [ ] A GO/NO-GO checklist names every blocking item and who clears it
- [ ] make test, lint, format-check and scan pass; CI is green on the pushed commit
- [ ] No backup hash, NVS value, MAC or USB serial number is in the repository
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/006-mission.md` and the report as `loops/006-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-006.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- The newer ESP-IDF 6.1 vendor bootloader starting an ESP-IDF 5.5 app is not proven here
- esptool has never worked on Windows with this device; the backups were made with Web Serial
- The backups hold Wi-Fi credentials and Bluetooth bond keys and sit in a folder other local accounts can read

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/006-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-006"
}
```
