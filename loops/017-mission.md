# Loop 017 — Pocket Hub sees the real serial ports, read-only, on Windows · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/017-mission.md` before building
> Built as Loop 016 and renumbered 017 on 2026-12-17: the reader's portal (another agent, pull request #10) holds 016.
> Project: `pocket-brain` · Loop: `loop-017` · Repository: existing — inspect before changing · Size: medium

## Objective
Give Pocket Hub a real, read-only view of the serial ports plugged into the owner's Windows computer: COM port, USB vendor and product ids, and a careful name (at most « possibly an X4 Pro »), kept visibly apart from the simulated bench, without opening any port and without any path to write, erase or flash.

## Context
- Base: head of draft pull request #11 (176f8f0, Loop 015, Pocket Hub 0.2.0, the owner approved its look), itself stacked on #9 (Loop 013), itself on #8 (loop-012a). None merged.
- D-035: standard library only; test_safety.py forbids subprocess, serial, ctypes and winreg. D-036: the page never calls a simulated reader real.
- The 0.2.0 page already has a « Your reader » card with a disabled « Look for a reader » button: the place for this loop.
- The X4 Pro's ESP32-S3 uses its built-in USB, ids 303A:1001; every ESP32-S3/C3/C6 board shows the same ids. Its USB serial number is its MAC address.
- RC5 is on the reader and works well per the owner; no device command is authorised.

## Request (user’s words)
> Le propriétaire confirme avoir testé et approuvé visuellement Pocket Hub UX 0.2.0. Enchaîne avec la prochaine loop: détection USB réelle Windows en LECTURE SEULE (ports COM, VID/PID, identification prudente du X4 Pro), distinction claire réel/simulé, tests avec mocks et sans appareil, aucun flash/écriture/effacement. Coordonne la base avec la branche UX PR #11 et la PR #9 sans écraser les modifications; vérifie état Git/CI et documente risques et instructions de test. Travaille dans ta branche/worktree, propose PR en brouillon si prêt, aucune fusion sans revue. Respecte Loop0, Second Brain, Remote Control et documentation. Ne prétends pas avoir validé le matériel sans test physique.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Nothing the Hub does can reach or change the reader: no port is opened
- The page never claims a reader was detected or that a port is surely an X4 Pro
- No hardware identifier (serial number, MAC) leaves the registry walk

## Decisions
### Confirmed by the user — requirements
- **Read-only Windows detection:** Requested by the owner (2026-12-17)

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **How: winreg in one module, KEY_READ, apart from the bench, on a click (D-039):** Registry read; no pyserial, no subprocess, no ctypes — Standard library only (D-035); the narrowest permission that answers the question

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Loop 015: the keyboard browser test ends its walk when focus leaves the section (failed on #11's head in this environment)

## Scope
- hub/pocket_hub/usb.py: read HKLM SERIALCOMM and Enum\USB PortName with KEY_READ; careful identification; no instance name returned
- GET /api/usb on demand; usb_listing in /api/status; --no-usb
- The « Your reader » card: button, listing, tags « Real · read-only », the strip's REAL DEVICE line; English and French
- Tests: fake registry, privacy, safety rule for winreg, server, page logic (Node), page in Chromium; a real registry read on Windows only
- Docs: hub/README, ARCHITECTURE, DECISIONS (D-039), STATUS, BACKLOG, TRACKER, devlog
- Draft pull request stacked on #11

## Out of scope
- Opening any port, reading firmware or mode, flash, erase, eFuse, reset
- Linux listing
- Polling
- Merging #8, #9, #11 or this pull request

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] Experience: One click on « Look for a reader » shows each COM port with what it may be, in plain words, in English or French
- [ ] Experience: Before any click the page says « Not listed yet »; it never says found, detected or connected
- [ ] Experience: A real port carries « Real · read-only » with an open dot, never the checkerboard of the simulation
- [ ] usb.py opens the registry with KEY_READ only; test_safety fails on any other winreg name, on open() in usb.py, or on a device path anywhere
- [ ] 303A:1001 is named « Possibly your X4 Pro »; no identification is stronger; adapters, Bluetooth and built-in ports are named as such; ambiguous ports are « unknown »
- [ ] Instance names and serial numbers never appear in /api/usb or the page (tested with made-up ones)
- [ ] A real port can never be planned: the planners offer simulated readers only and the Hub refuses a port id as no_device
- [ ] The list is read only on a click; the bench, scenarios and sourceMode are unchanged
- [ ] All hub tests pass on WSL and on native Windows; CI green on Ubuntu and Windows
- [ ] Docs say plainly that the list has not been seen with the reader plugged in
- [ ] Real use: the application launched and its main flows used through its window (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/017-mission.md` and the report as `loops/017-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-017.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Opening an ESP32-S3 port can reset it through DTR/RTS: hence no port is opened at all
- Registry layout differs by driver (FTDI keeps ports under FTDIBUS): such ports show without ids, never misnamed
- A stale registry entry could name the same COM port: two different ids → unknown
- Attached to WSL with usbipd, the reader leaves Windows's list
- Not validated with the reader plugged in: only by hand

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/017-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-017"
}
```
