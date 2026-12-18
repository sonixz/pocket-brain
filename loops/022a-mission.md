# Loop 022a — The server's idle stop becomes a setting on the reader (D-054); MCP clients are told · pocket-brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/022a-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-022a` · Repository: existing — inspect before changing · Size: small

## Objective
Follow-up to Loop 022 after the owner's message of 2026-12-18. Make the quiet time before the server stops a setting kept on the reader, 15 minutes by default, and say plainly what it means for MCP clients: in the documents and in the server's own instructions. Change nothing else of RC5, and treat no unconfirmed decision as approved. Rebuild the RC6 release folder and its evidence, and finish the report. Nothing reaches a reader.

## Context
- Loop 022 (draft PR #18, head 0c1523c) made RC6 a firmware: 0.7.0, image 928d8908…70ac07. Its server stops after 15 quiet minutes for agents too, a constant (D-054, proposed); RC5 has no such stop.
- The message above arrived as relayed text. Approvals actually received, checked on 2026-12-18 in the Second Brain (every proposal still pending), on PR #18 (no comment, no review) and in DECISIONS.md: none for D-051, D-052, D-053, D-055, D-056. For D-054 a direction was received: configurable, 15 minutes by default, impact on MCP clients documented.
- Agent A (Hub stream) is building Loop 023 on the branch am/pocket-brain-hub-rc6-integration (draft PR #19, stacked on PR #18): Pocket Hub takes the RC6 folder CI built. Its documents name the Loop 022 image; its code pins no digest.
- D-042 (confirmed by the owner): a browser's session ends after 15 minutes without a request. That rule is the portal's and is not the setting of this loop.
- This branch starts from Agent A's head (d4e825e) so the shared documents do not conflict; no file under hub/ is changed here.

## Request (user’s words)
> Le propriétaire confirme qu'il envoie les recommandations D-051 à D-056 à ta session et autorise la poursuite des travaux logiciels dans le périmètre RC6 déjà approuvé. Vérifie les approbations réellement reçues avant de les consigner; ne présume pas leur validation si elles ne sont pas arrivées. Pour D-054, recommandation : rendre le délai d'inactivité configurable avec valeur par défaut sécuritaire 15 min, documenter clairement impact sur clients MCP; ne change pas silencieusement les règles RC5 ni les décisions non approuvées. Coordonne avec l'agent A qui travaille déjà sur intégration RC6 au Hub; pas de nouvelle session ni de travail en doublon. Corrige les blocages logiciels ordinaires et termine preuves/rapport. AUCUN flash, sauvegarde physique, fusion, publication de release ou changement privilégié sans autorisation distincte.

## Decisions
### Confirmed by the user — requirements
- **D-042, the browser's session:** Ends after 15 minutes without a request, 8 hours in any case, one at a time — The owner, 2026-12-17: « 15 minutes d'inactivité, c'est parfait »

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **D-054 revised, the server's idle stop:** A setting on the reader: 15 minutes by default, or 30 minutes, 1 hour, 2 hours, or no automatic stop (what RC5 does). Kept on the reader, changed only on its screen; neither door can change it — The direction (configurable, 15 minutes by default, MCP impact documented) is the owner's message of 2026-12-18; the list of values, the storage and who may change it are this loop's proposal
- **Telling MCP clients:** One sentence added to the instructions the server sends at initialize, and a section in the documents — An agent reads the instructions, not the repository

### Assumed — revisit if the environment says otherwise
- **The name of the rebuilt image:** Still firmware 0.7.0, tag rc6: the Loop 022 image was never published or installed, and this build takes its place — D-051 is not confirmed; a release candidate is final when the owner publishes it

### Deferred — do not build now
- **D-051, D-052, D-053, D-055, D-056:** Left as they are, proposed or assumed; nothing recorded as approved — No approval was received
- **D-046 to D-050:** Left as they are, proposed — No answer yet

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- Owner: answer D-051 to D-056 and D-046 to D-050.
- On a reader, each step with the owner's go (docs/rc6-firmware.md section 10): RC6 was never run on a reader.
- The firmware's server wiring and the Web portal screen have no test on a computer.
- Only headless Chromium was tried: not Firefox, Safari or a real phone.

## Scope
- Read what RC5 does and what Loop 022 changed for agents; write it down as a before and after table.
- lib/pb_portal: IdleStop takes a time that can change and can be off; the allowed values and the rule that makes a stored value safe are one tested function.
- lib/pb_mcp: the server's instructions can be completed at run time; one sentence says when the server stops and what the agent should do then.
- Firmware overlay: the setting is read from the reader's own storage, shown on the Ready screen, changed from the screen's menu, applied at once; an unknown stored value gives 15 minutes.
- Simulator and end-to-end script: the same sentence, checked through a real initialize call.
- Host tests for all of the above; lint, tidy, format, scan.
- Rebuild the RC6 release folder from a clean commit, twice in fresh folders; sizes against RC5 and against the Loop 022 image; the Hub's verify-release and import-release from Agent A's branch, read only.
- Documents: DECISIONS.md (D-054 revised, nothing else marked approved), docs/rc6-firmware.md, the portal documents, firmware/README.md, a section for MCP clients, STATUS, TRACKER, devlog, report.
- Coordination: say in the documents and in the Second Brain that the Loop 022 image is replaced, with both digests; draft pull request stacked on PR #19.

## Out of scope
- Any action on a reader: flash, backup, reset, erase, eFuse, unlock, serial port.
- Publishing a release, tagging, merging, running release-draft.
- Any file under hub/, Agent A's worktree or branches.
- The browser session's own 15 minutes (D-042), the portal's API and its page: unchanged.
- Recording any of D-051 to D-056 as approved.
- The RC5 anomalies of BACKLOG item 16.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Validate:** Deliberate faults in the new code (default, unknown value, never due) must each be caught by a test. Compare the two builds byte for byte, and the image's header and app description with the Loop 022 image.
- **Document:** Say in every place that names the Loop 022 digest in this stream's documents that it is replaced.

## Acceptance criteria
- [ ] Experience (reader, cannot be checked here): from the Ready screen, tap, Automatic stop, pick a time: three taps; the Ready screen then shows the chosen time.
- [ ] Experience (MCP client): the answer to initialize says when the server stops by itself and what to do when it no longer answers.
- [ ] With nothing stored, or a stored value that is not offered, the quiet time is 15 minutes.
- [ ] With no automatic stop chosen, the server is never due to stop, whatever the clock says; a browser's session still ends after 15 quiet minutes.
- [ ] No request, through /mcp or /portal, can change the setting.
- [ ] A before and after table for agents (RC5, Loop 022, this loop) is in the documents, and D-054 says what is the owner's and what is proposed.
- [ ] DECISIONS.md marks none of D-051, D-052, D-053, D-055, D-056 as confirmed.
- [ ] make test, lint, tidy, format-check, e2e, scan and the Hub's tests pass; CI is green on the draft pull request.
- [ ] firmware/release.sh rc6 from a clean commit gives a folder the Hub's checker accepts; a second fresh build gives the same bytes; the image stays under 6,553,600 bytes.
- [ ] git diff against Agent A's head shows no change under hub/.
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/022a-mission.md` and the report as `loops/022a-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-022a.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- The screen's new menu row, its list and its line were only compiled: how they look and behave on the panel is unknown.
- A new key in the reader's storage: read with a default, but never run on a reader.
- Two different images now carry the tag rc6: the Loop 022 one named in Loop 023's documents, and this one.
- Agent A's branch may still move; this branch must take its last commits before the release folder is built.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/022a-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-022a"
}
```
