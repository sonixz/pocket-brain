# Security policy

Pocket Brain is pre-alpha firmware for a personal device that holds private notes. Security issues matter even at this stage.

## Reporting a vulnerability

Please **do not open a public issue** for a vulnerability. Use GitHub's private vulnerability reporting on this repository (Security tab → "Report a vulnerability"). We aim to acknowledge reports within 7 days. There is no bug bounty.

Do not include personal notes, flash dumps, credentials or device identifiers (MAC address, USB serial number) in a report. A minimal reproduction with synthetic data is enough.

## Supported versions

There is no release yet. Only the `main` branch is maintained.

## Practices in place (Loop 001)

| Practice | Where |
|---|---|
| Strict `.gitignore` for secrets, dumps, user data, books, logs and hardware identifiers | `.gitignore` |
| Public-safety scan (secrets, MAC addresses, USB serials, Windows instance ids, forbidden file types) | `tools/scan-public.sh`, `make scan`, CI |
| Secret scanning with gitleaks | CI |
| All path input passes one guard: no traversal, no hidden files, no absolute paths, FAT-safe names | `lib/pb_core/src/note_path.cpp` + tests |
| Bounded parsers (size, key and list limits) | `lib/pb_core/src/front_matter.cpp` + tests |
| Host tests run with AddressSanitizer and UndefinedBehaviorSanitizer | `make test` |
| No flashing, erasing, eFuse or unlocking code or instructions to run them | Repository-wide rule, see `docs/backup-and-recovery.md` |

## Security design commitments (future loops)

- **MCP is read-only by default.** Writing (capture) is a separate, explicit permission. Flashing or firmware updates are **never** exposed over MCP.
- **No public inbound port.** Remote access only goes through a tunnel client that the user runs and configures on their own computer.
- **Wi-Fi credentials and pairing tokens stay on the device** (or in the user's local config) and are never logged.
- **eFuses are never burned** by Pocket Brain tooling. Secure boot and flash encryption are not enabled by this project: doing so can make a device impossible to reflash.

## Hardware safety

Writing firmware to an e-reader can make it unusable ("brick" it), especially on vendor-locked units. Pocket Brain documents a backup and recovery plan ([docs/backup-and-recovery.md](docs/backup-and-recovery.md)). Follow it before any write, and only on a device you own.
