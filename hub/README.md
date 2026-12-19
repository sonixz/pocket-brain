# Pocket Hub

The Desktop Hub of Pocket Brain: a page on your own computer (Windows or Linux) to see the reader and, in later versions, to back it up, restore it and install a firmware on it with your confirmation at every step.

**New in 0.10.0 (Loop 025): writes behind a lock, and the reader over Wi-Fi.** « My device » can now **install a verified firmware** and **restore a backup of the same reader**. Each needs a write lock you open in the page by typing « write to my reader » (closed again at every launch), plus checks, a plan that opens with « REAL WRITE » and its phrase. A new panel, **MCP / My device**, reads your reader's notes over the home Wi-Fi with the reader's own token, read-only. It is simulated by default, and every answer says Simulated or Real. The token is protected by Windows (DPAPI) and never shown. See [Writes](#writes-install-and-restore-locked) and [docs/hub-mcp.md](../docs/hub-mcp.md). **Tested with the simulated esptool, a simulated reader and a local HTTPS server only: nothing was written to the reader, and the Hub has never paired with it.**

**New in 0.9.0 (Loop 024): « My device », the real reader on your click.** In Device, a panel framed in thick ink and tagged « Real · your reader » is the only place where the page reaches your reader. You choose its port yourself, and nothing is chosen for you. Then you click **Identify** or **Back up**, read the checks and the plan that opens with « REAL », and type its phrase. Only then does the Hub run esptool on that port. While a real job runs, the strip at the top turns to ink and says REAL. Restore and RC6 install are not built here yet (Loop 025). Everything else on the page — the bench, its backups, installs and rollbacks — stays simulated, and says so. See [My device](#my-device-real-on-your-click) and [docs/hub-hardware.md](../docs/hub-hardware.md). **Tested with a made-up port list and a simulated esptool only: nothing has run on the reader from the page.**

![My device: COM7 « Possibly your X4 Pro » and COM4, a Bluetooth link; nothing chosen; Identify and Back up wait for a port (made-up port list, for the test)](../devlog/img/loop-024/mydevice-nothing-chosen-1280.png)

**New in 0.4.0: firmware releases and an update assistant.** In Firmware, « Look on GitHub » lists the published releases of Pocket Brain and checks each one's manifest; « Download » brings one to this computer only after checking its size, SHA-256, image header and its fit to the X4 Pro. The update assistant then names eight checks (reader, firmware it runs, hardware, release, starting point, backup) and, when all pass, fills the dry-run rehearsal. A plan can now name only an image the Hub verified. See [firmware releases](#firmware-releases-and-the-update-assistant).

![Firmware: published releases (one ready, one not for the X4 Pro), the verified copy on this computer, the update assistant with all eight checks passed (made-up GitHub, for the test)](../devlog/img/loop-018/firmware-releases-1280.png)

**Since 0.3.0: a read-only list of the real serial ports, on Windows.** In Device, « Look for a reader » reads the list of COM ports Windows keeps in its registry, with their USB ids, and says carefully what each may be: at most « Possibly your X4 Pro ». It opens no port, so it sends nothing to a reader, and it cannot tell the reader's firmware or mode. A listed port is never a device on the bench: no plan, rehearsal or confirmation can name it. See [the read-only USB list](#the-read-only-usb-list-windows).

![Device: the simulated bench on the left, « Your reader » on the right with COM5 listed as « Possibly your X4 Pro », USB ids 303A:1001, firmware not read (made-up registry, for the test)](../devlog/img/loop-017/device-usb-1280.png)

![The Home section: a strip that says SIMULATION, four cards, the first steps and three things to know](../devlog/img/loop-015/home-1280.png)

## Run it

Needs Python 3.10 or newer and nothing else (standard library only).

```sh
cd hub
python -m pocket_hub serve
```

The terminal prints one address, `http://127.0.0.1:8780/?t=…`. Open it: the page sets a session cookie and drops the key from the address. The key changes at every launch. Do not share it.

Options: `--port 8795` uses that port (when another Hub already runs on 8780, for example), `--port 0` picks any free port, `--scenario none|x4pro|download|two|busy` sets the simulated readers at start, `--no-usb` switches off the read-only list of real ports, `--no-hardware` switches « My device » off (the page then reaches no reader at all), `--offline` never asks GitHub (only releases already on this computer are shown), `--data-dir <folder>` keeps verified releases there instead of the per-user folder. From the repository root, `make hub` does the same as the command above.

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

The strip at the top reads `SIMULATION · Hardware actions are disabled in this version.` and, beside it, `REAL DEVICE` with the last listing of real ports (« Not listed yet » until you press « Look for a reader »). If the Hub ever reported a device source the page does not know, the strip would say « Unknown state », every device would be tagged « Unverified » and the rehearsals would switch off. The page says « REAL » in one case only: while a job of « My device » runs, and the Hub marked that job real.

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
# POCKET_HUB_SHOTS=../devlog/img/loop-018 also write the devlog's screenshots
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
- **Seen with the reader plugged in, by the owner (2026-12-17):** COM7, `303A:1001`, « Possibly your X4 Pro », firmware « not read », port left closed. Without the reader the same computer lists only its built-in COM1 and four Bluetooth links.

## Firmware releases and the update assistant

What it does (D-060 to D-062, [docs/firmware-releases.md](../docs/firmware-releases.md)):

- **Lists** the published releases of `sonixz/pocket-brain` from `api.github.com` when you press « Look on GitHub » (kept five minutes). For each one it reads the small manifest `pocket-brain-firmware.json` and shows the eight X4 Pro checks; it never reads an image to list it. Drafts are invisible: the Hub uses no account.
- **Downloads** one release when you press its button: manifest, `SHA256SUMS` and `firmware.bin`, into a staging folder of the Hub's data folder (`%LOCALAPPDATA%\PocketHub\firmware` on Windows, `~/.local/share/pocket-hub/firmware` elsewhere). Kept only if the size and SHA-256 equal the manifest and `SHA256SUMS`, the image header says ESP32-S3 and every check passes; otherwise deleted. Releases on this computer are checked again each time they are listed.
- **Reaches only GitHub**: HTTPS, GET, no token, four GitHub hosts, size caps. The safety test keeps every network import in `releases.py`.
- **The update assistant** (Loop 021, D-068) runs a whole install in simulation. It needs:
  - a simulated reader;
  - a verified release on this computer;
  - a backup the Hub took itself (Backups → Take a backup): kept read-only, less than 24 hours old, and passing every check, the new image's room in the slot the reader starts included.

  It names its twelve checks. When all pass it shows the plan, which names the backup, and its phrase. Then it follows a job of four stages through the real executor with the simulated esptool. Choose what the simulated reader does (works, unplugged during the write, a verify that does not match, another flash chip) to see each failure explained. Nothing is written to any reader, and the release's files are only read.
- **The rollback, rehearsed** (Loop 023, D-069). After an install, finished or failed, « Rehearse the rollback to this backup » plans a `restore` of the backup the install named: seven checks, the plan (the whole backup from `0x0`), the phrase `restore <device> <4 hex>`, four stages, the same four simulated outcomes. It runs the commands of `docs/flash-procedure.md` §4b against the simulated esptool only. **The Hub has no real rollback:** its real executor refuses a restore, and a real one stays the manual §4b procedure.
- **RC6** (Loop 022, rebuilt in Loop 022a, firmware 0.7.0, image `c1943c59…b9d5b2`) is offered once its release folder is imported, like any release: `python -m pocket_hub import-release <folder>` with the folder CI uploads as `pocket-brain-x4pro-rc6-<commit>`. It has never run on a reader; the card under « On this computer » says so ([docs/rc6-readiness.md](../docs/rc6-readiness.md) §8).
- **A manifest field the Hub does not know is refused** (Loop 023), at every level.
- **A rebuilt release under the same tag replaces the kept one, and says so** (Loop 023a). Loop 022a rebuilt `rc6`. `import-release` prints the new image's SHA-256 and the one it replaces. A plan made for the replaced image is refused when it starts (`image_not_verified`). The page reads « On this computer » again when the Firmware view opens, so it never shows the old digest.

Three commands work without the page:

```sh
python -m pocket_hub verify-release <release folder>       # manifest, SHA256SUMS, image, 8 checks
python -m pocket_hub release-manifest <folder> --tag rc6 --version 0.7.0 --upgrade-from rc5
python -m pocket_hub import-release <folder> [--data-dir <folder>]
```

`firmware/release.sh` runs the second and the first for you. No GitHub Release exists yet: publishing one is the owner's act ([docs/firmware-releases.md](../docs/firmware-releases.md) §4). The real install is written for approval in [docs/x4pro-update-procedure.md](../docs/x4pro-update-procedure.md) and is not run by this version.

## Taking a backup from the page (simulated)

In **Backups → Take a backup**:

1. Choose a reader on the bench, and what the simulated reader does.
2. Press **Check before the backup**. The Hub runs seven checks:
   - the reader is on the bench;
   - its port is free;
   - it is an ESP32-S3 with 16 MB;
   - esptool answers;
   - the folder can be written, and only by you;
   - there is room for two reads;
   - no other backup is running.

   When all pass, it shows the plan and its phrase.
3. Type the phrase. **Start the backup** wakes up only when the phrase matches, and the Hub checks it again.
4. The job runs in the Hub, one at a time. The page follows its four stages: flash id, first read, second read, then the checks.
5. The result says what happened in a plain sentence, and the new backup appears in **Your backups**.

**What the simulated reader can do:**

| Choice | What happens |
|---|---|
| Works | A backup is kept and read-only. |
| Unplugged during the second read | No file is kept. |
| Gives two different reads | Both files are kept, read-only, and neither counts. |
| Has another flash chip | It stops at the first step. |
| Starts from the other app slot | The copy is kept, but it fails a check and cannot be used for a write. |

**What is real:**

- the plan, the phrase and the journal;
- the executor (`esptool_exec.py`) and the backup checks (`dump.py`);
- the files on disk, with their protection.

**What is simulated:** the reader, and esptool (`SimulatedEsptool` starts no program and opens no port).

**Where the files go:** `<data>/simulated/backups`. The terminal prints that folder at launch. It is never `<data>/backups`, where real backups go.

**How the files are protected:**

- the folder is private (0700 where modes exist);
- names come from the clock, and nothing is overwritten;
- kept files are read-only (on Windows, the read-only attribute);
- the page never receives a file's bytes or its path.

## My device (real, on your click)

On Windows, with the port list on, the Device section opens with **My device**:

1. **Choose your reader's port.** Every port Windows lists is shown with what it may be; none is chosen for you. Actions are offered only on a port listed as « Possibly your X4 Pro » (USB 303A:1001). « Look again » reads the list again; « Forget this port » clears the choice.
2. **Identify the reader (real).** Four checks (port chosen, still listed, esptool answers, no other job), then a plan, a warning that begins with « REAL », and a phrase such as `identify usb-com7 1a2b` to type. Start runs `esptool flash-id` on that port, then lets the reader restart. Nothing is written.
3. **Back up the reader (real).** Offered for 15 minutes after an identify of the same port. Seven checks (the four above, the identify, the backups folder, room for 48 MB). It reads the 16 MB twice, compares the two SHA-256 and checks the partition table, otadata and the app. It keeps one read-only file and its record in the Hub's real backups folder (`%LOCALAPPDATA%\PocketHub\backups`), apart from simulated ones. Two reads that differ are both kept, read-only, and nothing else is done. A read that does not finish keeps no file. Do not unplug the reader while it runs (several minutes).
4. **Real backups and journal.** The panel lists the real backups (date, size, SHA-256, checks; never a path) and the journal of real actions, hash-chained, also added to `journal.jsonl` in the Hub's data folder. esptool's output is never kept: it carries the chip's MAC address.

Erase and eFuse do not exist. `serve --no-hardware` turns the panel off; so do `--no-usb` and any system but Windows, each with a sentence that says why. Design and open questions: [docs/hub-hardware.md](../docs/hub-hardware.md), D-070 (proposed). **Tested with a made-up port list and the simulated esptool only.**

### Writes: install and restore, locked

Below the actions, **3. Write to the real reader**:

1. **The lock.** « Writes are locked » until you type « write to my reader » (or « écrire sur ma liseuse »). The lock closes again when you click « Lock writes again » or when the Hub restarts.
2. **Install the firmware (real write).** Choose a release verified on this computer. The checks:
   - the lock is open;
   - the port, and an identify of it in the last 15 minutes;
   - the release;
   - a real backup of this reader, under 24 h, read-only, passing its checks;
   - the same reader;
   - esptool, and no other job.

   Then a plan that opens with « REAL WRITE », and its phrase. It runs `write-flash 0x10000` and `verify-flash`, then the reader restarts.
3. **Restore this backup (real write).** Choose one of the real backups. The same checks apply, without the release. The backup must come from the reader on this port: the Hub compares a keyed hash of its MAC, never the MAC itself (D-073). It runs `write-flash 0x0` with the whole 16 MB, then `verify-flash`.

During a write, the strip says « Real write » and asks you not to unplug the reader or let the computer sleep. Details: [docs/hub-hardware.md](../docs/hub-hardware.md#writes-loop-025), D-072 and D-073 (proposed). **Never run on the reader.**

## MCP / My device (the reader over Wi-Fi, read-only)

In Device, below My device:

1. **Which reader.** « Simulated reader » is the default: made-up notes, on this computer. To use your own, choose « My real reader, on the home Wi-Fi » and paste the text under the reader's pairing QR code. You can also type its address (10.x, 172.16–31.x, 192.168.x or 169.254.x only), its port and its pin, or look up `pocketbrain.local`.
2. **Pair (read only).** Type the 8-character code the reader shows, then approve « Pocket Hub (read-only) » on the reader.
3. **Connection.** Test it (reachable, token accepted, server version, the reader's idle-stop rule), list the tools (the four read tools may be called), and forget the token. Forgetting tells you its id, so that you revoke it on the reader too.
4. **Ask the reader.** Choose a tool and fill its fields. The answer shows as text, tagged « Simulated answer » or « Real answer from your reader ».

The token is kept with Windows DPAPI (`<data>/secrets/reader-mcp-token.secret`). It never reaches the page, the journal or any AI provider. Design, contract and limits: [docs/hub-mcp.md](../docs/hub-mcp.md), D-074 and D-075 (proposed).

## The real phases (terminal only)

The procedure the owner approved (D-063, [docs/x4pro-update-procedure.md](../docs/x4pro-update-procedure.md)) runs from a Windows terminal, one phase per command. Each command prints the plan and asks for its phrase; anything else stops it before the reader is touched.

```bat
py -m pip install esptool==5.3.0
python -m pocket_hub hardware identify --port COM7
python -m pocket_hub hardware backup --port COM7
python -m pocket_hub hardware flash rc6 --port COM7
```

- `identify`: `flash-id` only. Expects 16MB, manufacturer 0b, device 4018.
- `backup`: reads the 16 MB twice and compares. It keeps one file and a record in the Hub's data folder (`backups\`). It checks the partition table, that otadata boots 0x10000, and that the app is ESP32-S3.
- `flash <tag>`: writes a release verified on this computer at 0x10000, then verifies it. It needs a backup from this Hub less than 24 h old that still passes its checks. The image's SHA-256 is recomputed just before.

Every event goes to `journal.jsonl`. esptool's output is dropped, because it carries the chip's MAC address. The port must be listed as « possibly your X4 Pro ». Restore is not in the Hub. **Built and tested against a fake esptool. `identify` ran on the owner's reader on 2026-12-17 (16MB, 0x0b, 0x4018, as expected); `backup` and `flash` have not run.** With the Microsoft Store Python, the data folder is redirected under `%LOCALAPPDATA%\Packages\PythonSoftwareFoundation.Python.3.13_…\LocalCache\Local\PocketHub`; use `--data-dir` to pick another.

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
| The page cannot reach hardware; one module may run esptool | no `serial`, `esptool`, `ctypes`… import anywhere; `subprocess` only in `esptool_exec.py`, `run` with `shell=False`, five esptool commands, no erase or eFuse string; the page's executor is the dry run | `test_no_forbidden_import`, `test_programs_only_esptool_and_only_known_commands`, `test_only_dry_run_executor` |
| The page reaches the real reader only through My device, on a typed phrase; writes only with the lock open | `mydevice.py` gets its runner from `cli.py` and imports none; `BUILT` = identify, backup, flash_app, restore; `WRITES` need `writes_open`, closed at every launch, checked at the plan and at the start; restore only for the same reader (`reader_ref`); the port is the owner's, read again before the job | `test_the_page_reaches_the_real_reader_only_through_my_device`, `tests/test_mydevice.py`, the My device browser tests |
| The page's simulated backups never reach a real reader; their files are protected | `backup_flow.py` uses `SimulatedEsptool`; the page's code may not name the real runner; read-only files apart from real ones; no path in answers | `test_the_page_never_reaches_a_real_esptool`, `tests/test_backup_flow.py`, the backup browser tests |
| The page's installs never reach a real reader, and always name a kept backup | `prepare_update` plans only with a verified release and a backup this Hub kept read-only, fresh and passing `check_backup`; `SimulatedEsptool` writes nothing | `tests/test_update_flow.py`, `test_an_install_needs_a_kept_backup_then_runs_in_simulation` |
| The page's rollback is a rehearsal only | `prepare_rollback` plans a `restore` of a backup this Hub kept, fresh and passing `check_backup`; `_run_rollback` drives `SimulatedEsptool` only; the real executor refuses `restore` unless built by My device with `allow_restore` | `tests/test_rollback_flow.py`, `test_restore_is_not_built` in `test_hardware.py`, the install browser test |
| A real phase runs only after its phrase, stops at the first doubt | `hardware.py`, `esptool_exec.py`, `dump.py` | `tests/test_hardware.py` |
| The registry is only read, in one place | `winreg` imported in `usb.py` only, with `OpenKey`, `EnumKey`, `EnumValue`, `QueryValueEx`, `KEY_READ`; no `open()`, no device path | `test_registry_is_only_read`, `test_no_forbidden_import` |
| A real port carries no identifier and is never planned | `usb.list_ports` returns port, USB ids and a careful name; plans read the simulated bench only | `test_no_serial_number_or_instance_name_comes_out`, `test_a_real_port_can_never_be_planned`, `test_the_real_usb_list_is_read_only_asked_for_and_kept_apart` |
| The network is GitHub only, read only | `urllib` imported in `releases.py` only; HTTPS, GET, four GitHub hosts (redirects included), no token, size caps | `test_network_only_in_the_releases_module`, `test_releases_reach_only_github_and_only_read`, `test_only_https_on_github_hosts` |
| Only a verified release is kept or planned | size, SHA-256 (manifest and `SHA256SUMS`), image header, 8 X4 Pro checks; failures deleted; checked again when listed; with a catalogue, `flash_app` names only a verified image | `test_a_tampered_image_is_not_kept`, `test_an_incompatible_release_is_not_kept`, `test_a_file_changed_on_disk_later_shows`, `test_a_typed_digest_is_refused_once_a_catalogue_exists` |
| The reader over Wi-Fi: home network only, pinned, read tools only, token never out | `socket`, `ssl`, `http.client` in `mcp_link.py` only; private IPv4 or `.local`; SPKI pin checked before a byte is sent; four requests; `reader_mcp.py` refuses non-read tools before any request | `test_the_reader_link_reaches_only_the_home_network`, `tests/test_reader_mcp.py`, the reader-link browser tests |
| Native code only to ask Windows to protect a secret | `ctypes` in `secret_store.py` only: `crypt32` `CryptProtectData`/`CryptUnprotectData`, `kernel32.LocalFree` | `test_native_code_only_asks_windows_to_protect`, `test_dpapi_protects_the_value_on_windows` |
| Erase and eFuse operations do not exist | `operations.KINDS` = backup, restore, flash_app | `test_refusals`, `test_erase_cannot_be_planned` |
| A write needs a fresh backup of the same device | `backup_sha256` and a backup less than 24 h old, checked again at the last moment | `test_refusals`, `test_backup_aged_between_plan_and_execution` |
| Same inputs, same plan; a typed phrase to confirm | plan id = SHA-256 of its canonical JSON; phrase `<verb> <device> <4 hex>`; 5-minute expiry; single use | `test_same_inputs_same_plan`, `test_execute_needs_exact_phrase` |
| Every decision is kept | hash-chained journal; any change breaks the chain | `test_every_refusal_is_journaled_and_chain_verifies`, `test_tampered_journal_fails_verification` |
| No key in the page, nothing kept in the browser | the page holds no secret, never reads cookies, uses no browser storage | `test_frontend_holds_no_key`, `test_language_and_appearance_live_in_the_address_and_nowhere_else` |
| The page asks no other host for anything | every file comes from an exact list in `server.STATIC`; the policy allows `'self'` only, fonts included | `test_page_and_assets_have_no_external_reference`, `test_static_files_are_an_exact_list`, `test_policy_lets_the_page_load_only_its_own_files`, `test_page_scripts_send_nothing_but_to_their_own_server` |
| The page never calls a simulation a real device | `core.sourceMode` knows `simulation`, `unknown` and `loading`, nothing else | `core.test.mjs`, `test_a_source_the_page_does_not_know_is_never_called_a_simulation` |
| The limits shown are the limits enforced | `/api/rules` returns the constants `operations.py` checks; the page validates nothing itself | `test_rules_are_the_ones_the_checks_use` |

## The API, for the page only

Every call needs the launch key. `GET /api/status`, `/api/devices`, `/api/scenarios`, `/api/journal`, `/api/rules`, `/api/usb`; `POST /api/scenario`, `/api/plans`, `/api/plans/{id}/confirm`, `/api/plans/{id}/execute`. `/api/rules` (new in 0.2.0) gives the operations that exist and their limits, so the page shows the Hub's numbers and not its own copy. `/api/usb` (new in 0.3.0) reads the real ports once per call; `/api/status` says whether it is offered (`usb_listing`: `read-only`, `unsupported` or `off`). New in 0.4.0: `GET /api/releases[?refresh=1]` (GitHub's list, checked), `GET /api/firmware` (verified releases here), `POST /api/releases/download` (`{tag}`), `POST /api/update/check` (`{device_id, tag, backup_sha256, backup_taken_at}`); `/api/status` adds `releases`: `github`, `local-only` or `off`. New in 0.6.0: `POST /api/backup/prepare` (`{device_id, outcome}`: checks, and a plan when all pass), `POST /api/backup/start` (`{plan_id, phrase}`, 202 with the job), `GET /api/backup/jobs/{id}`, `GET /api/backups` (records only); `/api/status` adds `backup`: `simulated` or `off`. New in 0.7.0: `POST /api/update/prepare` (`{device_id, tag, backup, outcome}`, `backup` a file name from `/api/backups`: checks, and a `flash_app` plan when all pass), `POST /api/update/start` (`{plan_id, phrase}`, 202 with the job), `GET /api/jobs/{id}` for both kinds of job; `/api/status` adds `update`: `simulated` or `off`. New in 0.8.0: `POST /api/rollback/prepare` (`{device_id, backup, outcome}`: checks, and a `restore` plan when all pass), `POST /api/rollback/start` (`{plan_id, phrase}`, 202 with the job, kind `restore`); `/api/status` adds `rollback`: `simulated` or `off`. New in 0.9.0: `GET /api/mydevice`, `POST /api/mydevice/choose` (`{port}`), `/forget`, `/prepare` (`{kind}`: `identify` or `backup`), `/start` (`{plan_id, phrase}`, 202), `GET /api/mydevice/jobs/{id}`; `/api/status` reports `hardware_actions: on_request` and `my_device: on` when the panel is on ([details](../docs/hub-hardware.md#api)). New in 0.10.0: `POST /api/mydevice/prepare` also takes `flash_app` (`{tag}`) and `restore` (`{backup}`); `POST /api/mydevice/writes/open` (`{sentence}`) and `/writes/close`; `GET /api/mcp`; `POST /api/mcp/{mode, configure, lookup, pair, poll, test, tools, call, forget, sim/approve, sim/deny, sim/new-code}`; `/api/status` adds `reader_mcp`: `simulated`, `real` or `off` ([details](../docs/hub-mcp.md)).

## Layout

```
hub/
  pocket_hub/
    cli.py          python -m pocket_hub serve
    server.py       the local HTTP server and its defences
    devices.py      the simulated bench
    usb.py          the read-only list of real serial ports (Windows registry)
    mydevice.py     « My device »: the owner's port, real identify and backup, on a phrase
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
