# Loop 009 — Pocket Habit, step 2: trends, habits and journal · Pocket Brain

> 2026-12-16 · Project: `pocket-brain` · Loop: `loop-009` · Repository: existing · Size: medium

## Objective
Enrich Pocket Habit before its first device test:
- a compact trends dashboard on the device;
- habits that can be configured;
- habit values and a journal written through MCP.

Released as RC4. RC3 is replaced and was never installed.

## Request (owner's words)
> « Est-ce que on pourrait enrichir tout de suite ce dashboard ? Compact, vu graphique dans le temps et etc ? » — « Pis on pourrait injecter des pensées et des notes plus détaillées via le MCP ? » — « Oui clairement rc4 »

## Decisions
- **Habits are configured by conversation** (`pb_habit_setup`, a note under `Areas/Habits/config/`). The owner has not yet picked his habits; until he does, the defaults are exercise (minutes), alcohol (count) and personal projects (minutes).
- **Journal and habit values from an agent** need the `habits` and `write` permissions. Agents never write check-ins.
- **The dashboard shows data only**: no arrows, goals or streaks, as asked in the owner's brainstorm (no guilt).

## Scope
- `pb::memory`:
  - habit configuration, log notes with a journal, calendar arithmetic and `build_history`;
  - the tools `pb_habit_summary`, `pb_habit_log` and `pb_habit_setup`;
  - tests.
- Firmware:
  - the Pocket Habit screen: dashboard, menu, check-in and logging a habit;
  - the menu row renamed « Pocket Habit », and its strings;
  - the habit tools registered with the device clock.
- Version 0.5.0, tag `rc4`, and `docs/pocket-habit.md`.

## Out of scope
- The personal avatar. The owner asked about it; it comes next, with an original design.
- Writing to the device: it needs « go RC4 ».

## Acceptance
- Host checks and CI are green.
- On the device:
  - the dashboard opens offline;
  - a check-in and a habit appear on it at once;
  - an agent's `pb_habit_log` entry appears on the dashboard;
  - `pb_habit_summary` matches what the screen shows.
