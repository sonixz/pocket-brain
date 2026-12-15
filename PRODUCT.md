# Product · Pocket Brain

> Serves [VISION.md](VISION.md). Last reviewed: 2026-12-15.

## Problem

Notes kept in a laptop or cloud Second Brain are out of reach when you are away from the screen. Phones distract. Dedicated e-ink readers are calm, but their firmware only reads books and cannot hold a structured notebook. They also cannot talk to an AI assistant.

## Users

| User | Need | Status |
|---|---|---|
| The owner | Carry the Second Brain, capture ideas, let AI agents read and file notes | Stated by the owner |
| E-ink tinkerers | Open firmware with a real use beyond reading | Assumption |

## Value proposition

A notebook that lives on a microSD card in PARA folders, can be browsed and captured on e-ink, and opens to the user's own AI assistant through MCP. It does this without a cloud or an account, and without giving up the ability to restore the device.

## User journey

```mermaid
---
title: From a thought to a filed note (scope: target product, loops 002-004) · Last reviewed: 2026-12-15
---
journey
  title Capture on the go, file with the AI later
  section Away from the computer
    Open Pocket Brain on the reader: 4: User
    Capture an idea into Inbox: 4: User
    Read a project note offline: 5: User
  section Back at the computer
    Connect over USB or local Wi-Fi: 3: User
    AI assistant lists the Inbox through MCP: 4: AI assistant
    User approves filing into Projects: 5: User, AI assistant
```

The diagram shows the main loop the product exists for: capture away from screens, then filing with the help of an AI assistant. It matters because it fixes two things. The device must work fully offline, and MCP writes need the user's approval. It leaves out EPUB reading and the remote gateway, which are secondary.

## Goals (to be made measurable with the owner)

- Capture a note on the device in a few key presses. *(Target to be set in Loop 002.)*
- MCP `search` over a card of 1,000 notes answers in under 2 seconds. *(Assumption, to be measured.)*
- Weeks of standby on one charge with Wi-Fi off. *(Assumption, to be measured in Loop 004.)*

## Non-goals

On-device AI, DRM, cloud sync service, flashing over MCP, multi-user accounts.

## Assumptions and unknowns

- The exact device model and whether it can be reflashed (see [docs/hardware-audit.md](docs/hardware-audit.md)).
- Whether CrossPoint/FreeInk code is reused (decided in Loop 002).
