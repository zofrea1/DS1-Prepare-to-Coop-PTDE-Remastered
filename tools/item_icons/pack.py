# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
"""Packs assets/icons/*.png into src/ds3/item_icons.bin, the resource src/ds3/title.cpp serves the co-op items' icons from.

Dark Souls III has every icon twice: large, in a texture of its own (menu/knowledge/menu_knowledge_NNNNN.tpf, 512 x 512),
and small, as a cell of 160 x 160 in the menus' atlases (menu/01_common.tpf, MENU_Icon_TT00P: icon NNNNN is cell
NNNNN % 1000 of the thousand TT, 12 to a row, 144 to the page P). All are BC7 with one level, and the small picture is
the large one scaled down. Each of our icons takes the place of one that no row of the game's parameters uses;
items.cpp's rows name that icon. title.cpp tells the game's textures by a hash of their blocks as the game makes them.
Only that hash is stored, nothing of the game's pictures.

usage: pack.py <folder with the game's menu_knowledge_NNNNN.tpf files> <the game's 01_common.tpf> [--check PNG]
The file: "PTCI", u32 version 2, u32 count, then per patch {i32 icon, u16 width, u16 height (of the texture), u16 x, y,
wide, high (the patch, in blocks of 4 x 4), u32 ops, u32 blocks, u64 hash}, then per patch its ops ((kind << 30) | count:
1 COPY the next blocks, 2 FILL with the next one) and its 16-byte blocks.
"""
import argparse
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
sys.dont_write_bytecode = True
from bc3patch import COPY, FILL, fnv1a64_words  # noqa: E402
from bc7patch import WEIGHTS4, decode, dds_level0  # noqa: E402

# our picture -> the game's icon whose place it takes (none is named by any parameter row of the game)
ICONS = [('hearth_bell', 1034), ('pilgrims_lantern', 1080), ('baleful_eye_orb', 98), ('vesper_crystal', 182), ('ominous_tome', 104),
         ('crimson_blossom', 29), ('death_knell', 173), ('bloody_mary', 1016), ('vigil_soapstone', 1006)]
SIZE = 512
CELL, ROW, PAGE = 160, 12, 144


def tpf_texture(f, name):
    """(width, height, blocks) of a texture of a TPF file, by its name."""
    for i in range(struct.unpack_from('<I', f, 8)[0]):
        at, size, _, _, _, _, text = struct.unpack_from('<IIBBBBI', f, 16 + i * 20)
        end = text
        while f[end:end + 2] != b'\0\0':
            end += 2
        if f[text:end].decode('utf-16le') == name:
            return dds_level0(f[at:at + size])
    raise KeyError(name)


class Bits:
    """n blocks of 128 bits, filled from the lowest bit."""
    def __init__(self, n):
        self.lo, self.hi, self.pos = np.zeros(n, np.uint64), np.zeros(n, np.uint64), 0

    def put(self, v, bits):
        v = np.broadcast_to(np.asarray(v), self.lo.shape).astype(np.uint64)
        if self.pos < 64:
            self.lo |= v << np.uint64(self.pos)
            if self.pos + bits > 64:
                self.hi |= v >> np.uint64(64 - self.pos)
        else:
            self.hi |= v << np.uint64(self.pos - 64)
        self.pos += bits

    def blocks(self):
        assert self.pos == 128
        return np.stack([self.lo, self.hi], -1)


WEIGHTS2 = np.array([0, 21, 43, 64])


def fit4(v, w, top):
    """v (n, 16, c) on a line of 4 steps between ends of 0..top, weighted by w (n, 16, 1): ends, steps, error."""
    n = len(v)
    mid = (v * w).sum(1, keepdims=True) / w.sum(1, keepdims=True)
    d = (v - mid) * np.sqrt(w)
    axis = np.linalg.eigh(np.einsum('nki,nkj->nij', d, d))[1][:, :, -1]
    t = np.einsum('nki,ni->nk', v - mid, axis)
    e0, e1 = mid[:, 0] + axis * t.min(1, keepdims=True), mid[:, 0] + axis * t.max(1, keepdims=True)
    best, out = np.full(n, 1e30), [np.zeros((n, v.shape[2]), int), np.zeros((n, v.shape[2]), int), np.zeros((n, 16), int)]
    for _ in range(4):
        q0, q1 = [np.clip(np.round(e * top / 255), 0, top).astype(int) for e in (e0, e1)]
        c0, c1 = [(q << 1 | q >> 6) if top == 127 else q for q in (q0, q1)]
        pal = ((64 - WEIGHTS2)[None, :, None] * c0[:, None] + WEIGHTS2[None, :, None] * c1[:, None] + 32) >> 6
        err = (((v[:, :, None] - pal[:, None]) ** 2) * w[:, :, None]).sum(-1)
        idx = err.argmin(-1)
        e = np.take_along_axis(err, idx[..., None], -1)[..., 0].sum(-1)
        b = e < best
        best = np.where(b, e, best)
        for o, x in zip(out, (q0, q1, idx)):
            o[b] = x[b]
        s = (WEIGHTS2 / 64.0)[out[2]][..., None]
        a, bb, c = ((1 - s) ** 2 * w).sum(1), ((1 - s) * s * w).sum(1), (s ** 2 * w).sum(1)
        x, y = ((1 - s) * v * w).sum(1), (s * v * w).sum(1)
        det = a * c - bb * bb
        ok = np.abs(det) > 1e-6
        dd = np.where(ok, det, 1)
        e0, e1 = np.where(ok, np.clip((x * c - y * bb) / dd, 0, 255), e0), np.where(ok, np.clip((y * a - x * bb) / dd, 0, 255), e1)
    q0, q1, idx = out
    flip = idx[:, 0] >= 2
    q0[flip], q1[flip] = q1[flip].copy(), q0[flip].copy()
    idx[flip] = 3 - idx[flip]
    return q0, q1, idx, best


def encode5(px, wt):
    """Mode 5: colour (7 bits a channel) and alpha (8 bits) each on their own line of 4 steps."""
    c0, c1, ci, ce = fit4(px[..., :3], wt, 127)
    a0, a1, ai, ae = fit4(px[..., 3:], np.ones_like(wt), 255)
    b = Bits(len(px))
    b.put(1 << 5, 6)
    b.put(0, 2)
    for c in range(3):
        b.put(c0[:, c], 7)
        b.put(c1[:, c], 7)
    b.put(a0[:, 0], 8)
    b.put(a1[:, 0], 8)
    for i in (ci, ai):
        b.put(i[:, 0], 1)
        for k in range(1, 16):
            b.put(i[:, k], 2)
    return b.blocks(), ce + ae


def encode(rgba):
    """BC7. Mode 6 for most blocks: one pair of RGBA endpoints (7 bits and a shared lowest bit each), 16 steps. Mode 5
    where it comes closer (outlines). The fit counts colour by how much of it shows (its alpha)."""
    h, w = rgba.shape[:2]
    px = rgba.astype(np.float64).reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4)
    n = len(px)
    wt = np.maximum(px[..., 3:4] / 255.0, 0.004)
    # colour under full transparency does not show: the block's shown mean stands in, so it costs no precision
    mean = (px[..., :3] * wt).sum(1, keepdims=True) / wt.sum(1, keepdims=True)
    px[..., :3] = np.where(px[..., 3:4] < 1, mean, px[..., :3])
    ww = np.concatenate([np.repeat(wt, 3, -1), np.full(wt.shape, 1.0)], -1)
    mid = (px * ww).sum(1, keepdims=True) / ww.sum(1, keepdims=True)
    d = (px - mid) * np.sqrt(ww)
    cov = np.einsum('nki,nkj->nij', d, d)
    axis = np.linalg.eigh(cov)[1][:, :, -1]
    t = np.einsum('nki,ni->nk', px - mid, axis)
    e0, e1 = mid[:, 0] + axis * t.min(1, keepdims=True), mid[:, 0] + axis * t.max(1, keepdims=True)
    wq = WEIGHTS4 / 64.0
    best = np.full(n, 1e30)
    out = [np.zeros((n, 4), int), np.zeros((n, 4), int), np.zeros(n, int), np.zeros(n, int), np.zeros((n, 16), int)]
    for _ in range(3):
        for p0 in (0, 1):
            for p1 in (0, 1):
                q0 = np.clip(np.round((e0 - p0) / 2), 0, 127).astype(int)
                q1 = np.clip(np.round((e1 - p1) / 2), 0, 127).astype(int)
                c0, c1 = q0 * 2 + p0, q1 * 2 + p1
                pal = ((64 - WEIGHTS4)[None, :, None] * c0[:, None] + WEIGHTS4[None, :, None] * c1[:, None] + 32) >> 6
                err = (((px[:, :, None] - pal[:, None]) ** 2) * ww[:, :, None]).sum(-1)
                idx = err.argmin(-1)
                e = np.take_along_axis(err, idx[..., None], -1)[..., 0].sum(-1)
                b = e < best
                best = np.where(b, e, best)
                for o, v in zip(out, (q0, q1, p0, p1, idx)):
                    o[b] = v[b] if isinstance(v, np.ndarray) else v
        # better ends for the steps chosen (least squares)
        s = wq[out[4]][..., None]
        a, bb, c = ((1 - s) ** 2 * ww).sum(1), ((1 - s) * s * ww).sum(1), (s ** 2 * ww).sum(1)
        x, y = ((1 - s) * px * ww).sum(1), (s * px * ww).sum(1)
        det = a * c - bb * bb
        ok = np.abs(det) > 1e-6
        dd = np.where(ok, det, 1)
        e0 = np.where(ok, np.clip((x * c - y * bb) / dd, 0, 255), out[0] * 2 + out[2][:, None])
        e1 = np.where(ok, np.clip((y * a - x * bb) / dd, 0, 255), out[1] * 2 + out[3][:, None])
    q0, q1, p0, p1, idx = out
    flip = idx[:, 0] >= 8  # the first step's highest bit is not stored: it must be 0
    q0[flip], q1[flip] = q1[flip].copy(), q0[flip].copy()
    p0[flip], p1[flip] = p1[flip].copy(), p0[flip].copy()
    idx[flip] = 15 - idx[flip]
    bits = Bits(n)
    bits.put(64, 7)
    for c in range(4):
        bits.put(q0[:, c], 7)
        bits.put(q1[:, c], 7)
    bits.put(p0, 1)
    bits.put(p1, 1)
    bits.put(idx[:, 0], 3)
    for i in range(1, 16):
        bits.put(idx[:, i], 4)
    other, err = encode5(px, wt)
    return np.where((err < best)[:, None], other, bits.blocks()).astype('<u8').tobytes()


def runs(blocks):
    n = len(blocks) // 16
    b = [blocks[i * 16:i * 16 + 16] for i in range(n)]
    ops, pool, i = [], [], 0
    while i < n:
        j = i
        while j < n and b[j] == b[i]:
            j += 1
        if j - i >= 3:
            ops.append((FILL << 30) | (j - i))
            pool.append(b[i])
        else:
            j = i
            while j < n and not (j + 2 < n and b[j] == b[j + 1] == b[j + 2]):
                j += 1
            ops.append((COPY << 30) | (j - i))
            pool += b[i:j]
        i = j
    return ops, b''.join(pool)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('icons')
    ap.add_argument('common')
    ap.add_argument('--check', help='a picture of all, as the game will draw them')
    a = ap.parse_args()
    head, body, sheet, pages = [], [], [], {}
    common = open(a.common, 'rb').read()

    def add(name, icon, art, theirs, tw, th, x, y):
        h, w = art.shape[:2]
        blocks = encode(art)
        back = decode(blocks, w, h).astype(float)
        over = [p[..., :3] * p[..., 3:] / 255 + 36 * (1 - p[..., 3:] / 255) for p in (art.astype(float), back)]
        mse = ((over[0] - over[1]) ** 2)[art[..., 3] > 0].mean()
        ops, pool = runs(blocks)
        head.append(struct.pack('<iHHHHHHIIQ', icon, tw, th, x // 4, y // 4, w // 4, h // 4, len(ops), len(pool) // 16, theirs))
        body.append(struct.pack('<%dI' % len(ops), *ops) + pool)
        sheet.append(Image.fromarray(back.astype(np.uint8), 'RGBA'))
        print('%-16s icon %5d %4d px  %5d of %5d blocks  %.1f dB over the menus' % (
            name, icon, w, len(pool) // 16, len(blocks) // 16, 10 * np.log10(65025 / max(mse, 1e-9))))

    for name, icon in ICONS:
        f = open(os.path.join(a.icons, 'menu_knowledge_%05d.tpf' % icon), 'rb').read()
        w, h, theirs = dds_level0(f[f.find(b'DDS '):])
        assert (w, h) == (SIZE, SIZE), (icon, w, h)
        png = Image.open(os.path.join(ROOT, 'assets', 'icons', name + '.png')).convert('RGBA')
        assert png.size == (SIZE, SIZE), (name, png.size)
        add(name, icon, np.asarray(png), fnv1a64_words(theirs), w, h, 0, 0)
        page = 'MENU_Icon_%02d00%d' % (icon // 1000, icon % 1000 // PAGE)
        if page not in pages:
            w, h, theirs = tpf_texture(common, page)
            pages[page] = (w, h, fnv1a64_words(theirs))
        w, h, theirs = pages[page]
        n = icon % 1000 % PAGE
        small = np.asarray(png.convert('RGBa').resize((CELL, CELL), Image.LANCZOS).convert('RGBA'))
        add(name, icon, small, theirs, w, h, n % ROW * CELL, n // ROW * CELL)
    print('atlases: ' + ', '.join(sorted(pages)))
    data = b'PTCI' + struct.pack('<II', 2, len(head)) + b''.join(head) + b''.join(body)
    out = os.path.join(ROOT, 'src', 'ds3', 'item_icons.bin')
    with open(out, 'wb') as f:
        f.write(data)
    print('wrote %s, %d bytes' % (os.path.relpath(out, ROOT), len(data)))
    if a.check:
        s = Image.new('RGB', (len(ICONS) * 170, 340), (38, 36, 34))
        for i, im in enumerate(sheet):
            t = im.resize((160, 160), Image.LANCZOS)
            s.paste(t, (i // 2 * 170, i % 2 * 170), t)
        s.save(a.check)


if __name__ == '__main__':
    main()
