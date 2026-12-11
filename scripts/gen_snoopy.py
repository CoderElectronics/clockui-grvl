#!/usr/bin/env python3
"""Generates the assets of the Snoopy clock face.

The generated files are written to romfs/ and are not read by anything else, so this only has to be run when the
artwork changes. It needs Pillow, numpy and lz4 (pip install pillow numpy lz4), and ffmpeg for the
sprites.

    gen_snoopy.py [--src DIR] [--sprite-size 720] [--bg-size 720] [--only clock|backgrounds|sprites]

--src is the folder of the ShutterBuddy assets: ShutterBuddy_Assets/mov/*.mov (ProRes 4444 with alpha, 1024x1024,
12 fps) and backgrounds/*.png. It defaults to ../shutterbuddy-simulation next to this repository.

What it makes:

* romfs/images/snoopy_digit_0..9, snoopy_colon, snoopy_am, snoopy_pm: the white clock, from scripts/fonts/peanuts.ttf (which has
  no digits: they are drawn) and romfs/snoopy_clock.xml, the place of each image on the screen
* romfs/images/ic_snoopy.png, ic_snoopy_on.png: the icon of the tab
* romfs/snoopy/backgrounds/<colourway>.png: the background patterns, scaled to the display
* romfs/snoopy/<clip>.spr: one file per clip, read a frame at a time by src/snoopy_sprite.cpp

Sprite file, all numbers little endian:

    "SPR1", u16 canvas, u16 frames, u16 fps, u16 reserved
    frames x { u32 offset, u32 size, u16 x, u16 y, u16 w, u16 h }   (w = 0 for an empty frame)
    the frames: the part of the canvas that is not transparent, as ARGB4444, LZ4 block compressed

A frame is a few tens of kilobytes on disk and is decoded when it is shown, so nothing but the frame on the screen
is in memory.
"""

import argparse
import glob
import math
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROMFS = os.path.join(HERE, "..", "romfs")
IMAGES = os.path.join(ROMFS, "images")
SPRITES = os.path.join(ROMFS, "snoopy")
FREDOKA = os.path.join(HERE, "fonts", "Fredoka.ttf")

# The digits sit side by side on a cell grid, see romfs/snoopy.xml. The glyphs are centred in their cell, which has
# room around them for the drop shadow.
DIGIT_CELL = (96, 140)
COLON_CELL = (46, 140)
AMPM_CELL = (84, 52)
BASELINE = 112  # of the digits, in the cell
DIGIT_SIZE = 150
AMPM_SIZE = 40
SS = 3  # the glass is shaded at this many times the size and scaled down


def save(img, folder, name):
    os.makedirs(folder, exist_ok=True)
    img.save(os.path.join(folder, name), optimize=True)


# --------------------------------------------------------------------------
# The clock: white, in the hand of the Peanuts font
# --------------------------------------------------------------------------
#
# The font has letters but no digits and no colon. So A, P and M (the AM and PM) and the period (the two dots of the
# colon) are the font's own glyphs, and the digits are strokes with round ends, drawn to go with them: the stroke is as
# thick as the stem of the font's letters (0.094 of their height) and the lines wobble a little, like a pen.

PEANUTS = os.path.join(HERE, "fonts", "peanuts.ttf")
DIGIT_H = 170                    # height of the digits, in pixels
STROKE = round(DIGIT_H * 0.094)  # as thick as the stem of the font's I, measured at 400 px: 31 / 330
AMPM_H = 54                      # height of the A, P and M
SS = 4                           # everything is drawn at this many times the size and scaled down
MARGIN = 30                      # of the clock to the right edge and to the bottom edge of the screen
GAP = 14                         # between the digits
SCREEN = 720


def bez(p0, p1, p2, p3, n=48):
    pts = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        pts.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return pts


def arc(cx, cy, rx, ry, a0, a1, n=96):
    # degrees, y runs down: 0 is the right, 90 the bottom, 180 the left, -90 the top
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def skeleton(d):
    """The centre line of a digit, as strokes of points. The height is 1 and the width about 0.6."""
    if d == 0:
        return [arc(0.3, 0.5, 0.27, 0.5, -100, 262)]
    if d == 1:
        return [[(0.06, 0.2), (0.3, 0.0), (0.3, 1.0)]]
    if d == 2:
        return [bez((0.04, 0.26), (0.08, -0.04), (0.58, -0.04), (0.54, 0.3))
                + bez((0.54, 0.3), (0.5, 0.55), (0.16, 0.75), (0.02, 1.0)) + [(0.58, 1.0)]]
    if d == 3:
        return [bez((0.05, 0.14), (0.14, -0.02), (0.56, -0.02), (0.5, 0.26))
                + bez((0.5, 0.26), (0.46, 0.42), (0.3, 0.48), (0.2, 0.48))
                + bez((0.2, 0.48), (0.66, 0.46), (0.64, 1.04), (0.03, 0.86))]
    if d == 4:
        return [[(0.42, 0.0), (0.03, 0.68), (0.58, 0.68)], [(0.42, 0.0), (0.42, 1.0)]]
    if d == 5:
        return [[(0.54, 0.02), (0.14, 0.04), (0.1, 0.45)] + bez((0.1, 0.45), (0.3, 0.36), (0.6, 0.4), (0.58, 0.7))
                + bez((0.58, 0.7), (0.56, 1.04), (0.2, 1.04), (0.02, 0.86))]
    if d == 6:
        return [bez((0.5, 0.04), (0.2, 0.0), (0.04, 0.4), (0.05, 0.68)) + arc(0.3, 0.7, 0.26, 0.3, 180, -180)]
    if d == 7:
        return [[(0.03, 0.03), (0.57, 0.03)] + bez((0.57, 0.03), (0.5, 0.35), (0.3, 0.7), (0.2, 1.0))]
    if d == 8:
        return [arc(0.3, 0.26, 0.2, 0.24, -90, 270), arc(0.3, 0.73, 0.26, 0.27, -90, 270)]
    # 9 is a 6 turned around
    return [[(0.6 - x, 1.0 - y) for x, y in stroke] for stroke in skeleton(6)]


def densify(stroke, step):
    out = [stroke[0]]
    for (x0, y0), (x1, y1) in zip(stroke, stroke[1:]):
        n = max(1, int(math.hypot(x1 - x0, y1 - y0) / step))
        out += [(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n) for i in range(1, n + 1)]
    return out


def digit_strokes(d):
    """The strokes of the digit in pixels, the top of the ink at y = 0 and the bottom at DIGIT_H, the left at x = 0."""
    strokes = skeleton(d)
    xs = [x for st in strokes for x, _ in st]
    ys = [y for st in strokes for _, y in st]
    k = (DIGIT_H - STROKE) / (max(ys) - min(ys))
    phase = [1.3 * d + 0.4, 2.1 * d + 1.1]
    wobble = 1.1  # pixels
    out = []
    for st in strokes:
        pts = []
        for x, y in densify([((x - min(xs)) * k + STROKE / 2, (y - min(ys)) * k + STROKE / 2) for x, y in st], 0.4):
            pts.append((x + wobble * math.sin(0.05 * y + phase[0]), y + wobble * math.sin(0.05 * x + phase[1])))
        out.append(pts)
    return out


def render_digit(d):
    strokes = digit_strokes(d)
    width = math.ceil(max(x for st in strokes for x, _ in st) + STROKE / 2 + 1)
    img = Image.new("L", (width * SS, DIGIT_H * SS), 0)
    draw = ImageDraw.Draw(img)
    r = STROKE / 2 * SS
    for st in strokes:
        for x, y in st:
            draw.ellipse([x * SS - r, y * SS - r, x * SS + r, y * SS + r], fill=255)
    return img.resize((width, DIGIT_H), Image.LANCZOS)


def white(alpha):
    out = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
    out.putalpha(alpha)
    return out


def font_ink(text, cap_height):
    """The ink of `text` in the Peanuts font, cropped, with the capital letters `cap_height` high."""
    probe = ImageFont.truetype(PEANUTS, 400 * SS)
    _, top, _, bottom = probe.getbbox("I", anchor="ls")
    size = round(400 * SS * cap_height * SS / (bottom - top))
    font = ImageFont.truetype(PEANUTS, size)
    img = Image.new("L", (size * 3 * len(text), size * 2), 0)
    ImageDraw.Draw(img).text((size // 2, size * 3 // 2), text, font=font, fill=255, anchor="ls")
    ink = np.asarray(img) > 0
    ys, xs = np.nonzero(ink)
    img = img.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    return img.resize((max(1, round(img.width / SS)), max(1, round(img.height / SS))), Image.LANCZOS)


def make_clock():
    digits = [render_digit(d) for d in range(10)]
    for d, img in enumerate(digits):
        save(white(img), IMAGES, f"snoopy_digit_{d}.png")

    # The colon is two periods of the font, at the heights of the middles of the top and bottom halves of the digits
    dot = font_ink(".", DIGIT_H)
    colon = Image.new("L", (dot.width, DIGIT_H), 0)
    for cy in (0.30, 0.72):
        colon.paste(dot, (0, round(cy * DIGIT_H - dot.height / 2)))
    save(white(colon), IMAGES, "snoopy_colon.png")

    ampm = {name: font_ink(name, AMPM_H) for name in ("AM", "PM")}
    width = max(i.width for i in ampm.values())
    height = max(i.height for i in ampm.values())
    for name, img in ampm.items():
        cell = Image.new("L", (width, height), 0)
        cell.paste(img, (width - img.width, height - img.height))  # the ink touches the right and the bottom
        save(white(cell), IMAGES, f"snoopy_{name.lower()}.png")

    write_clock_xml([i.width for i in digits], colon.width, width, height)
    print("clock written")


def write_clock_xml(digit_widths, colon_width, ampm_width, ampm_height):
    """romfs/snoopy_clock.xml: the images of the clock, with the margin to the right and bottom edge of the screen
    the same. The digits of the last slot end at the margin, the others are in the middle of their slot."""
    cell = max(digit_widths)
    right = SCREEN - MARGIN
    top = SCREEN - MARGIN - DIGIT_H
    slot = {"sm2": right - cell}
    slot["sm1"] = slot["sm2"] - GAP - cell
    colon_x = slot["sm1"] - GAP - colon_width
    slot["sh2"] = colon_x - GAP - cell
    slot["sh1"] = slot["sh2"] - GAP - cell
    limit = {"sh1": 3, "sh2": 10, "sm1": 6, "sm2": 10}  # the digits each slot can show

    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "<!-- Made by scripts/gen_snoopy.py, do not edit. -->",
             "<doc>"]
    for name, count in limit.items():
        for d in range(count):
            x = slot[name] + (cell - digit_widths[d]) // 2
            if name == "sm2":
                x = right - digit_widths[d]
            lines.append(f'    <image id="{name}_d{d}" contentId="snoopy_digit_{d}" x="{x}" y="{top}" visible="false" />')
    lines.append(f'    <image id="snoopy_colon" contentId="snoopy_colon" x="{colon_x}" y="{top}" />')
    y = top - 18 - ampm_height
    for name in ("am", "pm"):
        lines.append(f'    <image id="snoopy_{name}" contentId="snoopy_{name}" x="{right - ampm_width}" y="{y}" '
                     'visible="false" />')
    lines.append("</doc>")
    with open(os.path.join(ROMFS, "snoopy_clock.xml"), "w") as f:
        f.write("\n".join(lines) + "\n")


# --------------------------------------------------------------------------
# Tab icon: a paw print, in the grey and white of the other tab icons
# --------------------------------------------------------------------------

def make_icon():
    size, ss = 40, 8
    mask = Image.new("L", (size * ss, size * ss), 0)
    d = ImageDraw.Draw(mask)

    def ellipse(cx, cy, rx, ry):
        d.ellipse([(cx - rx) * ss, (cy - ry) * ss, (cx + rx) * ss, (cy + ry) * ss], fill=255)

    ellipse(20, 26, 9.5, 7.5)  # the pad
    ellipse(20, 20.5, 6, 3)    # joins the pad to the toes, so the print is one piece
    ellipse(9.5, 17.5, 3.4, 4.6)
    ellipse(16, 10.5, 3.6, 5)
    ellipse(24, 10.5, 3.6, 5)
    ellipse(30.5, 17.5, 3.4, 4.6)
    alpha = mask.resize((size, size), Image.LANCZOS)
    for suffix, color in (("", (142, 142, 147)), ("_on", (255, 255, 255))):
        out = Image.new("RGBA", (size, size), color + (0,))
        out.putalpha(alpha)
        save(out, IMAGES, f"ic_snoopy{suffix}.png")
    print("tab icons written")


# --------------------------------------------------------------------------
# Background
# --------------------------------------------------------------------------

def make_backgrounds(src, size):
    folder = os.path.join(ROMFS, "snoopy", "backgrounds")
    names = sorted(glob.glob(os.path.join(src, "backgrounds", "*.png")))
    for path in names:
        img = Image.open(path).convert("RGB").resize((size, size), Image.LANCZOS)
        save(img, folder, os.path.basename(path))
    print(f"{len(names)} backgrounds written")


# --------------------------------------------------------------------------
# Sprites
# --------------------------------------------------------------------------

def read_frames(path):
    proc = subprocess.Popen(["ffmpeg", "-v", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", "-"],
                            stdout=subprocess.PIPE)
    n = 1024 * 1024 * 4
    while True:
        raw = proc.stdout.read(n)
        if len(raw) < n:
            break
        yield Image.frombytes("RGBA", (1024, 1024), raw)
    proc.wait()


def to_argb4444(rgba):
    """rgba: uint8 (h, w, 4), straight alpha. Returns little endian uint16 ARGB4444, as grvl keeps it."""
    q = np.rint(rgba.astype(np.float32) / 17.0).astype(np.uint16)
    out = (q[..., 3] << 12) | (q[..., 0] << 8) | (q[..., 1] << 4) | q[..., 2]
    out[q[..., 3] == 0] = 0
    return out.astype("<u2")


def make_sprite(src_file, dest_file, size, fps=12):
    import lz4.block

    frames = []
    for im in read_frames(src_file):
        # scaled with premultiplied alpha, so the edges do not pick up the colour of the transparent pixels around
        im = im.convert("RGBa").resize((size, size), Image.LANCZOS).convert("RGBA")
        rgba = np.asarray(im)
        solid = rgba[..., 3] >= 8
        if not solid.any():
            frames.append((0, 0, 0, 0, b""))
            continue
        ys, xs = np.nonzero(solid)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        packed = to_argb4444(rgba[y0:y1, x0:x1])
        data = lz4.block.compress(packed.tobytes(), mode="high_compression", compression=12, store_size=False)
        frames.append((x0, y0, x1 - x0, y1 - y0, data))

    header = 12 + 16 * len(frames)
    table = b""
    body = b""
    for x, y, w, h, data in frames:
        table += struct.pack("<IIHHHH", header + len(body), len(data), x, y, w, h)
        body += data
    os.makedirs(os.path.dirname(dest_file), exist_ok=True)
    with open(dest_file, "wb") as f:
        f.write(b"SPR1" + struct.pack("<HHHH", size, len(frames), fps, 0) + table + body)
    return os.path.getsize(dest_file)


def make_sprites(src, size):
    total = 0
    for path in sorted(glob.glob(os.path.join(src, "ShutterBuddy_Assets", "mov", "*.mov"))):
        name = os.path.splitext(os.path.basename(path))[0]
        n = make_sprite(path, os.path.join(SPRITES, name + ".spr"), size)
        total += n
        print(f"{name:14s} {n / 1e6:5.1f} MB")
    print(f"sprites: {total / 1e6:.1f} MB")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--src", default=os.path.join(HERE, "..", "..", "shutterbuddy-simulation"))
    parser.add_argument("--sprite-size", type=int, default=720,
                        help="side of the square the clips are scaled to, in pixels. Smaller is cheaper to draw.")
    parser.add_argument("--bg-size", type=int, default=720, help="side of the background, in pixels (the display)")
    parser.add_argument("--only", choices=["clock", "backgrounds", "sprites"])
    args = parser.parse_args()

    if args.only in (None, "clock"):
        make_clock()
        make_icon()
    if args.only in (None, "backgrounds"):
        make_backgrounds(args.src, args.bg_size)
    if args.only in (None, "sprites"):
        make_sprites(args.src, args.sprite_size)


if __name__ == "__main__":
    sys.exit(main())
