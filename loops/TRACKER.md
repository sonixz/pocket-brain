# Loop tracker · road to the first X4 Pro firmware

The owner's directive of 2026-12-15: run the software loops one after another, without asking for approval at each loop, up to a firmware ready for a first upload. Then **stop** and ask for a separate, explicit authorisation before any write to the device.

| Loop | Theme | State | Report |
|---|---|---|---|
| 001 | Foundation and audit | Done | [001-report.json](001-report.json) |
| 002 | X4 Pro retarget, MCP slice on the host | Done | [002-report.json](002-report.json) |
| 003 | CrossPoint integration, flash map, memory engine | Done (software, CI green on a469026); device checks `not_run` | [003-report.json](003-report.json) |
| 004 | Security: HTTPS with pinned certificate, pairing screen, tokens in NVS, rate limit, CrossPoint routes | Done (software); device checks `not_run` | [004-report.json](004-report.json) |
| 005 | Release candidate: artifacts, hashes, source bundle, flash and rollback procedure, pre-flash checklist | Done; **hard stop reached** | [005-report.json](005-report.json) |
| 006 | Pre-flash readiness: backups explained, inventory, offline RC1 check, GO/NO-GO | Done; **hard stop kept** | [006-report.json](006-report.json) |
| 007 | Hardware preflight, read-only | Done; stopped before the first device command (eFuse reads excluded by the mandate); NO-GO | [007-report.json](007-report.json) |
| 007a | Preflight resume: eFuse reads allowed, esptool code reviewed | Done; flash-id passed; full digest mismatch, confined by a per-region check to nvs and littlefs; system intact; fresh backup `x4-fourth.bin` verified (system regions), gate 0 passed (D-027) | [007a-report.json](007a-report.json) |
| 008 | Pocket Habit step 1: daily check-in saved as a note, `habits` permission (D-029), RC3 | Software done, CI green; RC3 replaced by RC4 before install | [008-mission.md](008-mission.md) |
| 009 | Pocket Habit step 2: trends dashboard, configurable habits, journal through MCP, RC4 | Software done, CI green; **RC4 installed** (2026-12-16), screen works (owner); MCP habit tools not yet tested on the device; UI redesign asked | [009-mission.md](009-mission.md) |
| 010 | Pocket Habit step 3: the life dashboard designed in a browser simulator (D-030); indicators proposed from well-being research and revised with the owner's answers (D-031) | Design proposal done: simulator, screenshots and documents. The owner kept motivation and asked for good and bad sections, pain, his own drink unit and a dots view: all in the simulator. Waits for his remaining choices (calm, the list of habits). No firmware change, no device write | [010-mission.md](010-mission.md) |
| 011 | Pocket Habit step 4: the life dashboard on the device, RC5 (D-032) | Software done: day note, screen library, reader activity, host tests by taps, images of every screen with the reader's fonts; firmware builds and fits. **Installed on 2026-12-17 on the owner's go**, written and verified by digest; works well according to the owner (2026-12-17), item-by-item checks not reported | [011-report.json](011-report.json) |
| 012 | Identity: say what Pocket Brain is, clearly and with some fun (D-033) | Built. Two directions shown to the owner; he likes the look and the mark (direction A, applied in the branch), questioned « second brain » and **chose the sentence** *Your life dashboard, in your pocket. No cloud, no pings.* The rest is proposed. README as a front page, brand guide, mark and images, a site with the live simulator checked in a browser. No device command. **Merged to `main` on 2026-12-17 on the owner's go, with pull requests #3 to #7**; the same day the description and the topics were applied and the site put online. Left: the website field, the link-preview image | [012-report.json](012-report.json) |
| 013 | Desktop Hub, first runnable base (D-034, D-035) | Built: `hub/` (Python standard library), 127.0.0.1 only with a key per launch, simulated devices, plans with a typed phrase, dry-run executor only, hash-chained journal; 43 tests on WSL and native Windows; launched on both and driven in a browser. No device command. Pushed on the owner's go: pull request #9, based on `loop-012a` (stacked on #8); CI green on Ubuntu and Windows; not merged | [013-report.json](013-report.json) |
| 014 | RC6 web portal on the reader: specification, API contract and a host-tested core (D-040 to D-045) | Built on the host only: four documents, `lib/pb_portal`, the portal in `pbsim`, 6 contract files shared with the Desktop Hub, curl and headless-browser checks. No firmware file changed, no command sent to the device. The page, the reader's screen and the firmware routing are not built. The owner confirmed the six decisions on 2026-12-17, after the report | [014-mission.md](014-mission.md), [014-report.json](014-report.json) |
| 015 | Pocket Hub's page: a real dashboard, the project's identity, honest states (D-036 to D-038) | Built on the head of pull request #9 (`87856f7`), in its own branch and worktree: six sections by address, a strip that says SIMULATION in each, status cards, first steps, empty and error states, disabled « later » controls, English and French, light and dark, its own typeface, no storage, no external request. Still simulated, still dry run; `test_safety.py` forbids as much as before. 69 Python tests, 27 in Node, 14 in headless Chromium on WSL; 83 tests on native Windows (no Node there: the logic tests skipped); CI green on draft pull request #11, stacked on #9 and **not merged**. The owner confirmed the style on 2026-12-17 and wants the display worked on further; the loop itself is not marked accepted. No device command. Number 014 belongs to the reader's portal (another agent, pull request #10) | [015-report.json](015-report.json) |
| 016 | RC6 web portal: the page, import and export, Pocket Habit correction (D-046 to D-050, proposed) | Built and tested on a computer only: the page as one file in English and French, six new routes (Pocket Habit history, day, rendered correction; trash; kept versions), the exchange format with a reference tool and 22 example files for the Pocket Hub, tests of the page's logic with Node and of the page in headless Chromium. No firmware file changed, no command sent to the device. The Hub's own import and export, other browsers, a phone and the reader are not done. The five decisions wait for the owner | [016-mission.md](016-mission.md), [016-report.json](016-report.json) |
| 017 | Pocket Hub sees the real serial ports, read-only, on Windows (D-039) | Built on the head of draft pull request #11 (`176f8f0`), in branch `am/pocket-brain-hub-usb-readonly`: `usb.py` reads the COM ports and their USB ids from the registry with `KEY_READ`, opens no port, keeps no serial number; careful names (« Possibly your X4 Pro » at most); « Your reader » card and the strip's REAL DEVICE line, apart from the bench; plans can never target a real port. `winreg` allowed in one module, five functions. 103 tests on WSL (16 in Chromium) and on native Windows, including the real registry; the Hub run on the owner's Windows and the list read in a browser (COM1 built in, COM3 to COM6 Bluetooth). Built as 016, renumbered 017 (the portal holds 016). **Checked by the owner with the reader plugged in: COM7, 303A:1001, « Possibly your X4 Pro ».** Draft pull request #12, stacked on #11, CI green (six of six), not merged. No device command | [017-report.json](017-report.json) |
| 018 | Pocket Hub manages X4 Pro firmware, without touching it (D-060 to D-063) | Built on the head of draft pull request #12 (`57d5765`), in branch `am/pocket-brain-hub-firmware-manager`: release manifest made by `release.sh` through the Hub; GitHub Releases listed read-only and downloaded with every check; verified local releases; RC5 → RC6 update assistant with 8 prechecks feeding the dry-run rehearsal; a plan names only a verified image. Network confined to one module, GitHub only, GET only, no token. The real procedure written, **approved by the owner on 2026-12-17**, not run. No GitHub Release published, no device command. 161 tests on WSL | [018-report.json](018-report.json) |
| 019 | Pocket Hub's real phases, terminal only (D-064 to D-066) | Built on Loop 018 (`2f3fdf8`), branch `am/pocket-brain-hub-esptool-executor`: `esptool_exec.py` (the only module allowed `subprocess`; five esptool commands, no shell), `dump.py` (backup checks: partition table, boots 0x10000, ESP32-S3, fits), `hardware.py` and `python -m pocket_hub hardware identify|backup|flash`, one phase per typed phrase, journal file; `identify` kind; `release-draft` workflow (draft pre-releases from `main`, never run). Native Windows esptool chosen by the owner. Tested against a fake esptool; **nothing run on the reader**, no release, nothing merged | [019-report.json](019-report.json) |
| 020 | Pocket Hub's page takes a backup, in simulation (D-067) | Built on Loop 019 (`e9bb4d3`), branch `am/pocket-brain-hub-web-backup`: `backup_flow.py` (7 prechecks, plan and phrase, one job at a time with 4 stages, `SimulatedEsptool`), four API routes, a Take a backup panel and the list of backups in English and French; protected files in `simulated/backups`; no path reaches the page. Real use on Windows in Chromium. **No port opened, nothing read from the reader**, nothing merged | [020-report.json](020-report.json) |
| 021 | RC6 in Pocket Hub: audit, provenance, a simulated install with a mandatory backup (D-068) | Built on Loop 020 (`37654a8`), branch `am/pocket-brain-hub-rc-update`: RC6 audited (not a firmware: portal on a computer only), `docs/rc6-readiness.md` with the missing steps and a note for the portal stream; manifest `provenance`; `prepare_update` (12 prechecks, a kept backup named by the plan, a 4-stage job through the real executor and `SimulatedEsptool`); the page's update assistant rebuilt around it, in English and French. Real use on Windows in Chromium; CI 6/6 on draft PR #17, whose RC5 manifest carries provenance. **No port opened, nothing written**, nothing merged or published | [021-report.json](021-report.json) |
| 022 | RC6 becomes a firmware: the web portal in the X4 Pro image (D-051 to D-056, proposed or assumed) | Built on an integration branch that merges the portal stream (Loop 016) and the Hub stream (Loop 021), branch `am/pocket-brain-rc6-firmware-loop-022`. The portal's library and page are in the firmware: second door `/portal`, Web portal screen with the certificate's fingerprint, idle stop, index following the portal, trash and power-cut recovery in the card store. Firmware 0.7.0, tag `rc6`, 5,842,992 bytes, reproducible, release folder accepted by Pocket Hub's checker; CI builds the rc6 folder as a workflow artifact. **Nothing flashed; RC6 never ran on a reader**; no GitHub Release, no tag, no merge; no file under `hub/` changed. The server's wiring and the screen have no test on a computer. The decisions and the reader checks wait for the owner | [022-mission.md](022-mission.md), [022-report.json](022-report.json) |
| 023 | RC6 from CI in Pocket Hub: verified, imported, backup → install → rollback in simulation (D-069, proposed) | Built on Loop 022 (`0c1523c`, draft pull request #18), branch `am/pocket-brain-hub-rc6-integration`. Report 022 validated; CI artifact checked (`928d8908…70ac07`, 5/5 sums, two CI builds equal, manifest regenerated byte for byte); 16 tampered copies of the real folder, the unknown-field gap fixed; a rollback rehearsal (7 checks, `restore` plan from 0x0, 4 stages, simulated esptool only; the real executor still refuses restore); Hub 0.8.0. Tests: 235 on WSL and on Windows with the real RC6 folder, Node 42 on 20 and 24. Nothing flashed, no port opened, nothing published or merged | [report](023-report.json) |
| 022a | The server's idle stop becomes a setting on the reader; MCP clients are told (D-054: the direction is the owner's, the details proposed) | Follow-up of Loop 022 after the owner's message of 2026-12-18, branch `am/pocket-brain-rc6-firmware-loop-022a`, started from Loop 023's head. The quiet time is 15 minutes by default, or 30, 60 or 120 minutes, or none (RC5's rule); kept in the reader's NVS; changed only from the Ready menu, « Automatic stop »; no request can change it; the browser session's own 15 minutes are untouched. The server says the rule to each agent in the `instructions` of `initialize`. RC6 built again: 0.7.0, tag `rc6`, 5,846,832 bytes, SHA-256 `c1943c59…b9d5b2`, reproducible; it replaces the Loop 022 image. Approvals checked before recording: **none received for D-051 to D-053, D-055, D-056**. **Nothing flashed; RC6 never ran on a reader**; the firmware's wiring of the setting has no test on a computer; no GitHub Release, no tag, no merge; no file under `hub/` changed | [022a-mission.md](022a-mission.md), [022a-report.json](022a-report.json) |
| — | First upload | **Hard stop**: gate 0 (read-only), gate 1 (restore), gate 2 (RC1), each with its own authorisation | — |

## Done in Loop 003

- `firmware/`: pinned CrossPoint, 3 patches (checked), Pocket Brain screen, `HalNoteStore`, `build.sh` with a size gate, CI job `crosspoint`.
- `lib/pb_memory`: BM25 index, engine, three read tools; captures are searchable at once; 72 host checks; e2e extended.
- [docs/x4pro-flash-map.md](../docs/x4pro-flash-map.md): stock layout, NVS format v2, active slot app0, install plan.

## Done in Loop 004

- `lib/pb_tls`: device identity (P-256, self-signed certificate, SPKI pin), mbedTLS 3.6.6 fetched and checked by SHA-256.
- pbsim HTTPS only; `tools/pb-pair.sh` one-command pairing; back-off on bad credentials; e2e over pinned HTTPS.
- Firmware: agent server over `esp_https_server`, mDNS, pairing QR, approve/deny, agent list and revoke, NVS persistence. Compiled, never run.
- `tools/check-log-secrets.sh` in `make test`.

## Done in Loop 005

- Reproducible firmware: same bytes from two directories and on CI (D-023).
- `firmware/release.sh` and the CI artifact: firmware.bin, ELF, build-info, GPLv3 source bundle, SHA256SUMS.
- Index memory budget found with `tools/pbbench` and enforced (D-024).
- `make tidy` (clang-tidy 19) in CI; one real bug fixed (pairing answer pointed at http).
- [docs/flash-procedure.md](../docs/flash-procedure.md) (restore test first, D-025) and [docs/release-candidate.md](../docs/release-candidate.md) (checklist).

## Done in Loop 006

- The three backups compared offline: second = third; the first differs only in `nvs` (two items) and `littlefs` (two files), because the stock reader ran in between.
- `tools/flashimg/flashimg.py` (inspect, diff, check-app; 8 tests in `make test`) and `tools/windows-preflash-check.ps1` (read-only).
- RC1 from CI run 49720762629 verified; offline check PASS with one warning (ESP-IDF 6.1 bootloader, 5.5 app).
- [docs/pre-flash-readiness.md](../docs/pre-flash-readiness.md): GO/NO-GO, gate 0 added to the procedure (D-026).

## Blocking the first upload (not software)

1. ~~Second backup read with a matching SHA-256~~: done (`x4-second` = `x4-third`).
2. ~~A copy of the restore image on another disk~~: done (owner); `C:\Backup` closed to other local accounts (recommended).
3. ~~esptool reaches the device~~: done in WSL through usbipd (Loop 007a); the procedure is written for it.
4. Owner confirmation of D-015 to D-026 (D-027 accepted).
5. ~~Authorisation 0, read-only gate 0~~: done in Loop 007a; `x4-fourth.bin` matches the device's six system regions (D-027).
6. ~~Authorisation 1, restore test~~: done 2026-12-16; full image verified, stock reader restarted (owner).
7. ~~Authorisation 2, RC1 written at 0x10000~~: done 2026-12-16; verified; CrossPoint boots (owner).
8. ~~RC2 written at 0x10000 (« go RC2 »)~~: done 2026-12-16; 4 of 4 digests matched; touch pairing works, both agents kept (owner). See §12.
9. ~~RC2.1 written at 0x10000 (« go RC2.1 »)~~: done 2026-12-16; TLS works again (RC2 had run out of internal RAM); MCP 0.3.1 and searches checked. See §13.

Details: [docs/pre-flash-readiness.md](../docs/pre-flash-readiness.md) §6.

## Carried over

- Owner confirmation of D-002, D-009, D-011 to D-026.
- Dependabot PRs #1 and #2.
- Tunnel test credentials (later loops).
- First-run measures on the device: TLS heap, key generation time, index time, screens.
- Next feature loops (after the first install): semantic index, OpenAI tunnel.
