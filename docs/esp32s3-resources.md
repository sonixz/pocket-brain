# ESP32-S3 resource analysis (Xteink X4 Pro)

> Loop 002 · Measured: 2026-12-15 · Last reviewed: 2026-12-15
> Each figure is marked **Measured** (build output in this repository), **Established** (read from the device or a cited source) or **Estimate** (to be measured on the device, which has not run Pocket Brain yet).

## 1. The hardware budget

| Resource | Value | Status / source |
|---|---|---|
| CPU | ESP32-S3 (QFN56) rev v0.2, dual-core Xtensa LX7, 240 MHz | Established: authorised `get_security_info` read, 2026-12-15 ([hardware-audit.md](hardware-audit.md)) |
| Internal SRAM | 512 KB (part is reserved for caches, ROM and the Wi-Fi stack) | Established: [ESP32-S3 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf) |
| PSRAM | 8 MB, embedded, octal (OPI) | Established: chip description read from the device |
| Flash | 16 MB, quad SPI, 3.3 V | Established: JEDEC id read from the device |
| Static RAM reported by the linker | 327,680 B (the `dram0` segment the linker can place static data in) | Measured: PlatformIO output |
| App partition | 6,553,600 B each (`app0`, `app1`, OTA pair) | Measured: [`partitions/x4pro-16MB.csv`](../partitions/x4pro-16MB.csv), same layout as CrossPoint |

## 2. What Pocket Brain costs today

Built with `pio run -e x4pro` (pioarduino 55.03.311, Arduino-ESP32 3.3.x, `-Os` default), 2026-12-15:

| Build | Static RAM | Flash (app image) | Status |
|---|---|---|---|
| Core + MCP service, **no network** (default build) | 29,784 B (9.1 %) | 422,976 B (6.5 % of 6.25 MB) | Measured |
| Same + Wi-Fi station + `WebServer` + mDNS linked (placeholder credentials) | 49,116 B (15.0 %) | 1,005,383 B (15.3 %) | Measured |
| Delta for the network stack and the HTTP server | +19.3 KB | +582 KB | Measured (difference) |
| CrossPoint Reader x4pro firmware, for comparison | — | about 6 MB budget per OTA slot; the real image size has not been measured here | To measure in Loop 003 when building the fork |

Static RAM is only what the linker places. At run time the heap holds much more:

| Run-time item | Size | Status |
|---|---|---|
| Token store: 16 records × (id 11 B, name ≤ 48 B, hash 64 B, timestamps) | < 4 KB | Estimate from the code (`kMaxTokens = 16`) |
| One MCP request: body ≤ 64 KB (`kMaxBodyBytes`) + ArduinoJson document | ≤ 2 × body in the worst case, typically < 8 KB | Estimate. Put request buffers in PSRAM on the device. |
| Wi-Fi station (Arduino-ESP32 defaults) | about 40–60 KB of internal heap | Estimate from Espressif's [Wi-Fi buffer configuration](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/wifi.html); to measure with `ESP.getFreeHeap()` |
| One TLS client session with mbedTLS (for the OpenAI tunnel) | about 30–50 KB during the handshake, with 16 KB input record buffers | Estimate; see [security-tls-secrets.md](security-tls-secrets.md). Can be moved to PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`), at a speed cost. |
| E-ink frame buffer | the X4 Pro panel resolution × 1 bit per pixel, or 2 bits for grey levels; tens of KB | Estimate; CrossPoint owns this today |

## 3. Conclusions

1. **Memory is not the constraint for V1.** The MCP service with Wi-Fi and HTTP uses 15 % of static RAM and 15 % of one OTA partition. The 8 MB PSRAM leaves room for request buffers, a TLS session and, in V2, a compact index. *(Established for static figures, estimate for the heap.)*
2. **Combined with CrossPoint, flash is the budget to watch.** CrossPoint already fills a large part of its OTA slot with fonts, the EPUB stack, wolfSSL and BLE. Adding about 0.6 MB of network code may not be needed at all, because CrossPoint already links Wi-Fi, `WebServer` and mDNS: the incremental cost of Pocket Brain inside the fork should be the `pb_core` + `pb_mcp` + ArduinoJson part (well under 0.4 MB). *(Hypothesis: to measure in Loop 003.)*
3. **Concurrency.** The Arduino `WebServer` serves one request at a time on the loop task. That is enough for one or two coding agents. The e-ink refresh (hundreds of ms) must not block MCP requests: run the HTTP service on its own FreeRTOS task, pinned to the core that does not drive the display. *(Proposed.)*
4. **Power.** Wi-Fi in station mode draws far more than the e-ink display at rest. V1 runs the MCP service only while the "Pocket Brain server" screen is open; deep sleep stops it. Battery measurements are planned once a firmware runs on the device. *(Proposed.)*

## 4. How to reproduce

```sh
pio run -e x4pro                       # default, no network
PLATFORMIO_BUILD_FLAGS='-DPB_WIFI_SSID=\"placeholder\" -DPB_WIFI_PASSWORD=\"placeholder\"' pio run -e x4pro
```

Both builds run in CI ([.github/workflows/ci.yml](../.github/workflows/ci.yml)). Building never touches a device. Uploading is not authorised.
