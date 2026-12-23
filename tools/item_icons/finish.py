# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
"""From render.exe's light to an icon as Dark Souls III's own are: a film curve, crisp detail, and the game's flat
shadow (the object's outline laid down to the right, black at about two fifths).

usage: finish.py IN.raw OUT.png [--exposure 1.35] [--shadow X,Y,LEAN,FLAT] [--sat 0.9] [--sharpen 0.8] [--clarity 0] [--edge 0] [--grit 0] [--reach 2]
"""
import argparse
import struct

import numpy as np
from PIL import Image
from scipy.ndimage import affine_transform, gaussian_filter


def curve(x):  # a filmic curve (the ACES fit of Narkowicz)
    return np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0, 1)


def quiet(rgb, cover, n, base, reach=2):
    """Takes the grain out of the light: each place becomes the mean of its neighbours that face the same way, have the
    same colour and are about as bright. What the object looks like (its colour, its bumps) guides it and stays."""
    k = np.maximum(cover, 1e-3)[..., None]
    c = np.where(cover[..., None] > 0.02, rgb / k, 0)
    lum = np.log(c.mean(-1) + 0.02)
    lum = gaussian_filter(lum, 0.8)
    s, wsum = np.zeros_like(c), np.zeros(cover.shape)
    for dy in range(-reach, reach + 1):
        for dx in range(-reach, reach + 1):
            def m(v):
                return np.roll(v, (dy, dx), (0, 1))
            w = np.exp(-(dx * dx + dy * dy) / 3.0 - ((n - m(n)) ** 2).sum(-1) / 0.05 - ((base - m(base)) ** 2).sum(-1) / 0.006
                       - (lum - m(lum)) ** 2 / 0.18) * (m(cover) > 0.5)
            q = np.minimum(m(c), 6.0)
            s += q * w[..., None]
            wsum += w
    out = np.where((cover > 0.5)[..., None], s / np.maximum(wsum, 1e-6)[..., None], c)
    return np.where(cover[..., None] > 0.02, out * k, rgb)


def finish(raw, exposure=1.35, sat=0.9, shadow=(0, 0.95, 0.50, 0.20), sharpen=0.8, contrast=1.12, clarity=0.0, edge=0.0, grit=0.0, reach=2):
    w, h = struct.unpack_from('<ii', raw, 0)
    a = np.frombuffer(raw, np.float32, w * h * 13, 8).reshape(h, w, 13)
    rgb, cover = a[..., :3].astype(float), a[..., 3].astype(float)
    rgb = quiet(rgb, cover, a[..., 4:7].astype(float), a[..., 7:10].astype(float), reach)
    k = np.maximum(cover, 1e-3)[..., None]
    solid = np.where(cover[..., None] > 0.02, rgb / k, 0)
    # what glows beside the object is laid on as its own cover
    out = a[..., 10:13].astype(float) / np.maximum(1 - cover, 0.05)[..., None]
    y = curve(solid * exposure) ** (1 / 2.2)
    lum = y.mean(-1, keepdims=True)
    y = lum + (y - lum) * sat
    y = np.clip((y - 0.5) * contrast + 0.5 - 0.02, 0, 1)
    wide = np.stack([gaussian_filter(y[..., i] * cover, 1.1 * w / 512) / np.maximum(gaussian_filter(cover, 1.1 * w / 512), 0.05) for i in range(3)], -1)
    y = np.clip(y + sharpen * (y - wide), 0, 1)
    if clarity:  # as painted over: what stands out of its surroundings is lifted, in two sizes
        for r in (3.0, 9.0):
            soft = np.stack([gaussian_filter(y[..., i] * cover, r * w / 512) / np.maximum(gaussian_filter(cover, r * w / 512), 0.05) for i in range(3)], -1)
            y = np.clip(y + clarity * (y - soft) * (0.35 + 1.3 * soft.mean(-1, keepdims=True)), 0, 1)
    if grit:  # a photograph's grain, strongest in the half tones
        rng = np.random.default_rng(5)
        z = sum(gaussian_filter(rng.standard_normal((h, w)), r * w / 512) * r * w / 512 * 3.54 * k for r, k in ((0.55, 0.6), (1.1, 0.5), (2.2, 0.3)))[..., None]
        l = y.mean(-1, keepdims=True)
        y = np.clip(y * (1 + grit * z * (1 - l)), 0, 1)
    if edge:  # and the outline goes dark
        inside = np.clip((gaussian_filter(cover, 1.5 * w / 512) - 0.5) * 2, 0, 1)
        y = y * (1 - edge * (1 - inside) ** 1.5)[..., None]
    glow = curve(out * exposure) ** (1 / 2.2)
    ga = glow.max(-1)
    alpha = cover + (1 - cover) * ga
    col = (y * cover[..., None] + glow * (1 - cover)[..., None]) / np.maximum(alpha, 1e-3)[..., None]
    # the shadow
    ys, xs = np.where(cover > 0.5)
    base, lean, flat = ys.max() - (1 - shadow[1]) * (ys.max() - ys.min()), shadow[2], shadow[3]
    # picture (y, x) <- shadow place: the object's row grows by 1 / flat for each row up from the base, and leans right
    m = np.array([[1 / flat, 0], [lean / flat, 1.0]])
    off = np.array([base - base / flat, -lean / flat * base - shadow[0] * w])
    sh = affine_transform(cover, m, offset=off, order=1, mode='constant')
    sh = gaussian_filter(sh, 1.6 * w / 512) * 0.42
    sh *= np.clip((w - 6 - np.arange(w)) / (0.14 * w), 0, 1)[None] ** 0.8  # gone before the picture ends
    a2 = alpha + sh * (1 - alpha)
    col = np.where(a2[..., None] > 1e-3, col * alpha[..., None] / np.maximum(a2, 1e-3)[..., None], 0)
    return Image.fromarray(np.dstack([np.round(np.clip(col, 0, 1) * 255), np.round(np.clip(a2, 0, 1) * 255)]).astype(np.uint8), 'RGBA')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src'); ap.add_argument('dst')
    ap.add_argument('--exposure', type=float, default=1.35)
    ap.add_argument('--sat', type=float, default=0.9)
    ap.add_argument('--shadow', default='0,0.95,0.50,0.20')
    ap.add_argument('--sharpen', type=float, default=0.8)
    ap.add_argument('--clarity', type=float, default=0.0)
    ap.add_argument('--edge', type=float, default=0.0)
    ap.add_argument('--grit', type=float, default=0.0)
    ap.add_argument('--reach', type=int, default=2)
    a = ap.parse_args()
    finish(open(a.src, 'rb').read(), a.exposure, a.sat, tuple(float(v) for v in a.shadow.split(',')), a.sharpen, 1.12, a.clarity, a.edge, a.grit, a.reach).save(a.dst)


if __name__ == '__main__':
    main()
