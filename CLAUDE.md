# CLAUDE.md · Pocket Brain

Way of working: read [LOOP.md](LOOP.md) first.

## Commands
- Host build and tests: `make test` (g++, C++17, ASan/UBSan)
- Lint: `make lint` · Format: `make format` / `make format-check` (clang-format 19)
- Public-safety scan: `make scan`
- Firmware skeleton build only: `pio run -e esp32c3` (or `esp32s3`)
- Tooling used in Loop 001: a user venv with `pip install clang-format==19.1.7 platformio`

## Hard rules
- Never flash, erase, burn eFuses, unlock, reset the device, enter the bootloader or open its serial port without explicit owner authorisation for that exact action. No `pio run -t upload`, no `esptool`, no `pio device monitor`.
- Never commit secrets, dumps, user notes, books, logs or hardware identifiers (MAC, USB serial). Run `make scan` before committing.
- Repository files in English. Project notes go to the owner's Second Brain, not here.
