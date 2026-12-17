# Loop 008 — Pocket Habit, step 1: daily check-in saved as a note · Pocket Brain

> 2026-12-16 · Project: `pocket-brain` · Loop: `loop-008` · Repository: existing · Size: medium

## Objective
A daily check-in on the X4 Pro that writes one Pocket Brain note, with a separate `habits` permission for agents. Built and verified in software, packaged as RC3. Nothing is written to the device without the owner's « go ».

## Request (owner's words)
> « Est-ce qu'on utilise Pocket Brain pour Pocket Habit, par exemple ? » — then, on the proposal of a check-in that writes a note: « Ok go. As-tu des bloquants ? As-tu besoin du device branché tout de suite ? Ou tu peux avancer jusqu'au prochain déploiement RC ? »

## Decisions
- **D-029, accepted:** Pocket Habit is a feature of Pocket Brain. Check-ins are notes under `Areas/Habits/`. Health data needs the `habits` permission.
- **Agent's choices, to be confirmed by the owner on the device:**
  - five gauges from 1 to 10 (energy, sleep and recovery, mood, physical comfort, motivation);
  - the entry point is a row in the File Transfer menu;
  - one note per check-in.

## Scope
- `pb::memory` habits: date check, path, note format, parse back, readiness score and save; host tests.
- MCP: the `habits` scope bit; habit notes hidden from `read`-only agents; the tool `pb_habit_checkins`; `pb-pair.sh --habits`; tests.
- Firmware: `PocketCheckInActivity`, a menu row and strings in English and French; the habits permission shown on the approval and agent screens.
- Version 0.4.0 and tag `rc3`; documentation: D-029 and `docs/pocket-habit.md`.

## Out of scope
- Writing to the device (needs its own « go RC3 »).
- +1 habits, graphs, the avatar, settings for the questions, the AI archivist.

## Acceptance
- `make test`, `make lint`, `make tidy`, `make e2e`, `make format-check` and `make scan` pass; CI is green, including the CrossPoint firmware build.
- On the device, after the owner's go:
  - the check-in saves a note offline;
  - a `read` agent does not see it;
  - a `read` + `habits` agent gets it from `pb_habit_checkins`;
  - existing agents and notes are kept.
