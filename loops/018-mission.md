# Loop 018 — Pocket Hub manages X4 Pro firmware without touching it · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/018-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-018` · Repository: existing — inspect before changing · Size: large
>
> Note: loop0 dates this 2026-12-18 (its clock); the owner's request and the work are of 2026-12-17 (local time). The owner's message itself was the go for this non-destructive loop.

## Objective
Make Pocket Hub the X4 Pro's firmware manager, without touching the reader: a release manifest, a read-only GitHub Releases catalogue, a verified download, X4 Pro compatibility checks, an RC5 to RC6 update assistant with prechecks feeding the dry-run rehearsal, and a written real procedure for the owner's approval.

## Context
- Built on the head of draft pull request #12 (Loop 017, 57d5765), stacked on #11 and #9; none merged.
- No GitHub Release exists; firmware/release.sh makes a release folder, CI uploads it as a workflow artifact.
- The reader runs RC5 (0.6.0); the established install is esptool 5.3.0 in WSL through usbipd, app-only at 0x10000 (docs/flash-procedure.md, D-027).
- The portal stream (another agent) holds Loop 016 and D-040 to D-050; this stream takes D-060 to D-069.

## Request (user’s words)
> CHANGEMENT DE PRIORITÉ EXPLICITE DU PROPRIÉTAIRE : ARRÊTE la mission client MCP, OpenAI, navigation et export de données; ne recherche pas de clés ni de configurations MCP. Pocket Hub doit devenir l'outil de gestion matérielle X4 Pro : catalogue des versions RC publiées via GitHub Releases, consultation/téléchargement d'artefacts firmware officiels, vérification SHA-256 et compatibilité matérielle, sauvegarde complète de firmware flash en lecture seule à concevoir, préparation d'un assistant de mise à jour RC5→RC6 via USB avec précontrôles, plan et confirmations explicites. Priorité à une boucle de conception + implémentation NON DESTRUCTIVE : interface de versions, téléchargement sécurisé, vérifications, simulation de sauvegarde/installation, tests mock, documentation et CI. AUCUN flash, effacement, reset, ouverture de port ou sauvegarde physique réelle sans autorisation séparée; aucun GitHub Release publié sans approbation, aucune fusion. Évalue comment produire les fichiers firmware release et leur manifeste de compatibilité, puis présente un plan détaillé de procédure réelle pour approbation.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Nothing reaches the reader: the only executor stays the dry run
- The network is read-only and GitHub only; no key anywhere
- A release is kept only once the Hub verified it itself

(loop0 warned that « real esptool executor » and « publishing a release » being out of scope might break the promise. They do not: leaving them out is what keeps it.)

## Decisions
### Confirmed by the user — requirements
- **No hardware action, no publication, no merge:** Owner's words, 2026-12-17

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Manifest:** pocket-brain-firmware/1, made by release.sh through the Hub (D-060)
- **Catalogue:** GitHub Releases read-only, verified downloads in the user's data folder (D-061)
- **Update assistant:** Eight prechecks; only verified images planned (D-062)
- **Real procedure:** Four phases, each authorised separately; awaiting approval (D-063)

## Carried over
- From Loop 017 (left, not done here): the Linux read-only list, USB devices without a COM port, the port's holder and the reader's mode.
- Stopped by the owner: M8, the Hub's assistant (MCP client, OpenAI).

## Scope
- A pocket-brain-firmware/1 manifest, made by release.sh through the Hub and checked in CI
- releases.py: GitHub Releases listed read-only, one release downloaded into the user's data folder, verified, kept or deleted
- firmware.py: manifest, image header, SHA256SUMS, eight X4 Pro checks
- update.py and POST /api/update/check: eight prechecks; flash_app plans name only verified images
- Firmware page: releases, local releases, update assistant, in English and French
- Safety tests confining the network to one module, GitHub only, GET only, no token
- docs/firmware-releases.md, docs/x4pro-update-procedure.md (proposed), decisions, Loop0 files, devlog

## Out of scope
- Any flash, erase, reset, port opening or physical backup
- Publishing a GitHub Release or a tag
- Merging any pull request
- The MCP client and OpenAI assistant (stopped by the owner)
- Real esptool executor

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

## Acceptance criteria
- [ ] Experience: From Firmware: one click lists releases, one click downloads, the assistant shows eight named checks, one click fills the rehearsal
- [ ] Experience: Every refusal says why in plain words, in both languages
- [ ] make hub-test passes on WSL with the browser checks running; ruff, mypy and make scan clean
- [ ] A tampered or incompatible release is never kept, and a file changed later shows as changed
- [ ] With a catalogue, a typed digest cannot be planned for flash_app
- [ ] The page asks GitHub nothing before the click and the browser talks only to 127.0.0.1
- [ ] The real RC5 folder verifies with the CLI
- [ ] The real procedure is written as proposed, phase by phase, each with its own authorisation
- [ ] CI green on a draft pull request; nothing merged or published
- [ ] Real use: the application launched and its main flows used through its window (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/018-mission.md` and the report as `loops/018-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-018.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- GitHub's unauthenticated rate limit (60 per hour)
- Trust rests on GitHub HTTPS and the owner publishing by hand: no signatures yet
- The approved procedure will need subprocess in one module, a change to D-035

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/018-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-018"
}
```
