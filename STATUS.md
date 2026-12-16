# Status · Pocket Brain

> Verified on 2026-12-16, end of Loop 007a.

| Area | State | Evidence |
|---|---|---|
| Target | Xteink X4 Pro, ESP32-S3, 16 MB flash, 8 MB PSRAM; Secure Boot and Flash Encryption off | [docs/hardware-audit.md](docs/hardware-audit.md), D-010 |
| Core library | Unchanged since Loop 001; 55 checks pass under ASan/UBSan | `make test` |
| MCP service (`lib/pb_mcp`) | Tokens, pairing, MCP 2026-07-28 + 2025-11-25, HTTP routes, two notebook tools; 186 checks pass under ASan/UBSan | `make test` |
| Memory engine (`lib/pb_memory`) | Bounded BM25 search over PARA notes; tools `pb_memory_search`, `pb_read_note`, `pb_list_notes`; captures searchable at once; 72 checks pass under ASan/UBSan | `make test` |
| TLS and pairing | `pb_tls` makes the device identity (P-256, self-signed, SPKI pin; 27 checks); `pb-pair` pairs in one command over pinned HTTPS; failed-auth back-off (429) | `make test`, `make e2e` |
| Simulator | `pbsim` serves MCP over **pinned HTTPS only** on 127.0.0.1 and indexes its card folder at start; end-to-end curl test passes (401 → pairing → ping → scoped tools/list → write refused → capture → search, read, list → path traversal refused → revoke → 401) | `make e2e`, `make sim` |
| Tunnel | Secure MCP Tunnel message layer prototyped and unit-tested; never connected to OpenAI | [docs/secure-mcp-tunnel-study.md](docs/secure-mcp-tunnel-study.md) |
| Firmware (CrossPoint + Pocket Brain) | Pinned CrossPoint + 3 patches + Pocket Brain screen with the agent server over HTTPS (`esp_https_server`), pairing QR, approve/deny, agent list and revoke, identity and tokens in NVS, memory engine; `firmware.bin` 5 620 656 bytes (CrossPoint alone 5 405 952), size gate 0x640000. **Never uploaded; never run.** Release candidate RC1: reproducible (D-023), source bundle, hashes; see [docs/release-candidate.md](docs/release-candidate.md). | `firmware/build.sh`, CI job `crosspoint` |
| Firmware (standalone skeleton) | `x4pro` env builds: 29.8 KB RAM / 423 KB flash; kept for quick checks | `pio run -e x4pro`, CI firmware job |
| Flash map | Stock layout, NVS format, active slot and install plan read offline from the owner's backup | [docs/x4pro-flash-map.md](docs/x4pro-flash-map.md) |
| CI | Host job (format, lint, test, e2e, scan), firmware job, gitleaks | GitHub Actions |
| Backup | Three full 16 MB reads by the owner (Web Serial); the second and third are equal, the first differs only in `nvs`/`littlefs` (explained). **Off-disk copy and restore test not done.** | [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md) |
| Pre-flash readiness | RC1 passes the offline check against the stock bootloader and partition table (1 warning: ESP-IDF 6.1 bootloader, 5.5 app). Loop 007 hardware preflight (read-only): device attached to WSL as `/dev/ttyACM0`; esptool 5.3.0 available in WSL, not on Windows. **No device command ran**: every esptool connection reads eFuse registers, which the Loop 007 mandate excludes. Loop 007a: the owner allowed the read-only eFuse reads; the esptool code review found no flash, flash-status or eFuse write in the two commands, then the owner reconnected the device: `flash-id` **passed** (ESP32-S3 v0.2, 16 MB flash, 8 MB PSRAM) and `verify-flash` of `x4-third.bin` **failed with a digest mismatch** ; a per-region check then matched all six system regions (bootloader, partition table, otadata, both apps, coredump): only the stock reader's data (`nvs`, `littlefs`) changed. A fresh backup is needed before any restore test. Gates 0, 1 and 2: NO-GO. | [docs/pre-flash-readiness.md](docs/pre-flash-readiness.md), `tools/flashimg` |
| CrossPoint | Integrated in-repo as patch series + overlay (D-015); binary GPLv3, libraries MIT (D-009); nothing installed | [docs/crosspoint-integration.md](docs/crosspoint-integration.md), [firmware/README.md](firmware/README.md) |
