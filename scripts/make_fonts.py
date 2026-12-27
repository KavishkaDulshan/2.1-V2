"""Makes src/nova/FontData.cpp: the smooth fonts and the icons of the New theme, in the VLW format of LovyanGFX.

usage: python scripts/make_fonts.py [preview.png]
Needs Pillow. The font is Nunito (fonts/, SIL Open Font License).
"""
import math
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
TEXT = [chr(c) for c in range(0x20, 0x7F)] + ["\u00b0"]
DIGITS = list("0123456789:-") + ["\u00b0"]

# name, pixels, weight, characters
FONTS = [
    ("SMALL", 17, 700, TEXT),
    ("TEXT", 19, 700, TEXT),
    ("TITLE", 22, 800, TEXT),
    ("LARGE", 34, 800, TEXT),
    ("NUMBER", 40, 800, DIGITS),
    ("BIG", 54, 800, DIGITS),
    ("CLOCK", 78, 800, DIGITS),
]

ICON_SIZE = 28  # Pixels, and the icon itself is about 22
SCALE = 16      # Drawn this much larger, then made smaller for smooth edges


class Pen:
    """Draws with round ends and corners. 0, 0 is the middle of the icon"""

    def __init__(self):
        self.image = Image.new("L", (ICON_SIZE * SCALE, ICON_SIZE * SCALE))
        self.draw = ImageDraw.Draw(self.image)

    def at(self, x, y):
        return (x + ICON_SIZE / 2) * SCALE, (y + ICON_SIZE / 2) * SCALE

    def dot(self, x, y, r, value=255):
        cx, cy = self.at(x, y)
        self.draw.ellipse((cx - r * SCALE, cy - r * SCALE, cx + r * SCALE, cy + r * SCALE), fill=value)

    def line(self, points, width=2.4, value=255):
        for a, b in zip(points, points[1:]):
            self.draw.line((*self.at(*a), *self.at(*b)), fill=value, width=round(width * SCALE))
        for x, y in points:
            self.dot(x, y, width / 2, value)

    def fill(self, points, value=255):
        self.draw.polygon([self.at(*p) for p in points], fill=value)

    def finish(self):
        return self.image.resize((ICON_SIZE, ICON_SIZE), Image.BOX)


def arc(cx, cy, r, start=0.0, end=2 * math.pi):
    """Angles as in a browser: clockwise from the right"""
    n = max(8, int(abs(end - start) * r * 2))
    return [(cx + r * math.cos(start + (end - start) * i / n), cy + r * math.sin(start + (end - start) * i / n)) for i in range(n + 1)]


def curve(a, b, c):
    """Quadratic, from a to c"""
    return [tuple((1 - t) ** 2 * a[k] + 2 * t * (1 - t) * b[k] + t * t * c[k] for k in (0, 1)) for t in (i / 16 for i in range(17))]


CLOUD = arc(-4, 3, 5, math.pi * .5, math.pi * 1.45) + arc(2, -2, 6.5, math.pi * 1.15, math.pi * 1.9) + arc(7, 3.5, 4.5, math.pi * 1.5, math.pi * 2.5)
CLOUD += CLOUD[:1]
HIGH_CLOUD = [(x, y - 4) for x, y in CLOUD]


def timer(p):
    p.line(arc(0, 2, 9))
    p.line([(0, 2), (0, -3)])
    p.line([(-3, -11), (3, -11)])


def alarm(p):
    bell = curve((-9, 6), (-6, 3), (-6, -2)) + arc(0, -3, 6, math.pi, 2 * math.pi) + curve((6, -2), (6, 3), (9, 6))
    p.line(bell + bell[:1])
    p.line(arc(0, 8, 2.2, 0, math.pi))


def clock(p):
    p.line(arc(0, 0, 10))
    p.line([(0, -6), (0, 0), (4, 3)])


def chat(p):
    shape = [(-4, 6), (-8, 10), (-8, 5)] + arc(-6, 1, 4, 2.2, math.pi) + arc(-6, -5, 4, math.pi, 1.5 * math.pi)
    shape += arc(6, -5, 4, 1.5 * math.pi, 2 * math.pi) + arc(6, 2, 4, 0, .5 * math.pi)
    p.line(shape + shape[:1])


def moon(p):
    shape = arc(0, 0, 9, .6, 5) + curve((9 * math.cos(5), 9 * math.sin(5)), (-3, 0), (9 * math.cos(.6), 9 * math.sin(.6)))
    p.line(shape)


def settings(p):
    for x, y in ((4, -6), (-4, 0), (3, 6)):
        p.line([(-9, y), (9, y)])
        p.dot(x, y, 3)


def speaker(p):
    p.line([(-9, -3), (-5, -3), (0, -8), (0, 8), (-5, 3), (-9, 3), (-9, -3)])


def sound(p):
    speaker(p)
    p.line(arc(1, 0, 5, -.9, .9))
    p.line(arc(1, 0, 9, -.9, .9))


def mute(p):
    speaker(p)
    p.line([(4, -3), (10, 3)])
    p.line([(4, 3), (10, -3)])


def wifi(p):
    p.dot(0, 7, 2)
    p.line(arc(0, 7, 7, -2.3, -.85))
    p.line(arc(0, 7, 13, -2.3, -.85))


def no_wifi(p):
    wifi(p)
    p.line([(-8, 9), (8, -9)], 5.4, 0)
    p.line([(-8, 9), (8, -9)])


def back(p):
    p.line([(4, -8), (-4, 0), (4, 8)], 2.8)


def next_(p):
    p.line([(-3, -6), (3, 0), (-3, 6)], 2.8)


def sun(p):
    p.line(arc(0, 0, 4.6))
    for i in range(8):
        a = i * math.pi / 4
        p.line([(8.2 * math.cos(a), 8.2 * math.sin(a)), (10.6 * math.cos(a), 10.6 * math.sin(a))])


def cloud(p):
    p.line(CLOUD)


def rain(p):
    p.line(HIGH_CLOUD)
    for x in (-4, 1, 6):
        p.line([(x, 8), (x - 1.4, 11.4)], 2)


def storm(p):
    p.line(HIGH_CLOUD)
    p.line([(3, 5), (-1, 8.6), (3, 8.8), (0, 12.4)], 2)


def snow(p):
    p.line(HIGH_CLOUD)
    for x, y in ((-5, 8.4), (1, 8.4), (7, 8.4), (-2, 12), (4, 12)):
        p.dot(x, y, 1.2)


def face(p):
    for x in (-5.8, 5.8):
        p.draw.rounded_rectangle((*p.at(x - 3.8, -6.5), *p.at(x + 3.8, 6.5)), 2.6 * SCALE, fill=255)


def info(p):
    p.line(arc(0, 0, 10))
    p.line([(0, -.5), (0, 5)])
    p.dot(0, -5, 1.5)


def key(p):
    p.line(arc(-5, 4, 4.6))
    p.line([(-1.6, .6), (8, -9)])
    p.line([(5, -6), (8.4, -2.6)])


# In the order of the enum Icon in Fonts.h, from U+E000
ICONS = [timer, alarm, clock, chat, moon, settings, sound, mute, no_wifi, back, next_, sun, cloud, rain, storm, snow, wifi, face, info, key]


def vlw(size, ascent, descent, glyphs):
    """glyphs: code, image or None, advance, distance from the baseline up to the top, distance from the cursor to the left"""
    glyphs = sorted(glyphs, key=lambda g: g[0])
    data = struct.pack(">6I", len(glyphs), 11, size, 0, ascent, descent)
    for code, image, advance, top, left in glyphs:
        w, h = image.size if image else (0, 0)
        data += struct.pack(">IIIIiiI", code, h, w, advance, top, left, 0)
    return data + b"".join(image.tobytes() for _, image, *_ in glyphs if image)


def make_font(size, weight, characters):
    font = ImageFont.truetype(str(ROOT / "fonts" / "Nunito.ttf"), size)
    font.set_variation_by_axes([weight])
    widest = max(round(font.getlength(c)) for c in "0123456789")
    glyphs = []
    for c in characters:
        x0, y0, x1, y1 = font.getbbox(c, anchor="ls")
        advance, image = round(font.getlength(c)), None
        if x1 > x0 and y1 > y0:
            image = Image.new("L", (x1 - x0, y1 - y0))
            ImageDraw.Draw(image).text((-x0, -y0), c, fill=255, font=font, anchor="ls")
        if c.isdigit() and size >= 40:  # So that a running clock does not move
            x0 += (widest - advance) // 2
            advance = widest
        glyphs.append((ord(c), image, advance, -y0, x0))
    capital = -font.getbbox("H", anchor="ls")[1]
    top = max(g[3] for g in glyphs)
    bottom = max(g[1].size[1] - g[3] for g in glyphs if g[1])
    return vlw(size, top, bottom, glyphs), capital


def make_icons():
    glyphs = []
    for i, shape in enumerate(ICONS):
        pen = Pen()
        shape(pen)
        glyphs.append((0xE000 + i, pen.finish(), ICON_SIZE, ICON_SIZE, 0))
    return vlw(ICON_SIZE, ICON_SIZE, 0, glyphs), ICON_SIZE


def write(fonts):
    out = ["// Made by scripts/make_fonts.py, do not edit. Nunito, SIL Open Font License, see fonts/OFL.txt", '#include "Fonts.h"', ""]
    for name, (data, capital) in fonts.items():
        out.append(f"static const uint8_t {name}[] = {{")
        out += [",".join(map(str, data[i:i + 48])) + "," for i in range(0, len(data), 48)]
        out += ["};", ""]
    out.append("Font typefaces[] = {")
    out += [f"    Font({name}, sizeof({name}), {capital})," for name, (_, capital) in fonts.items()]
    out += ["};", ""]
    (ROOT / "src" / "nova" / "FontData.cpp").write_text("\n".join(out), encoding="ascii", newline="\n")


def preview(path, fonts):
    """Draws the glyphs from the finished data"""
    sheet = Image.new("RGB", (900, 620), (8, 20, 36))
    y = 6
    for name, (data, _) in fonts.items():
        count, _, size, _, ascent, descent = struct.unpack(">6I", data[:24])
        at, x = 24 + count * 28, 8
        for i in range(count):
            _, h, w, advance, top, left, _ = struct.unpack(">IIIIiiI", data[24 + i * 28:52 + i * 28])
            if x + advance > 890:
                x, y = 8, y + ascent + descent + 2
            if w * h:
                sheet.paste((234, 246, 255), (x + left, y + ascent - top), Image.frombytes("L", (w, h), data[at:at + w * h]))
            at += w * h
            x += advance + (8 if name == "ICONS" else 0)
        y += ascent + descent + 10
    sheet.save(path)


if __name__ == "__main__":
    made = {name: make_font(size, weight, characters) for name, size, weight, characters in FONTS}
    made["ICONS"] = make_icons()
    write(made)
    print(", ".join(f"{n} {len(d) / 1024:.1f} KB" for n, (d, _) in made.items()), f"| together {sum(len(d) for d, _ in made.values()) / 1024:.0f} KB")
    if len(sys.argv) > 1:
        preview(sys.argv[1], made)