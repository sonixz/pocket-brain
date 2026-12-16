# Pocket Habit · daily check-in (Loop 008)

Pocket Habit is the habit and well-being side of Pocket Brain (D-029). Its first step is a daily check-in on the device, saved as an ordinary note, and readable by an agent that holds the `habits` permission.

```mermaid
flowchart LR
  A[File Transfer menu<br/>Daily check-in] --> B[5 questions<br/>1-10 or Skip]
  B --> C[Note on the card<br/>Areas/Habits/2026-12/2026-12-17-0742.md]
  C --> D[Pocket Brain screen<br/>indexes the card]
  D --> E{Agent permission}
  E -- read --> F[Habit notes hidden<br/>from search, list, read]
  E -- habits --> G[pb_habit_checkins<br/>and the notes]
```

The check-in screen works without Wi-Fi. The note is indexed the next time the Pocket Brain screen opens. What an agent sees depends on the permissions granted at pairing.

## On the device

- **Where:** Home → File Transfer → **Daily check-in**. No Wi-Fi is needed.
- **Questions:** energy, sleep and recovery, mood, physical comfort and motivation, in that order.
  - Each one is a CrossPoint popup with **Skip** and 1 to 10, where 10 is the favourable state.
  - A tap picks a value. On boards with keys, the side keys move and Confirm picks.
  - Back, or a tap outside the dialog, leaves **without saving**.
- **Result:** « Check-in saved », the five answers, the readiness score and the note path. A tap leaves.
- **Clock:** the date and time come from the X4 Pro's clock chip (BM8563), which CrossPoint sets from the network.
  - If the clock does not give a plausible date (years 2024 to 2099), the screen says so and saves nothing. A note filed under a wrong date would mislead every trend.

## The note

```markdown
---
title: Check-in 2026-12-17 07:05
type: checkin
date: 2026-12-17
time: "07:05"
energy: 7
recovery: 6
comfort: 8
motivation: 5
tags: [checkin, habits]
---
# Check-in 2026-12-17 07:05

- Energy: 7/10
- Recovery: 6/10
- Mood: not recorded
- Comfort: 8/10
- Motivation: 5/10

Readiness: 61/100 (4 of 5 recorded). Subjective, not a medical measure.
```

- **One note per check-in.** A morning and an evening check-in are two notes. A second one in the same minute gets `-2`, `-3` or `-4`.
- **Skipped values.** A skipped gauge has no key in the front matter. Zero is not a valid value.
- **Readiness.** It is the mean of the answered gauges on 0–100 (1 → 0, 10 → 100), rounded, with at least 3 answers. It does not penalise skipped gauges.
- **Writing.** The note is written to a temporary name, then renamed (`HalNoteStore`), so a power cut never leaves half a note.

## Through MCP

| Permission | What the agent sees |
|---|---|
| `read` | Every note **except** `Areas/Habits/`. Habit notes are left out of `pb_memory_search` and `pb_list_notes`, and `pb_read_note` refuses them. |
| `read` + `habits` | Everything, plus `pb_habit_checkins`. |
| `habits` alone | Only `pb_habit_checkins`; the notebook tools stay closed. |

- **`pb_habit_checkins`** takes `{"limit": 1..200}` (default 14). It returns check-ins newest first, as text and as structured content: `date`, `time`, `path`, each answered gauge, `recorded` and `readiness`.
  - Its description tells the agent the data is subjective self-reports: describe trends and associations, never causes or diagnoses.
- **Pairing with the permission:** `tools/pb-pair.sh '<QR text>' --habits`, optionally with `--write`. The device's approval popup then reads « Read notes and daily check-ins ».
- **Writing:** agents cannot write check-ins. `pb_capture_note` writes only to `Inbox/`.

## Limits and open points

- **Rollback.** A token with the `habits` permission is stored in NVS with a new bit. RC2.1 and older refuse the whole token file when they see it. So after a rollback, **every agent would have to pair again**.
- **Not encrypted.** The card is not encrypted, and flash encryption is off (D-007). Anyone holding the card can read the check-ins.
- **Not yet built:** +1 habits during the day, graphs, the avatar and settings for the questions. They come after a two-week personal trial (D-029).
