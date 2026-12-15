# Infrastructure · Pocket Brain

> Last reviewed: 2026-12-15.

Pocket Brain has no hosted infrastructure, and will not have any: it is firmware plus host tools. This page covers how it is built, checked and (later) delivered.

## Environments

| Environment | What runs there | Status |
|---|---|---|
| Developer machine (Linux/WSL 2) | `make test`, `pbcard`, PlatformIO build | In use |
| GitHub Actions | Same host checks plus a gitleaks secret scan | Built (Loop 001) |
| The reader | Firmware | **Not deployed.** No upload until the recovery plan is validated |

## Build and delivery

```mermaid
---
title: Build and delivery path (scope: Loop 001 actual, dashed = future) · Last reviewed: 2026-12-15
---
flowchart LR
  dev[Developer: make format lint test scan] --> push[git push / pull request]
  push --> ci[GitHub Actions: format-check, lint, test, scan, gitleaks]
  ci --> main[(main branch)]
  main -. future: tagged release .-> rel[Release: firmware.bin + license bundle + source]
  rel -. user choice, after backup .-> device[Reader]
```

The diagram shows that today the code goes from a developer's checks through CI to `main`, and stops there. The dashed path (releases and installing them on a device) does not exist yet and depends on the backup and recovery plan. It leaves out the PlatformIO firmware build in CI, which is planned once the toolchain download is cached.

## Secrets

Loop 001 has no secrets. Future names, never values: device Wi-Fi credentials and MCP pairing token (stored on the device), tunnel client credentials (stored by MCP Tunnel Manager on the user's computer). None of them belongs in this repository.

## Backups

Device flash backups are private and live outside Git. See [docs/backup-and-recovery.md](docs/backup-and-recovery.md).

## Costs

None. GitHub Actions minutes on a public repository.
