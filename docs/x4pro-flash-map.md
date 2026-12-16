# Xteink X4 Pro · flash map, board and first-install plan

> Loop 003 · 2026-12-15 · Status labels: **established** (read from a named source), **hypothesis** (likely, not tested here), **unknown**.
> No device was touched to write this page. Facts about the owner's unit come from an **offline analysis of the owner's private 16 MB backup file** (made by the owner with CrossPoint's web debug tool). This page publishes no MAC address, serial number or checksum of that file.

## 1. The chip and its memory

| Fact | Status | Source |
|---|---|---|
| ESP32-S3 (QFN56), revision v0.2 | Established | Read-only chip query, Loop 001 (owner-authorised) |
| 16 MB flash, DIO mode, 80 MHz | Established | Same query; the bootloader header in the backup file |
| 8 MB octal PSRAM (OPI) | Established | Same query; FreeInk SDK X4 Pro doc |
| Secure Boot off, Flash Encryption off, eFuse key blocks empty | Established | Read-only security query, Loop 001 |
| Build profile: PlatformIO board `esp32-s3-devkitc1-n16r8`, `memory_type = dio_opi`, `BOARD_HAS_PSRAM` | Established | CrossPoint `platformio.ini`, env `x4pro` |

Because Secure Boot and Flash Encryption are off, an unsigned app image boots, and a full 16 MB write restores the unit exactly. No step in this project touches eFuses.

## 2. The stock flash layout (owner's unit)

```mermaid
---
title: Stock flash layout of the owner's X4 Pro (scope: read offline from the backup file) · Last reviewed: 2026-12-15
---
flowchart LR
  boot["0x0000 bootloader, ESP-IDF v6.1"] --> pt["0x8000 partition table"]
  pt --> nvs["0x9000 nvs, 20 KB"]
  nvs --> ota["0xE000 otadata, 8 KB"]
  ota --> app0["0x10000 app0, 7.875 MB, vendor app (active)"]
  app0 --> app1["0x7F0000 app1, 7.875 MB, erased"]
  app1 --> lfs["0xFD0000 littlefs, 80 KB"]
  lfs --> core["0xFE4000 coredump, 112 KB"]
```

*The stock 16 MB layout, left to right by address. The vendor app runs from app0; app1 is empty. A CrossPoint app-only install writes only the app0 region.*

| Partition | Type / subtype | Offset | Size | Content in the backup | Status |
|---|---|---|---|---|---|
| (bootloader) | — | 0x0000 | — | ESP-IDF v6.1 bootloader, DIO, 16 MB, 80 MHz; checksum and SHA-256 valid | Established |
| (partition table) | — | 0x8000 | 0xC00 | Table MD5 valid | Established |
| nvs | data / nvs | 0x9000 | 0x5000 | NVS format v2 (page version byte 0xFE); 3 pages used, 2 empty | Established |
| otadata | data / ota | 0xE000 | 0x2000 | Sequence 1, so **app0 boots**; second sector erased | Established |
| app0 | app / ota_0 | 0x10000 | 0x7E0000 | Vendor app, ESP-IDF v6.1, about 6.2 MB; checksum and SHA-256 valid | Established |
| app1 | app / ota_1 | 0x7F0000 | 0x7E0000 | Erased | Established |
| littlefs | data / 0x83 | 0xFD0000 | 0x14000 | About 21 KB of data | Established |
| coredump | data / coredump | 0xFE4000 | 0x1C000 | Erased | Established |

The FreeInk SDK notes that its reference unit booted **app1**. The owner's unit boots **app0**. Units differ, so the procedure must read otadata from the unit's own backup before any write.

## 3. How the Pocket Brain firmware is installed (plan, not done)

CrossPoint documents the X4 Pro install as **one write of `firmware.bin` at 0x10000**. The vendor bootloader, partition table, NVS, otadata, littlefs and coredump stay as they are.

| Question | Answer | Status |
|---|---|---|
| Does the image fit? | `firmware.bin` is 5 422 880 bytes. The stock app0 slot is 8 257 536 bytes; CrossPoint's own slot is 6 553 600 bytes. The build fails above 6 553 600. | Established (Loop 003 build) |
| Will the stock bootloader boot it? | otadata selects app0, and app0 is where the image goes. CrossPoint documents this exact install for the X4 Pro. | Established by CrossPoint's README; **not tested by this project** |
| IDF 6.1 bootloader with an IDF 5.5 app | The ESP32-S3 second-stage bootloader loads any valid app image with a matching chip ID and a minimum chip revision the chip meets. | Hypothesis, backed by CrossPoint's documented install |
| Is the NVS kept? | The stock NVS uses format v2, the same format ESP-IDF 5.5 writes, and has 2 free pages. `nvs_flash_init` should therefore open it without erasing it. CrossPoint then adds its own keys. | Format: established. Runtime behaviour: hypothesis |
| Is the stock littlefs kept? | CrossPoint only looks for a data partition of subtype SPIFFS (0x82) for its font cache. The stock partition is subtype 0x83, so CrossPoint never finds or writes it. | Established by reading CrossPoint's `FlashBlobCache.cpp` |
| OTA updates from CrossPoint later | They target the next OTA slot (app1, 0x7F0000) and then switch otadata. | Established by reading CrossPoint's `esp_ota_get_next_update_partition` use |
| Rollback | Write the owner's full 16 MB backup at 0x0. | Procedure: Loop 005. **Restore not tested.** |

**Hard stop.** Nothing in this table has been done on the device. Three things are still missing:

- a second backup read, with a matching SHA-256 compared privately by the owner;
- a tested restore path;
- the owner's separate, explicit authorisation for the exact write.

## 4. Board wiring (from the FreeInk SDK)

Source: `freeink-sdk/docs/xteink-x4pro-support.md` at the pinned SDK commit. CrossPoint drives all of it. Pocket Brain does not touch these pins.

| Block | Pins / bus | Status |
|---|---|---|
| E-ink display 800×480 (SSD1677, or UC8179/UC8279 by batch; runtime probe) | SPI SCLK 12, MOSI 11, CS 13, DC 18, RST 14, BUSY 6 | Established (SDK doc) |
| BOE panel variants 0x40–0x42 | Supported by probe; grayscale tuning **pending hardware validation** in the SDK | Established as pending |
| Buttons | Left GPIO0, Right GPIO7, Power GPIO3; Home is a GT911 capacitive key | Established (SDK doc) |
| Power rails | GPIO1 held high; GPIO2 touch power enable (active low) | Established (SDK doc) |
| microSD | SDMMC 1-bit: CLK 41, CMD 42, DAT0 40; enable GPIO5 (active low, power-cycled before mount) | Established (SDK doc) |
| I²C (SDA 39, SCL 38) | RTC BM8563 0x51, fuel gauge CW2017 0x63, touch GT911 0x5D | Established (SDK doc) |
| USB | Native USB on GPIO19/20 (Serial/JTAG, and USB mass storage in CrossPoint) | Established (SDK doc, CrossPoint `FREEINK_CAP_USB_MSC`) |
| Charger status / front light | GPIO21 / cool GPIO8, warm GPIO9 (25 kHz PWM) | Established (SDK doc) |

GPIO0 is a strapping pin and is also the Left button. Holding Left at power-on can enter the ROM download mode. The owner should know this before any install.

## 5. Memory budget for Pocket Brain

| Item | Value | Status |
|---|---|---|
| CrossPoint x4pro baseline, unmodified | RAM 113 676 B (static), flash 5 400 682 B, `firmware.bin` 5 405 952 B | Established (Loop 003 build) |
| With Pocket Brain (screen + memory engine) | RAM 113 708 B (+32 B), flash 5 417 614 B (+16 932 B), `firmware.bin` 5 422 880 B | Established (Loop 003 build) |
| With the agent server (HTTPS, pairing, NVS, pb_tls) | RAM 114 196 B (+520 B over baseline), flash 5 615 394 B (+214 712 B), `firmware.bin` 5 620 656 B | Established (Loop 004 build) |
| TLS session heap | mbedTLS allocates from internal RAM only (`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`), 16 KB records; about 40–50 KB per handshake; at most 2 open sockets | Config established; size is a hypothesis to measure on first run |
| Index limits | 4 000 notes, 60 000 distinct words, 32 KB of text per note, 256 KB largest readable note | Established (code) |
| Where the index lives | Heap; with `CONFIG_SPIRAM_USE_MALLOC`, large blocks go to the 8 MB PSRAM | Hypothesis until measured on the unit |
| Index for 1 000 synthetic notes (host, `make bench`) | 150 words each: 145 703 postings, about 2.1 MB of heap, rebuilt in about 50 ms. 300 words each: the budget stops at 916 notes, about 3.3 MB | Established on the host (64-bit); the 32-bit device needs less per entry (hypothesis) |
| Index budget | 250 000 postings, about 2 MB (D-024); notes beyond it are left out and the screen shows `+` | Established (unit test) |
| Index time on the device | Not measured | Unknown until the first run |

## 6. Related pages

- [backup-and-recovery.md](backup-and-recovery.md): backup status and the restore plan.
- [crosspoint-integration.md](crosspoint-integration.md): how the firmware is built from CrossPoint.
- [esp32s3-resources.md](esp32s3-resources.md): RAM, PSRAM and flash budgets.
- [security-tls-secrets.md](security-tls-secrets.md): TLS and token storage plan (Loop 004).
