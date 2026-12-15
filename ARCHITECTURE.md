# Architecture · Pocket Brain

> Last reviewed: 2026-12-15. Built in Loop 001: `lib/pb_core`, `tools/pbcard`, firmware skeleton `src/main.cpp`. Everything else on this page is **proposed** (see [DECISIONS.md](DECISIONS.md)).

## System context

```mermaid
---
title: System context (scope: target system, dashed = proposed, not built) · Last reviewed: 2026-12-15
---
flowchart LR
  user([User])
  subgraph device[Trust boundary: the e-ink reader]
    fw[Pocket Brain firmware · ESP32-C3 hypothesis]
    sd[(microSD card · PARA Markdown notes, books)]
  end
  subgraph host[Trust boundary: the user computer]
    bridge[USB MCP bridge · stdio server]
    ai[AI assistant / MCP client]
    tunnel[Tunnel client · MCP Tunnel Manager]
    pbcard[pbcard · card checker]
  end
  remote([Remote AI client])

  user -- buttons, e-ink --> fw
  fw --- sd
  pbcard -. reads a card copy .-> sd
  ai -- MCP stdio --> bridge
  bridge -. JSON-RPC over USB CDC .-> fw
  ai -. MCP over HTTP, LAN only .-> fw
  remote -. private tunnel, no inbound port .-> tunnel
  tunnel -. forwards .-> bridge
```

The diagram shows who talks to the device and across which boundaries. The device and the user's computer are separate trust zones. Only the user's computer may reach the device, over USB or the local network. Remote clients only get through a tunnel client that the user runs. It matters because every MCP request crosses a boundary, so each one passes the path guard and the read-only default. It leaves out BLE keyboards and Calibre import. In Loop 001 only `pbcard` and the core library exist. The dashed lines are proposals.

## Components

| Component | Role | Status |
|---|---|---|
| `lib/pb_core` | Portable C++17 core: PARA places, note path guard, front-matter parser. No Arduino dependency, so it is tested on the host. | **Built (Loop 001)** |
| `tools/pbcard` | Read-only host CLI that checks a card folder with the same core rules as the device | **Built (Loop 001)** |
| `src/main.cpp` | Firmware skeleton: links the core, prints a self-check over USB CDC | **Built, never uploaded** |
| Storage layer | SdFat on microSD; index of notes per place; bounded search | Proposed (002) |
| E-ink UI | Display driver and input, probably from FreeInk SDK (MIT) | Proposed (002), reuse decision pending |
| MCP device endpoint | JSON-RPC 2.0 framing over USB CDC, and HTTP on the LAN; tools `list_places`, `list_notes`, `read_note`, `search`, `capture` (write, needs permission) | Proposed (003-004) |
| USB MCP bridge | Host program: MCP stdio server ↔ serial JSON-RPC. Handles device offline, timeouts and a `doctor` command. | Proposed (003) |
| Gateway | Reuse MCP Tunnel Manager: ChatGPT/remote client → secure tunnel → tunnel client on the host → bridge or device LAN endpoint | Proposed (004+) |
| Reader | EPUB (DRM-free) parsing and pagination; Calibre import into `Resources/` | Proposed (005) |

## Main flow: an AI reads a note over USB (proposed)

```mermaid
---
title: read_note over USB (scope: proposed Loop 003 flow) · Last reviewed: 2026-12-15
---
sequenceDiagram
  participant AI as AI assistant
  participant B as USB MCP bridge (host)
  participant F as Firmware
  participant G as pb_core path guard
  participant SD as microSD
  AI->>B: tools/call read_note {path}
  B->>F: JSON-RPC frame over USB CDC
  F->>G: validate_note_path(path)
  alt path rejected
    G-->>F: PathError
    F-->>B: error (describe(error))
  else path ok
    F->>SD: read, max 256 KB
    SD-->>F: bytes
    F-->>B: result {front matter, body}
  end
  B-->>AI: MCP result or error
```

The diagram shows why the path guard built in Loop 001 sits in the core. Every path coming from outside goes through `validate_note_path` before it reaches the card. The guard rejects `..`, absolute paths, hidden files and names that FAT cannot store. It leaves out framing details, authentication (not needed on USB, a pairing token on Wi-Fi) and capture, which uses the same guard plus a write permission.

## Constraints

- **RAM:** about 380 KB usable on ESP32-C3 (CrossPoint README). Parsers have hard limits: 4 KB front matter, 32 keys, notes of 256 KB at most read at once.
- **Storage:** FAT32/exFAT. Names must avoid `<>:"|?*`, control characters and a trailing dot or space.
- **Power:** e-ink plus deep sleep. Wi-Fi only on demand.
- **Licensing:** avoid GPL crypto in the firmware so it can stay permissive (see [docs/third-party-licenses.md](docs/third-party-licenses.md)).
