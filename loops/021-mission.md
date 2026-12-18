# Loop 021 — RC6 in Pocket Hub: audit, provenance, a simulated install with a mandatory backup · Pocket Brain

> Mission rendered by loop0 · 2026-12-18 · saved as `loops/021-mission.md`
> Project: `pocket-brain` · Loop: `loop-021` · Repository: existing — inspect before changing · Size: medium
>
> The go: the owner's explicit authorisation of 2026-12-18 (below). loop0's two warnings are answered here: leaving the real reader, release publication and merging out of scope is what keeps the promise (nothing reaches a reader; nothing made up is presented as installable).

## Objective
Prepare RC6 in Pocket Hub without touching the reader: audit what RC6 really is (a flashable ESP32 firmware or a portal on a computer), make the release manifest reproducible and traceable, and turn the page's update assistant into a full simulated install whose plan always names a backup the Hub kept.

## Context
- Loop 020 (draft PR #16): the page takes backups through the real executor with a simulated reader and SimulatedEsptool (D-067).
- Loop 018 and 019: manifest pocket-brain-firmware/1, release.sh, release-draft workflow (never run), EsptoolExecutor with a flash_app path.
- RC6 is the name of the portal stream (agent B, draft PRs #10 and #13); no GitHub Release exists.

## Request (user’s words)
> « AUTORISATION EXPLICITE DU PROPRIÉTAIRE : prépare RC6 dans Pocket Hub dès maintenant … SANS toucher physiquement à la liseuse : (1) auditer les artefacts/builds RC6 réels disponibles, vérifier si RC6 est seulement un portail simulateur ou un firmware ESP32 flashable; ne jamais présenter un simulateur comme firmware installable; (2) préparer pipeline reproductible de build et manifest compatible X4 Pro (partitionnement, offsets, SHA256, taille, provenance), GitHub Releases en brouillon/local uniquement sans publication; (3) intégrer dans l'UI Hub existante la sélection RC6, validation des artefacts et précontrôles, assistant de mise à jour en simulation, avec sauvegarde préalable obligatoire dans le plan; (4) tests Windows et WSL, mocks USB/esptool, vérification erreurs et sécurité, rapport Loop0 et Second Brain, PR brouillon. Si RC6 n'est pas flashable, signaler clairement les étapes manquantes et coordonner avec agent B par les fichiers sans lui lancer de travaux. AUCUN flash, effacement, écriture sur appareil, reset, eFuse, déverrouillage, sauvegarde physique réelle, changement privilégié, publication release ni fusion sans approbation distincte. »

## The promise — mandatory
- Nothing from the page reaches a real reader; nothing is written anywhere
- A simulator or a made-up release is never presented as an installable firmware
- An install plan always names a backup the Hub kept, read-only, fresh and passing its checks
- Every refusal and failure is journaled and explained in the page

## Decisions
### Confirmed by the user — requirements
- **Real reader, release publication, merge:** Not in this loop; each needs a separate go

### Proposed — recommendations, not confirmed
- **RC6 in the Hub:** Not offered until it is a firmware; a card says why; made-up releases named made-up-rc (D-068)
- **Manifest provenance:** Optional provenance block (FreeInk commit, SOURCE_DATE_EPOCH, PlatformIO, built_by), strict when present
- **Mandatory backup:** The assistant takes a backup from the Hub's kept list, never a typed digest; partitions read from it

## Carried over — not finished
- A real backup and write from the page, each on the owner's go (Loops 019-020)
- Server's found words in English in the French page (Loop 018)
- Linux read-only USB list (Loop 017)

## Scope
- Audit of RC6 artifacts, branches, PRs, CI artifacts; docs/rc6-readiness.md with missing steps and a note for the portal stream
- Manifest provenance in firmware.py, release.sh, release-draft workflow and the release-manifest command; checked on CI's RC5 folder
- backup_flow.py: prepare_update (12 prechecks), install jobs with 4 stages through EsptoolExecutor and SimulatedEsptool (4 outcomes)
- Server: POST /api/update/prepare, POST /api/update/start, GET /api/jobs/<id>, status.update
- Page: update assistant rebuilt (kept backup choice, outcome, checks, plan, phrase, progress, result) and an RC6 card, English and French
- Tests: flow, HTTP, Node logic, Chromium; WSL and native Windows; docs, D-068

## Experience
- From Firmware without a backup: Run the checks names three failed backup checks and offers Take a backup first
- After a backup: choose the release and the backup, Run the checks, type the phrase, Start: four stages move, then a plain result saying nothing was written
- Each simulated failure (unplugged during the write, verify mismatch, other flash) shows what happened and what to do with a real reader
- The Firmware page says plainly that RC6 is not a firmware yet

## Out of scope
- Opening any COM port, any real read or write on the reader
- Changing the portal stream's files or starting other agents
- Publishing a GitHub Release, running release-draft, merging
- MCP, Pocket Habit
- Flash, erase, reset, eFuse, unlock, privileged operations

## Loop contract
Follow `LOOP.md`: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**.

## Acceptance criteria
- [ ] docs/rc6-readiness.md states with sources whether RC6 is flashable and lists every missing step
- [ ] Manifest provenance strict when present, absent still accepted, filled by release.sh; verified on a real CI release folder
- [ ] No install plan without a kept, read-only, fresh backup passing check_backup with the image size; the plan names it
- [ ] One job at a time across backups and installs; an image changed after the plan stops before any esptool step
- [ ] Safety tests unchanged and passing: the page never names the real runner
- [ ] All hub tests on WSL (Chromium) and native Windows; Node tests on 20 and 24; ruff, mypy, scan clean; CI green on a draft PR
- [ ] Real use on Windows in Chromium with the README commands; screenshots in the devlog; anything that cannot run here is `not_run`, carried over and named in the summary
- [ ] This mission is saved as `loops/021-mission.md` and the report as `loops/021-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] `devlog/loop-021.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Showing a fake release as RC6 in pictures
- Stacked draft PRs: #17 on #16 on #15 and earlier

## Honest reporting
A test is `passed` only if it ran and passed; anything not executed is `not_run`. Only the user accepts a loop.

## Report
`loops/021-report.json`, starting from:

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-021"
}
```
