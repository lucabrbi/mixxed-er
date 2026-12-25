#!/usr/bin/env python3
"""Generates the graphics and style sheets of the Mixxed-er skin.

The layout lives in the XML files in res/skins/Mixxed-er and is edited by hand.
Everything that depends on a colour scheme is written by this script, so that
colours are defined in exactly one place: SCHEMES below.

    python3 tools/mixxed-er/build_skin.py
"""

import math
import pathlib
import string

ROOT = pathlib.Path(__file__).resolve().parents[2]
SKIN = ROOT / "res/skins/Mixxed-er"
IMAGES = ROOT / "res/images"

DECK1_DISC = ["#ff2d2d", "#ff5468", "#e78bb4", "#bdb2ee", "#a9b8ff"]
DECK2_DISC = ["#3d1480", "#6a2ba0", "#9a5794", "#d58f86", "#f5b88f"]

SCHEMES = {
    # Near-black HUD
    "void": {
        "shell": "#000000",
        "card": "#000000",
        "inset": "#000000",
        "raised": "#141416",
        "hover": "#1c1c1f",
        "line": "#1d1d20",
        "text": "#f5f5f7",
        "muted": "#86868b",
        "dim": "#48484d",
        "on": "#f3f3f5",
        "onText": "#08080a",
        "accent1": "#ff5a36",
        "accent2": "#9a78ff",
        "accentText": "#08080a",
        "good": "#5ff2c1",
        "bad": "#ff4d6d",
        "knob": "#1c1c1f",
        "knobTick": "#ffffff",
        "handle": "#f5f5f7",
        "handleDots": "#c4c4ca",
        "track": "#26262a",
        "tick": "#26262a",
        "row": "#000000",
        "rowAlt": "#000000",
        "selected": "#1c1c1f",
        "selectedText": "#ffffff",
        "cardPadding": "0px",
        "rowPadding": "0px 6px 0px 6px",
        "outline": "#2f2f34",
        "wave1": "#33140d",
        "wave2": "#1e1833",
        "menu": "#161618",
    },
    # Light cards on a dark body
    "paper": {
        "shell": "#000000",
        "card": "#f5f5f7",
        "inset": "#f5f5f7",
        "raised": "#e8e8ed",
        "hover": "#dedee3",
        "line": "#dcdce1",
        "text": "#1d1d1f",
        "muted": "#7b7b81",
        "dim": "#b4b4ba",
        "on": "#1b1b1f",
        "onText": "#ffffff",
        "accent1": "#f0401c",
        "accent2": "#6a3df0",
        "accentText": "#ffffff",
        "good": "#0c9f73",
        "bad": "#d81e46",
        "knob": "#ffffff",
        "knobTick": "#1d1d1f",
        "handle": "#1d1d1f",
        "handleDots": "#55555b",
        "track": "#d2d2d7",
        "tick": "#d2d2d7",
        "row": "#f5f5f7",
        "rowAlt": "#f5f5f7",
        "selected": "#e2e2e8",
        "selectedText": "#1d1d1f",
        "cardPadding": "14px",
        "rowPadding": "0px 12px 0px 12px",
        "outline": "#c7c7cd",
        "wave1": "#f5f5f7",
        "wave2": "#f5f5f7",
        "menu": "#ffffff",
    },
}


def svg(width, height, body):
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}">{body}</svg>\n'
    )


def write(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content)


def mix(a, b, t):
    a, b = (tuple(int(c[i : i + 2], 16) for i in (1, 3, 5)) for c in (a, b))
    return "#" + "".join(f"{round(x + (y - x) * t):02x}" for x, y in zip(a, b))


def ramp(colors, t):
    position = min(max(t, 0), 0.9999) * (len(colors) - 1)
    index = int(position)
    return mix(colors[index], colors[index + 1], position - index)


# --- Controls ---------------------------------------------------------------


def knob_bg(c, size):
    r = size * 0.36
    return svg(size, size, f'<circle cx="{size/2}" cy="{size/2}" r="{r:.2f}" fill="{c["knob"]}"/>')


def knob_tick(c, size):
    r = size * 0.36
    middle = size / 2
    return svg(
        size,
        size,
        f'<path d="M{middle} {middle - r + 2.5:.2f}V{middle - r * 0.38:.2f}" '
        f'stroke="{c["knobTick"]}" stroke-width="1.8" stroke-linecap="round"/>',
    )


def slider_vertical(c, width, height):
    middle = width / 2
    margin = 13
    return svg(
        width,
        height,
        f'<path d="M{middle} {margin}V{height - margin}" stroke="{c["track"]}" '
        'stroke-width="2" stroke-linecap="round"/>',
    )


def handle(c, width, height, pill_width, pill_height):
    """A pill centred in a transparent box. Mixxx scales the box, not the pill."""
    x, y = width / 2, height / 2
    tall = pill_height > pill_width
    dots = "".join(
        f'<circle cx="{x + dx}" cy="{y + dy}" r="0.7" fill="{c["handleDots"]}"/>'
        for dx in ((-1.6, 1.6) if tall else (-3, 0, 3))
        for dy in ((-3, 0, 3) if tall else (-1.6, 1.6))
    )
    return svg(
        width,
        height,
        f'<rect x="{x - pill_width / 2}" y="{y - pill_height / 2}" width="{pill_width}" '
        f'height="{pill_height}" rx="{min(pill_width, pill_height) / 2}" fill="{c["handle"]}"/>{dots}',
    )


def crossfader(c, width, height):
    middle = height / 2
    return svg(
        width,
        height,
        f'<path d="M14 {middle}H{width - 14}" stroke="{c["track"]}" stroke-width="2" '
        'stroke-linecap="round"/>'
        f'<circle cx="{width / 2}" cy="{middle}" r="2" fill="{c["track"]}"/>',
    )


def vu(width, height, colors):
    """A hairline that fills with colour, bottom to top."""
    stops = "".join(
        f'<stop offset="{i / (len(colors) - 1):.3f}" stop-color="{color}"/>'
        for i, color in enumerate(colors)
    )
    return svg(
        width,
        height,
        f'<defs><linearGradient id="g" x1="0" y1="1" x2="0" y2="0">{stops}</linearGradient></defs>'
        f'<rect width="{width}" height="{height}" rx="{width / 2}" fill="url(#g)"/>',
    )


# --- Icons ------------------------------------------------------------------

ICONS = {
    "play": '<path d="M9 6.5v11l9-5.5z" fill="{c}"/>',
    "pause": '<path d="M9 7v10M15 7v10" stroke="{c}" stroke-width="2.4" stroke-linecap="round"/>',
    "headphone": '<path d="M5.5 15v-2.5a6.500 6.500 0 0 1 13 0V15" fill="none" stroke="{c}" '
    'stroke-width="1.6"/><rect x="4.500" y="13.500" width="3.600" height="5" rx="1.500" fill="{c}"/>'
    '<rect x="15.900" y="13.500" width="3.600" height="5" rx="1.500" fill="{c}"/>',
    "eject": '<path d="M7 13.500l5-6 5 6z" fill="{c}"/><path d="M7.500 16.800h9" stroke="{c}" '
    'stroke-width="1.700" stroke-linecap="round"/>',
    "back": '<path d="M12 7.500L7 12l5 4.500zM18 7.500L13 12l5 4.500z" fill="{c}"/>',
    "forward": '<path d="M12 7.500L17 12l-5 4.500zM6 7.500L11 12l-5 4.500z" fill="{c}"/>',
    "loop": '<path d="M7 9.500h8.500a2.500 2.500 0 0 1 2.500 2.500M17 14.500H8.500A2.500 2.500 0 0 1 6 12" '
    'fill="none" stroke="{c}" stroke-width="1.700" stroke-linecap="round"/>'
    '<path d="M9.200 7l-3 2.500 3 2.500zM14.800 12l3 2.500-3 2.500z" fill="{c}"/>',
    "up": '<path d="M8 14l4-4 4 4" fill="none" stroke="{c}" stroke-width="1.700" stroke-linecap="round"/>',
    "down": '<path d="M8 10l4 4 4-4" fill="none" stroke="{c}" stroke-width="1.700" stroke-linecap="round"/>',
    "right": '<path d="M10 8l4 4-4 4" fill="none" stroke="{c}" stroke-width="1.700" stroke-linecap="round"/>',
    "check": '<path d="M7.500 12.500l3 3 6-6.500" fill="none" stroke="{c}" stroke-width="1.800" '
    'stroke-linecap="round"/>',
    "lock": '<rect x="7.500" y="11" width="9" height="6.500" rx="1.500" fill="{c}"/>'
    '<path d="M9.500 11V9a2.500 2.500 0 0 1 5 0v2" fill="none" stroke="{c}" stroke-width="1.500"/>',
    "unlock": '<rect x="7.500" y="11" width="9" height="6.500" rx="1.500" fill="none" stroke="{c}" '
    'stroke-width="1.300"/><path d="M9.500 11V9a2.500 2.500 0 0 1 4.800-1" fill="none" stroke="{c}" '
    'stroke-width="1.300"/>',
    "dot": '<circle cx="12" cy="12" r="4" fill="{c}"/>',
}


def icon(name, color):
    return svg(24, 24, ICONS[name].replace("{c}", color))


# --- Brand ------------------------------------------------------------------

BRAND_DISC = ["#ff2d2d", "#ff5468", "#ff9a6b", "#e78bb4", "#9a78ff", "#5b3df0"]


def disc_wedges(cx, cy, radius, colors, wedges=180, start=-90.0):
    """SVG has no conic gradient, so build one out of thin wedges."""
    parts = []
    for i in range(wedges):
        a0 = math.radians(start + 360 * i / wedges)
        # Overlap the next wedge a little to hide the seams
        a1 = math.radians(start + 360 * min(i + 1.6, wedges) / wedges)
        parts.append(
            f'<path d="M{cx} {cy}L{cx + radius * math.cos(a0):.2f} {cy + radius * math.sin(a0):.2f}'
            f'A{radius} {radius} 0 0 1 {cx + radius * math.cos(a1):.2f} {cy + radius * math.sin(a1):.2f}Z" '
            f'fill="{ramp(colors, i / (wedges - 1))}"/>'
        )
    return "".join(parts)


def tick_ring(cx, cy, inner, outer, count, lit, on, off, width):
    parts = []
    for i in range(count):
        a = math.radians(-90 + 360 * i / count)
        parts.append(
            f'<path d="M{cx + inner * math.cos(a):.2f} {cy + inner * math.sin(a):.2f}'
            f'L{cx + outer * math.cos(a):.2f} {cy + outer * math.sin(a):.2f}" '
            f'stroke="{on if i < lit else off}" stroke-width="{width}" stroke-linecap="round"/>'
        )
    return "".join(parts)


def app_icon():
    # macOS icon grid: 824 of 1024 with rounded corners
    body = (
        '<defs><linearGradient id="b" x1="0" y1="0" x2="0" y2="1">'
        '<stop offset="0" stop-color="#1d1d21"/><stop offset="1" stop-color="#060607"/>'
        "</linearGradient></defs>"
        '<rect x="100" y="100" width="824" height="824" rx="186" fill="url(#b)"/>'
        '<rect x="102" y="102" width="820" height="820" rx="184" fill="none" stroke="#34343b" stroke-width="4"/>'
    )
    body += tick_ring(512, 512, 334, 362, 60, 41, "#ff5a36", "#3b3b43", 9)
    body += '<g transform="rotate(38 512 512)">' + disc_wedges(512, 512, 296, BRAND_DISC) + "</g>"
    body += '<circle cx="512" cy="512" r="30" fill="#0a0a0c"/><circle cx="512" cy="512" r="9" fill="#ffffff"/>'
    return svg(1024, 1024, body)


def wordmark(color, height=48):
    return svg(
        236,
        height,
        '<g transform="rotate(38 24 24)">'
        + disc_wedges(24, 24, 17, BRAND_DISC, 90)
        + '</g><circle cx="24" cy="24" r="2.400" fill="#0a0a0c"/>'
        + f'<text x="54" y="32.500" font-family="Helvetica Neue" font-size="27" font-weight="500" '
        f'letter-spacing="-0.900" fill="{color}">mixxed-er</text>',
    )


def main():
    template = string.Template(
        (pathlib.Path(__file__).parent / "style.qss.in").read_text()
    )
    for name, c in SCHEMES.items():
        out = SKIN / name
        write(out / "knob_bg.svg", knob_bg(c, 36))
        write(out / "knob_tick.svg", knob_tick(c, 36))
        write(out / "volume_bg.svg", slider_vertical(c, 32, 176))
        write(out / "volume_handle.svg", handle(c, 32, 26, 12, 26))
        write(out / "tempo_bg.svg", slider_vertical(c, 32, 200))
        write(out / "tempo_handle.svg", handle(c, 32, 26, 12, 26))
        write(out / "crossfader_bg.svg", crossfader(c, 220, 32))
        write(out / "crossfader_handle.svg", handle(c, 26, 32, 26, 12))
        write(out / "vu_bg.svg", vu(3, 150, [c["track"], c["track"]]))
        write(out / "vu_1.svg", vu(3, 150, list(reversed(DECK1_DISC))))
        write(out / "vu_2.svg", vu(3, 150, ["#5b3df0", "#9a78ff", "#d9a3c8", "#f5b88f"]))
        for icon_name in ICONS:
            write(out / f"ic_{icon_name}.svg", icon(icon_name, c["text"]))
            write(out / f"ic_{icon_name}_on.svg", icon(icon_name, c["onText"]))
            write(out / f"ic_{icon_name}_muted.svg", icon(icon_name, c["muted"]))
            write(out / f"ic_{icon_name}_accent.svg", icon(icon_name, c["accentText"]))
            write(out / f"ic_{icon_name}_good.svg", icon(icon_name, c["good"]))
        write(out / "logo.svg", wordmark("#f3f3f5"))
        write(SKIN / f"style_{name}.qss", template.substitute(c, scheme=name))

    write(IMAGES / "mixxed-er-logo.svg", wordmark("#f3f3f5"))
    write(IMAGES / "icons/scalable/apps/mixxed-er.svg", app_icon())


if __name__ == "__main__":
    main()
