# Pocket Habit · the life dashboard, designed in a simulator (Loop 010)

> A design proposal, 2026-12-16. **Nothing here is on the device.** The reader still runs RC4, described in [pocket-habit.md](pocket-habit.md).
> Porting this design is a later loop (RC5) and needs the owner's explicit go.

## Why

RC4 put Pocket Habit on the reader. The owner tried it and asked for more:

> « Il faut que ça soit un dashboard de vie. [...] Comment qu'on pourrait considérablement enrichir le UI, mais aussi l'interface cliquable, pour qu'on soit capable de loguer des habits. Le personal project, 5 minutes, 10 minutes, c'est pas super clair. »

Then, while the mockup took shape:

- a guided routine: « Je clique sur Morning Check-in, puis là, j'aurais des questions [...] plus de contexte, plus d'accompagnement » ;
- sessions: « des sessions où on veut décrocher » and « des sessions de deep work satisfaisantes » ;
- two languages: « bilingue, mais que l'anglais soit primary ».

Each try on the device needs an install with the owner present. So the design is drawn first in a browser simulator that keeps the reader's limits (D-030).

## Try it

Open [`tools/pbmock/index.html`](../tools/pbmock/index.html) in a browser and click the screen. See the simulator's [README](../tools/pbmock/README.md).

![The simulator: the reader on the left, the controls on the right](img/pocket-habit-ui/simulator.png)

## The screens

All of them on one sheet:

![Every screen of the mockup](img/pocket-habit-ui/all-screens.png)

### Today

| Day | Morning, before the routine | Evening |
|---|---|---|
| ![Today](img/pocket-habit-ui/today.png) | ![Morning](img/pocket-habit-ui/morning.png) | ![Evening](img/pocket-habit-ui/evening.png) |

- **The top card** shows how I feel: the companion, the readiness score, the gap with my 30-day average, the lowest gauge and the five gauges.
- Before the morning routine, the card invites to start it. In the evening, it offers the evening routine.
- **Six tiles** show what I did. Each has today's value, one action button, the last three days and the week's total.
- **One tap logs.** The bar under the tiles names the last entry and offers Undo.
- A tile marked "priority" is the one picked in the morning.

### Morning routine

| First question | A question with context | Summary |
|---|---|---|
| ![Morning routine](img/pocket-habit-ui/routine.png) | ![Question about last night](img/pocket-habit-ui/question.png) | ![Routine summary](img/pocket-habit-ui/summary.png) |

- One question per screen, in a companion's voice, with one line of context under it.
- Eight questions, about a minute. The list and its sources are in [pocket-habit-indicators.md](pocket-habit-indicators.md).
- **Skip** passes a question. **Finish** ends the routine at any step. A skipped question stays empty; it is never saved as a number.
- "Did you drink alcohol last night?" appears only when yesterday has no entry. The answer is saved on yesterday.
- A low body score brings one optional question: where?
- The summary lists the answers. A tap on a line reopens its question.
- **Quick**, on the morning card, opens the five gauges on one screen for the days without time.

![Quick check-in](img/pocket-habit-ui/checkin.png)

### Sessions

| Start or add | Deep work | Unwinding | End of a session |
|---|---|---|---|
| ![Start or add a session](img/pocket-habit-ui/minutes.png) | ![Deep work in progress](img/pocket-habit-ui/timer.png) | ![Unwinding](img/pocket-habit-ui/unwind.png) | ![End of a session](img/pocket-habit-ui/rate.png) |

- A tile's play button opens a sheet: **start a session**, or **add time already done** with +5, +15, +30 and +60.
- A running session shows a calm screen: the elapsed time and one square for each 5 minutes. Nothing else moves.
- **Unwind** offers 10 or 15 minutes, or an open session. Its screen says one thing: think of nothing.
- **Deep work** ends with one question: are you satisfied with this session? Yes, I moved forward; so-so; not really; or skip.

### Evening routine

![Evening routine](img/pocket-habit-ui/eveningq.png)

- It opens with the day: how satisfied are you?
- Then it asks only the habits with no entry today. "No" saves a zero.

### Trends and detail

| How I feel | What I did | One indicator |
|---|---|---|
| ![Trends: how I feel](img/pocket-habit-ui/trends.png) | ![Trends: what I did](img/pocket-habit-ui/habits.png) | ![One habit in detail](img/pocket-habit-ui/detail.png) |

- Two pages: **How I feel** (readiness, the gauges, hours slept, day rating) and **What I did** (the habits).
- 7, 30 or 90 days. Each line has a small chart, a figure and a mark against the previous period.
- A tap on a line opens its detail: a large chart with the average, three figures, a reference point from public guidance, and a calendar.
- In the calendar, **an empty box is a logged zero and a dot is a day with nothing logged**.

### Journal and sleep screen

| Journal | Entry | Sleep screen |
|---|---|---|
| ![Journal](img/pocket-habit-ui/journal.png) | ![Journal entry](img/pocket-habit-ui/entry.png) | ![Sleep screen](img/pocket-habit-ui/sleep.png) |

- The journal lists the notes an agent wrote through `pb_habit_log`. A weekly review written by an agent sits at the top: an idea, not built.
- The sleep screen shows the companion, readiness and the week so far. Habits to watch, such as alcohol, are never on it: anyone can see that screen.

## Rules of the design

- **One tap to log, one tap to undo.**
- **Every question can be skipped.**
- **Zero, no and not recorded are three different things.**
- **No guilt.** No streak, no goal, no lost point, no sad or punished companion. Reference points are context.
- **I compare with myself:** my own 30-day average and my previous period.
- **Readiness excludes habits.** It is the mean of the gauges only.
- **English first, French available.** French uses "tu".
- **The companion is a placeholder:** an original round face with a sprout. The owner's avatar is a later step.

## What the simulator keeps from the reader

Established from the firmware sources:

| Fact | Source |
|---|---|
| 480 × 800 pixels, portrait. The interface is drawn in one bit | CrossPoint `lib/GfxRenderer/GfxRenderer.h` |
| Two greys only, as 4 × 4 dither patterns | Same file, `Color` |
| Lines, arcs, rectangles, rounded rectangles, polygons, dithered fills and partial updates exist | Same file |
| Ubuntu at 8, 10 and 12 points for the interface; NotoSans 18 bold for the large numbers | CrossPoint `src/main.cpp`, the registered fonts |
| Touch is read as taps inside rectangles | RC4's Pocket Habit screen |
| Two side keys, a Power key and a touch Home key | The owner's tests of RC2 and RC4 on the device |

Estimates, to check on the device:

- the refresh time (0.4 s in the simulator);
- finger-size targets, above all the ten cells of the quick check-in, about 5 mm wide;
- how the dithered greys look on the real panel;
- exact text widths.

## What RC5 would need

The design asks the firmware and the note format for things RC4 does not have:

- **A zero entry.** "No" must be saved, so that a zero day differs from a forgotten day.
- **Sessions:** a start, a length and, for deep work, a satisfaction value.
- **New fields:** hours slept, day rating, connection, the priority of the day, a pain location.
- **New gauge names,** if D-031 is accepted. Notes written by RC4 must stay readable.
- **An entry dated yesterday,** for "alcohol last night".
- **Undo.** Notes are append-only today. Undo needs a short buffer before the write, or a correction entry.
- **Reading time** taken from the reader itself. Not checked: it may need a hook in CrossPoint.
- **Two languages** on the Pocket Habit screens.
- **Side keys.** The owner's note asks for use with buttons only. The mockup is touch-first, and its side keys only move between pages.

## Open questions for the owner

1. **Gauges.** Replace motivation by calm, or keep motivation? (D-031)
2. **Sleep.** Two questions (hours and quality), or one?
3. **Scale.** 1 to 10 as today, or 1 to 5 with larger targets?
4. **Your habits.** Which tiles, in which units, and which ones stay off the sleep screen?
5. **Deep work.** Does a session name a project? Should it reach your time tracking, and through which tool?
6. **Trends.** Loop 009 chose no arrows. The mockup shows a neutral mark against the previous period. Keep it?
7. **The companion.** Which direction for your avatar?
8. **Side keys.** What should they do on the Today page?
