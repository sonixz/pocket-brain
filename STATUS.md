# Status · Pocket Brain

> Verified on 2026-12-15, end of Loop 002.

| Area | State | Evidence |
|---|---|---|
| Target | Xteink X4 Pro, ESP32-S3, 16 MB flash, 8 MB PSRAM; Secure Boot and Flash Encryption off | [docs/hardware-audit.md](docs/hardware-audit.md), D-010 |
| Core library | Unchanged since Loop 001; 55 checks pass under ASan/UBSan | `make test` |
| MCP service (`lib/pb_mcp`) | Tokens, pairing, MCP 2026-07-28 + 2025-11-25, HTTP routes, two notebook tools; 186 checks pass under ASan/UBSan | `make test` |
| Simulator | `pbsim` serves MCP over HTTP on 127.0.0.1; end-to-end curl test passes (401 → pairing → ping → scoped tools/list → write refused → capture → revoke → 401) | `make e2e`, `make sim` |
| Tunnel | Secure MCP Tunnel message layer prototyped and unit-tested; never connected to OpenAI | [docs/secure-mcp-tunnel-study.md](docs/secure-mcp-tunnel-study.md) |
| Firmware | `x4pro` env builds: 29.8 KB RAM / 423 KB flash; with Wi-Fi + WebServer + mDNS 49.1 KB / 1.0 MB. **Never uploaded.** | `pio run -e x4pro`, CI firmware job |
| CI | Host job (format, lint, test, e2e, scan), firmware job, gitleaks | GitHub Actions |
| Backup | One full 16 MB read made by the owner with the CrossPoint web debug tool. **Second read and restore test not done.** | [docs/backup-and-recovery.md](docs/backup-and-recovery.md) |
| CrossPoint | Reuse decided (fork, D-008); GPLv3 binary consequence documented (D-009); nothing installed | [docs/crosspoint-integration.md](docs/crosspoint-integration.md) |
