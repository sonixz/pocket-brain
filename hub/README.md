# Pocket Hub

The Desktop Hub of Pocket Brain: a page on your own computer (Windows or Linux) to see the reader and, in later versions, to back it up, restore it and install a firmware on it with your confirmation at every step.

**This version (0.2.0, Loop 015) never touches a device.** The readers it shows are simulated, and the only way to "run" an operation is a dry run that lists the steps it would take. The page says so in every section, in a strip that never leaves the screen.

![The Home section: a strip that says SIMULATION, four cards, the first steps and three things to know](../devlog/img/loop-015/home-1280.png)

## Run it

Needs Python 3.10 or newer and nothing else (standard library only).

```sh
cd hub
python -m pocket_hub serve
```

The terminal prints one address, `http://127.0.0.1:8780/?t=…`. Open it: the page sets a session cookie and drops the key from the address. The key changes at every launch. Do not share it.

Options: `--port 8795` uses that port (when another Hub already runs on 8780, for example), `--port 0` picks any free port, `--scenario none|x4pro|download|two|busy` sets the simulated readers at start. From the repository root, `make hub` does the same as the command above.

## What you see

Six sections, each with its own address, so the browser's Back button and a bookmark work:

| Section | Address | What it holds |
|---|---|---|
| Home | `#/home` | Where things stand in four cards, the first steps, three things to know, the journal, what is not built |
| Device | `#/device` | The simulation and its scenarios, next to the real device this version does not look at; the readers on the bench |
| Firmware | `#/firmware` | What each simulated reader claims to run; the rehearsal of an install; the limits the Hub enforces |
| Backups | `#/backups` | The (empty) list of backups; the rehearsal of a backup or a restore |
| Assistant | `#/assistant` | Not built: a disabled conversation, and the plan for it |
| Settings | `#/settings` | Language and appearance of the page; the facts the Hub reports about itself |

Three signs carry the meaning, and none of them is a colour:

- **A checkerboard, the grey of the reader's own screen, marks what is simulated**: the left end of the strip, the tag « Simulated », the shadow under a simulated reader or card.
- **A dashed line marks what is not built**: the real device, the firmware file picker, the assistant. Those controls are disabled and each says why next to it.
- **Solid ink is for what is real and works**: this Hub, its address, its journal.

The strip at the top reads `SIMULATION · Hardware actions are disabled in this version.` and, beside it, `REAL DEVICE · None. This version never looks at USB.` If the Hub ever reported a device source the page does not know, the strip would say « Unknown state », every device would be tagged « Unverified » and the rehearsals would switch off: the page has no way to say « real ».

**The first steps** on Home walk through one rehearsal: make a plan, type its phrase, run it dry. Each step ticks when the Hub's journal has recorded it, not when a button was pressed.

**When the Hub stops**, the page says « The Hub is not answering » in a bar that stays in view, and keeps showing what it last received. **When the Hub is started again**, its key has changed: the page says its key is no longer valid and points to the terminal. Opening the Hub's address without a key gives a short page that explains the same thing, in English and French.

**Language and appearance.** English and French; light and dark. Both follow the browser and the system by default, and can be chosen in Settings. The choice is kept in the page's address (`#/home?lang=fr&theme=dark`) and nowhere else: the page stores nothing in the browser. The Hub's own sentences (the steps of a plan, the journal's details) stay in English, because they are part of what a plan's digest covers.

The page works with the keyboard alone, announces changes to a screen reader, and stays usable at 390 pixels wide.

## Test it

```sh
make hub-test           # Python: operations, server over real HTTP, safety, the page's structure,
                        # and the page's own logic tests run with Node (83 tests with a browser, 69 without)
make hub-lint           # ruff + mypy --strict (pip install ruff==0.8.6 mypy==1.14.1)
make hub-format-check
```

On Windows, without make: `cd hub` then `python -m unittest discover -s tests -t .`.

The page is tested in three layers. Only the first needs nothing but Python.

| Layer | What it checks | Needs | When it is missing |
|---|---|---|---|
| `tests/test_web_page.py`, `test_server.py`, `test_safety.py` | The page as written: six sections in order, one heading each, every control named, nothing inline, every « later » control disabled with its reason, no file from another host, the typeface unmodified, the mark equal to the brand's | Python | — |
| `tests/web/*.test.mjs`, run by `tests/test_web_logic.py` | The page's reasoning (`core.mjs`) and words (`strings.mjs`): routing, what counts as a simulation, the cards, the first steps, the plan request; both languages complete; no sentence that claims a reader was found; contrast of the colour tokens | Node.js 20 or newer | Skipped on a developer's machine, **fails in CI** |
| `tests/test_browser.py` | The page running in Chromium against a real Hub: the six sections, a whole backup rehearsal with the keyboard only, the Tab key reaching every control with a visible focus ring, refusals, an expired plan, the scenarios, an unknown source, language and theme, the Hub stopped then started again, 390 pixels wide with touch targets of 44 pixels, the contrast of every text shown in both themes, no request to another host, no error in the console | `pip install playwright` and a Chromium | Skipped, and says so. **Not run in CI.** |

```sh
pip install playwright && playwright install chromium
cd hub && python -m unittest tests.test_browser -v
# POCKET_HUB_CHROMIUM=/path/to/chromium   use this browser instead of Playwright's own
# POCKET_HUB_SHOTS=../devlog/img/loop-015 also write the devlog's screenshots
```

## What the simulated readers do not do

The list of readers is a simulation, chosen in the page (Device) or with `--scenario`. In this version:

- **It never looks at USB.** Plugging or unplugging the reader changes nothing on the page; a real reader is never listed, and no port (COM or `/dev/tty…`) is opened or even enumerated.
- **The values are fixed.** Port names `SIM1` and `SIM2`, the USB ids `303A:1001` every ESP32-S3 reports, « Pocket Brain RC5 (0.6.0) » as firmware: none is read from a device. There is no serial number, chip revision, MAC address or flash content.
- **Modes do not change by themselves.** A simulated reader does not reboot into download mode, time out or disconnect; only a scenario change does that.
- **Nothing is read or written.** A backup plan produces no file; the image and backup digests you type are only checked for their form (64 hex digits) and the backup's age; no file is opened. « Fill with made-up values » writes random digits, and says so.
- **The journal lives in memory** and is gone when the Hub stops.
- **Run is always a dry run**, whatever the scenario.
- **The countdown of a plan is a hint.** It runs on the browser's steady clock from the Hub's own limit, so a computer clock that is set or that jumps cannot show more time than a plan has. The Hub decides what has expired, with its own clock (the time of day, in this version).
- **The page does not watch the Hub.** It asks again when you act, when you come back to its tab, when you change section after a few seconds, or when you press Refresh. A scenario changed from another tab shows up at the next of those.

## What it guarantees

| Rule | Where it is enforced | Test |
|---|---|---|
| Listens on 127.0.0.1 only; no option to change it | `server.HOST`, the only bind address | `test_listens_on_loopback_only`, `test_bind_address_is_the_loopback_constant`, `test_no_wildcard_address` |
| A new random key at every launch; every API call needs it | cookie (HttpOnly, SameSite=Strict) or `Authorization: Bearer` | `test_api_needs_token`, `test_token_is_random_per_launch` |
| Other sites cannot drive it | `Host` check (421), `Origin` check (403), JSON only (415), strict CSP | `test_wrong_host_is_421`, `test_cross_origin_post_refused` |
| No way to reach hardware or run a program | no `subprocess`, `serial`, `esptool`, `ctypes`… import; one executor, the dry run | `test_no_forbidden_import`, `test_only_dry_run_executor` |
| Erase and eFuse operations do not exist | `operations.KINDS` = backup, restore, flash_app | `test_refusals`, `test_erase_cannot_be_planned` |
| A write needs a fresh backup of the same device | `backup_sha256` and a backup less than 24 h old, checked again at the last moment | `test_refusals`, `test_backup_aged_between_plan_and_execution` |
| Same inputs, same plan; a typed phrase to confirm | plan id = SHA-256 of its canonical JSON; phrase `<verb> <device> <4 hex>`; 5-minute expiry; single use | `test_same_inputs_same_plan`, `test_execute_needs_exact_phrase` |
| Every decision is kept | hash-chained journal; any change breaks the chain | `test_every_refusal_is_journaled_and_chain_verifies`, `test_tampered_journal_fails_verification` |
| No key in the page, nothing kept in the browser | the page holds no secret, never reads cookies, uses no browser storage | `test_frontend_holds_no_key`, `test_language_and_appearance_live_in_the_address_and_nowhere_else` |
| The page asks no other host for anything | every file comes from an exact list in `server.STATIC`; the policy allows `'self'` only, fonts included | `test_page_and_assets_have_no_external_reference`, `test_static_files_are_an_exact_list`, `test_policy_lets_the_page_load_only_its_own_files`, `test_page_scripts_send_nothing_but_to_their_own_server` |
| The page never calls a simulation a real device | `core.sourceMode` knows `simulation`, `unknown` and `loading`, nothing else | `core.test.mjs`, `test_a_source_the_page_does_not_know_is_never_called_a_simulation` |
| The limits shown are the limits enforced | `/api/rules` returns the constants `operations.py` checks; the page validates nothing itself | `test_rules_are_the_ones_the_checks_use` |

## The API, for the page only

Every call needs the launch key. `GET /api/status`, `/api/devices`, `/api/scenarios`, `/api/journal`, `/api/rules`; `POST /api/scenario`, `/api/plans`, `/api/plans/{id}/confirm`, `/api/plans/{id}/execute`. `/api/rules` (new in 0.2.0) gives the operations that exist and their limits, so the page shows the Hub's numbers and not its own copy.

## Layout

```
hub/
  pocket_hub/
    cli.py          python -m pocket_hub serve
    server.py       the local HTTP server and its defences
    devices.py      device sources (simulated only, for now)
    operations.py   plans, confirmation, journal, executors (dry run only)
    web/            the page; no build step, no dependency, no external request
      index.html    the six sections, the drawings, the planner's template (English)
      style.css     the look: ink on paper, checkerboard = simulated, dashed = later
      app.js        fetches, draws, moves focus; the only file that talks to the Hub
      core.mjs      the reasoning, with no page in it, so Node can test it
      strings.mjs   French, and every sentence built at run time in both languages
      401.html      the page served when the launch key is missing
      icon.svg      the Pocket Brain mark (a copy of docs/brand/icon.svg)
      fonts/        Ubuntu, unmodified, with its licence
  tests/            unittest: operations, server over real HTTP, static safety, page structure
    web/            the page's own tests, for Node's built-in runner
    test_browser.py the page in Chromium (optional)
```

The typeface is Ubuntu (Ubuntu Font Licence 1.0, `web/fonts/LICENCE.txt`), the same file the repository already uses for its images; a test checks that it is byte for byte the same.

The design, its limits and what comes next are in [ARCHITECTURE.md](../ARCHITECTURE.md#desktop-hub-pocket-hub), decisions D-034 to D-038 in [DECISIONS.md](../DECISIONS.md) and the Pocket Hub section of [docs/brand.md](../docs/brand.md).
