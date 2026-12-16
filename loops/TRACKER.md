# Loop tracker · road to the first X4 Pro firmware

The owner's directive of 2026-12-15: run the software loops one after another, without asking for approval at each loop, up to a firmware ready for a first upload. Then **stop** and ask for a separate, explicit authorisation before any write to the device.

| Loop | Theme | State | Report |
|---|---|---|---|
| 001 | Foundation and audit | Done | [001-report.json](001-report.json) |
| 002 | X4 Pro retarget, MCP slice on the host | Done | [002-report.json](002-report.json) |
| 003 | CrossPoint integration, flash map, memory engine | Done (software, CI green on a469026); device checks `not_run` | [003-report.json](003-report.json) |
| 004 | Security: HTTPS with pinned certificate, pairing screen, tokens in NVS, rate limit, CrossPoint routes | Done (software); device checks `not_run` | [004-report.json](004-report.json) |
| 005 | Release candidate: artifacts, hashes, source bundle, flash and rollback procedure, pre-flash checklist | Done; **hard stop reached** | [005-report.json](005-report.json) |
| — | First upload | **Hard stop**: owner's separate authorisation, second backup read, tested restore | — |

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

## Blocking the first upload (not software)

1. Second backup read with a matching SHA-256 (owner, private).
2. Two copies of the backup outside the repository (owner).
3. Authorisation 1: restore test (the backup written back, verified), then the device checked by the owner.
4. Owner confirmation of D-015 to D-025.
5. esptool 5.3.0 on Windows and the X4 Pro's COM port (owner).
6. Authorisation 2: RC1 written at 0x10000.

Details: [docs/release-candidate.md](../docs/release-candidate.md) §3–4.

## Carried over

- Owner confirmation of D-002, D-009, D-011 to D-025.
- Dependabot PRs #1 and #2.
- Tunnel test credentials (later loops).
- First-run measures on the device: TLS heap, key generation time, index time, screens.
- Next feature loops (after the first install): semantic index, OpenAI tunnel.
