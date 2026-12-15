# Backlog · Pocket Brain

In order. Items need the owner's go before they start.

1. **Owner:** install usbipd-win and attach the device to WSL ([docs/hardware-audit.md §3](docs/hardware-audit.md)).
2. **Owner:** confirm the exact model (label or box) and whether the unit was bought from a store that "USB-locks" devices.
3. **Owner authorisation needed:** run `esptool.py --chip auto get_security_info` once (read-only, resets into download mode). Keep the output private.
4. **Owner authorisation needed:** full flash backup, twice, with checksums ([docs/backup-and-recovery.md](docs/backup-and-recovery.md)).
5. Decide CrossPoint fork vs FreeInk SDK reuse (D-004) on evidence: RAM headroom, display driver for the confirmed model.
6. Storage layer: SdFat, note index per place, bounded search; host simulator of the card on top of `pb_core`.
7. E-ink UI: browse places, read a note, capture into Inbox.
8. Add the PlatformIO build to CI with a cached toolchain.
9. MCP over USB: device JSON-RPC framing + host bridge (stdio), `doctor` command.
10. MCP over Wi-Fi with pairing token, read-only default; deep sleep; battery measurements.
11. Gateway via MCP Tunnel Manager.
12. EPUB (DRM-free) reader and Calibre import.
13. BLE keyboard; Second Brain archivist sync.
