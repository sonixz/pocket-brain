# Pocket Hub

The Desktop Hub of Pocket Brain: a page on your own computer (Windows or Linux) to see the reader and, in later versions, to back it up, restore it and install a firmware on it with your confirmation at every step.

**This version (0.3.0, Loop 016) never touches a device.** The readers on its bench are simulated, and the only way to "run" an operation is a dry run that lists the steps it would take. The page says so in every section, in a strip that never leaves the screen.

**New in 0.3.0: a read-only list of the real serial ports, on Windows.** In Device, « Look for a reader » reads the list of COM ports Windows keeps in its registry, with their USB ids, and says carefully what each may be: at most « Possibly your X4 Pro ». It opens no port, so it sends nothing to a reader, and it cannot tell the reader's firmware or mode. A listed port is never a device on the bench: no plan, rehearsal or confirmation can name it. See [the read-only USB list](#the-read-only-usb-list-windows).

![Device: the simulated bench on the left, « Your reader » on the right with COM5 listed as « Possibly your X4 Pro », USB ids 303A:1001, firmware not read (made-up registry, for the test)](../devlog/img/loop-016/device-usb-1280.png)

![The Home section: a strip that says SIMULATION, four cards, the first steps and three things to know](../devlog/img/loop-015/home-1280.png)

## Run it

Needs Python 3.10 or newer and nothing else (standard library only).

```sh
cd hub
python -m pocket_hub serve
```

The terminal prints one address, `http://127.0.0.1:8780/?t=…`. Open it: the page sets a session cookie and drops the key from the address. The key changes at every launch. Do not share it.

Options: `--port 8795` uses that port (when another Hub already runs on 8780, for example), `--port 0` picks any free port, `--scenario none|x4pro|download|two|busy` sets the simulated readers at start, `--no-usb` switches off the read-only list of real ports. From the repository root, `make hub` does the same as the command above.

## What you see

Six sections, each with its own address, so the browser's Back button and a bookmark work:

| Section | Address | What it holds |
|---|---|---|
| Home | `#/home` | Where things stand in four cards, the first steps, three things to know, the journal, what is not built |
| Device | `#/device` | The simulation and its scenarios, next to « Your reader », the read-only list of real ports (Windows); the readers on the bench |
| Firmware | `#/firmware` | What each simulated reader claims to run; the rehearsal of an install; the limits the Hub enforces |
| Backups | `#/backups` | The (empty) list of backups; the rehearsal of a backup or a restore |
| Assistant | `#/assistant` | Not built: a disabled conversation, and the plan for it |
| Settings | `#/settings` | Language and appearance of the page; the facts the Hub reports about itself |

Three signs carry the meaning, and none of them is a colour:

- **A checkerboard, the grey of the reader's own screen, marks what is simulated**: the left end of the strip, the tag « Simulated », the shadow under a simulated reader or card.
- **A dashed line marks what is not built**: the firmware file picker, the assistant. Those controls are disabled and each says why next to it.
- **Solid ink is for what is real and works**: this Hub, its address, its journal, and the real ports it lists (tag « Real · read-only », an open dot, never the checkerboard).

The strip at the top reads `SIMULATION · Hardware actions are disabled in this version.` and, beside it, `REAL DEVICE` with the last listing of real ports (« Not listed yet » until you press « Look for a reader »). If the Hub ever reported a device source the page does not know, the strip would say « Unknown state », every device would be tagged « Unverified » and the rehearsals would switch off: the page has no way to say « real ».

**The first steps** on Home walk through one rehearsal: make a plan, type its phrase, run it dry. Each step ticks when the Hub's journal has recorded it, not when a button was pressed.

**When the Hub stops**, the page says « The Hub is not answering » in a bar that stays in view, and keeps showing what it last received. **When the Hub is started again**, its key has changed: the page says its key is no longer valid and points to the terminal. Opening the Hub's address without a key gives a short page that explains the same thing, in English and French.

**Language and appearance.** English and French; light and dark. Both follow the browser and the system by default, and can be chosen in Settings. The choice is kept in the page's address (`#/home?lang=fr&theme=dark`) and nowhere else: the page stores nothing in the browser. The Hub's own sentences (the steps of a plan, the journal's details) stay in English, because they are part of what a plan's digest covers.

The page works with the keyboard alone, announces changes to a screen reader, and stays usable at 390 pixels wide.

## Test it

```sh
make hub-test           # Python: operations, server over real HTTP, safety, the page's structure,
                        # and the page's own logic tests run with Node (103 tests when a browser is installed)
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
# POCKET_HUB_SHOTS=../devlog/img/loop-016 also write the devlog's screenshots
```

## The read-only USB list (Windows)

Pressing « Look for a reader » asks the Hub for `GET /api/usb`. The Hub then reads, and only reads:

1. `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM`: the COM ports that exist right now, and the kind of driver behind each (`\Device\USBSER…`, `\Device\BthModem…`, `\Device\Serial…`).
2. `HKLM\SYSTEM\CurrentControlSet\Enum\USB\VID_xxxx&PID_yyyy[&MI_nn]\…\Device Parameters\PortName`: which USB ids gave each port.

| What it says | When | Why no more |
|---|---|---|
| Possibly your X4 Pro | USB ids `303A:1001` | That is the built-in USB of the ESP32-S3, and of other Espressif chips. Only opening the port could tell them apart. |
| An Espressif board, not shaped like an X4 Pro | `303A` with another product id | |
| A USB-to-serial adapter | CH340, CH9102, CP210x, FTDI | The X4 Pro has none |
| Another USB serial device | Any other USB ids | |
| A Bluetooth serial link / A port built into this computer | No USB ids; the driver is Bluetooth or the board's own UART | |
| A serial port the Hub cannot tie to USB ids | No USB ids, or two different USB ids name the same port (an old entry) | The Hub does not guess |

What it does not do:

- **It opens no port.** No COM port and no `\\.\` device path is ever opened: nothing is sent to the reader, the reader is not reset, and the port stays free for other programs. So **the firmware and the mode (running or download) are « not read »**, and a port held by another program is not seen as busy.
- **It writes nothing.** The registry is opened with `KEY_READ` only, from one module (`usb.py`), with five functions of `winreg`; a test fails if anything else appears.
- **It keeps no identifier.** Under `Enum\USB`, an instance name may be the reader's USB serial number (for an ESP32-S3, its MAC address). The Hub walks through those names and never returns, keeps, shows or logs them. A port is named in the Hub by its COM number only (`usb-com5`).
- **It does not watch.** The list is read when you press the button, never in the background. Plug the reader in, then press it again.
- **It never makes a port a target.** Plans look only at the simulated bench: a port's name is refused as `no_device`, and the planners offer simulated readers only.
- **Windows only, in this version.** On Linux and elsewhere the button is off and says so. On WSL, a reader attached with `usbipd` leaves Windows's list while it is attached.
- **Not checked yet with the reader plugged in.** On the owner's computer (2026-12-17) the list showed the built-in COM1 and four Bluetooth links, and the registry held an old `303A:1001` entry for COM7, which was not listed because the reader was not plugged in. With the reader plugged in, it should show as « Possibly your X4 Pro » on its COM port: that is the next check, by hand.

## What the simulated readers do not do

The list of readers is a simulation, chosen in the page (Device) or with `--scenario`. In this version:

- **The bench never looks at USB.** Plugging or unplugging the reader changes nothing on the bench; a real reader is listed only in « Your reader », read-only, and never put on the bench.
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
| The registry is only read, in one place | `winreg` imported in `usb.py` only, with `OpenKey`, `EnumKey`, `EnumValue`, `QueryValueEx`, `KEY_READ`; no `open()`, no device path | `test_registry_is_only_read`, `test_no_forbidden_import` |
| A real port carries no identifier and is never planned | `usb.list_ports` returns port, USB ids and a careful name; plans read the simulated bench only | `test_no_serial_number_or_instance_name_comes_out`, `test_a_real_port_can_never_be_planned`, `test_the_real_usb_list_is_read_only_asked_for_and_kept_apart` |
| Erase and eFuse operations do not exist | `operations.KINDS` = backup, restore, flash_app | `test_refusals`, `test_erase_cannot_be_planned` |
| A write needs a fresh backup of the same device | `backup_sha256` and a backup less than 24 h old, checked again at the last moment | `test_refusals`, `test_backup_aged_between_plan_and_execution` |
| Same inputs, same plan; a typed phrase to confirm | plan id = SHA-256 of its canonical JSON; phrase `<verb> <device> <4 hex>`; 5-minute expiry; single use | `test_same_inputs_same_plan`, `test_execute_needs_exact_phrase` |
| Every decision is kept | hash-chained journal; any change breaks the chain | `test_every_refusal_is_journaled_and_chain_verifies`, `test_tampered_journal_fails_verification` |
| No key in the page, nothing kept in the browser | the page holds no secret, never reads cookies, uses no browser storage | `test_frontend_holds_no_key`, `test_language_and_appearance_live_in_the_address_and_nowhere_else` |
| The page asks no other host for anything | every file comes from an exact list in `server.STATIC`; the policy allows `'self'` only, fonts included | `test_page_and_assets_have_no_external_reference`, `test_static_files_are_an_exact_list`, `test_policy_lets_the_page_load_only_its_own_files`, `test_page_scripts_send_nothing_but_to_their_own_server` |
| The page never calls a simulation a real device | `core.sourceMode` knows `simulation`, `unknown` and `loading`, nothing else | `core.test.mjs`, `test_a_source_the_page_does_not_know_is_never_called_a_simulation` |
| The limits shown are the limits enforced | `/api/rules` returns the constants `operations.py` checks; the page validates nothing itself | `test_rules_are_the_ones_the_checks_use` |

## The API, for the page only

Every call needs the launch key. `GET /api/status`, `/api/devices`, `/api/scenarios`, `/api/journal`, `/api/rules`, `/api/usb`; `POST /api/scenario`, `/api/plans`, `/api/plans/{id}/confirm`, `/api/plans/{id}/execute`. `/api/rules` (new in 0.2.0) gives the operations that exist and their limits, so the page shows the Hub's numbers and not its own copy. `/api/usb` (new in 0.3.0) reads the real ports once per call; `/api/status` says whether it is offered (`usb_listing`: `read-only`, `unsupported` or `off`).

## Layout

```
hub/
  pocket_hub/
    cli.py          python -m pocket_hub serve
    server.py       the local HTTP server and its defences
    devices.py      the simulated bench
    usb.py          the read-only list of real serial ports (Windows registry)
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
