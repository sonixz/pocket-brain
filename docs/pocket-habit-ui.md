# Pocket Habit · the life dashboard, designed in a simulator (Loop 010)

> A design proposal, 2026-12-16. On that day nothing here was on the device. Since 2026-12-17 the reader runs RC5, which builds part of it: [pocket-habit.md](pocket-habit.md) says which part.
> Porting this design is a later loop (RC5) and needs the owner's explicit go.

## Why

RC4 put Pocket Habit on the reader. The owner tried it and asked for more:

> « Il faut que ça soit un dashboard de vie. [...] Comment qu'on pourrait considérablement enrichir le UI, mais aussi l'interface cliquable, pour qu'on soit capable de loguer des habits. Le personal project, 5 minutes, 10 minutes, c'est pas super clair. »

Then, while the mockup took shape:

- a guided routine: « Je clique sur Morning Check-in, puis là, j'aurais des questions [...] plus de contexte, plus d'accompagnement » ;
- sessions: « des sessions où on veut décrocher » and « des sessions de deep work satisfaisantes » ;
- two languages: « bilingue, mais que l'anglais soit primary » ;
- two sections: « je voudrais une section good habits puis bad habits » ;
- context for every indicator: « peut-être une table information sur le contexte de tout ça » ;
- a second way to read the trends: « une vue avec des points [...] pour chacun des jours » ;
- pain: « j'aimerais ça quantifier, voir si j'ai mal à quelque part » ;
- the priority of the day, closed in the evening: « établir mes priorités le matin, [...] arriver le soir puis dire oui, c'était ça que je voulais faire » ;
- one gesture everywhere: « J'aime le fait que ce soit facile à ajouter comme ça. [...] Plus d'uniformité. » ;
- a device that stands alone: « je veux pas trop rendre le device dépendant de Claude Code ».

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

- **The top card** shows how I feel: the companion, the readiness score, the gap with my 30-day average and the six gauges. Its last line names what needs attention: today's pain if there is one, or else the lowest gauge.
- Before the morning routine, the card invites to start it. In the evening, it offers the evening routine.
- **Good habits** are tiles. Each has today's value, the week's total and one button. With seven habits the first tile, deep work, takes the full width: it keeps the marks of the last days and has two buttons, start a session and add.
- **The same two gestures on every tile.** The button adds in one tap: +10 minutes (+30 for deep work), +1 for a count, or done for a yes or no. A tap on the rest of the tile opens the sheet: start a timed session, or add another amount.
- **Bad habits** are a row of compact tiles: the name, the week's total, today's value and one button. The line above the row counts the days without any of them this week.
- A bad habit counted in times takes **+1** for each time. One counted in minutes takes **+10** in one tap; a tap on its tile opens a sheet to add another amount. It has no session to start.

![Add minutes to a bad habit](img/pocket-habit-ui/scroll.png)

- **One tap logs.** The bar under the tiles names the last entry and offers Undo.
- A tile marked "priority" is the one picked in the morning.
- **"?"** in the corner opens the Guide.

The page holds four, six, seven or eight good habits, each time with the row of bad habits:

![Four, six, seven and eight good habits](img/pocket-habit-ui/tiles-compared.png)

The small tile, used for seven and eight, is about 8.5 mm high and loses the day marks. Seven good habits and four bad ones is the proposal: the seven are the habits the owner named. See [pocket-habit-indicators.md](pocket-habit-indicators.md).

### Morning routine

| First question | Does anything hurt? | How strong? |
|---|---|---|
| ![Morning routine](img/pocket-habit-ui/routine.png) | ![The pain question](img/pocket-habit-ui/painq.png) | ![The strength of the pain](img/pocket-habit-ui/painlevel.png) |

| A question about last night | Summary | Quick check-in |
|---|---|---|
| ![Question about last night](img/pocket-habit-ui/question.png) | ![Routine summary](img/pocket-habit-ui/summary.png) | ![Quick check-in](img/pocket-habit-ui/checkin.png) |

- One question per screen, in a companion's voice, with one line of context under it.
- Ten questions, about a minute. The list and its sources are in [pocket-habit-indicators.md](pocket-habit-indicators.md).
- **Skip** passes a question. **Finish** ends the routine at any step. A skipped question stays empty; it is never saved as a number.
- **Pain:** "No pain" is one tap. A place brings one more question, the strength from 1 to 10.
- "Did you drink alcohol last night?" appears only when yesterday has no entry. The answer is saved on yesterday. The line under the choices says what "1" means: the owner's own drink.
- The summary lists the answers. A tap on a line reopens its question.
- **Quick**, on the morning card, opens the six gauges on one screen for the days without time.

### Sessions

| Start or add | Deep work | A break | End of a session |
|---|---|---|---|
| ![Start or add a session](img/pocket-habit-ui/minutes.png) | ![Deep work in progress](img/pocket-habit-ui/timer.png) | ![A break in progress](img/pocket-habit-ui/unwind.png) | ![End of a session](img/pocket-habit-ui/rate.png) |

- A tap on a tile opens a sheet: **start a session**, or **add time already done** with +5, +15, +30 and +60. The wide deep work tile also starts a session from its own play button.
- A running session shows a calm screen: the elapsed time and one square for each 5 minutes. Nothing else moves.
- **Break** offers 10 or 15 minutes, or an open session. Its screen says one thing: think of nothing.
- **Deep work** ends with one question: are you satisfied with this session? Yes, I moved forward; so-so; not really; or skip.

### Evening routine

| The priority of the morning | A habit with no entry today |
|---|---|
| ![Evening: was the priority kept?](img/pocket-habit-ui/kept.png) | ![Evening routine](img/pocket-habit-ui/eveningq.png) |

- It opens with the priority chosen in the morning: did you keep it? Yes, partly or no. The line under the question shows what was logged for it today.
- Then the day: how satisfied are you?
- Then it asks only the habits with no entry today, good and bad. "No" saves a zero.

### Trends

Three pages: **How I feel**, **Good habits** and **Bad habits**. Each covers 7, 30 or 90 days.

| How I feel | Good habits | Bad habits |
|---|---|---|
| ![Trends: how I feel](img/pocket-habit-ui/trends.png) | ![Trends: good habits](img/pocket-habit-ui/habits.png) | ![Trends: bad habits](img/pocket-habit-ui/bad.png) |

- **Bars:** each line has a small chart, a figure and a mark against the previous period.
- The Good habits page opens with the priority of the day: the days it was kept. The Bad habits page opens with the days without any bad habit. Each habit follows on its own line.

**Dots** shows the same pages as a grid, one dot per day, the way a paper habit tracker looks:

| Good habits as dots | Bad habits as dots |
|---|---|
| ![Trends: good habits as dots](img/pocket-habit-ui/dots.png) | ![Trends: bad habits as dots](img/pocket-habit-ui/dotsbad.png) |

- A full dot is a day done. A ring is a logged zero. A short dash is a day with nothing logged.
- For the gauges, the size of the dot gives the level: high, middle or low.
- Seven days show large dots under the letters of the days. Thirty days show one line with a tick above each Monday. Ninety days wrap into three lines of thirty.

### Detail

| One habit | Pain |
|---|---|
| ![One habit in detail](img/pocket-habit-ui/detail.png) | ![Pain over 30 days](img/pocket-habit-ui/pain.png) |

- A tap on a line opens its detail: a large chart with the average, three figures, two lines of meaning and a calendar.
- **Pain** shows the days with pain, the average strength on those days, and the places that come back.
- **Alcohol** shows the count and its value in standard drinks.
- In the calendar, **an empty box is a logged zero and a dot is a day with nothing logged**.

### Guide

| How I feel | Good habits | Bad habits |
|---|---|---|
| ![Guide: how I feel](img/pocket-habit-ui/guide.png) | ![Guide: good habits](img/pocket-habit-ui/guidedid.png) | ![Guide: bad habits](img/pocket-habit-ui/guidebad.png) |

- The Guide answers "what is this, and how do I log it?" for every indicator: its name, how it is entered, and two lines of meaning.
- A tap on a line opens its history.

### Journal and sleep screen

| Journal | Entry | Sleep screen |
|---|---|---|
| ![Journal](img/pocket-habit-ui/journal.png) | ![Journal entry](img/pocket-habit-ui/entry.png) | ![Sleep screen](img/pocket-habit-ui/sleep.png) |

- The journal lists the notes an agent wrote through `pb_habit_log`. A weekly review written by an agent sits at the top: an idea, not built.
- The sleep screen shows the companion, readiness and the week so far. Bad habits are never on it: anyone can see that screen.

## Rules of the design

- **One tap to log, one tap to undo.**
- **The same gesture everywhere.** A button adds one step; the tile opens the rest.
- **The device works on its own.** What is logged and read every day needs no agent and no network. An agent adds what the device cannot do: text, such as a journal entry or the reason for an unusual period, settings, and questions across the data. It can do so later, with a past date.
- **Every question can be skipped.**
- **Zero, no and not recorded are three different things.**
- **No guilt.** No streak, no goal, no lost point, no sad or punished companion. Reference points are context. "Bad habits" is the owner's own word for his list; the screen counts, it does not judge.
- **I compare with myself:** my own 30-day average and my previous period.
- **Readiness excludes habits and pain.** It is the mean of the gauges only.
- **Names are the owner's.** A habit's label is free text, and it can be discreet.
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
- finger-size targets, above all the ten cells of the quick check-in, about 5 mm wide, and the buttons of the bad habits row, about 4.5 mm wide;
- how the dithered greys look on the real panel;
- whether the small dots of the 30- and 90-day grids stay readable: a dot is about 1 mm wide;
- exact text widths.

## What RC5 would need

The design asks the firmware and the note format for things RC4 does not have:

- **A zero entry.** "No" must be saved, so that a zero day differs from a forgotten day.
- **Sessions:** a start, a length and, for deep work, a satisfaction value.
- **Two families of habits,** and more of them: RC4 holds 8 habits in one list. The proposal is up to 8 good and 4 bad.
- **A sixth gauge,** if calm is kept. Notes written by RC4 must stay readable.
- **New fields:** hours slept, day rating, the priority of the day and whether it was kept, a pain place and a pain strength.
- **A step on a habit in minutes:** what one tap adds.
- **A unit on a count:** the size and strength of one drink, to show standard drinks.
- **An entry dated yesterday,** for "alcohol last night".
- **Undo.** Notes are append-only today. Undo needs a short buffer before the write, or a correction entry.
- **Reading time** taken from the reader itself. Not checked: it may need a hook in CrossPoint.
- **Two languages** on the Pocket Habit screens.
- **Side keys.** The owner's note asks for use with buttons only. The mockup is touch-first, and its side keys only move between pages.

## Open questions for the owner

1. **Calm.** Keep it as a sixth gauge next to motivation, or drop it?
2. **The bad habits as a family.** Is "days without" the measure you meant, or do you want sub-items under one habit?
3. **How many on the Today page.** Seven good habits with deep work as a wide tile, and four bad ones, or another split?
4. **Pain.** One place a day, or several? Asked in the morning only, or also in the evening?
5. **Sleep.** Two questions (hours and quality), or one?
6. **Scale.** 1 to 10 as today, or 1 to 5 with larger targets?
7. **Deep work.** Its button adds 30 minutes where the others add 10: keep it, or +10 everywhere? Should a session reach your time tracking, and through which tool?
8. **Trends.** Loop 009 chose no arrows. The mockup shows a neutral mark against the previous period. Keep it?
9. **The companion.** Which direction for your avatar?
10. **Side keys.** What should they do on the Today page?
11. **Family.** A yes or no on the time you wanted, or minutes like the others?
12. **Unusual periods.** An agent will be able to mark a period and its reason. Should those days leave the 30-day average?
