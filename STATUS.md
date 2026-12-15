# Status · Pocket Brain

> Verified on 2026-12-15, end of Loop 001.

| Area | State | Evidence |
|---|---|---|
| Repository | Public foundation: docs, license, security policy, strict ignore rules | This commit |
| Core library | PARA places, note path guard, front-matter parser; 55 unit checks pass under ASan/UBSan | `make test` |
| Host tool | `pbcard check` validates a card folder (read-only) | `make test` runs it on good and bad fixtures |
| CI | GitHub Actions green on main (format, lint, test, scan, gitleaks) | Actions tab |
| Firmware | Skeleton builds for ESP32-C3: RAM 4.4% (14,468 / 327,680 B), flash 22.7% of the 1.25 MB app partition | `pio run -e esp32c3` (not in CI yet). **Never uploaded.** |
| Device | Espressif USB-Serial/JTAG seen on Windows; model, chip variant and protections unconfirmed | [docs/hardware-audit.md](docs/hardware-audit.md) |
| USB in WSL | **Blocked:** usbipd-win not installed (owner action, admin) | [docs/hardware-audit.md §3](docs/hardware-audit.md#3-owner-action-to-unblock-usb-in-wsl-not-executed) |
| Backup | Plan written, not executed | [docs/backup-and-recovery.md](docs/backup-and-recovery.md) |
| Licenses | CrossPoint and its dependencies audited; wolfSSL makes CrossPoint's binary GPLv3 | [docs/third-party-licenses.md](docs/third-party-licenses.md) |
