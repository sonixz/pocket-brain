# Vision · Pocket Brain

> Changes only when the owner says so. Last reviewed: 2026-12-15.

## Why it exists

The owner wants "un firmware Xteink personnalisé dont la fonction principale est un Second Brain local-first (navigation PARA, notes Markdown/JSON sur microSD, recherche), avec lecteur EPUB simple sans DRM et import Calibre comme module secondaire" (owner, 2026-12-15, from the project framing note).

A Second Brain usually lives on a laptop or in the cloud. Pocket Brain puts it in the pocket, on a calm e-ink device that runs for weeks, with notes that stay plain files on a card the user owns.

## For whom

- First: the owner, a builder who already runs a Second Brain and AI coding agents connected over MCP.
- Then: people with an ESP32-based e-ink reader who want their notes offline, in open formats, reachable by their own AI assistant. *(Assumption: the owner has not described other users yet.)*

## The promise

**Your notes, in your pocket, in plain files, reachable by your own AI only when you allow it.**

## What success looks like

- Notes can be read and captured on the device without any network.
- An AI assistant on the user's computer can list, search and read those notes over USB or the local Wi-Fi through MCP.
- The device can always be restored to its original firmware.
*(Assumption: measurable targets such as battery life and search speed will be set with the owner in Loop 002.)*

## What it will never be

- **Not a place for an on-device AI model:** "pas de LLM embarqué" (owner, 2026-12-15).
- **Not a DRM tool:** EPUB support is "sans DRM" (owner, 2026-12-15).
- **Not a cloud service:** no account, no public inbound port: "Pas de port entrant public" (owner, 2026-12-15).
- **Not a flashing tool:** "pas de flash via MCP" (owner, 2026-12-15).
- **Not a leak:** "Ne jamais publier données personnelles, sauvegardes flash, livres, credentials, journaux privés, clés ou identifiants de tunnel" (owner, 2026-12-15).

## Principles that decide trade-offs

1. Recovery first: never risk the device without a tested way back.
2. Local-first, then local network, then a private tunnel. Each step is opt-in.
3. Read-only by default ("lecture seule par défaut et capture contrôlée", owner, 2026-12-15).
4. Plain, portable files over clever formats.
5. Bounded memory and work on a small microcontroller.

## How the vision changed

- 2026-12-15: first version, from the owner's framing note and the decision to make the repository public ("propriétaire confirme dépôt GitHub public pocket-brain").
