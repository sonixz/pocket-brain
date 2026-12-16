# Roadmap

Pocket Brain is built in loops (see [LOOP.md](LOOP.md)). Each loop is reviewed and accepted by the owner. Since 2026-12-15 the owner lets software loops follow each other without a stop in between, up to a release candidate; device writes still need a separate authorisation. Progress: [loops/TRACKER.md](loops/TRACKER.md). This roadmap is a plan, not a promise. Dates are not set.

| Loop | Theme | Main outcome | Hardware actions |
|---|---|---|---|
| **001** | Foundation and audit | Public repo, docs, host-tested core, `pbcard`, non-destructive hardware audit, backup and recovery plan | None (inventory only) |
| **002** | X4 Pro retarget and MCP slice on the host | Authenticated MCP over HTTP (tokens, device-confirmed pairing, 2026-07-28 + 2025-11-25), `pbsim`, e2e test in CI, X4 Pro firmware build, ESP32-S3 resources, TLS/secrets risks, tunnel study and prototype, CrossPoint/GPL plan | None (one authorised read-only security query; owner-made backup) |
| **003** | CrossPoint integration and memory engine | Pinned CrossPoint + 3 patches + Pocket Brain screen, built in CI with a size gate; `pb_memory` BM25 search and 3 read tools; X4 Pro flash map from the backup | None |
| 004 | Security | Device MCP server over HTTPS (certificate pinned in the pairing QR), pairing screen, tokens in NVS (hashes only), failed-auth rate limit, CrossPoint's unauthenticated routes guarded | None |
| 005 | Release candidate | Artifacts with SHA-256 manifest, GPLv3 source bundle, flash and rollback procedure, static analysis, known limits, pre-flash checklist; then the owner's separate authorisation is asked | **Hard stop** before any write |
| 006 | Pre-flash readiness | Explain the three backups, read-only inventory, offline RC1 compatibility check, GO/NO-GO gates 0–2 | **Hard stop** kept; no write |
| **007** | Hardware preflight (read-only) | Launch parameters, device state, esptool review, preflight GO/NO-GO; no device command because eFuse reads were excluded | **Hard stop** kept |
| 008+ | Remote and V2 | Tunnel through the official client, then native; embeddings as an extra ranking signal; PARA classification by the archivist | — |

## Principles that shape the order

1. **Recovery before features.** No firmware is written to the device before a verified full backup exists and the restore path is known.
2. **Local-first.** The notebook works without a network. Network access is opt-in, per agent, read-only by default.
3. **Bounded work.** Every parser and buffer has a hard limit, even with 8 MB of PSRAM.
4. **Public by design.** The repository never holds personal data, dumps, books, credentials or hardware identifiers.
