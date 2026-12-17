# pbmock · the Pocket Habit screen in a browser

`pbmock` is a clickable mockup of the next Pocket Habit screens (Loop 010). It lets the owner try a design in minutes, before anyone writes firmware.

It is one HTML file. It has no build step and no server.

- The design it shows: [docs/pocket-habit-ui.md](../../docs/pocket-habit-ui.md)
- The indicators it asks for: [docs/pocket-habit-indicators.md](../../docs/pocket-habit-indicators.md)

## Run it

Open `tools/pbmock/index.html` in a browser.

- Click the screen as you would touch the reader.
- The panel on the right jumps to any screen, switches between English and French, sets the number of good habits on the Today page, and starts the day again.
- On the Trends pages, **Bars** and **Dots** switch between small charts and one dot per day.
- Keyboard: the left and right arrows are the side keys, Escape is Home, P is Power.

The page asks no other host for anything. The Ubuntu typeface comes with it in `fonts/`, unmodified, under the Ubuntu Font Licence 1.0 ([fonts/LICENCE.txt](fonts/LICENCE.txt)). If a browser refuses to load it, the system font is used and text widths change a little.

## What it simulates

| On the reader | In the mockup |
|---|---|
| 480 × 800 pixels, drawn in one bit | A 480 × 800 canvas, reduced to pure black and white |
| Greys are 4 × 4 dither patterns | The same two patterns: light grey 5/16, dark grey 10/16 |
| The renderer's primitives: lines, rectangles, rounded rectangles, polygons, text | Helper functions with the same shapes, and nothing the renderer cannot draw |
| Tap zones are rectangles | Tap zones are rectangles; the topmost wins |
| Ubuntu at 8, 10 and 12 points, NotoSans 18 bold for the large numbers | Ubuntu at 17, 21, 26 and 39 pixels |
| The e-ink refresh | A delay of 0.4 s after each tap; 0.9 s with an inversion flash when the reader wakes |

## What it does not prove

- **Speed.** The refresh delay is an estimate.
- **Touch.** Target sizes must be tried with a finger on the device.
- **Exact text widths.** The browser's font is not the reader's bitmap font.
- **Data.** Every number is invented from a fixed seed. Nothing is saved.
- **Your habits.** The habits, their names and the size of a drink are examples. They are constants near the top of the script.

## URL parameters

| Parameter | Effect |
|---|---|
| `lang=en` or `lang=fr` | Language. English is the default |
| `screen=<name>` | Opens one screen: `today`, `tiles4`, `tiles6`, `tiles8`, `morning`, `routine`, `painq`, `painlevel`, `question`, `summary`, `evening`, `kept`, `eveningq`, `minutes`, `scroll`, `timer`, `unwind`, `rate`, `checkin`, `trends`, `habits`, `bad`, `dots`, `dotsbad`, `detail`, `pain`, `guide`, `guidedid`, `guidebad`, `journal`, `entry`, `sleep` |
| `tiles=4`, `6`, `7` or `8` | The number of good habits on the Today page. 7 is the default |
| `shot=1` | Shows the bare 480 × 800 screen, for screenshots |
| `sheet=1` | Shows every screen on one page |
| `period=7`, `30` or `90` | The period of the Trends pages |
| `detail=<key>` | The indicator of the detail page, for example `deepwork`, `pain`, `kept` (the priority of the day) or `badfree` (the days without a bad habit) |
| `tap=x,y;x,y` | Plays taps at these screen positions, through the real hit-testing |

A hash also selects a screen: `index.html#trends`.

## Regenerate the screenshots

```sh
CHROME=/path/to/chrome tools/pbmock/shots.sh            # English, into docs/img/pocket-habit-ui
CHROME=/path/to/chrome tools/pbmock/shots.sh /tmp/fr fr  # French, somewhere else
```

`CHROME` is any Chromium-based browser with a headless mode.
