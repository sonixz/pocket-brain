# pbshots · every Pocket Habit screen as an image, without the device

`pbshots` runs the Pocket Habit screens of [`lib/pb_ui`](../../lib/pb_ui) on a computer and writes each one to a PNG. The text is drawn with the reader's own font tables, so widths, line breaks and overlaps are the ones the device will show.

It exists because the screens cannot be looked at before an install, and an install is a write to the device.

## Use

```sh
firmware/build.sh                      # once: fetches the reader's source into build/crosspoint
make shots                             # writes build/pbshots/
make shots CROSSPOINT_DIR=/other/tree  # with the reader's source elsewhere
build/host/pbshots out en today,timer  # some screens only, one language, on one sheet
build/host/pbshots --demo out en today # the screens of the public pages (see below)
```

| Output | What it is |
|---|---|
| `build/pbshots/en/<screen>.png`, `fr/<screen>.png` | One image per screen, 480 × 800, in the two inks of the panel. |
| `build/pbshots/all-en.png`, `all-fr.png` | Every screen on one sheet. |
| The first lines printed | The reader's font sizes next to the sizes the screens assume. |
| `missing in a font: "…"` | A character the screens use and a font lacks. The tool then exits with an error. |

It needs `g++`, zlib and the reader's source tree. It never talks to the device.

## What it shows, and what it does not

- **Same code as the firmware:** the scenes drive `pb::ui::HabitApp` with taps, on a card held in memory.
- **Made-up data:** thirty days from a fixed random seed. Nothing here is anybody's record.
- **Greys:** drawn with the reader's two dither patterns.
- **`--demo`:** the same screens and the same made-up month, with a neutral list of habits to watch: one of the four usual habits is replaced by a plain example through a habit configuration, as a user could do. The images in [docs/brand/](../../docs/brand/) are drawn this way ([docs/brand.md](../../docs/brand.md)).
- **Not the panel:** an e-paper panel has its own contrast, ghosting and refresh time. Shapes are drawn by this tool's own code, so a rounded corner can differ by a pixel from the reader's.

## Licence

GPL-3.0-or-later, unlike the MIT libraries. The program is built against two things from CrossPoint Reader's source tree, and neither is in this repository:

- its font layout header (`lib/EpdFont/EpdFontData.h`), which CrossPoint marks as LGPLv3, from EPDiy;
- its font tables (`lib/EpdFont/builtinFonts/`), converted from Ubuntu Sans and Noto Sans, which keep the fonts' own licences.

GPLv3 is the cautious label, the same as for `firmware/overlay/`. This is an engineering choice, not legal advice ([docs/third-party-licenses.md](../../docs/third-party-licenses.md)). The program itself is not published: only the images it draws are.
