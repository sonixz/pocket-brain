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
    - **RC5 is built (Loop 011), not installed.** It is what logs: the Today page, tap to log with Undo, both routines with pain, timed sessions, a plain Trends page and the storage format (D-032). The install needs the owner's go for that exact step; the steps are in [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) §15.
    - **After the install:** the device checks listed there, then fixes.
    - **RC6 is what reads:** the dots view and the other Trends pages, the detail page, the Guide, the journal tab and the final companion drawing.
12. **Context for an unusual period** (the owner agreed to plan it on 2026-12-16): an agent records, after the fact and through MCP, why a period was unusual: a start, an end and a reason, such as an illness or a trip. The device shows it as a mark on the trends.
    - No pause button and no recurring question: the owner refused both.
    - Today `pb_habit_log` can already save a journal text on a past date; it covers one day and the device does not show it on the trends.
    - Open: whether the marked days leave the 30-day average.
13. **The device works on its own** (the owner's rule, 2026-12-16): daily logging and reading never wait for an agent. An agent adds text, settings and context, and can do it later with a past date. Check each new feature against it. A list of work fronts set through an agent was proposed and refused for this reason; the priority of the day stays one of the good habits.
14. **Documentation and site pass** (asked by the owner on 2026-12-16, after RC5): the README, the website, screenshots, and perhaps the simulator page itself on the site.
    - **Done in Loop 012 (identity first, as the owner asked on 2026-12-17):** the README as a front page, [docs/brand.md](docs/brand.md), the mark and the images, the site with the live simulator ([docs/site.md](docs/site.md)).
    - **Done on the owner's go, 2026-12-17:** pull requests #3 to #7 merged into `main`; the description applied; GitHub Pages on and the site online at https://sonixz.github.io/pocket-brain/; « Try it in a browser » links to it.
    - **Left from that go:** the 16 topics. GitHub answered every attempt with a server error; try again, or add them by hand in the About box ([docs/brand.md](docs/brand.md#the-steps-in-order)).
    - **Waits for the owner:** the website field and the link-preview image of the About box; whether the neutral habit label stays on the public pages (he agreed that the source keeps its own label).
    - **Then:** a real photo of the reader for the front image once RC5 is on it.
    - **Proposed for a later loop:** a code of conduct, issue and pull request templates (GitHub's community profile is at 71%); the actions of the CI workflow pinned to a commit, as the site workflow's are; a first release once RC5 has been checked on a reader.
    - Loops 008 to 010 have a mission but no report file and no devlog page.
    - [STATUS.md](STATUS.md) carries rows from the first loops that later rows correct; it needs a rewrite, not more rows.
