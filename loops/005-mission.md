# Loop 005 — Release candidate 1 for the X4 Pro, flash and rollback procedure, pre-flash checklist · Pocket Brain

> Mission rendered by loop0 · 2026-12-16 · save as `loops/005-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-005` · Repository: existing — inspect before changing · Size: medium

## Objective
Turn the Loop 004 firmware into a release candidate the owner can decide on: a reproducible firmware.bin (same bytes from any work directory), a release folder with the image, its ELF, a SHA-256 manifest, build information and a complete GPLv3 source bundle, all made by one script and by CI; a written flash procedure (app-only write at 0x10000) and rollback procedure (full write of the owner's backup), never executed; the known limits; static analysis of the Pocket Brain code; an index size and time measurement for 1 000 synthetic notes; and a pre-flash checklist that shows exactly what is done and what is missing. The loop ends at the hard stop with a separate, explicit authorisation request to the owner.

## Context
- Loop 004 delivered pinned HTTPS, pb-pair, the device agent server and pairing screen (compiled, never run); CI green on 80c14ea
- Two firmware builds from different work directories gave the same size but different SHA-256
- Stock layout: app0 0x10000 (active), bootloader IDF 6.1, NVS format v2 (docs/x4pro-flash-map.md)
- Only one owner-made 16 MB backup exists; no second read, no tested restore

## Request (user’s words)
> « Générer firmware RC avec artefacts, hashes, procédure flash/rollback, tests statiques/CI et limites connues. HARD STOP avant toute écriture physique sur X4 Pro : backup unique 16MB signalé, deuxième lecture SHA256 identique non confirmée; aucune restauration validée, aucun flash, erase, eFuse, changement bootloader, même si l'utilisateur demande d'aller jusqu'à l'upload. Demander autorisation explicite distincte une fois checklist pré-flash complète, et rapporter tout blocage réel. »

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Recovery before features: no write without a verified backup and a known restore path
- The owner decides: the agent never writes to the device, whatever the request says in this loop
- GPLv3: every binary comes with its complete corresponding source

## Decisions
### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Release channel:** Local release folder and CI workflow artifacts only; no GitHub Release until the owner says so — A GitHub Release is an outward publication; the owner has not asked for one
- **Reproducibility:** Strip build paths with -ffile-prefix-map and fix any date or time stamp, then prove equality across two work directories
- **Install method:** App-only write of firmware.bin at 0x10000 with the vendor bootloader, partition table and otadata kept (D-016)

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: second backup read and SHA-256 comparison; tested restore
- Owner: confirm D-002, D-009, D-011 to D-022
- Device checks of Loops 003 and 004 not run (screens, handshake, heap, key generation time)
- Measure index size and time for 1 000 synthetic notes on the host
- Reproducible firmware build
- Dependabot PRs #1 and #2

## Scope
- Find why two work directories give different images and fix it; CI checks that two builds match
- firmware/release.sh: builds and fills build/release/pocket-brain-x4pro-rc1/ with firmware.bin, firmware.elf, SHA256SUMS, build-info.json (commits, platform and library versions, sizes) and a GPLv3 source bundle (this repository at the commit, CrossPoint and the FreeInk SDK at their pinned commits, PlatformIO library sources)
- CI uploads the release folder as a workflow artifact
- Static analysis of the Pocket Brain code (GCC -fanalyzer or clang-tidy), wired into make and CI
- tools/pbbench: index 1 000 synthetic notes on the host; report time and heap used
- docs/flash-procedure.md: preconditions, exact commands for the app-only write and for the rollback, verification steps; marked never executed
- docs/release-candidate.md: what RC1 contains, hashes, known limits, the pre-flash checklist with each item's status
- Tracker, status, devlog, report; the authorisation request text for the owner

## Out of scope
- Executing any command of the flash or rollback procedure, opening the serial port, reading or writing the device
- A GitHub Release or any public announcement
- New features

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Validate:** Build the release twice from two different work directories and compare SHA-256 Unpack the source bundle in an empty folder and check it contains everything needed to rebuild

## Acceptance criteria
- [ ] Experience: The owner reads one page (docs/release-candidate.md) and knows what RC1 is, what is still missing before a first upload, and what exactly they would be authorising
- [ ] Experience: The flash procedure can be followed command by command without guessing a value
- [ ] Two release builds from different work directories produce the same firmware.bin SHA-256, and CI checks it
- [ ] The release folder contains firmware.bin, firmware.elf, SHA256SUMS, build-info.json and the source bundle; sha256sum -c passes
- [ ] The source bundle unpacked alone contains this repository, CrossPoint and the FreeInk SDK at the pinned commits, and the PlatformIO library sources
- [ ] Static analysis runs with no finding in Pocket Brain code, or each finding is fixed or explained
- [ ] pbbench reports index time and heap for 1 000 synthetic notes; the numbers are in the flash map memory budget
- [ ] docs/flash-procedure.md and docs/release-candidate.md exist; every pre-flash checklist item is marked done or missing with its owner
- [ ] make test, e2e, lint, format-check, scan pass; CI green
- [ ] No device action of any kind happened; the final summary asks the owner for a separate authorisation and lists what is still missing
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/005-mission.md` and the report as `loops/005-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-005.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Some non-reproducibility may come from prebuilt framework objects outside our control
- The source bundle may be large (library sources)
- GCC -fanalyzer has limited C++ support; findings may be noisy

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/005-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-005"
}
```
