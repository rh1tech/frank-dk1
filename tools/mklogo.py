#!/usr/bin/env python3
"""The logo (src/ui/fonts/logo_pixels.h): "Dungeon Keeper" as the game writes
its menus, antique roman letters in fire, here cut in relief, its D and K
large; "Frank" the same in bronze. IM Fell English SC (SIL OFL 1.1).

A pixel is 0 clear, 1 black, or 2 + 8 * ramp + tone (ramp 0 the fire, 1 the
bronze; tone 0..7 dark to light). src/ui/dklogo.c colours them.

    python3 tools/mklogo.py [preview.png]        (numpy, scipy, Pillow)

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

SS = 6
HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "../fonts/IMFeENsc28P.ttf")


def down(a, H, W):
    return a.reshape(H, SS, W, SS).mean(axis=(1, 3))


def words(parts, out, ramp, bold, track, gap, relief):
    """parts: (text, size) on one baseline; bold: strokes grown by so many pixels"""
    glyphs, x = [], 0.0
    for text, size in parts:
        f = ImageFont.truetype(FONT, round(size * SS))
        for i, ch in enumerate(text):
            if ch == " ":
                x += gap * SS
                continue
            nxt = text[i + 1] if i + 1 < len(text) else ""
            glyphs.append((ch, f, x))
            x += f.getlength(ch + nxt) - (f.getlength(nxt) if nxt else 0) + track * SS
    boxes = [(gx + f.getbbox(ch, anchor="ls")[0], f.getbbox(ch, anchor="ls")[1], gx + f.getbbox(ch, anchor="ls")[2],
              f.getbbox(ch, anchor="ls")[3]) for ch, f, gx in glyphs]
    x0, y0 = min(b[0] for b in boxes), min(b[1] for b in boxes)
    x1, y1 = max(b[2] for b in boxes), max(b[3] for b in boxes)
    m = out + 2 + int(np.ceil(bold))
    W, H = int((x1 - x0) // SS) + 2 * m, int((y1 - y0) // SS) + 2 * m
    im = Image.new("L", (W * SS, H * SS))
    d = ImageDraw.Draw(im)
    for ch, f, gx in glyphs:
        d.text((m * SS + gx - x0, m * SS - y0), ch, font=f, fill=255, anchor="ls")
    t = np.array(im) > 127
    if bold:
        t = ndimage.distance_transform_edt(~t) <= bold * SS
    cov = down(t.astype(float), H, W)
    # the relief: lit from the top left, a ridge along the strokes' middle
    dist = np.minimum(ndimage.distance_transform_edt(t), relief * SS)
    h = ndimage.gaussian_filter(dist, 0.5 * SS)
    gy, gx = np.gradient(h)
    lit = np.clip((gx * 0.5 + gy * 0.85), -1, 1)
    rows = np.where(cov.max(axis=1) > 0.45)[0]
    v = np.clip((np.arange(H * SS) / SS - rows[0]) / max(1, rows[-1] - rows[0]), 0, 1)[:, None]
    # fire: bright at the foot, deep red at the head
    rng = np.random.default_rng(3)
    worn = ndimage.gaussian_filter(rng.normal(size=t.shape), 1.4 * SS)
    worn = worn / np.abs(worn).max()
    base = (0.40 + 0.36 * v if ramp == 0 else 0.66 - 0.26 * v) + 0.10 * worn
    val = down(np.where(t, np.clip(base + 0.42 * lit, 0, 1), 0), H, W) / np.maximum(cov, 1e-6)
    a = np.where(ndimage.distance_transform_edt(cov < 0.42) <= out + 0.3, 1, 0)
    return np.where(cov >= 0.42, 2 + 8 * ramp + np.clip(np.round(val * 7), 0, 7).astype(int), a)


def main():
    out = ["/* Made by tools/mklogo.py: 0 clear, 1 black, 2 + 8 * ramp + tone */",
           "/* SPDX-License-Identifier: GPL-2.0-or-later */", "#pragma once", "#include <stdint.h>", ""]
    dk = lambda big, small, **k: words([("D", big), ("ungeon ", small), ("K", big), ("eeper", small)], **k)
    pics = [("keeper_big", dk(92, 72, out=3, ramp=0, bold=1.2, track=2.2, gap=15, relief=4.5)),
            ("frank_big", words([("F", 44), ("rank", 38)], out=2, ramp=1, bold=0.7, track=4, gap=0, relief=3)),
            ("keeper_small", dk(35, 28, out=1, ramp=0, bold=0.45, track=1.2, gap=6, relief=2)),
            ("frank_small", words([("F", 35), ("rank", 28)], out=1, ramp=1, bold=0.45, track=1.2, gap=0, relief=2))]
    for name, a in pics:
        ys, xs = np.nonzero(a)
        a = a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
        h, w = a.shape
        data = a.ravel()
        out += [f"#define {name.upper()}_W {w}", f"#define {name.upper()}_H {h}", f"static const uint8_t {name}_px[{len(data)}] = {{"]
        out += ["    " + ", ".join(str(v) for v in data[i:i + 28]) + "," for i in range(0, len(data), 28)]
        out += ["};", ""]
        print(name, w, h)
    open(os.path.join(HERE, "../src/ui/fonts/logo_pixels.h"), "w").write("\n".join(out))
    if len(sys.argv) > 1:
        ramp = lambda s: [tuple(int(np.interp(i, range(len(s)), [c >> k & 255 for c in s])) for k in (16, 8, 0))
                          for i in np.linspace(0, len(s) - 1, 8)]
        pal = [(24, 16, 10), (0, 0, 0)] + ramp([0x480400, 0xA41400, 0xE83810, 0xFF7830, 0xFFD890]) + \
            ramp([0x2C1C0C, 0x5C4420, 0x8C7440, 0xC4A868, 0xFFECC0])
        im = Image.new("RGB", (640, 260), pal[0])
        y = 6
        for name, a in pics:
            t = Image.new("RGB", (a.shape[1], a.shape[0]))
            t.putdata([pal[v] for v in a.ravel()])
            im.paste(t, (8, y))
            y += a.shape[0] + 6
        im.resize((1280, 520), 0).save(sys.argv[1])


main()
