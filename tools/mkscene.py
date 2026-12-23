#!/usr/bin/env python3
"""The welcome screen's picture (src/ui/fonts/scene_pixels.h): a dungeon heart
beating between its four pillars in a torch-lit hall, ray-marched here, in
SCENE_N colours of its own.

    python3 tools/mkscene.py [preview.png] [fast]     (numpy, scipy, Pillow; some minutes)

Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
FAST = "fast" in sys.argv
SS = 1 if FAST else 2
W, H = 640 * SS, 480 * SS
COLOURS = 88
V = lambda *a: np.array(a, np.float32)

CAM, AT, FOV = V(0, 3.3, -10.4), V(0, 2.75, 0), 2.02
HEART = V(0, 2.15, 0)
PILLARS = [(-2.75, -1.35), (2.75, -1.35), (-2.45, 2.15), (2.45, 2.15)]
TORCH = [V(-5.0, 4.1, 5.35), V(5.0, 4.1, 5.35)]

rng = np.random.default_rng(7)
LAT = rng.random((64, 64, 64)).astype(np.float32)


def noise(p):
    i = np.floor(p).astype(int)
    f = p - i
    f = f * f * (3 - 2 * f)
    i &= 63
    j = (i + 1) & 63
    g = lambda a, b, c: LAT[a, b, c]
    x0, y0, z0, x1, y1, z1 = i[..., 0], i[..., 1], i[..., 2], j[..., 0], j[..., 1], j[..., 2]
    l = lambda a, b, t: a + (b - a) * t
    return l(l(l(g(x0, y0, z0), g(x1, y0, z0), f[..., 0]), l(g(x0, y1, z0), g(x1, y1, z0), f[..., 0]), f[..., 1]),
             l(l(g(x0, y0, z1), g(x1, y0, z1), f[..., 0]), l(g(x0, y1, z1), g(x1, y1, z1), f[..., 0]), f[..., 1]), f[..., 2])


def fbm(p, n=4):
    v, a = 0, 0.5
    for _ in range(n):
        v = v + a * noise(p)
        p, a = p * 2.03 + 7.1, a / 2
    return v


def box(p, b, r=0.0):
    q = np.abs(p) - (V(*b) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(axis=-1), 0) - r


def cyl(p, r, h, e=0.04):
    d = np.stack([np.hypot(p[..., 0], p[..., 2]) - r + e, np.abs(p[..., 1]) - h + e], -1)
    return np.linalg.norm(np.maximum(d, 0), axis=-1) + np.minimum(d.max(axis=-1), 0) - e


def capsule(p, a, b, r0, r1):
    pa, ba = p - a, b - a
    t = np.clip((pa @ ba) / (ba @ ba), 0, 1)
    return np.linalg.norm(pa - t[..., None] * ba, axis=-1) - (r0 + (r1 - r0) * t)


FLOOR, WALL, STEP, PILLAR, GOLD, ORB, HEARTM, IRON = range(8)


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def scene(p, mat=False):
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    parts = [(FLOOR, y)]
    # the hall: the far wall with an arch in it, the sides
    far = 5.7 - z
    ax, ay = np.abs(x), y - 3.0
    arch = np.where(ay > 0, np.hypot(x, ay), ax) - 2.3
    far = np.maximum(far, -np.maximum(arch, z - 8.5))
    rim = np.maximum(np.abs(arch - 0.24) - 0.24, np.abs(z - 5.7) - 0.16)
    parts += [(WALL, np.minimum(far, 7.6 - np.abs(x))), (STEP, rim)]
    parts += [(STEP, np.minimum(cyl(p - V(0, 0.16, 0), 3.0, 0.16), cyl(p - V(0, 0.42, 0), 1.95, 0.14)))]
    # the heart's cradle: a ring and six claws
    r = np.hypot(x, z)
    ring = np.hypot(r - 1.12, y - 0.98) - 0.17
    a = np.arctan2(z, x)
    k = np.round(a / (np.pi / 3)) * (np.pi / 3)
    q = np.stack([np.cos(k) * x + np.sin(k) * z, y, -np.sin(k) * x + np.cos(k) * z], -1)
    claw = smin(capsule(q, V(1.45, 0.5, 0), V(1.42, 1.5, 0), 0.17, 0.13), capsule(q, V(1.42, 1.5, 0), V(1.06, 2.28, 0), 0.13, 0.03), 0.08)
    parts += [(GOLD, smin(ring, claw, 0.1)), (GOLD, cyl(p - V(0, 0.72, 0), 1.0, 0.2, 0.08))]
    parts += [(HEARTM, np.linalg.norm(p - HEART, axis=-1) - 1.05)]
    for cx, cz in PILLARS:
        c = p - V(cx, 0, cz)
        w = 0.46 - 0.035 * np.clip(y, 0, 3.4)
        s = np.maximum(np.maximum(np.abs(c[..., 0]), np.abs(c[..., 2])) - w, y - 3.35) * 0.95
        parts += [(PILLAR, s), (PILLAR, box(c - V(0, 0.2, 0), (0.62, 0.22, 0.62), 0.05)), (PILLAR, box(c - V(0, 3.35, 0), (0.50, 0.12, 0.50), 0.04))]
        cl = 9.0
        for sx, sz in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
            cl = np.minimum(cl, capsule(c, V(0.40 * sx, 3.4, 0.40 * sz), V(0.42 * sx, 3.85, 0.42 * sz), 0.10, 0.075))
            cl = np.minimum(cl, capsule(c, V(0.42 * sx, 3.85, 0.42 * sz), V(0.2 * sx, 4.2, 0.2 * sz), 0.075, 0.02))
        parts += [(GOLD, cl), (ORB, np.linalg.norm(c - V(0, 3.86, 0), axis=-1) - 0.40)]
    for t in TORCH:
        c = p - t
        parts += [(IRON, np.minimum(capsule(c, V(0, -1.0, 0.25), V(0, -0.15, -0.1), 0.05, 0.07), cyl(c - V(0, -0.12, -0.1), 0.2, 0.1)))]
    d = np.stack([v for _, v in parts], -1)
    if not mat:
        return d.min(-1)
    return d.min(-1), np.array([m for m, _ in parts])[d.argmin(-1)]


def march(o, d, far=26, steps=110, near=0.02):
    t = np.full(d.shape[0], near, np.float32)
    live = np.arange(len(t))
    for _ in range(steps):
        s = scene(o[live] + d[live] * t[live, None])
        t[live] += s * 0.92
        live = live[(s > 0.0012 * (1 + t[live] * 0.2)) & (t[live] < far)]
        if not len(live):
            break
    return t


def shadow(p, l, k=9):
    """how much of the light at l reaches p"""
    d = l - p
    dist = np.linalg.norm(d, axis=-1)
    d = d / dist[:, None]
    t, r = np.full(len(p), 0.06, np.float32), np.ones(len(p), np.float32)
    end = dist - 1.12 if np.allclose(l, HEART) else dist - 0.25
    live = np.arange(len(p))
    for _ in range(42):
        s = scene(p[live] + d[live] * t[live, None])
        r[live] = np.minimum(r[live], np.clip(k * s / t[live], 0, 1))
        t[live] += np.clip(s, 0.04, 0.6)
        live = live[(r[live] > 0.01) & (t[live] < end[live])]
        if not len(live):
            break
    return r


def blocks(u, v, bw, bh, stagger=0.5):
    """courses of stone: 0 in the joints, each stone's own number, and its edges' slope"""
    row = np.floor(v / bh)
    u2 = u / bw + stagger * (row % 2) + 0.17 * np.sin(row * 7.7)
    col = np.floor(u2)
    fu, fv = (u2 - col) * bw, v - row * bh
    e = np.minimum(np.minimum(fu, bw - fu), np.minimum(fv, bh - fv))
    n = np.abs(np.sin(row * 127.1 + col * 311.7) * 43758.5) % 1
    return np.clip(e / 0.05, 0, 1), n


def main():
    f = (AT - CAM) / np.linalg.norm(AT - CAM)
    r = np.cross(V(0, 1, 0), f)
    r /= np.linalg.norm(r)
    u = np.cross(f, r)
    px, py = np.meshgrid((np.arange(W) + 0.5 - W / 2) / (H / 2), -(np.arange(H) + 0.5 - H / 2) / (H / 2))
    d = (f + (px[..., None] * r + py[..., None] * u) / FOV).reshape(-1, 3).astype(np.float32)
    d /= np.linalg.norm(d, axis=-1, keepdims=True)
    o = np.broadcast_to(CAM, d.shape)
    parts = []
    for k in range(0, len(d), 120000):
        parts.append(march(o[k:k + 120000], d[k:k + 120000]))
    t = np.concatenate(parts)
    out = np.zeros((len(d), 3), np.float32)
    glow = np.zeros((len(d), 3), np.float32)
    for k in range(0, len(d), 120000):
        s = slice(k, min(k + 120000, len(d)))
        p = CAM + d[s] * t[s, None]
        hit = t[s] < 25
        _, m = scene(p, True)
        # the surface's colour and its roughness
        X, Y, Z = p[:, 0], p[:, 1], p[:, 2]
        onside = np.abs(X) > 7.5
        jw, nw = blocks(np.where(onside, Z, X), Y, 1.05, 0.52)
        jf, nf = blocks(X, Z, 1.15, 1.15, 0.5)
        jp, np_ = blocks(X + Z, Y, 0.9, 0.42)
        ang = np.arctan2(Z, X) * 2.4
        js, ns = blocks(ang, Y * 0 + np.hypot(X, Z), 0.8, 1.0)
        rough = fbm(p * 2.6)
        grain = fbm(p * 9.0, 3)
        stone = V(0.44, 0.36, 0.28)
        alb = np.zeros_like(p)
        joint, own = np.ones(len(p)), np.zeros(len(p))
        for mm, j, n in ((FLOOR, jf, nf), (WALL, jw, nw), (STEP, js, ns), (PILLAR, jp, np_)):
            joint, own = np.where(m == mm, j, joint), np.where(m == mm, n, own)
        tone = (0.35 + 0.65 * joint) * (0.62 + 0.45 * own) * (0.45 + 0.85 * rough) * (0.75 + 0.5 * grain)
        alb[:] = stone * tone[:, None]
        alb[m == PILLAR] *= V(1.15, 1.0, 0.85)
        alb[m == GOLD] = V(0.95, 0.62, 0.20) * (0.55 + 0.6 * grain[m == GOLD, None])
        alb[m == ORB] = V(0.42, 0.05, 0.03)
        alb[m == IRON] = V(0.12, 0.11, 0.11)
        # the normal, the joints and the roughness in it
        e = 0.004

        def field(q):
            v = scene(q)
            jj = np.where(m == WALL, blocks(np.where(onside, q[:, 2], q[:, 0]), q[:, 1], 1.05, 0.52)[0],
                          np.where(m == FLOOR, blocks(q[:, 0], q[:, 2], 1.15, 1.15)[0],
                                   np.where(m == PILLAR, blocks(q[:, 0] + q[:, 2], q[:, 1], 0.9, 0.42)[0], 1)))
            b = np.isin(m, (FLOOR, WALL, STEP, PILLAR))
            return v - np.where(b, 0.030 * jj + 0.050 * fbm(q * 3.1, 3), 0)
        n = np.stack([field(p + V(e, 0, 0)) - field(p - V(e, 0, 0)), field(p + V(0, e, 0)) - field(p - V(0, e, 0)),
                      field(p + V(0, 0, e)) - field(p - V(0, 0, e))], -1)
        n /= np.linalg.norm(n, axis=-1, keepdims=True) + 1e-9
        occ = np.clip(0.35 + scene(p + n * 0.35) / 0.35 * 0.65, 0, 1)
        c = alb * V(0.050, 0.036, 0.040) * occ[:, None]
        shiny = np.isin(m, (GOLD, ORB, IRON))
        lights = [(HEART, V(1.0, 0.13, 0.04) * 26.0), (TORCH[0] + V(0, 0.35, -0.5), V(1.0, 0.50, 0.17) * 7.5),
                  (TORCH[1] + V(0, 0.35, -0.5), V(1.0, 0.50, 0.17) * 7.5), (V(-3.5, 7.5, -8.0), V(1.0, 0.70, 0.48) * 6.5)]
        for i, (lp, lc) in enumerate(lights):
            L = lp - p
            dd = np.linalg.norm(L, axis=-1)
            L /= dd[:, None]
            nl = np.clip((n * L).sum(-1), 0, 1)
            sh = shadow(p + n * 0.02, lp)
            att = 1 / (1 + 0.35 * dd * dd)
            h = L - d[s]
            h /= np.linalg.norm(h, axis=-1, keepdims=True)
            sp = np.clip((n * h).sum(-1), 0, 1) ** np.where(shiny, 42, 14) * np.where(shiny, 1.6, 0.10)
            c += lc * ((alb * nl[:, None] + np.where(shiny[:, None], alb + 0.25, 0.5) * sp[:, None]) * (sh * att)[:, None])
        # the heart: burning swirls, hottest at its middle
        hm = m == HEARTM
        if hm.any():
            q = (p[hm] - HEART) / 1.05
            face = -(q * d[s][hm]).sum(-1)
            a, rr = np.arctan2(q[:, 1], q[:, 0]), np.hypot(q[:, 0], q[:, 1])
            sw = fbm(np.stack([np.cos(a + rr * 2.1) * 2.6 + 9, np.sin(a + rr * 2.1) * 2.6 + 9, rr * 3.5], -1), 4)
            hot = np.clip(face, 0, 1) ** 2.2 * 0.52 + (sw - 0.47) * 0.85
            c[hm] = np.stack([np.interp(hot, [-.2, .15, .5, .9], x) for x in ((.10, .55, 1.0, 1.0), (.0, .015, .10, .62), (.0, .01, .03, .30))], -1)
            hl = np.clip((q @ (V(-0.45, 0.62, -0.62) / 0.98)), 0, 1) ** 60
            c[hm] += hl[:, None] * V(0.9, 0.7, 0.6)
        c *= np.exp(-0.0022 * np.clip(t[s] - 8, 0, 99) ** 2)[:, None]
        out[s] = np.where(hit[:, None], c, 0)
        # light in the air about the heart and the flames
        for lp, lc, w in ((HEART, V(1.0, 0.10, 0.03), 0.75), (TORCH[0] + V(0, 0.4, 0), V(1.0, 0.45, 0.12), 0.20), (TORCH[1] + V(0, 0.4, 0), V(1.0, 0.45, 0.12), 0.20)):
            tc = np.clip((lp - CAM) @ d[s].T, 0, t[s])
            q = np.linalg.norm(CAM + d[s] * tc[:, None] - lp, axis=-1)
            glow[s] += lc * (w * 0.16 / (0.12 + q ** 1.8))[:, None]
    img = (out + glow).reshape(H, W, 3)
    # the flames, on the picture
    for tp in TORCH:
        v = tp + V(0, 0.0, -0.1) - CAM
        sx, sy = (v @ r) / (v @ f) * FOV * H / 2 + W / 2, H / 2 - (v @ u) / (v @ f) * FOV * H / 2
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        s = 1.0 * SS
        h = (sy - yy) / (60 * s)
        wob = (noise(np.stack([xx * 0 + sx, yy / (11 * s), yy * 0 + 3], -1)) - 0.5) * 13 * s * np.clip(h, 0, 1)
        half = 14 * s * np.where(h < 0.22, 0.5 + 0.5 * np.clip(h + 0.05, 0, 1) / 0.27, np.clip((1 - h) / 0.78, 0, 1) ** 0.8)
        q = np.abs(xx - sx - wob) / np.maximum(half, 0.01)
        heat = np.clip(1 - q, 0, 1) * np.clip((h + 0.08) * 12, 0, 1) * (h < 1) * (1.35 - 0.65 * h)
        fl = np.stack([np.interp(heat, [0, .12, .45, 1], c) for c in ((0, .8, 1.0, 1.0), (0, .13, .52, .95), (0, .01, .06, .62))], -1)
        a = np.clip(heat * 5, 0, 1)[..., None]
        img = img * (1 - a) + fl * a
    img = 1 - np.exp(-img * 1.55)
    if SS > 1:
        img = img.reshape(480, SS, 640, SS, 3).mean(axis=(1, 3))
    img = np.clip(img, 0, 1) ** (1 / 2.0)
    # darker where the logo and the text are
    y = np.arange(480)[:, None, None]
    img *= np.interp(y, [0, 60, 160, 390, 430, 479], [0.35, 0.5, 1, 1, 0.5, 0.35])
    im = Image.fromarray((img * 255 + 0.5).clip(0, 255).astype(np.uint8))
    pal = im.quantize(COLOURS, method=Image.Quantize.MEDIANCUT, kmeans=12)
    q = im.quantize(COLOURS, palette=pal, dither=Image.Dither.FLOYDSTEINBERG)
    if len(sys.argv) > 1 and sys.argv[1].endswith(".png"):
        q.convert("RGB").save(sys.argv[1])
    colours = q.getpalette()[:COLOURS * 3]
    colours += [0] * (COLOURS * 3 - len(colours))
    px = np.asarray(q).ravel()
    lines = ["/* Made by tools/mkscene.py: 640x480, its colours first */", "/* SPDX-License-Identifier: GPL-2.0-or-later */", "#pragma once",
             "#include <stdint.h>", "", f"#define SCENE_N {COLOURS}", "static const uint32_t scene_rgb[SCENE_N] = {"]
    lines += ["    " + ", ".join("0x%02X%02X%02X" % tuple(colours[3 * i:3 * i + 3]) for i in range(j, min(j + 10, COLOURS))) + "," for j in range(0, COLOURS, 10)]
    lines += ["};", "static const uint8_t scene_px[640 * 480] = {"]
    lines += [",".join(map(str, px[i:i + 64])) + "," for i in range(0, len(px), 64)]
    lines += ["};", ""]
    open(os.path.join(HERE, "../src/ui/fonts/scene_pixels.h"), "w").write("\n".join(lines))


main()
