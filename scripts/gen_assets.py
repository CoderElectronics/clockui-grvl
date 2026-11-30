#!/usr/bin/env python3
"""Generates the images of the alarm clock UI into romfs/images.

The generated PNGs are committed, so this only has to be run when the artwork
changes. It needs Pillow (pip install pillow). All shapes are drawn at a higher
resolution and scaled down to get anti-aliased edges.
"""

import math
import os
import random

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROMFS = os.path.join(HERE, "..", "romfs")
OUT = os.path.join(ROMFS, "images")
INTER_MEDIUM = os.path.join(ROMFS, "fonts", "inter-medium.ttf")
GEIST_MONO_MEDIUM = os.path.join(ROMFS, "fonts", "geistmono-medium.ttf")

SS = 8  # supersampling factor for icons

ACCENT = (255, 143, 63)
GRAY = (142, 142, 147)
WHITE = (255, 255, 255)
DARK = (10, 10, 12)


def save(img, name):
    os.makedirs(OUT, exist_ok=True)
    img.save(os.path.join(OUT, name), optimize=True)


# --------------------------------------------------------------------------
# Icons: drawn as an alpha mask in a 0..1 coordinate system, then coloured
# --------------------------------------------------------------------------

class Mask:
    def __init__(self, size):
        self.size = size
        self.s = size * SS
        self.img = Image.new("L", (self.s, self.s), 0)
        self.d = ImageDraw.Draw(self.img)

    def p(self, x, y):
        return (x * self.s, y * self.s)

    def poly(self, points, fill=255):
        self.d.polygon([self.p(*pt) for pt in points], fill=fill)

    def circle(self, cx, cy, r, fill=255):
        self.d.ellipse([*self.p(cx - r, cy - r), *self.p(cx + r, cy + r)], fill=fill)

    def ring(self, cx, cy, r, w, fill=255):
        self.circle(cx, cy, r + w / 2, fill)
        self.circle(cx, cy, r - w / 2, 0 if fill else 255)

    def rect(self, x0, y0, x1, y1, radius=0.0, fill=255):
        self.d.rounded_rectangle([*self.p(x0, y0), *self.p(x1, y1)], radius * self.s, fill=fill)

    def line(self, x0, y0, x1, y1, w):
        self.d.line([self.p(x0, y0), self.p(x1, y1)], fill=255, width=max(1, round(w * self.s)))
        self.circle(x0, y0, w / 2)
        self.circle(x1, y1, w / 2)

    def arc(self, cx, cy, r, a0, a1, w):
        # Pillow angles run clockwise from 3 o'clock
        self.d.arc([*self.p(cx - r, cy - r), *self.p(cx + r, cy + r)], a0, a1,
                   fill=255, width=max(1, round(w * self.s)))
        for a in (a0, a1):
            self.circle(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)), w / 2)

    def render(self, color):
        alpha = self.img.resize((self.size, self.size), Image.LANCZOS)
        out = Image.new("RGBA", (self.size, self.size), color + (0,))
        out.putalpha(alpha)
        return out


def icon_digital(m):

    m.rect(0.07, 0.22, 0.93, 0.78, 0.15)
    m.rect(0.07 + 0.075, 0.22 + 0.075, 0.93 - 0.075, 0.78 - 0.075, 0.09, fill=0)
    m.circle(0.5, 0.43, 0.045)
    m.circle(0.5, 0.57, 0.045)
    m.line(0.30, 0.38, 0.30, 0.62, 0.07)
    m.line(0.70, 0.38, 0.70, 0.62, 0.07)


def icon_analog(m):
    m.ring(0.5, 0.5, 0.40, 0.08)
    m.line(0.5, 0.5, 0.5, 0.27, 0.07)
    m.line(0.5, 0.5, 0.68, 0.60, 0.07)
    m.circle(0.5, 0.5, 0.06)


def icon_alarm(m):
    m.circle(0.5, 0.13, 0.05)
    m.d.pieslice([*m.p(0.22, 0.17), *m.p(0.78, 0.73)], 180, 360, fill=255)
    m.poly([(0.22, 0.45), (0.78, 0.45), (0.86, 0.74), (0.14, 0.74)])
    m.rect(0.10, 0.70, 0.90, 0.79, 0.045)
    m.d.pieslice([*m.p(0.40, 0.73), *m.p(0.60, 0.93)], 0, 180, fill=255)


def icon_music(m):
    m.circle(0.30, 0.74, 0.14)
    m.circle(0.70, 0.66, 0.14)
    m.rect(0.38, 0.20, 0.44, 0.74)
    m.rect(0.78, 0.12, 0.84, 0.66)
    m.poly([(0.38, 0.20), (0.84, 0.10), (0.84, 0.28), (0.38, 0.38)])


def icon_settings(m):
    m.circle(0.5, 0.5, 0.30)
    for k in range(8):
        a = math.radians(k * 45)
        ca, sa = math.cos(a), math.sin(a)
        r0, r1, hw = 0.24, 0.45, 0.075
        pts = [(r0 * ca - hw * sa, r0 * sa + hw * ca), (r1 * ca - hw * sa, r1 * sa + hw * ca),
               (r1 * ca + hw * sa, r1 * sa - hw * ca), (r0 * ca + hw * sa, r0 * sa - hw * ca)]
        m.poly([(0.5 + x, 0.5 + y) for x, y in pts])
    m.circle(0.5, 0.5, 0.13, fill=0)


def icon_wifi(m):
    for r in (0.66, 0.44, 0.22):
        m.arc(0.5, 0.84, r, 225, 315, 0.095)
    m.circle(0.5, 0.84, 0.075)


def icon_lock(m):
    m.d.arc([*m.p(0.28, 0.08), *m.p(0.72, 0.62)], 180, 360, fill=255, width=round(0.11 * m.s))
    m.line(0.335, 0.35, 0.335, 0.46, 0.11)
    m.line(0.665, 0.35, 0.665, 0.46, 0.11)
    m.rect(0.16, 0.42, 0.84, 0.92, 0.12)
    m.circle(0.5, 0.64, 0.07, fill=0)
    m.rect(0.47, 0.64, 0.53, 0.78, 0.03, fill=0)


def icon_sun(m):
    m.circle(0.5, 0.5, 0.19)
    for k in range(8):
        a = math.radians(k * 45)
        m.line(0.5 + 0.31 * math.cos(a), 0.5 + 0.31 * math.sin(a),
               0.5 + 0.44 * math.cos(a), 0.5 + 0.44 * math.sin(a), 0.075)


def icon_volume(m):
    m.poly([(0.10, 0.38), (0.28, 0.38), (0.48, 0.18), (0.48, 0.82), (0.28, 0.62), (0.10, 0.62)])
    m.arc(0.48, 0.5, 0.20, -50, 50, 0.075)
    m.arc(0.48, 0.5, 0.36, -50, 50, 0.075)


def icon_refresh(m):
    cx, cy, r = 0.5, 0.5, 0.31
    m.arc(cx, cy, r, 40, 335, 0.09)
    a = math.radians(335)
    px, py = cx + r * math.cos(a), cy + r * math.sin(a)
    tx, ty = -math.sin(a), math.cos(a)  # clockwise tangent
    nx, ny = math.cos(a), math.sin(a)
    m.poly([(px + tx * 0.20, py + ty * 0.20), (px + nx * 0.15, py + ny * 0.15), (px - nx * 0.15, py - ny * 0.15)])


def icon_prev(m):
    m.poly([(0.80, 0.18), (0.80, 0.82), (0.32, 0.50)])
    m.rect(0.16, 0.18, 0.25, 0.82, 0.03)


def icon_next(m):
    m.poly([(0.20, 0.18), (0.20, 0.82), (0.68, 0.50)])
    m.rect(0.75, 0.18, 0.84, 0.82, 0.03)


def icon_play(m):
    m.poly([(0.30, 0.16), (0.30, 0.84), (0.84, 0.50)])


def icon_pause(m):
    m.rect(0.24, 0.17, 0.43, 0.83, 0.05)
    m.rect(0.57, 0.17, 0.76, 0.83, 0.05)


def icon_chev_up(m):
    m.line(0.16, 0.68, 0.5, 0.34, 0.11)
    m.line(0.5, 0.34, 0.84, 0.68, 0.11)


def icon_chev_down(m):
    m.line(0.16, 0.34, 0.5, 0.68, 0.11)
    m.line(0.5, 0.68, 0.84, 0.34, 0.11)


def make_chevrons():
    for name, fn in ("up", icon_chev_up), ("down", icon_chev_down):
        m = Mask(40)
        fn(m)
        save(m.render((200, 200, 205)), f"ic_chev_{name}.png")


def make_icons():
    tabs = [("digital", icon_digital), ("analog", icon_analog), ("alarm", icon_alarm),
            ("music", icon_music), ("settings", icon_settings)]
    for name, fn in tabs:
        for suffix, color in (("", GRAY), ("_on", WHITE)):
            m = Mask(40)
            fn(m)
            save(m.render(color), f"ic_{name}{suffix}.png")

    small = [("wifi", icon_wifi), ("sun", icon_sun), ("volume", icon_volume), ("refresh", icon_refresh),
             ("gear", icon_settings), ("clock", icon_analog)]
    for name, fn in small:
        m = Mask(40)
        fn(m)
        save(m.render(GRAY), f"ic_{name}.png")

    m = Mask(24)
    icon_alarm(m)
    save(m.render(ACCENT), "ic_bell.png")

    m = Mask(20)
    icon_lock(m)
    save(m.render(GRAY), "ic_lock.png")

    # Signal strength: the arcs that are not lit are dimmed
    for level in (1, 2, 3):
        lit, dim = Mask(24), Mask(24)
        for index, radius in enumerate((0.22, 0.44, 0.66)):
            (lit if index < level else dim).arc(0.5, 0.84, radius, 225, 315, 0.095)
        lit.circle(0.5, 0.84, 0.075)
        img = dim.render((62, 62, 66))
        img.alpha_composite(lit.render((220, 220, 225)))
        save(img, f"ic_wifi_l{level}.png")

    for name, fn, size, color in [("prev", icon_prev, 56, WHITE), ("next", icon_next, 56, WHITE),
                                  ("play", icon_play, 64, DARK), ("pause", icon_pause, 64, DARK)]:
        m = Mask(size)
        fn(m)
        save(m.render(color), f"ic_{name}.png")

    make_chevrons()

    # Slider knob
    m = Mask(40)
    m.circle(0.5, 0.5, 0.48)
    save(m.render(WHITE), "slider_knob.png")


# --------------------------------------------------------------------------
# Album art
# --------------------------------------------------------------------------

def gradient(size, c0, c1, angle=45):
    img = Image.new("RGB", (size, size))
    px = img.load()
    a = math.radians(angle)
    dx, dy = math.cos(a), math.sin(a)
    lo = min(0, dx * size) + min(0, dy * size)
    span = abs(dx * size) + abs(dy * size)
    for y in range(size):
        for x in range(size):
            t = ((x * dx + y * dy) - lo) / span
            px[x, y] = tuple(round(c0[i] + (c1[i] - c0[i]) * t) for i in range(3))
    return img


def overlay_layer(size, draw_fn, ss=4):
    layer = Image.new("RGBA", (size * ss, size * ss), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(layer), ss)
    return layer.resize((size, size), Image.LANCZOS)


def rounded(img, radius):
    size = img.size[0]
    ss = 4
    mask = Image.new("L", (size * ss, size * ss), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size * ss - 1, size * ss - 1], radius * ss, fill=255)
    mask = mask.resize((size, size), Image.LANCZOS)
    out = img.convert("RGBA")
    out.putalpha(mask)
    return out


def make_art():
    size = 240

    def morning(d, s):
        for r, a in ((112, 40), (92, 70), (72, 110)):
            d.ellipse([(120 - r) * s, (150 - r) * s, (120 + r) * s, (150 + r) * s], fill=(255, 235, 190, a))
        d.ellipse([(120 - 54) * s, (150 - 54) * s, (120 + 54) * s, (150 + 54) * s], fill=(255, 240, 200, 255))
        d.rectangle([0, 176 * s, 240 * s, 240 * s], fill=(120, 30, 70, 150))

    def focus(d, s):
        for i, r in enumerate(range(24, 120, 16)):
            d.ellipse([(120 - r) * s, (120 - r) * s, (120 + r) * s, (120 + r) * s],
                      outline=(255, 255, 255, 40 + i * 22), width=3 * s)
        d.ellipse([(120 - 10) * s, (120 - 10) * s, (120 + 10) * s, (120 + 10) * s], fill=(255, 255, 255, 230))

    def jazz(d, s):
        d.ellipse([(160 - 36) * s, (68 - 36) * s, (160 + 36) * s, (68 + 36) * s], fill=(255, 214, 120, 240))
        for k in range(5):
            pts = []
            for x in range(0, 241, 4):
                y = 140 + k * 20 + 14 * math.sin(x / 240 * math.tau * 1.5 + k * 0.7)
                pts.append((x * s, y * s))
            d.line(pts, fill=(255, 255, 255, 70 + k * 30), width=5 * s)

    def chill(d, s):
        for cx, cy, col in ((90, 100, (255, 255, 255, 60)), (150, 120, (255, 255, 255, 60)),
                            (118, 160, (20, 80, 90, 90))):
            d.ellipse([(cx - 70) * s, (cy - 70) * s, (cx + 70) * s, (cy + 70) * s], fill=col)

    arts = [("relax", (255, 170, 92), (235, 76, 110), morning), ("rain", (20, 40, 100), (10, 160, 170), focus),
            ("jazz", (110, 40, 170), (240, 70, 150), jazz), ("chimes", (20, 110, 100), (130, 215, 150), chill)]
    for name, c0, c1, fn in arts:
        base = gradient(size, c0, c1).convert("RGBA")
        base.alpha_composite(overlay_layer(size, fn))
        save(rounded(base, 28), f"art_{name}.png")


def icon_airplay(m):
    # The screen, open at the bottom where the triangle comes through
    m.rect(0.04, 0.05, 0.96, 0.75, 0.12)
    m.rect(0.04 + 0.075, 0.05 + 0.075, 0.96 - 0.075, 0.75 - 0.075, 0.07, fill=0)
    m.poly([(0.5, 0.44), (0.88, 0.92), (0.12, 0.92)], fill=0)
    m.poly([(0.5, 0.58), (0.79, 0.96), (0.21, 0.96)])


def make_airplay():
    """The screen of the AirPlay mode: a white AirPlay logo on the dark background of the other pages, with a
    soft glow in another shade. It is opaque, because grvl does not blend a translucent layer over the page."""
    w = h = 720
    img = Image.new("RGB", (w, h))
    px = img.load()
    rnd = random.Random(11)
    base = (10, 10, 12)
    glow = (24, 52, 88)
    gx, gy, gr = 360, 330, 470
    for y in range(h):
        for x in range(w):
            t = max(0.0, 1.0 - math.hypot(x - gx, y - gy) / gr)
            t = t * t * (3 - 2 * t)
            n = rnd.random() - 0.5  # dither against banding
            px[x, y] = tuple(max(0, min(255, round(base[i] + (glow[i] - base[i]) * t + n))) for i in range(3))
    out = img.convert("RGBA")

    logo = Mask(200)
    icon_airplay(logo)
    out.alpha_composite(logo.render(WHITE), (360 - 100, 330 - 100))
    save(out, "airplay_bg.png")


# --------------------------------------------------------------------------
# Analog dial and background
# --------------------------------------------------------------------------

FACE_W, FACE_H = 720, 720  # the whole screen, the tab bar floats above it
FACE_BG = (5, 5, 6)


def make_dial():
    """Ticks and numerals laid out along the border of the whole face area, no disc."""
    ss = 3
    w, h = FACE_W * ss, FACE_H * ss
    img = Image.new("RGBA", (w, h), FACE_BG + (255,))
    d = ImageDraw.Draw(img)
    cx, cy = w / 2, h / 2

    def project(angle_deg, half_w, half_h):
        """Point on the border of a half_w x half_h rectangle around the centre, in the given direction"""
        a = math.radians(angle_deg)
        dx, dy = math.sin(a), -math.cos(a)
        tx = half_w / abs(dx) if abs(dx) > 1e-9 else 1e9
        ty = half_h / abs(dy) if abs(dy) > 1e-9 else 1e9
        return dx * min(tx, ty), dy * min(tx, ty), min(tx, ty) == tx

    edge, num_inset = 12, 74
    corner_lean = math.tan(math.radians(20))  # how far the two ticks next to a corner lean in
    half_w, half_h = FACE_W / 2 - edge, FACE_H / 2 - edge

    def tick(px, py, nx, ny, length, half, color):
        """A tick starting at (px, py), pointing inwards in the direction (nx, ny)"""
        norm = math.hypot(nx, ny)
        nx, ny = nx / norm, ny / norm
        ox, oy = -ny * half, nx * half
        pts = [(px + ox, py + oy), (px - ox, py - oy), (px - ox + nx * length, py - oy + ny * length),
               (px + ox + nx * length, py + oy + ny * length)]
        d.polygon([(cx + x * ss, cy + y * ss) for x, y in pts], fill=color)

    for i in range(60):
        x, y, vertical_edge = project(i * 6, half_w, half_h)
        hour = i % 5 == 0
        length, half, color = (30, 3.5, (240, 240, 242)) if hour else (14, 1.3, (92, 92, 98))

        # The tick points inwards, straight across the edge it is on
        if vertical_edge:
            nx, ny = (-1 if x > 0 else 1), 0
        else:
            nx, ny = 0, (-1 if y > 0 else 1)
        if i % 15 in (7, 8):  # next to a corner, the minute ticks at 42 and 48 degrees: lean in towards the centre
            if vertical_edge:
                ny = -corner_lean if y > 0 else corner_lean
            else:
                nx = -corner_lean if x > 0 else corner_lean
        tick(x, y, nx, ny, length, half, color)

    font = ImageFont.truetype(INTER_MEDIUM, 46 * ss)
    for hour in range(1, 13):
        x, y, _ = project(hour * 30, FACE_W / 2 - num_inset, FACE_H / 2 - num_inset)
        d.text((cx + x * ss, cy + y * ss), str(hour), font=font, fill=(236, 236, 238, 255), anchor="mm")

    save(img.resize((FACE_W, FACE_H), Image.LANCZOS), "dial.png")


DIGIT_SIZE = 406


def make_digits():
    """The digits of the digital face as images.

    grvl keeps the offsets of a glyph in an int8_t, so text can not be this large. Every digit is
    drawn into a cell of the same size, so they can be swapped without moving anything.
    """
    ss = 2
    font = ImageFont.truetype(GEIST_MONO_MEDIUM, DIGIT_SIZE * ss)
    left, top, right, bottom = font.getbbox("8", anchor="ls")
    width = round(font.getlength("0") / ss)
    above, below = math.ceil(-top / ss) + 3, math.ceil(bottom / ss) + 3
    height = above + below

    for digit in range(10):
        mask = Image.new("L", (width * ss, height * ss), 0)
        ImageDraw.Draw(mask).text((width * ss / 2, above * ss), str(digit), font=font, fill=255, anchor="ms")
        img = Image.new("RGBA", (width, height), (242, 242, 243, 0))
        img.putalpha(mask.resize((width, height), Image.LANCZOS))
        save(img, f"digit_{digit}.png")
    print("digit cell", width, "x", height)


def make_colon():
    """The blinking colon of the digital face: two dots the size of the stems of the digits"""
    ss = 4
    w, h = 52, 208
    dot = DIGIT_SIZE * 0.115  # diameter
    spacing = DIGIT_SIZE * 0.36
    mask = Image.new("L", (w * ss, h * ss), 0)
    d = ImageDraw.Draw(mask)
    for cy in (h / 2 - spacing / 2, h / 2 + spacing / 2):
        d.ellipse([(w / 2 - dot / 2) * ss, (cy - dot / 2) * ss, (w / 2 + dot / 2) * ss, (cy + dot / 2) * ss], fill=255)
    img = Image.new("RGBA", (w, h), (242, 242, 243, 0))
    img.putalpha(mask.resize((w, h), Image.LANCZOS))
    save(img, "colon.png")


def make_background():
    w = h = 720
    img = Image.new("RGB", (w, h))
    px = img.load()
    rnd = random.Random(7)
    base = (10, 10, 12)
    glow = (38, 30, 66)
    gx, gy, gr = 360, 210, 470
    for y in range(h):
        for x in range(w):
            t = max(0.0, 1.0 - math.hypot(x - gx, y - gy) / gr)
            t = t * t * (3 - 2 * t)
            n = rnd.random() - 0.5  # dither against banding
            px[x, y] = tuple(max(0, min(255, round(base[i] + (glow[i] - base[i]) * t + n))) for i in range(3))
    save(img.convert("RGBA"), "bg_face.png")


if __name__ == "__main__":
    make_icons()
    make_art()
    make_airplay()
    make_dial()
    make_digits()
    make_colon()
    make_background()
    print("images written to", os.path.normpath(OUT))
