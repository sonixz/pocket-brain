# Loop 015 — Pocket Hub, a real dashboard: navigation, identity, honest states (still simulated, still dry run) · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/015-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-015` · Repository: existing — inspect before changing · Size: large

## Objective
Turn the Pocket Hub page of pull request #9 (one plain column of forms) into a real local dashboard that is clearly Pocket Brain: a branded shell with six sections (Home, Device, Firmware, Backups, Assistant, Settings), readable status cards, an onboarding path, empty and error states, keyboard and screen-reader access, and a permanent, unmistakable display of SIMULATION versus REAL DEVICE. The page shows only what the Hub's server provides. Nothing is added that reaches hardware, USB or an AI service: what is not built is disabled and labelled as later.

## Context
- Base: pull request #9 (branch am/pocket-brain-rc6-architecture-desktop-hu, head 87856f7, CI green on Ubuntu and Windows, not merged). This loop's branch was fast-forwarded onto it on 2026-12-17 before any change; agent A's worktree was clean and its session idle.
- Pocket Hub 0.1.0 (Loop 013): Python standard library server on 127.0.0.1, key per launch, simulated devices (5 scenarios), plans with a typed phrase, dry-run executor only, hash-chained journal in memory; 43 tests. API: /api/status, /api/devices, /api/scenarios, /api/journal, POST /api/scenario, /api/plans, /api/plans/{id}/confirm, /api/plans/{id}/execute.
- The server's Content-Security-Policy forbids inline scripts and styles and any other host; two existing tests forbid external references and key-like strings in the page (including the substring « sk- » and the word localStorage).
- Identity (D-033, docs/brand.md): the mark is the Pocket Habit companion (a round face with a two-leaf sprout), liked by the owner on 2026-12-17; colours are the panel's ink, paper and page with no accent colour; the panel's grey is a checkerboard; the typeface is Ubuntu (tools/pbmock/fonts, Ubuntu Font Licence, unmodified); screens are shown in a line-drawn reader.
- Agent B (session be0e6a1e) finished Loop 014, the RC6 web portal core, on its own branch (draft pull request #10, decisions D-040 to D-045). It changes shared documents (DECISIONS, STATUS, BACKLOG, ARCHITECTURE, TRACKER, devlog index, Makefile). This loop does not touch firmware/, lib/pb_portal or the portal documents.
- Loop numbers: 013 is agent A's, 014 is agent B's; this loop is 015. Decision numbers D-036 to D-039 are free between the two ranges.
- Tools on the workstation: Python 3.12 (WSL), Node 20, headless Chromium with a Playwright module in a local virtual environment outside the repository.

## Request (user’s words)
> Mission Loop0 dédiée à la refonte UX/UI et au branding du Pocket Hub du monorepo public sonixz/pocket-brain. L'utilisateur veut un dashboard nettement plus riche, distinctif, moderne et clairement marqué Pocket Brain, en harmonie avec le site et le produit Pocket Habit, sans se limiter à une interface textuelle. Construis une vraie interface locale responsive (desktop prioritaire, mobile utilisable), identité graphique Pocket Brain (logo/wordmark si assets déjà présents, sinon proposition originale sans prétendre qu'elle est officielle), navigation structurée Accueil/Appareil/Firmware/Sauvegardes/Assistant/Paramètres, cartes d'état lisibles, onboarding, états vides et erreurs, accessibilité, affichage très explicite SIMULATION versus APPAREIL RÉEL. Montrer des données réelles seulement si backend les fournit; ne jamais faire croire que le X4 Pro est détecté quand le simulateur fonctionne. Ne pas inventer d'intégration USB ou IA opérationnelle; boutons non fonctionnels doivent être honnêtement désactivés ou explicitement indiqués à venir. Priorité à une vraie implémentation de frontend utilisable sur localhost, avec tests UI et vérification navigateur si disponible. COORDINATION: agent A f742e9aa est en train de finaliser PR #9 Hub; agent B be0e6a1e travaille sur portail ESP32. Tu es dans un worktree séparé; inspecte la branche PR #9 et établis une base stable à partir de son code Hub avant modifications; si la base n'est pas accessible, ne modifie pas les fichiers Hub concurrents et signale le blocage. Ne touche pas firmware/portail, n'écrase pas leur travail, ne fusionne pas PR, ne publie pas sur main. Documente les décisions, tests, captures si possible, résultats Loop0 et Second Brain. Aucun flash, effacement, eFuse, élévation de privilèges ou opération matérielle réelle. AUTO local, Remote Control, Brain, Document, Loop0 obligatoires. Signale tout blocage de coordination.

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- « Honest about the state » (docs/brand.md): every screen says that devices are simulated and that hardware actions are disabled; no simulated value is presented as read from a reader.
- The Hub cannot touch a reader in this version: no new code path to hardware, USB, a serial port, another process or another host; the Loop 013 guarantees and their tests stay in force.
- No key in the page: no API key field, no browser storage, no cookie read by scripts.

## Decisions
### Confirmed by the user — requirements
- **Hardware:** No executor that touches hardware; no flash, erase, eFuse, privilege elevation or real device operation in this loop. — Owner's words of 2026-12-17 in this mission.
- **Navigation:** Six sections: Home, Device, Firmware, Backups, Assistant, Settings. — Owner's words: « navigation structurée Accueil/Appareil/Firmware/Sauvegardes/Assistant/Paramètres ».
- **Simulation display:** A very explicit SIMULATION versus REAL DEVICE display; real data only when the server provides it. — Owner's words in this mission.
- **Coordination:** Stack this loop's branch on pull request #9; do not merge, do not push to main, do not touch firmware or the portal. — Owner's words in this mission.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **Identity of the Hub:** Use the existing mark, colours, typeface and drawn reader of docs/brand.md. New drawings (icons, the « Pocket Hub » lockup, the companion's states in the Hub) are this loop's proposal, not an official identity. — The mark and the look exist and were liked by the owner; the mission asks not to present a new proposal as official.
- **Meaning of the patterns:** The panel's checkerboard grey marks everything simulated; solid ink is kept for what is real. No accent colour: states are told by shape, pattern, an icon and words. — Keeps the one-bit identity, makes SIMULATION visible at a glance and does not depend on colour (accessibility).
- **Preferences:** Language and theme are kept in the page's address (after the #), never in browser storage. — The Loop 013 safety test forbids browser storage in the page; the address survives a reload and stores nothing.
- **Front-end stack:** Plain HTML, CSS and JavaScript modules served by the existing server; no build step, no dependency, no external request. — Same reasons as D-035: nothing to audit, runs as is on Windows and Linux.
- **Server changes:** Smallest additive changes only: serve the new static files, allow the Hub's own font in the Content-Security-Policy, and one read-only endpoint that gives the operation rules (expiry, backup age, sizes) so the page does not hard-code them. — The page must show only what the server provides; agent A's code keeps its behaviour and its tests.
- **UI tests:** Three layers: static checks of the page with Python's standard library; the page's logic with Node's built-in test runner; real-browser checks with Playwright, skipped where it is not installed. — The first two run in the existing CI job without a new dependency; the browser layer runs on the workstation and gives the screenshots.

### Assumed — revisit if the environment says otherwise
- **Languages:** The page is in English and in French; it follows the browser's language and can be switched in Settings. — Pocket Habit already has both languages and the owner works in French; repository files stay in English. To confirm with the owner.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- From Loop 013 (agent A, not this loop's work): the executor against a fake flasher (M7), read-only USB listing, the assistant (M8) stay later loops, each with its own go.
- From Loop 013: the journal lives in memory; a log on disk comes with the real executor.

## Scope
- hub/pocket_hub/web/: a new page shell (sidebar on desktop, compact navigation on a phone), six sections, design tokens from docs/brand.md, the Ubuntu typeface served locally, icons and the companion as inline drawings, light and dark themes.
- SIMULATION versus REAL DEVICE: a permanent strip in every section, a source comparison in Device, a simulated tag and the checkerboard pattern on every simulated card; an « unknown source » state that claims nothing if the server ever reports another source.
- Home: status cards (reader, firmware, backups, Hub), an onboarding path whose progress comes from the server's journal, the journal with its chain check, and what comes later (not built).
- Device: scenario picker, a drawn reader per simulated device with its state, the values and where they come from, empty and busy states, the real-device slot disabled and explained.
- Firmware and Backups: the Loop 013 plan, phrase and dry-run flow as guided steps with an expiry countdown, example values marked as made up, field-level errors, refusals in plain words; lists of real backups and firmware files shown as empty with the reason.
- Assistant: not built, said plainly; a disabled composer; what it will and will not do. Settings: language, theme, the Hub's facts from the server, security facts.
- Errors: Hub stopped, key no longer valid, refusals, expired plan, loading states.
- Accessibility: landmarks, skip link, focus management, labels and descriptions on every field, live announcements, reduced motion, no information by colour alone, contrast checked.
- Server: static file map, font-src in the CSP, GET /api/rules; version 0.2.0. The two Loop 013 tests that read the page's files are widened to every served file.
- Tests: static page checks and API tests (Python), logic and string tables (Node, through the same unittest command), browser checks at 1280 and 390 pixels with screenshots (Playwright, optional).
- Documents: hub/README.md, ARCHITECTURE (Hub section), DECISIONS (D-036 to D-038), docs/brand.md (the Hub's use of the identity, as a proposal), STATUS, BACKLOG, README, TRACKER, devlog/loop-015.html with screenshots, loops/015-report.json. Second Brain: directive, decisions, journal, project card update.

## Out of scope
- Any action on a device: flash, erase, eFuse, restore, reset, serial port, real USB enumeration. Does not break the promise: the page says so and offers only dry runs.
- A real executor, a fake flasher, a log on disk (mission M7). The page shows the dry run only and says it.
- An assistant, an AI provider call, an API key anywhere. The Assistant section says it is not built.
- firmware/, lib/pb_portal, the RC6 portal documents (agent B) and any merge, push to main, release or site publication.
- Persisting preferences or the journal on disk. Said in Settings and Home.
- Running the browser checks in CI (needs a browser download in the workflow): proposed for a later loop; they run on the workstation in this loop.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Inspect pull request #9 and fast-forward this branch onto it; read the other agents' sessions and branches before choosing loop and decision numbers.
- **Validate:** Launch the Hub with the printed link and drive every section in a headless browser at 1280 × 800 and 390 × 844, light and dark, English and French; keep the screenshots in devlog/img/loop-015/. Stop the Hub while the page is open and check the error state; restart it and check the invalid-key state. Run the test suite on WSL and with the native Windows Python if it is reachable; otherwise mark it not_run.
- **Document:** Say in every document what is proposed and what the owner confirmed; list the coordination points for agents A and B (files touched in common, numbers taken).

## Acceptance criteria
- [ ] Experience: From the printed link, the first screen shows without scrolling on a 1280 × 800 window: the Pocket Brain mark and the name Pocket Hub, the six sections, the word SIMULATION, and the state of the reader, the firmware, the backups and the Hub.
- [ ] Experience: At any moment and in every section, one glance tells whether the page shows a simulation or a real device; with the simulator on, nothing on the page says or suggests that an X4 Pro is detected.
- [ ] Experience: A first-time user is told in three short points what the Hub is, and can rehearse a backup from Home in at most 4 actions (open the rehearsal, make the plan, type the phrase, run the dry run) without typing a digest.
- [ ] Experience: Every control that does nothing yet is visibly disabled and says « later » with one sentence of why; none looks like a working button.
- [ ] Experience: Every section can be reached and every flow completed with the keyboard alone; focus is always visible; moving to a section moves the focus to its title.
- [ ] Experience: On a 390-pixel-wide phone screen every section is usable: no horizontal scrolling of the page, touch targets at least 44 pixels high.
- [ ] Experience: When the Hub is stopped or its key is no longer valid, the page says so in plain words and says what to do; it never shows stale data as current without a warning.
- [ ] The page served by `python -m pocket_hub serve` has the six sections, each reachable by its own address (#/home, #/device, #/firmware, #/backups, #/assistant, #/settings), and a reload stays on the same section.
- [ ] The exact sentence « Hardware actions are disabled in this version. » and the word SIMULATION are visible in every section while the server reports simulated devices.
- [ ] With the « none » scenario the page says that no simulated reader is present and that a real reader plugged in would not appear either; it never says a reader is connected.
- [ ] No element of the page states or implies that a value was read from a reader: every simulated value carries a simulated mark, in the card and in the details.
- [ ] A backup rehearsal can be completed from Home with the keyboard alone, and the onboarding path then shows its steps as done from the journal's entries.
- [ ] A refused request (for example a flash without a backup) shows the server's reason next to the form and is listed in the journal; an expired plan is announced and cannot be run.
- [ ] Controls that are not built (USB detection, file pickers, the assistant's composer) are disabled in the page's markup and carry a visible « later » label.
- [ ] Stopping the Hub makes the page show a « not answering » state; a restarted Hub makes it show the « key no longer valid » state.
- [ ] The page makes no request to another host and loads no inline script or style; the existing safety and server tests pass, widened to all served files.
- [ ] Switching language (English, French) and theme (auto, light, dark) works without a reload, survives a reload and stores nothing in the browser.
- [ ] Text contrast is at least 4.5:1 in light and dark themes, measured; every form field has a label; every image or icon that carries meaning has a text alternative.
- [ ] At 390 pixels wide no section scrolls sideways and every interactive element is at least 44 pixels high (measured in the browser).
- [ ] `make hub-test`, `make hub-lint` and `make hub-format-check` pass; `make scan` passes; the C++ host tests are untouched.
- [ ] Screenshots of the real page (desktop and phone, light and dark) are in the devlog, and the devlog says the devices in them are simulated.
- [ ] Real use: every form and main flow done in a real browser, as a user would (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/015-mission.md` and the report as `loops/015-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-015.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- Two other branches change the same shared documents: merge conflicts in DECISIONS, STATUS, BACKLOG, TRACKER and the devlog index are likely and are listed for the owner.
- Pull request #9 may still change: this branch would then need a rebase; server changes are kept small for that reason.
- A richer page could oversell: every card is checked against what the server really returns.
- The Ubuntu typeface is one megabyte and must stay byte-identical to the repository's copy (licence); a test compares the two files.
- The browser checks do not run in CI in this loop; a regression of the layout would be seen only on the workstation.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/015-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-015"
}
```
