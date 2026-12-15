# Decisions · Pocket Brain

Status values: **confirmed** (by the owner), **proposed** (agent recommendation), **assumed** (default taken while the owner was away), **superseded**.

## D-001 · Public repository on GitHub — confirmed (2026-12-15)
- **Context:** open-source project run with Loop0.
- **Decision:** public repository `sonixz/pocket-brain`. "propriétaire confirme dépôt GitHub public pocket-brain" (owner, 2026-12-15).
- **Consequences:** strict `.gitignore`, a public-safety scan and redacted hardware documents. Private material lives in the owner's Second Brain or local backups.

## D-002 · MIT for original code — proposed (2026-12-15)
- **Context:** "MIT proposé pour code original; audit dépendances et notices obligatoire avant release" (owner's note, 2026-12-15).
- **Alternatives:** Apache-2.0 (patent grant, longer notices); GPLv3 (aligned with CrossPoint's combined binary).
- **Consequences:** the source stays MIT. A binary that links wolfSSL would be GPLv3 as a whole.

## D-003 · Stack: C++17 core tested on the host + PlatformIO/Arduino-ESP32 firmware — proposed (2026-12-15)
- **Context:** the owner asked for "Architecture C++/PlatformIO proposée". CrossPoint uses the same platform (pioarduino 55.03.311, Arduino framework).
- **Alternatives:** ESP-IDF directly (more control, less reuse); Rust on ESP32-C3 (safer memory, little e-ink ecosystem).
- **Why:** reuse of the e-ink drivers and the community stack. The core has no Arduino dependency, so it runs host tests in milliseconds.

## D-004 · No CrossPoint fork in Loop 001; reuse decision in Loop 002 — proposed
- **Context:** CrossPoint and the FreeInk SDK are MIT, but CrossPoint's combined binary is GPLv3 (wolfSSL).
- **Options for Loop 002:** (a) fork CrossPoint and add a Notes mode; (b) start clean and depend on the FreeInk SDK for display and input; (c) contribute upstream.
- **Leaning:** (b), keeping the firmware permissive and free of wolfSSL. To be decided on evidence: RAM headroom, driver coverage of the confirmed model.

## D-005 · Target chip ESP32-C3 (Xteink X4/X3) — assumed
- **Evidence:** Espressif USB-Serial/JTAG (303A:1001) seen on Windows. CrossPoint lists X4/X3 as ESP32-C3.
- **Revisit:** when the owner confirms the model, or after an authorised `get_security_info`.

## D-006 · Host checks via Makefile, not CMake — proposed
- **Why:** g++ and make are present everywhere. CMake is not installed. The core is small.
- **Revisit:** if the core grows beyond a handful of files or needs a Windows-native build.

## D-007 · Never burn eFuses, never enable secure boot or flash encryption from this project — proposed
- **Why:** these changes cannot be undone, and they can make the device impossible to reflash or restore. This is consistent with the owner's ban on "eFuse" actions without authorisation.
