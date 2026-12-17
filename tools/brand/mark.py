#!/usr/bin/env python3
"""Writes the Pocket Brain mark as SVG files.

The mark is the companion of the Pocket Habit screens: a round face with a
two-leaf sprout. The numbers below are the ones lib/pb_ui/src/painter.cpp uses
to draw it on the reader, at a radius of 100, with the leaves and the smile of
a good day.

Usage: mark.py <output folder>
"""
import math
import sys
from pathlib import Path

R = 100.0  # the face's radius; the reader draws it at 28 to 62
CX, CY = 120.0, 176.0
LINE = round(R * 3 / 36, 2)  # the reader's 3-pixel line at a radius of 36
LIFT = -0.6  # the leaves' angle in radians: -0.4 on a middling day, -0.95 on a great one
BEND = 0.30  # how far the smile bends, as a share of the radius

INK = "#202020"  # the panel's ink, as tools/pbshots draws it
PAPER = "#dedede"  # the panel's paper
LIGHT = "#ebebeb"  # the mark's lines on a dark page


def shapes(line: str, face: str) -> str:
    """The companion, drawn with one line colour and one face fill."""
    top = CY - R - R * 0.26
    rx, ry = R * 0.30, R * 0.13
    out = [
        f'<line x1="{CX:g}" y1="{CY - R + LINE / 2:g}" x2="{CX:g}" y2="{top:g}" '
        f'stroke="{line}" stroke-width="{LINE:g}" stroke-linecap="round"/>'
    ]
    for side in (1, -1):
        x = CX + side * rx * math.cos(LIFT)
        y = top + rx * math.sin(LIFT)
        angle = math.degrees(side * LIFT)
        out.append(
            f'<ellipse cx="{x:.2f}" cy="{y:.2f}" rx="{rx:g}" ry="{ry:g}" fill="{line}" '
            f'transform="rotate({angle:.2f} {x:.2f} {y:.2f})"/>'
        )
    out.append(
        f'<circle cx="{CX:g}" cy="{CY:g}" r="{R - LINE / 2:g}" fill="{face}" '
        f'stroke="{line}" stroke-width="{LINE:g}"/>'
    )
    ex, ey = R * 0.36, CY - R * 0.10
    for side in (1, -1):
        out.append(f'<circle cx="{CX + side * ex:g}" cy="{ey:g}" r="{R * 0.09:g}" fill="{line}"/>')
    my, half = CY + R * 0.30, R * 0.34
    out.append(
        f'<path d="M{CX - half:g} {my:g} Q{CX:g} {my + R * BEND:g} {CX + half:g} {my:g}" '
        f'fill="none" stroke="{line}" stroke-width="{LINE:g}" stroke-linecap="round"/>'
    )
    return "\n  ".join(out)


def svg(body: str, view: str, title: str) -> str:
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{view}" role="img" '
        f'aria-label="{title}">\n  <title>{title}</title>\n  {body}\n</svg>\n'
    )


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    view = "12 6 216 276"
    title = "Pocket Brain"
    files = {
        # For a light page and for a dark page. The face is left empty, so the page shows through.
        "mark-light.svg": svg(shapes(INK, "none"), view, title),
        "mark-dark.svg": svg(shapes(LIGHT, "none"), view, title),
        # A square of e-ink paper with the mark on it: the site's icon.
        "icon.svg": svg(
            f'<rect x="0" y="0" width="320" height="320" rx="64" fill="{PAPER}"/>\n  '
            f'<g transform="translate(40 14)">\n  {shapes(INK, "#f7f7f5")}\n  </g>',
            "0 0 320 320",
            title,
        ),
    }
    for name, text in files.items():
        (out / name).write_text(text, encoding="utf-8", newline="\n")
        print(out / name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
