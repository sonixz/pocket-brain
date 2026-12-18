# Backlog · Pocket Brain

In order. Items need the owner's go before they start. Device writes need a new explicit authorisation for that exact action. Done items are in [loops/TRACKER.md](loops/TRACKER.md); the gates are in [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §6.

1. **Owner decision:** confirm D-015 to D-026, D-027 is accepted. D-016 is accepted. Also still open: D-002 (MIT), D-009 (GPLv3 binary), D-011 to D-014.
2. **RC2 fix:** the Pocket Brain screen needs touch targets (Pair, Approve, Deny) and visible hints on the X4 Pro; RC1 needs the power double-click set to Confirm. Also: fold accented letters in capture file names (« Décisions » gives `d-cisions`).
3. **RC1 first run** (RC1 installed and booted on 2026-12-16): Pocket Brain screens, pairing with `tools/pb-pair.sh`, a search from Claude Code, and measures (TLS heap, key generation time, index time).
4. Recovery path: confirm, without a write, whether holding the Left button (GPIO0) at power-on enters download mode. Needs its own authorisation, because it resets the device.
5. Measure the index size and build time for 1 000 synthetic notes on the host; on the device after the first install.
6. Tunnel: validate the chain with the official `tunnel-client` on the computer; then an on-device HTTPS loop for the prototype message layer (D-014); validate fixtures against `openapi.json` in CI.
7. Dependabot PRs #1 (`actions/checkout` 4 → 7, CI green) and #2 (`gitleaks-action` 2 → 3, CI red on an old base, needs a rebase); owner to merge or close.
8. `C:\Backup` closed to other local accounts (recommended, owner).
9. V2: compact semantic index on microSD; embeddings and PARA classification by a remote API or the Second Brain archivist.
10. EPUB and Calibre (CrossPoint already reads EPUB); BLE keyboard.
11. **Pocket Habit on the device (RC5, then RC6):** the Loop 010 design ([docs/pocket-habit-ui.md](docs/pocket-habit-ui.md)) on the reader.
    - **RC5 is installed (2026-12-17, on the owner's go).** It is what logs: the Today page, tap to log with Undo, both routines with pain, timed sessions, a plain Trends page and the storage format (D-032). The owner says it works well (2026-12-17); his item-by-item checks of [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §15 are not reported yet. Open anomalies: item 16.
    - **After the install:** the device checks listed there, then fixes.
    - **RC6 is what reads:** the dots view and the other Trends pages, the detail page, the Guide, the journal tab and the final companion drawing.
12. **Context for an unusual period** (the owner agreed to plan it on 2026-12-16): an agent records, after the fact and through MCP, why a period was unusual: a start, an end and a reason, such as an illness or a trip. The device shows it as a mark on the trends.
    - No pause button and no recurring question: the owner refused both.
    - Today `pb_habit_log` can already save a journal text on a past date; it covers one day and the device does not show it on the trends.
    - Open: whether the marked days leave the 30-day average.
13. **The device works on its own** (the owner's rule, 2026-12-16): daily logging and reading never wait for an agent. An agent adds text, settings and context, and can do it later with a past date. Check each new feature against it. A list of work fronts set through an agent was proposed and refused for this reason; the priority of the day stays one of the good habits.
14. **Documentation and site pass** (asked by the owner on 2026-12-16, after RC5): the README, the website, screenshots, and perhaps the simulator page itself on the site.
    - **Done in Loop 012 (identity first, as the owner asked on 2026-12-17):** the README as a front page, [docs/brand.md](docs/brand.md), the mark and the images, the site with the live simulator ([docs/site.md](docs/site.md)).
    - **Done on the owner's go, 2026-12-17:** pull requests #3 to #7 merged into `main`; the description and the 16 topics applied; GitHub Pages on and the site online at https://sonixz.github.io/pocket-brain/; « Try it in a browser » links to it.
    - **Waits for the owner:** the website field and the link-preview image of the About box ([docs/brand.md](docs/brand.md#the-steps-in-order)); whether the neutral habit label stays on the public pages (he agreed that the source keeps its own label).
    - **Then:** a real photo of the reader for the front image, now that RC5 is on it.
    - **Proposed for a later loop:** a code of conduct, issue and pull request templates (GitHub's community profile is at 71%); the actions of the CI workflow pinned to a commit, as the site workflow's are; a first release once RC5 has been checked on a reader.
    - Loops 008 to 010 have a mission but no report file and no devlog page.
    - [STATUS.md](STATUS.md) carries rows from the first loops that later rows correct; it needs a rewrite, not more rows.
15. **Desktop Hub (Pocket Hub) and RC6** (the owner's go of 2026-12-17: the Hub first; the order is proposed, D-034). Each step is its own loop and needs its own go; none touches the device unless the owner authorises that exact action.
    - ~~L013 · Hub base~~: done in Loop 013 (simulated devices, dry run only).
    - ~~L015 · The Hub's page as a dashboard~~: done in Loop 015 (six sections, SIMULATION said everywhere, English and French; D-036 to D-038). Left from it, each small:
        - **the display, worked on further** (the owner, 2026-12-17: « on va travailler un peu son affichage, tout, mais le style est là »): the style is confirmed (D-038); what changes in the display is his to say;
        - the two languages are still an assumption (D-037);
        - a run in Firefox; a pass with a real screen reader (NVDA or Orca); Node.js on the Windows side of the development machine, so that the page's logic tests run there too (the rest ran there: 83 tests);
        - the browser tests in CI, if a 150 MB Chromium per run is worth it;
        - the three other moods of the face are drawn from the reader's numbers by hand: generate them from `tools/brand/mark.py` as the mark is;
        - **found in Loop 015, not fixed:** the Hub measures a plan's five minutes and a backup's age with the time of day (`time.time`). On the development machine that clock was seen jumping by 62 seconds and back every five seconds; a plan can then expire a minute early or late. The page's countdown no longer depends on it; the Hub's own expiry should use a steady clock, and keep the time of day for the journal only;
        - ~~when a real device source arrives~~: done differently in Loop 017 (D-039): the real ports have their own card and address, so `sourceMode` and the bench did not change; the list is read on a click, not on a timer.
    - **M7 · Backup, restore and flash in the Hub, against a fake flasher**: the executor that would call esptool, tested only against a stand-in; a real run is a separate authorisation.
    - ~~L017 · Real, read-only USB listing on Windows~~: done in Loop 017 (D-039): COM ports and USB ids from the registry, careful names, no port opened, apart from the bench. Left from it:
        - ~~seen with the reader plugged in~~: done by the owner on 2026-12-17 (COM7, `303A:1001`, « Possibly your X4 Pro »);
        - the Linux side (`/sys/class/tty/*/device`, read-only), never opening a port;
        - a USB device without a COM port (a reader in a mode that makes no serial port) is not seen: SetupAPI would see it, at the cost of `ctypes` (refused in D-039 for now);
        - whether a port is held by another program, and the reader's mode and firmware: only by opening the port, which needs its own decision.
    - ~~L018 · Firmware releases and the update assistant, non-destructive~~: done in Loop 018 (D-060 to D-063). Left from it:
        - ~~the owner's approval of the real procedure~~: approved on 2026-12-17 (D-063);
        - ~~the executor, native Windows, the release-draft workflow~~: built in Loop 019 (D-064 to D-066), not run. Left: install esptool on Windows and run `hardware identify`, then `backup`, then `flash`, each on the owner's go; the page showing the real phases (later); restore in the Hub (not planned);
        - ~~a backup workflow from the page~~: built in simulation in Loop 020 (D-067). Left: the real reader from the page (a listed port and the real runner, on the owner's go); ~~choosing and installing a GitHub RC from the page~~: built in simulation in Loop 021 (D-068), with a mandatory kept backup; RC6 waits for its firmware integration (docs/rc6-readiness.md §4);
        - Hub-side backups: a « Backups » list of real dumps with their SHA-256, `flashimg` checks shown in the page;
        - the server's « found » words are English in the French page (the update checks);
        - signatures on releases (D-060 alternatives), if the trust in GitHub's HTTPS is not enough.
    - **M8 · The Hub's assistant (MCP client, OpenAI)**: stopped by the owner on 2026-12-17 in favour of L018; not started, nothing kept.
    - **M2 · Shared core for the RC6 portal** on the host: one write lock for the screen, MCP and the web; ETag; an OpenAPI description; `/api/v1` served by `pbsim`.
    - **M3 · Import and export** (format, validator, fuzzing, RC4 and RC5 notes).
    - **M4 · The portal's web interface** against `pbsim` (notes, Pocket Habit, statistics).
    - **M5 · The portal in the firmware**, built only (flash margin about 815 KB after RC5, internal RAM for a second TLS session to measure).
16. **RC5 anomalies still open** (recorded, not fixed; read-only checks on 2026-12-17 by the Loop 001 session, Brain journals « RC5 habit access over MCP and Today date issue » and « retour de PY sur RC5 »; nothing on the reader was touched in Loop 013):
    - **The day that « did not reset »** (cause established): entries made on the evening of 2026-12-16 under RC4 carry the date 2026-12-17, because the reader's clock had no time zone and ran on universal time (five hours ahead of Québec). Pocket Habit sums every entry of the current date; it resets nothing. Gaps it shows: nothing warns that the time zone is not set; an entry already written cannot be corrected from the reader or by an agent (Undo covers only the taps since the screen opened). The owner decides what to do with the test entries of the 17th.
    - **`pb_list_notes` on the folder `Areas/Habits`** answers « No notes » even with the habits permission, while the folder `Areas` lists the habit notes (seen on the reader; cause not yet read in the code).
    - **Wrong permission named**: a call refused for lack of the habits permission says « this token is read-only … allow write access » (established in `lib/pb_mcp/src/server.cpp`, the same message for every missing scope).
    - **Tool list too wide**: a pairing with habits and without write is offered `pb_habit_log` and `pb_habit_setup`; the call itself is refused without write (host test), not tried on the reader.
    - The fixes are a firmware loop (RC5.1 or folded into RC6) when the owner picks it; a new install needs his go for that exact step.
17. **RC6 web portal, after Loop 014** (the owner allowed a first mission on 2026-12-17: analysis, specification and host-tested parts only). Each step is its own loop and needs its own go.
    - **Done in Loop 014:** the four specification documents, `lib/pb_portal`, the portal in `pbsim`, the contract files, the curl and browser checks. Against the scoping list of D-034 this covers M2 (shared core and API on `pbsim`) and the validator of M3, with three differences to confirm: revisions (SHA-256) and a kept copy instead of one write lock (D-043); the contract as a document plus replayable exchanges instead of an OpenAPI file (D-045); the API under `/portal/api/v1/`, not `/api/v1/`.
    - **Answered by the owner on 2026-12-17:** D-040 to D-045 are confirmed as recommended, through the five questions of `loops/014-report.json`: the browser's certificate warning is accepted, the page lives in the firmware, the portal may replace notes (Pocket Habit notes included) for the revision that was read with the replaced version kept, 15 quiet minutes, one session and one API. His words are in [DECISIONS.md](DECISIONS.md). They confirm the design; they are not read as a go for the steps below.
    - **Done in Loop 016** (the owner's go of 2026-12-17 for a second mission, on a computer only): the portal's page against `pbsim` (M4): notes, editor, conflicts, import with its preview, export built in the browser, Pocket Habit history and correction through a form, kept versions and their restore; the routes for the habit history, the trash and the kept versions; the exchange format with its reference tool and example files. Proposed as D-046 to D-050, **waiting for the owner**.
    - **For the Pocket Hub's work stream:** import and export in the Hub from [docs/exchange-format.md](docs/exchange-format.md) §9, checked against `test/fixtures/exchange/` and against archives made by the portal's page. Not started; nothing under `hub/` was touched from the portal's stream.
    - **Next, host only:** the page in Firefox and Safari and on a real phone, against `pbsim`; a rendered view of a note, if wanted (D-046 leaves it out); search, move and card figures (specified, not built); a way to see the size of the trash and of the kept versions, and to empty them (D-049 leaves the portal unable to erase); longer fuzzing of the page's ZIP reader, of `check_note` and of the request path; a read-only session.
    - **Then, firmware built only (M5):** `lib/pb_portal` in `firmware/build.sh`, routing and four headers in `PocketBrainService`, `max_req_hdr_len` at 2,048, the Web portal screen with its QR code, the idle stop, the index update, `.tmp` recovery before a replace, a `NoteRemover` for the card and the two folders under `.pocketbrain/`, the page in flash with its policy hash. Size against the gate measured by the build.
    - **Then, on the reader, each with its own authorisation:** RAM during a 64 KB write, time per request with and without TLS session tickets or keep-alive, Chrome, Firefox and Safari (computer and phone) against the single connection, their header sizes, the `.local` name on a phone.
    - **Not planned:** any use of the portal to update or flash the reader; any access from outside the home network.
