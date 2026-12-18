# Loop 022 — RC6 firmware: the web portal in the X4 Pro firmware, and a release folder Pocket Hub can verify · pocket-brain

> Mission rendered by loop0 · 2026-12-18 · save as `loops/022-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-022` · Repository: existing — inspect before changing · Size: large

## Objective
Put the web portal of Loops 014 and 016 into the real X4 Pro firmware (pinned CrossPoint plus Pocket Brain, the RC5 base), audit what it depends on and what it costs in flash and RAM, and build an RC6 release folder that is reproducible and that Pocket Hub's own checks accept: the image, the manifest pocket-brain-firmware/1, the offset, the SHA-256 digests. Prove it by compiling, by host tests, by the simulator and by CI. Everything happens on a computer: nothing is sent to the reader, nothing is published, nothing is merged. RC6 is called installable only as far as the build and the checks show it; that it runs on a reader stays unknown until the owner allows a first install.

## Context
- RC5 (firmware 0.6.0, image of 5,738,624 bytes) is on the owner's reader since 2026-12-17. The firmware is a pinned CrossPoint commit, three patches, an overlay and five Pocket Brain libraries, built by firmware/build.sh; the reader keeps its stock partition table (D-016) and only the app image at 0x10000 is ever written.
- Loops 014 and 016 (draft pull requests #10 and #13) built the portal on a computer: lib/pb_portal (sign-in by a code, one session, request guard, 14 routes) and its page, one file of 151,888 bytes, 42,587 with gzip. No firmware build includes them. docs/web-portal.md section 6 lists what the firmware needs.
- The Pocket Hub stream (agent A, Loops 013 to 021, draft pull requests #9 to #17) built the release tooling: firmware/release.sh writes a manifest pocket-brain-firmware/1 through the Hub's code and verifies the folder; CI builds an rc5 release folder as a workflow artifact; a release-draft workflow exists and was never run. Its audit docs/rc6-readiness.md says RC6 is not a firmware yet and lists what it needs from this stream: a release.sh rc6 folder from a clean commit with upgrade_from rc5, an image under 6,553,600 bytes, version 0.7.0.
- That session was idle on 2026-12-18, its Loop 021 delivered; its last question to the owner was whether the portal stream should start the firmware integration. No other session is started and its worktree is not touched.
- The two streams are separate stacks of branches on loop-012a. The firmware needs both, so this loop starts from a merge of the two (branch am/pocket-brain-rc6-firmware-base), where five documents had additions from both sides and keep both. No file under hub/ is edited.
- Decision ids D-051 to D-059 were left free for this stream by the Hub stream, which uses D-060 and later. Loop numbers up to 021 are taken.
- D-046 to D-050 (the page, the exchange format, the import rules, the trash and the kept versions, the Pocket Habit correction form) are still proposed: the owner has not answered them.

## Request (user’s words)
> FEU VERT EXPLICITE DU PROPRIÉTAIRE pour la mission logicielle RC6 : réutilise CETTE session existante AUTO local WSL avec remote, brain, document et loop0 tous exigés. Intègre le portail Web RC6 déjà livré au vrai firmware ESP32 X4 Pro (base RC5), audite les dépendances/partitionnement/contraintes flash et construis un artefact firmware RC6 installable et reproductible, avec manifeste de compatibilité, offsets, SHA-256 et documentation pour Pocket Hub. Valide par compilation, tests hôte, tests simulateur et CI; coordonne le contrat d'artefacts avec la branche Pocket Hub de l'agent A sans modifier son worktree ni lancer de session doublon. PR brouillon, rapport Loop0 et propositions Second Brain. Ne prétends pas que RC6 est installable tant que build et contrôles ne le prouvent. STRICTEMENT AUCUN flash, sauvegarde physique, effacement, reset, eFuse, déverrouillage, modification matérielle/système privilégiée, publication de GitHub Release, fusion, secret ou dump exposé sans approbation distincte. Rapporte toute limitation ou décision bloquante.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- Reachable only when you allow it: the portal answers only while the owner has opened the Pocket Brain screen, and signs a browser in only with a code that screen shows. The server stops by itself after 15 quiet minutes (D-042).
- No cloud, no pings: the firmware serves the page from its own flash and adds no outside address; the page asks nothing of any other host.
- Plain Markdown on your card: the portal on the reader writes the same bytes as on the computer; a replaced or removed note is kept on the card, outside the notebook.
- The device works on its own: reading, Pocket Habit and the agent server keep working as in RC5; the portal is one more entry on a screen that already exists.
- The reader is never touched without the owner's word for that exact action: this loop compiles and checks files, and stops there.

## Decisions
### Confirmed by the user — requirements
- **Device safety:** No flash, no physical backup, no erase, no reset, no eFuse, no unlock, no hardware or privileged system change, no GitHub Release, no merge, no secret or dump exposed. Compiling is allowed. — Owner's words of 2026-12-18.
- **What installable may mean in this loop:** A release folder is called installable only when the build and the Hub's checks pass. Running on a reader is not claimed. — Owner's words: « Ne prétends pas que RC6 est installable tant que build et contrôles ne le prouvent. »
- **Portal design (D-040 to D-045):** HTTPS with the reader's certificate, a code shown on the reader, one session, 15 quiet minutes, the page as one file in the firmware, replace only the revision read and keep the replaced version. — Owner's answers of 2026-12-17.
- **Partition table (D-016):** The reader keeps its own partition table; a release writes only the app image at 0x10000. — Accepted by the owner on 2026-12-16.
- **Release manifest (D-060) and update procedure (D-063):** The release folder carries the manifest pocket-brain-firmware/1 made and checked by the Hub's code; the real install is the Hub stream's four-phase procedure, each phase on the owner's word. — D-063 approved by the owner on 2026-12-17; D-060 built in Loop 018 at his request. This loop uses them unchanged.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Version and name (D-051):** RC6 is firmware 0.7.0, tag rc6, upgrade_from rc5, and the build date in the image moves to 2026-12-18. — The Hub's audit and tests already expect 0.7.0 and rc5 as the starting point.
- **The page in flash (D-052):** The gzip file of the page is committed next to the page and a test proves it unpacks to the page byte for byte; the build embeds those bytes and the two policy hashes computed from the page. — Compressing at build time would make the image depend on the zlib installed; committed bytes make the same image everywhere.
- **The portal on the reader's screen (D-053):** The portal is an entry of the Pocket Brain screen, on the same server as the agents: code in large type, QR code of the address with the code after #, time left, disconnect. — One server and one TLS connection exist; a second screen would need a second server the reader has no memory for.
- **Idle stop on the reader (D-054):** After 15 minutes without a signed-in request, an agent call with a valid token or a key press, the Pocket Brain screen closes as it does when the owner leaves it: server off, Wi-Fi off. — D-042 decided the timer; this is its wiring. It changes RC5's behaviour, where the server ran as long as the screen stayed open.

### Assumed — revisit if the environment says otherwise
- **The portal as delivered (D-046 to D-050):** The firmware is built with the portal as Loop 016 delivered it, the trash and the kept versions included. One constant in the firmware turns the trash off without touching the rest. — The owner asked to integrate « le portail Web RC6 déjà livré » and has not answered D-046 to D-050. Nothing is installed in this loop, so he can still refuse before any reader sees it.
- **Where the two streams meet:** An integration branch merges the Hub stream into the portal stream; this loop is stacked on it and its pull request shows this loop alone. No file under hub/ is edited. — The firmware needs the portal and the release tooling; neither stream is merged to main, and merging is the owner's.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- From Loop 016: the owner's answers to D-046 to D-050, D-049 first.
- From Loop 016: firmware, built only: lib/pb_portal and the page in the firmware build, routing and headers in PocketBrainService, the Web portal screen, the idle stop, a NoteRemover and the two folders on the card, the index update. This loop.
- From Loop 016, not in this loop: the page in Firefox and Safari and on a real phone; import and export in the Pocket Hub; routes specified and not built (search, move, card figures, habit configuration); a way to see and empty the trash and the kept versions; longer fuzzing.
- From Loop 016, not in this loop: everything on the reader (memory during a write, time for an export, real browsers against the single connection).
- From the Hub stream's audit (docs/rc6-readiness.md section 4): steps 1 to 3 and 5 are this loop; step 4 (measurements on the reader), 6 (merges), 7 (release-draft and publishing) and 8 (the real install) are not.
- RC5 anomalies recorded in BACKLOG item 16 (a folder listing, a wrong permission named, a tool list too wide): not picked by the owner for this loop; asked in the report.

## Scope
- Base: the merge of the Hub stream into the portal stream (branch am/pocket-brain-rc6-firmware-base), conflicts resolved by keeping both sides' additions, checked by both streams' tests. This loop's branch is stacked on it.
- A control before any change: build the firmware as it is and compare its image with RC5's published digest, so that later differences are this loop's and not the machine's.
- Build: firmware/build.sh copies lib/pb_portal; a small standard-library tool turns the page into a source file (the committed gzip bytes, checked against the page, and the two policy hashes); the generated file is part of the firmware build and of a host test.
- Server (firmware/overlay, PocketBrainService): paths under /portal go to PortalService, the rest to the agent server as before; four more request headers pass (host, cookie, x-pb-csrf, sec-fetch-site); the request header limit is raised; each door keeps its own body limit; the reader's names for the guard are pocketbrain.local and its current address, with the port; the firmware version is shown to a signed-in client; status lines for the portal's answers.
- Card (HalNoteStore): recovery of an interrupted replace before the portal reads, creates or replaces a note; the history and trash folders are made when first needed; a remover used only by the portal's delete, after the copy to the trash.
- Index (lib/pb_memory): the search index follows a note the portal wrote or removed, without a full rebuild; host tests.
- Idle stop: one timer for the whole server, fed by a signed-in portal request, an agent call with a valid token and a key press; when it runs out the screen closes the way it does when the owner leaves.
- Screen (PocketBrainActivity, touch and keys): a Web portal entry; the sign-in code in large type and as a QR code of the address; the time left; who is signed in or not; disconnect. English and French strings through the existing strings patch; the patch scope check still passes.
- Version 0.7.0 and the build date; nothing else changes in the agent server's behaviour.
- Simulator: pbsim can serve the very bytes the firmware embeds (the gzip page with its policy), and the browser test and the curl script run against that.
- Audit, written down: libraries and SDK options the portal needs and whether any is new; the partition table and the offsets a release relies on; flash by section and static RAM, before and after; the request header and body limits; what cannot be known without a reader.
- Release folder: PB_RELEASE_UPGRADE_FROM=rc5 firmware/release.sh rc6 on a clean commit; the Hub's verify-release and import-release on it, in a scratch data folder; SHA256SUMS; a second build in another folder gives the same bytes; CI builds the rc6 folder as a workflow artifact (never a GitHub Release) and its image digest is compared with the local one.
- Documents: a new docs/rc6-firmware.md (what RC6 is, the audit, the artifact, how to verify it, what is unknown, what the Hub needs to know); docs/web-portal.md, firmware/README.md, docs/rc6-readiness.md and docs/firmware-releases.md brought up to date where a fact changed; DECISIONS, STATUS, BACKLOG, ARCHITECTURE, the tracker; devlog and report.
- Coordination with the Hub stream: a note in the Second Brain and the documents above; what changes for the Hub (an RC6 folder now exists, its card « Not a firmware yet » is out of date) is said, not done.

## Out of scope
- Any command to the reader: flash, backup, erase, reset, bootloader, serial port, eFuse, unlock. No pio upload, no esptool, no device monitor.
- Publishing a GitHub Release, running the release-draft workflow, creating a tag, merging any pull request, changing a GitHub setting.
- Editing any file under hub/, or the Hub stream's branches and worktree. Starting or steering another session.
- Measurements on the reader: free memory with the portal, time per request, TLS session tickets or keep-alive, real browsers against the single connection. The server's TLS settings stay as in RC5.
- New portal features: search, move, card figures, habit configuration, emptying the trash, a rendered view of a note.
- The RC5 anomalies of BACKLOG item 16, unless the owner picks them.
- Firefox, Safari and a real phone.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the CrossPoint tree at the pinned commit for the card and screen interfaces the overlay uses (directory creation, remove, rename, QR drawing, translation files) before writing against them. Read the SDK headers actually installed for the request header limit and the app description, instead of trusting memory.
- **Plan:** Order: control build, library and host changes with their tests, the generated page file, the server, the card, the screen and strings, the first portal build, sizes, the release folder, CI, documents.
- **Build:** Small commits by layer; the firmware is compiled after each layer that it compiles. No file under hub/ is edited; if a Hub test fails because of this loop, stop and report it instead of editing the test.
- **Validate:** Every figure in a document is read from a build log or a command output of this loop. Compare digests: control against RC5, local against CI, first against second build.
- **Document:** Each claim marked established, hypothesis or unknown, with its source. A coordination section for the Hub stream in docs/rc6-firmware.md and a note proposed to the Second Brain.

## Acceptance criteria
- [ ] Experience: On the reader, as designed and not tried: from the Pocket Brain screen, the Web portal entry is one choice away; the screen then shows the code in large type and a QR code, and a phone that scans it opens the page signed in, with no typing.
- [ ] Experience: The reader's screen always says whether someone is signed in and how long the portal stays open, and offers to disconnect.
- [ ] Experience: The owner never types an address with a port by hand unless he wants to: the QR code carries it.
- [ ] Experience: On the computer: one command builds the release folder, one command verifies it with Pocket Hub, and each prints the digest to compare.
- [ ] Control: the firmware built from the merged tree before any change has the same SHA-256 as RC5's image (38d2d568…6cac26), or the report says it does not and why.
- [ ] firmware/build.sh builds the firmware with the portal; the image is an ESP32-S3 app image under 6,553,600 bytes; its size, the size of each section and the static RAM are recorded next to the control's.
- [ ] Two builds of the same commit in two folders give the same image bytes; the image built by CI has the same SHA-256 as the local one, or the report says which input differs.
- [ ] firmware/release.sh rc6 on a clean commit makes a folder whose manifest says format pocket-brain-firmware/1, tag rc6, version 0.7.0, offset 0x10000, upgrade_from rc5, with provenance; python -m pocket_hub verify-release passes every check on it; import-release keeps it in a scratch data folder; sha256sum -c SHA256SUMS passes.
- [ ] The page in the firmware is the page of the repository: the embedded gzip bytes unpack to lib/pb_portal/web/portal.html byte for byte, and the embedded policy equals the one page_from_html computes. A changed page without a regenerated gzip fails a test.
- [ ] The simulator serving the embedded bytes passes the curl script and the browser test (89 checks or more), the gzip answer included.
- [ ] Host tests pass under ASan and UBSan, the new ones included: the index follows a written and a removed note; make e2e, make lint, make tidy, make format-check, make scan and make site pass; the Hub's tests pass unchanged.
- [ ] The patch scope check passes and no overlay file replaces a CrossPoint file; the firmware compiles with warnings as CrossPoint builds them.
- [ ] With the trash constant off, the firmware still builds and the session does not list delete (compiled, or shown by a host test of the same wiring).
- [ ] CI is green on the draft pull request, the rc6 folder is a workflow artifact, and no GitHub Release, tag or merge was made.
- [ ] git shows no change under hub/ against the Hub stream's head.
- [ ] The report separates what a build proves from what only a reader can show, lists every limit and every decision waiting for the owner, and never says RC6 runs.
- [ ] Real use: the product used the way its user will use it (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/022-mission.md` and the report as `loops/022-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-022.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- A firmware that compiles is not a firmware that works: nothing here runs on a reader. The first run may show a crash, a memory shortage or a screen that reads badly.
- Internal RAM: one TLS handshake needs about 45 KB of it and RC2.1 had 88 KB free with the server running. The portal's objects and a larger header buffer take some; how much is free on the reader is unknown until measured.
- One connection at a time: browsers open several. The page was written for it, but Chrome, Firefox and Safari against the real reader are untried.
- The idle stop changes RC5's behaviour for agents too: a paired agent that is quiet for 15 minutes finds the server off.
- The strings patch touches CrossPoint's translation files; a wrong regeneration breaks the build or the patch scope check.
- The Hub stream may move on while this loop runs; the base merge is taken at its commit b8f16b6 and a later rebase may be needed.
- Reproducibility across machines depends on the same PlatformIO core and packages; a difference between CI and the computer would show as a different digest and has to be explained, not hidden.
- The app description inside the image comes from the prebuilt Arduino libraries and says the same in every release so far; if it cannot be set safely, the Hub cannot read the version from the image and must rely on the manifest.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/022-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-022"
}
```
