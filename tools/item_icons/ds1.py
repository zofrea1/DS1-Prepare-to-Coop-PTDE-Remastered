# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
"""The co-op items' icons for the two Dark Souls 1 editions, from render.exe's light (the same as Dark Souls III's).

Dark Souls 1 draws an item's icon from a cell of 80 x 90 in its menu atlas (Remastered: 160 x 180). Its own icons fill the
cell, are crisp and full of contrast at that size, and have a short, flat shadow to the lower right. So each picture is
framed to the cell here, gets that shadow, is scaled down once from the full render and sharpened at the size it is shown.

usage: ds1.py [ITEM...]   reads build/item_icons/ITEM.raw (render_all.sh), writes assets/icons/ds1/ITEM.png and ITEM-2x.png
Then tools/build_icons.py and tools/build_icons_dsr.py. Needs numpy, scipy and Pillow.
"""
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import affine_transform, gaussian_filter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
from finish import finish  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
RAW = os.path.join(ROOT, 'build', 'item_icons')
OUT = os.path.join(ROOT, 'assets', 'icons', 'ds1')
CELL = (80, 90)
# item -> how it is framed: (the most of the cell's width and height the object may take, its place across: 0 left, 1 right),
# how much brighter than Dark Souls III's picture (Dark Souls 1's icons are brighter, and dark metal is lost at 80 x 90),
# and the finish of its surface (finish.py): Dark Souls III's settings, but for the grain, which is noise at this size.
RELIC = {'clarity': 0.22, 'edge': 0.45, 'reach': 1, 'sat': 0.90}
ITEMS = {
    'hearth_bell': (0.92, 0.95, 0.40, 1.25, RELIC),
    'pilgrims_lantern': (0.86, 0.96, 0.40, 1.35, RELIC),
    'baleful_eye_orb': (0.74, 0.80, 0.42, 1.12, dict(RELIC, sat=0.95)),  # as large and as deep a red as the Red Eye Orb
    'vesper_crystal': (0.86, 0.93, 0.40, 1.15, RELIC),
    'ominous_tome': (0.88, 0.94, 0.30, 1.15, RELIC),
    'crimson_blossom': (0.96, 0.90, 0.50, 1.20, RELIC),
    'death_knell': (0.95, 0.94, 0.45, 1.45, {'sat': 1.0}),  # the picture of before
    'bloody_mary': (0.94, 0.95, 0.45, 1.20, RELIC),
    'vigil_soapstone': (0.92, 0.94, 0.40, 1.05, RELIC),
}
ABOVE = {'baleful_eye_orb': 0.08}  # how far above the cell's end it stands (the others 0.02)


def over(top, top_a, under_a):
    """A colour with its cover laid over black of a cover."""
    a = top_a + under_a * (1 - top_a)
    return top * (top_a / np.maximum(a, 1e-4))[..., None], a


def frame(item):
    """The object framed to the cell's shape, with its shadow, in the render's own resolution: premultiplied colour, cover."""
    wide, high, across, bright, surface = ITEMS[item]
    raw = open(os.path.join(RAW, item + '.raw'), 'rb').read()
    w, h = struct.unpack_from('<ii', raw, 0)
    cover = np.frombuffer(raw, np.float32, w * h * 13, 8).reshape(h, w, 13)[..., 3].astype(float)
    pic = np.asarray(finish(raw, exposure=1.35 * bright, shadow=(10, 0.95, 0.5, 0.2), **surface)).astype(float) / 255  # no shadow
    ys, xs = np.where(cover > 0.5)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    fh = max((y1 - y0) / high, (x1 - x0) / wide * CELL[1] / CELL[0])
    fw = fh * CELL[0] / CELL[1]
    fw, fh = int(round(fw)), int(round(fh))
    left = int(round(x0 - (fw - (x1 - x0)) * across))
    top = int(round(y1 + ABOVE.get(item, 0.02) * fh - fh)) if (y1 - y0) / fh < 0.95 else int(round((y0 + y1 - fh) / 2))

    def cut(v):
        out = np.zeros((fh, fw) + v.shape[2:])
        a, b = max(top, 0), min(top + fh, h)
        c, d = max(left, 0), min(left + fw, w)
        out[a - top:b - top, c - left:d - left] = v[a:b, c:d]
        return out
    cover, pic = cut(cover), cut(pic)
    base, flat, lean = y1 - top - 0.05 * (y1 - y0), 0.17, 0.42
    m = np.array([[1 / flat, 0], [lean / flat, 1.0]])
    off = np.array([base - base / flat, -lean / flat * base])
    sh = affine_transform(cover, m, offset=off, order=1, mode='constant')
    sh = np.clip(gaussian_filter(sh, 0.010 * fw) * 0.62, 0, 1)
    sh *= np.clip((fw - np.arange(fw)) / (0.10 * fw), 0, 1)[None]
    rgb, a = over(pic[..., :3], pic[..., 3], sh)
    return rgb * a[..., None], a


def scaled(pm, a, size, sharp, contrast):
    w, h = size
    planes = [np.asarray(Image.fromarray(v.astype(np.float32), 'F').resize((w, h), Image.LANCZOS)).astype(float)
              for v in (pm[..., 0], pm[..., 1], pm[..., 2], a)]
    a = np.clip(planes[3], 0, 1)
    pm = np.clip(np.stack(planes[:3], -1), 0, 1)
    rgb = np.where(a[..., None] > 0.02, pm / np.maximum(a, 0.02)[..., None], 0)
    # crisp at this size: against the mean of its neighbours inside the object
    s = 0.8 * w / 80
    mean = np.stack([gaussian_filter(rgb[..., i] * a, s) / np.maximum(gaussian_filter(a, s), 0.02) for i in range(3)], -1)
    rgb = rgb + sharp * (rgb - mean)
    lum = rgb.mean(-1, keepdims=True)
    rgb = np.clip(rgb + (lum - 0.36) * contrast, 0, 1)
    out = np.dstack([rgb, a])
    out[a < 0.02] = 0
    return Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA')


def main():
    os.makedirs(OUT, exist_ok=True)
    for item in sys.argv[1:] or ITEMS:
        pm, a = frame(item)
        scaled(pm, a, CELL, 0.9, 0.12).save(os.path.join(OUT, item + '.png'))
        scaled(pm, a, (CELL[0] * 2, CELL[1] * 2), 0.8, 0.12).save(os.path.join(OUT, item + '-2x.png'))
        print(item)


if __name__ == '__main__':
    main()
