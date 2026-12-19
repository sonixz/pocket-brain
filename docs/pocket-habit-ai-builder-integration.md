# Pocket Habit AI Builder · where it will plug into Pocket Hub

**Integration points only, from the Hub stream (Loop 025).** This branch holds no code of the AI Builder.

The UX stream owns the builder's screens. On the owner's mandate of 2026-12-18 it built the page and a mock backend in its own isolated branch: Loop 027, commit `5c40c22` on `am/pocket-brain-hub-habit-builder`, local, not pushed, not merged, decisions D-080 to D-088 proposed. That work makes no AI call, keeps no real key (it takes only a made-up `demo-` key), and sends nothing to the reader. See `docs/pocket-hub-habit-builder.md` on that branch.

This page says where those screens meet what the Hub already has, so neither stream builds it twice. The seams named there:

- `habit_vault.KeyVault` is written to this branch's `SecretStore` (`set`, `has`, `forget`, `protection`). Whoever wires it turns `SecretError` into a `Refused`. Keeping a real key is its own decision.
- `habit_sync.ReaderLink` is where the reader link plugs in, with the separate `habits,write` pairing described below.

The five areas the owner named: a protected local API key, objectives, presets, preview, profile sync.

```mermaid
flowchart LR
  owner["Owner in the Hub page"] --> builder["AI Builder section<br/>(UX stream, later)"]
  builder -->|"objectives, presets"| prompt["Prompt built on this computer"]
  prompt -->|"openai-api-key<br/>(secret_store)"| ai["AI provider"]
  ai --> draft["Draft profile<br/>(habits list)"]
  draft --> preview["Preview<br/>(the reader's own drawing code)"]
  preview -->|"owner approves"| sync["Sync to the reader<br/>pb_habit_setup over MCP<br/>needs habits + write"]
  reader["X4 Pro"] -.->|"read scope today:<br/>pb_list_notes Areas"| builder
```

## 1. The API key, protected on this computer

- **Where it lives.**
  - `secret_store.py` keeps it under the name `openai-api-key`. The name is reserved in Loop 025, and nothing stores it yet.
  - On Windows it is protected with DPAPI for the current user. Elsewhere it is a 0600 file, and the page says « not encrypted ».
- **It is apart from the reader's token.** `reader-mcp-token` is another entry. The builder never reads it and never sends it to the provider. A test must hold both rules when the builder lands.
- **What the page may do with it.**
  - It may enter the key once, through a password field from the named list (see [contracts/hub-ux.md](contracts/hub-ux.md)).
  - It may see whether a key is set, and forget it.
  - It never sees the key again.
- **Who calls the provider.** The server calls it, never the page. A new network module would be needed for that, like `releases.py` for GitHub: one host, HTTPS, its own safety test and its own decision.

## 2. Objectives

- **What they are.** The owner's words (« sleep better », « read every day ») go into the prompt as text.
- **What may join them.** Data from the reader is added only if the owner ticks each item. One example is the list of current habits read with `pb_list_notes {folder: "Areas"}` and `pb_read_note`, through the read-only link built in Loop 025.
- **Nothing is sent by default.**

## 3. Presets

- **Presets are local files** of the Hub, such as « sleep », « focus » or « training ». They are versioned in the repository and contain no personal data.
- **What a preset fills.** Objectives and constraints: the number of habits, the units, `kind` and `step` as `pb_habit_setup` takes them.

## 4. Preview

- **How it is drawn.** A draft profile is drawn with the reader's own screens, like `tools/pbshots`, before anything leaves the computer.
- **What the owner checks:** labels that fit, units, the number of tiles on Today.

## 5. Profile sync

- **The tool.** `pb_habit_setup {habits: [{key, label, unit, kind?, step?}]}` on the reader. It needs the `habits` and `write` scopes ([pocket-habit.md](pocket-habit.md#through-mcp)).
- **Today's pairing is read-only.** The Hub pairs with `read` only, so sync would need:
  - a separate pairing that asks for `habits,write`, on the owner's explicit click, approved on the reader;
  - its token in its own entry (for example `reader-mcp-token-habits`), so that the read-only one stays read-only;
  - a plan, a phrase and a journal entry, like the Hub's other writes;
  - a backup of `Areas/Habits/` first (`pb_list_notes`, then `pb_read_note`), kept on this computer.
- **Not before:** the owner's decision on the builder, agent B confirming `pb_habit_setup` on RC6, and a real read-only pairing that worked.

## What this page does not decide

The provider (OpenAI is the owner's example), the model, the price, the prompt, the screens. These are the UX stream's and the owner's.
