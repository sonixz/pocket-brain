# Loop 016 — RC6 web portal: the page, import and export, Pocket Habit history and correction (host only) · Pocket Brain

> Mission rendered by loop0 · 2026-12-17 · save as `loops/016-mission.md` before building
> Project: `pocket-brain` · Loop: `loop-016` · Repository: existing — inspect before changing · Size: large

## Objective
Build the portal's real page and prove it on a computer against the simulator: notes and their editor, import and export, Pocket Habit history and correction. Import and export work in the reader's own portal with no Desktop Hub, and their formats are written down, with replayable example files and a reference checker, so that the Desktop Hub can offer the same import and export with compatible files. Define and test the formats, the validation, the preview before an import, the backup, the protections against overwriting and the permissions. Nothing is installed: no firmware file changes and no command is sent to the reader.

## Context
- Loop 014 (pull request #10, draft) built lib/pb_portal on the host: sign-in by a code shown on the reader, one session, request guard, note check, routes for session, notes list/read/write and import check, served by pbsim. Only a test page exists.
- The owner confirmed D-040 to D-045 on 2026-12-17: HTTPS with the reader's certificate, the page as one file in the firmware, replace only for the revision read with the replaced version kept, 15 quiet minutes, one session and one API for the browser and the Desktop Hub.
- His first request for RC6 (Brain note « RC6 : portail Web local et import/export ») names the formats: Markdown, JSON/CSV and an archive, with strict validation of imports, protection of files and compatibility with RC4 and RC5 notes.
- A real need was recorded the same day: after RC5 was installed, test entries made under RC4 counted in the wrong day, and neither the reader nor an agent can correct or remove an entry.
- Two other work streams run in parallel and are not to be touched: the Desktop Hub (hub/, Loop 013, pull request #9) and its page (Loop 015, pull request #11). They use D-034 to D-038 and loop numbers 013 and 015. Their backlog lists « M3 · Import and export (format, validator, fuzzing, RC4 and RC5 notes) » as not started.
- The Hub's page is tested by Node's built-in runner for its logic and by an optional headless browser; it speaks English and French. This loop follows the same way of testing a page.
- The page is served under the policy of Loop 014: one inline script and one inline style named by their SHA-256, requests to the reader only, no framing. The reader serves one connection at a time.

## Request (user’s words)
> « Feu vert explicite du propriétaire pour mission 2 RC6: construire et tester sur ordinateur l'interface portail ESP32 (notes, éditeur, import ET export, historique/correction Pocket Habit), sans toucher au firmware ni au lecteur. Exigence supplémentaire: import/export disponible directement dans portail ESP32, indépendant du Pocket Hub, et également import/export dans Pocket Hub (à coordonner avec agent A, contrats de formats compatibles). Définir formats, validation, aperçu, sauvegarde, protections contre écrasement et permissions; tests simulateur et documentation. Branche/worktree séparé, PR brouillon, aucune fusion ni flash. Respecte intégrations existantes. » (2026-12-17)

## The promise — mandatory
The product's promise makes these mandatory. They are in scope even if the loop is small.

- No cloud, no pings: the page asks nothing of any other host (no font, no library, no statistics). Checked in a real browser.
- Plain Markdown on your card: an export holds the notes byte for byte under their own paths, readable without Pocket Brain; an import stores exactly the bytes it was given.
- Reachable only when you allow it: every new route needs the signed-in session of Loop 014; nothing new is reachable signed out or from another site.
- The device works on its own: nothing here changes what the reader's screens or agents do; the portal only adds a way in for the owner.

## Decisions
### Confirmed by the user — requirements
- **Device safety:** No firmware file and no reader command in this loop; branch apart; draft pull request; no merge, no flash. — Owner's words of 2026-12-17.
- **Import and export in two places:** Available in the reader's portal without the Hub, and in the Hub too, with compatible formats coordinated with the Hub stream. — Owner's words of 2026-12-17.
- **Design of Loop 014:** D-040 to D-045 hold: one file in the firmware, one session, replace only for the revision read with the replaced version kept, exports built by the client. — Owner's answers of 2026-12-17.

### Proposed — recommendations, not confirmed; you may revisit them with a stated reason
- **The page (D-046):** One hand-written HTML file, no build step, no dependency, English and French; its logic is tested by Node from the same file. — What is tested is what is served; the Hub's page is tested the same way.
- **Exchange format (D-047):** pocket-brain-export/1: one manifest, two containers (ZIP archive, JSON bundle), notes byte for byte under their own paths; loose Markdown accepted on import; CSV and JSON of habit history for export only. — The owner named Markdown, JSON/CSV and an archive; one manifest keeps the portal and the Hub compatible.
- **Import rules (D-048):** Preview first; never overwrite unless the note is ticked and still the revision previewed; replaced version kept; Pocket Habit notes and a habit configuration need their own tick. — The owner asked for a preview and protections against overwriting.
- **Removing and going back (D-049):** Delete moves to a trash folder; kept versions can be listed, read and restored through the portal; the portal never erases. — A correction sometimes means removing a wrong entry; a kept copy that cannot be reached protects little.
- **Pocket Habit correction (D-050):** The page sends the fields; the reader's own writer produces the day note; the save is the normal checked write. — No second writer of the format in the browser; the note stays the one the reader would have written.

### Assumed — revisit if the environment says otherwise
- **Loop number and decision ids:** This loop is 016 and its decisions start at D-046; 015 and D-036 to D-038 belong to the Hub page stream, D-039 is left to it. — Read on GitHub on 2026-12-17.
- **How the Hub stream is told:** Through the contract files in the repository and a note in the Second Brain; no file of theirs is edited and no other session is started. — The morning directive (« ne pas modifier hub/ », « ne pas démarrer d'autres agents ») is taken as still in force.

## Carried over — not finished
These items were not completed according to the previous report. They are not done.

- From Loop 014: the portal's real page against pbsim (notes, editor, import with its summary, export built in the browser, Pocket Habit history and correction).
- From Loop 014: routes specified and not built (habit summary, trash); a way to restore the kept versions.
- From Loop 014, not in this loop: firmware integration built only; anything on the reader; Firefox, Safari and phone browsers; fuzzing of check_note and of the request path; search, move and card information routes.
- From Loop 014: pull request #10 is a draft based on loop-012a and will need a rebase after pull requests #8 and #9.

## Scope
- The page: lib/pb_portal/web/portal.html, one file with one inline script and one inline style, no build step and no dependency, English and French, the reader's ink and paper look. Sign-in (code typed or carried by the reader's link), session time left, sign-out, a warning when the reader's clock disagrees with the browser's.
- Notes: list by folder with a filter, read, edit, create, save for the revision read; a conflict is shown with both versions and nothing is overwritten without an explicit choice; refusals show the reader's reason; download of one note.
- Import in the page, with no Hub: loose Markdown or JSON files, a Pocket Brain archive (ZIP) and a Pocket Brain bundle (JSON). Every candidate is checked by the reader first; a preview lists new, identical, different and refused notes; nothing is written before the owner confirms; a different note is replaced only if ticked, and only if it is still the revision seen in the preview.
- Export in the page, with no Hub: the whole notebook or one folder, with or without Pocket Habit notes, as a ZIP archive or a JSON bundle built in the browser, each with a manifest of paths, sizes and SHA-256; Pocket Habit history as CSV and JSON.
- The exchange format, shared with the Desktop Hub: docs/exchange-format.md, example files with expected verdicts under test/fixtures/exchange/, and a reference reader, writer and checker in Python's standard library (tools/pbexchange), so that both sides can prove they agree. hub/ itself is not edited.
- Pocket Habit: history by day from a new route that reuses the reader's own history builder; a day view listing the notes that make up that day; correction of the day note through a form whose text is produced by the reader's own writer, then saved by the normal checked write.
- Removing and going back: a delete that moves a note to a trash folder and never erases; a list of the versions the portal kept (replaced or trashed), reading one, restoring one by a normal write.
- New routes in lib/pb_portal, each with host tests, contract exchanges under test/fixtures/portal-api and curl steps against pbsim: habits/summary, habits/day, habits/day/render, notes/delete, history/list, history/read.
- Tests: C++ unit and contract tests; the page's logic by Node from the page file itself; the reference tool's own tests; curl end to end; the page in headless Chromium against pbsim (sign-in, edit, conflict, import, export, round trip, correction, trash, restore, no outside request), with screenshots.
- Documents: the four portal documents brought up to date (routes, data, permissions table, page rules), the exchange format, decisions from D-046, ARCHITECTURE, STATUS, BACKLOG, loops/TRACKER, a devlog page with real screenshots, the report; the Second Brain journal and a contract note for the Desktop Hub stream.

## Out of scope
- Any action on the reader: flash, erase, eFuse, unlock, reset, bootloader, serial port, USB.
- Any change under firmware/, and any change to lib/pb_core, lib/pb_mcp, lib/pb_memory, lib/pb_tls or lib/pb_ui, which the firmware compiles. lib/pb_portal stays out of the firmware build.
- hub/ and the branches of the Desktop Hub streams. Import and export inside the Hub are theirs to build from the contract.
- Merging, publishing, changing a setting of the GitHub repository, starting other agents.
- Importing a CSV; a rendered Markdown preview; search, move and rename routes; emptying the kept versions (it would erase).
- Charts beyond simple bars; an OpenAPI file.
- Firefox, Safari and phone browsers: only headless Chromium is available on this computer.

## Loop contract
Follow the loop described in `LOOP.md` at the repository root: **Mission** → **Discover** → **Plan** → **Build** → **Validate** → **Document** → **Report**. If `LOOP.md` is missing, say so in your report and follow these steps anyway.

For this loop:
- **Discover:** Read the Hub branches for what they already say about import, export and page testing, without changing them. Read Pocket Habit's own writers and history builder in lib/pb_memory and reuse them; add no second reading of the format.
- **Plan:** Write the exchange format and its example files before the page's import and export code, so that the page and the reference tool are written against the same contract.
- **Build:** Keep every change inside lib/pb_portal, tools/pbsim, tools/pbexchange, test/ and the documents.
- **Validate:** Run the full host targets with BUILD on a Linux folder; run the page in headless Chromium against pbsim and keep the screenshots; check exports with the reference tool and with Python's zipfile; prove that firmware/, hub/ and the firmware's libraries did not change.
- **Document:** Propose to the Second Brain: the directive, each decision, the pitfalls, the contract note for the Desktop Hub stream, the journal and the project card update.

## Acceptance criteria
- [ ] Experience: From the link the reader shows (with its code), the owner is signed in without typing, and the code leaves the address bar.
- [ ] Experience: On a screen 390 pixels wide the page does not scroll sideways; tables scroll inside their own box; every action is reachable.
- [ ] Experience: An import writes nothing before the owner has seen the summary and pressed one button; replacing a note is a tick per note, never the default.
- [ ] Experience: Every action that changes or removes a note says what is kept and where to find it again.
- [ ] Experience: The page always shows who it talks to, how long the session has left, and a clear message when the session has ended.
- [ ] Experience: The same page in English and in French, chosen from the browser's language and changeable.
- [ ] The page is one file with exactly one inline script and one inline style, served by pbsim under the unchanged policy of Loop 014; in headless Chromium it loads with no request to another host and no policy violation; its raw and gzip sizes are measured and the gzip size is under the 64 KB budget.
- [ ] In headless Chromium against pbsim: sign-in from the reader's link, list, open, edit and save a note, create a note; the file on the simulated card holds exactly the bytes sent.
- [ ] A note changed on the card after it was opened is not overwritten: the page shows the conflict, and only an explicit choice replaces it, with the replaced version kept.
- [ ] Import of loose files, of a ZIP archive made by the reference tool and of a JSON bundle: the preview shows new, identical, different and refused; the card is unchanged before the confirmation; after it only the chosen notes are written; a note that changed after the preview is refused and reported.
- [ ] A damaged archive (wrong hash, path that leaves the notebook, duplicate path, declared size that lies, encrypted entry) is refused entry by entry with a reason, by the page and by the reference tool alike.
- [ ] Export from the page as ZIP and as JSON bundle: the reference tool validates both; Python's zipfile opens the ZIP; every note is byte for byte the card's; importing the export into an empty simulated card gives the same files.
- [ ] Pocket Habit: the history shown comes from habits/summary and equals what the reader's own builder returns for the same card (checked in the host tests); correcting a value through the form gives a note the reader's parser accepts, keeps the previous version, and the history shows the new value; the CSV has one row per day.
- [ ] Delete moves a note to the trash and it leaves the list and the habit totals; kept versions are listed, read and restored; no route erases a file.
- [ ] Each new route has host tests, contract exchanges replayed by make test and curl steps in make e2e; signed out, from another site or with an agent token, each is refused.
- [ ] The exchange format has a document, example files with expected verdicts, and a reference tool with its own tests in make test; the page's logic tests read the same example files and reach the same verdicts.
- [ ] make format-check, make lint, make tidy, make test, make e2e, make scan and make site pass; the checks of Loop 014 still pass; CI is green on the draft pull request.
- [ ] git diff against the Loop 014 branch shows nothing under firmware/, hub/, lib/pb_core, lib/pb_mcp, lib/pb_memory, lib/pb_tls or lib/pb_ui; no device command was run.
- [ ] The documents are up to date and say what is established, decided, proposed, a hypothesis or unknown; the devlog page shows real screenshots; the report is validated by loop0.
- [ ] Real use: every form and main flow done in a real browser, as a user would (not only through tests that call the code directly), with screenshots or transcripts in the devlog; what is handed to the user to use (a link, a command, a password) is tried exactly as it is written to them; if that cannot run here, the check is `not_run`, carried over and named in the summary.
- [ ] This mission is saved as `loops/016-mission.md` and the report as `loops/016-report.json`.
- [ ] The project documents listed in `LOOP.md` and their diagrams are updated wherever this loop changed what they describe.
- [ ] If the devlog standard is on: `devlog/loop-016.html` tells this loop and is linked from `devlog/index.html`.

## Risks and unknowns
- The page reads compressed archives with the browser's own DecompressionStream; an old browser lacks it. Firefox, Safari and phones are not tested here.
- Reading an archive is parsing untrusted bytes in the browser: paths, sizes and counts must be bounded before anything is shown or sent.
- The new routes cost memory on the reader: a 90-day history as JSON, a list of kept versions. Only the simulator measures them in this loop.
- Delete needs a remove in the reader's card store, which the firmware store does not offer through its interface; it is specified here and built for the host only.
- The form makes the portal a writer of the day note beside the reader's screen; the revision check and the kept version are the protection.
- The Hub stream may plan its import and export differently; the contract is proposed to it, not imposed, and hub/ is not edited.
- This branch, pull request #10 and the Hub branches all add to the shared documents and the Makefile; later merges will meet conflicts that keep both additions.
- A page written by one author in one session: its security rules (text shown with textContent, no HTML from a note) need a second reader before it ships.

## Honest reporting
The honest reporting rules in `LOOP.md` apply: a test is `passed` only if you ran it and saw it pass; anything not executed is `not_run`. Only the user accepts a loop.

## Report
Write `loops/016-report.json` (format in `LOOP.md`), starting from these values, then give the user a short summary. Do not add a status or acceptance field.

```json
{
  "schemaVersion": "loop0.report/1",
  "projectId": "pocket-brain",
  "loopId": "loop-016"
}
```
