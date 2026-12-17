# Infrastructure · Pocket Brain

> Last reviewed: 2026-12-17 (the project site row and section; the rest dates from 2026-12-15).

Pocket Brain has no hosted infrastructure for the product, and will not have any: it is firmware plus host tools. The only thing that may be hosted is a static project site. This page covers how it is built, checked and (later) delivered.

## Environments

| Environment | What runs there | Status |
|---|---|---|
| Developer machine (Linux/WSL 2) | `make test`, `pbcard`, PlatformIO build | In use |
| GitHub Actions | Same host checks plus a gitleaks secret scan; firmware builds; since Loop 013 a `hub` job runs the Hub's format, lint, types and tests on Ubuntu and on Windows | Built (Loop 001); `hub` job added in Loop 013; first run green on 2026-12-17 on Ubuntu and Windows (run 50127667682, pull request #9) |
| GitHub Pages | The project site: landing page, simulator, devlog ([docs/site.md](docs/site.md)) | **Online since 2026-12-17** at `https://sonixz.github.io/pocket-brain/`, source GitHub Actions. The workflow starts only by hand, from `main` (Loop 012) |
| The owner's computer (Windows or Linux) | Pocket Hub, the Desktop Hub (`hub/`): a page served on 127.0.0.1 only, started by hand with `python -m pocket_hub serve`; nothing installed, no service, no autostart | **Built (Loop 013), simulated devices only**; no hardware path |
| The reader | Firmware | **Installed by hand on the owner's reader** (RC5 on 2026-12-17). Each install is a separate step the owner authorises; nothing deploys by itself ([docs/flash-procedure.md](docs/flash-procedure.md)) |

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

## The project site

`make site` assembles a folder of plain files; CI does it on every pull request and fails if a page would load anything from another host. Publishing is a separate workflow, [.github/workflows/pages.yml](.github/workflows/pages.yml), which runs only when someone starts it, and publishes from `main` only. GitHub Pages was turned on and the workflow first ran on 2026-12-17, on the owner's go. The site has no server side, no tracker and no cookie.

## Secrets

Loop 001 has no secrets. Pocket Hub makes a random session key at each launch, keeps it in memory and in the browser's HttpOnly cookie, and never writes it to disk or to its log. Future names, never values: the OpenAI API key of the Hub's assistant (in the operating system's keyring: Windows Credential Manager or the Secret Service on Linux, never in a file of this repository or in the page); device Wi-Fi credentials and MCP pairing token (stored on the device), tunnel client credentials (stored by MCP Tunnel Manager on the user's computer). None of them belongs in this repository.

## Backups

Device flash backups are private and live outside Git. See [docs/backup-and-recovery.md](docs/backup-and-recovery.md).

## Costs

None. GitHub Actions minutes on a public repository.
