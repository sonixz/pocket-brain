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
    - **RC5 is installed (2026-12-17, on the owner's go).** It is what logs: the Today page, tap to log with Undo, both routines with pain, timed sessions, a plain Trends page and the storage format (D-032). Next: the owner's checks on the device, listed in [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §15.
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
17. **RC6 web portal, after Loop 014** (the owner allowed a first mission on 2026-12-17: analysis, specification and host-tested parts only). Each step is its own loop and needs its own go.
    - **Done in Loop 014:** the four specification documents, `lib/pb_portal`, the portal in `pbsim`, the contract files, the curl and browser checks. Against the scoping list of D-034 this covers M2 (shared core and API on `pbsim`) and the validator of M3, with three differences to confirm: revisions (SHA-256) and a kept copy instead of one write lock (D-043); the contract as a document plus replayable exchanges instead of an OpenAPI file (D-045); the API under `/portal/api/v1/`, not `/api/v1/`.
    - **Answered by the owner on 2026-12-17:** D-040 to D-045 are confirmed as recommended, through the five questions of `loops/014-report.json`: the browser's certificate warning is accepted, the page lives in the firmware, the portal may replace notes (Pocket Habit notes included) for the revision that was read with the replaced version kept, 15 quiet minutes, one session and one API. His words are in [DECISIONS.md](DECISIONS.md). They confirm the design; they are not read as a go for the steps below.
    - **Next, host only:** the portal's real page against `pbsim` (M4): notes, editor, import with its summary, export built in the browser, Pocket Habit history and correction through a form; the routes specified and not built (habit summary, search, trash, move, card info); fuzzing of `check_note` and of the request path; an emptying and a restore for `.pocketbrain/history/`.
    - **Then, firmware built only (M5):** `lib/pb_portal` in `firmware/build.sh`, routing and four headers in `PocketBrainService`, `max_req_hdr_len` at 2,048, the Web portal screen with its QR code, the idle stop, the index update, `.tmp` recovery before a replace, the page in flash with its policy hash. Size against the gate measured by the build.
    - **Then, on the reader, each with its own authorisation:** RAM during a 64 KB write, time per request with and without TLS session tickets or keep-alive, Chrome, Firefox and Safari (computer and phone) against the single connection, their header sizes, the `.local` name on a phone.
    - **Not planned:** any use of the portal to update or flash the reader; any access from outside the home network.
