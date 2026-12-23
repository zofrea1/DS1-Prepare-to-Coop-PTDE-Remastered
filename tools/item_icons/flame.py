# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
"""Fire for the icons: a small two-dimensional gas simulation (hot gas that rises, curls and cools), and its light as a
picture that render.exe hangs into the scene as a thin sheet (engine.h, Card).

usage: flame.py KIND OUT.raw [--png OUT.png] [--n 384] [--steps 260] [--seed 1]
KIND: ember (a low fire), lick (fire up the Hearth Bell's right side, where it stands in its picture), soul (one still, pale flame)
OUT.raw: int32 n, int32 n, then n * n * {r, g, b} float32, the first row on top, linear light.
"""
import argparse

import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates


class Gas:
    def __init__(self, n, seed):
        self.n, self.rng = n, np.random.default_rng(seed)
        self.u = np.zeros((n, n)); self.v = np.zeros((n, n)); self.t = np.zeros((n, n))
        self.y, self.x = np.mgrid[0:n, 0:n].astype(float)
        k = np.fft.fftfreq(n) * 2 * np.pi
        self.kx, self.ky = np.meshgrid(k, k)
        self.k2 = self.kx ** 2 + self.ky ** 2
        self.k2[0, 0] = 1

    def look(self, f, dx, dy, order=1):
        return map_coordinates(f, [self.y - dy, self.x - dx], order=order, mode='constant' if f is self.t else 'nearest')

    def carry(self, f):  # MacCormack: carried forth and back, the error taken off, so that thin sheets stay thin
        a = self.look(f, self.u, self.v)
        b = map_coordinates(a, [self.y + self.v, self.x + self.u], order=1, mode='nearest')
        c = a + 0.5 * (f - b)
        lo = np.minimum.reduce([np.roll(a, s, x) for s in (-1, 0, 1) for x in (0, 1)])
        hi = np.maximum.reduce([np.roll(a, s, x) for s in (-1, 0, 1) for x in (0, 1)])
        return np.clip(c, lo, hi)

    def step(self, heat, lift, cool, curl, wind=0.0, gust=0.0):
        self.t = np.maximum(self.t, heat)
        w = (np.roll(self.v, -1, 1) - np.roll(self.v, 1, 1) - np.roll(self.u, -1, 0) + np.roll(self.u, 1, 0)) * 0.5
        a = np.abs(w); gx = (np.roll(a, -1, 1) - np.roll(a, 1, 1)) * 0.5; gy = (np.roll(a, -1, 0) - np.roll(a, 1, 0)) * 0.5
        g = np.sqrt(gx * gx + gy * gy) + 1e-5
        self.u += curl * gy / g * w + wind * self.t; self.v += -curl * gx / g * w - lift * self.t
        if gust:
            r = gaussian_filter(self.rng.standard_normal((self.n, self.n)), self.n / 40) * self.n / 40 * 3.5
            self.u += gust * r * (self.t > 0.02)
        fu, fv = np.fft.fft2(self.u), np.fft.fft2(self.v)
        div = (self.kx * fu + self.ky * fv) / self.k2
        self.u = np.real(np.fft.ifft2(fu - self.kx * div)); self.v = np.real(np.fft.ifft2(fv - self.ky * div))
        self.u, self.v, self.t = self.carry(self.u) * 0.995, self.carry(self.v) * 0.995, self.carry(self.t)
        self.t = np.maximum(0, self.t - cool * (0.25 + self.t) * (self.t > 0))
        edge = np.minimum.reduce([self.x, self.n - 1 - self.x, self.y]) / (self.n * 0.05)
        self.t *= np.clip(edge, 0, 1)


def light(t, ramp, front):
    """Fire is seen where it burns, in thin sheets at the edge of the hot gas: its steepness counts as much as its heat."""
    gy, gx = np.gradient(gaussian_filter(t, 0.6)); g = np.sqrt(gx * gx + gy * gy)
    g = np.clip(g / np.percentile(g[t > 0.05], 97), 0, 1.4)
    e = np.clip(t, 0, 1) ** 1.25 * ((1 - front) + front * 1.6 * g) + 0.10 * np.clip(t, 0, 1) ** 3
    e = np.clip(e / np.percentile(e[t > 0.05], 99.3), 0, 1.3)
    k = np.array([r[0] for r in ramp]); c = np.array([r[1:] for r in ramp], float)
    return np.stack([np.interp(e, k, c[:, i]) for i in range(3)], -1).astype(np.float32)


FIRE = [(0, 0, 0, 0), (0.10, .10, .008, .001), (0.28, .75, .10, .008), (0.50, 2.3, .55, .04), (0.75, 4.6, 1.9, .22), (1.0, 7.0, 4.3, .95), (1.3, 9, 7, 2.6)]
SOUL = [(0, 0, 0, 0), (0.10, .006, .016, .030), (0.30, .045, .12, .23), (0.52, .20, .46, .78), (0.74, .75, 1.35, 1.9), (0.92, 2.1, 2.9, 3.4), (1.3, 5.2, 5.8, 6.2)]


def make(kind, n, steps, seed):
    g = Gas(n, seed); q = n / 384
    for i in range(steps):
        r = gaussian_filter(g.rng.standard_normal((n, n)), 5 * q) * 5 * q * 3.5
        slow = slow * 0.93 + r * 0.37 if i else r  # what burns well goes on burning for a while
        if kind == 'ember':  # a bed of coals across the lower middle, stronger to the right
            x, y = (g.x / n - 0.52) / 0.27, (g.y / n - 0.80) / 0.030
            heat = np.clip(1.15 - x * x - y * y, 0, 1) * np.clip(0.75 + 0.35 * x + 0.45 * r, 0, 1.2)
            g.step(heat, 0.080 * q, 0.0150, 0.20, 0.012 * q, 0.045 * q)
        elif kind == 'lick':  # from under the bell's lip on the right and up along its flank, as on the firebombs
            heat = np.zeros((n, n))
            for (ax, ay), (bx, by), w, s in (((0.640, 0.838), (0.725, 0.822), 0.012, 0.85), ((0.725, 0.822), (0.728, 0.700), 0.017, 1.0), ((0.728, 0.700), (0.695, 0.550), 0.012, 0.80)):
                px, py = g.x / n - ax, g.y / n - ay; dx, dy = bx - ax, by - ay
                h = np.clip((px * dx + py * dy) / (dx * dx + dy * dy), 0, 1)
                heat = np.maximum(heat, s * np.clip(1.3 - np.hypot(px - h * dx, py - h * dy) / w, 0, 1))
            g.step(heat * np.clip(0.45 + 0.95 * slow, 0, 1.2), 0.062 * q, 0.017 / q, 0.24, 0.003 * q, 0.085 * q)
        else:
            x, y = (g.x / n - 0.5) / 0.070, (g.y / n - 0.80) / 0.035
            heat = np.clip(1.2 - x * x - y * y, 0, 1) * np.clip(0.95 + 0.2 * r, 0, 1.1)
            g.step(heat, 0.055 * q, 0.0090, 0.09, 0.0, 0.010 * q)
    return light(g.t, SOUL if kind == 'soul' else FIRE, {'soul': 0.62, 'lick': 0.55}.get(kind, 0.72))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('kind', choices=['ember', 'lick', 'soul']); ap.add_argument('out'); ap.add_argument('--png')
    ap.add_argument('--n', type=int, default=384); ap.add_argument('--steps', type=int, default=260); ap.add_argument('--seed', type=int, default=1)
    a = ap.parse_args(); c = make(a.kind, a.n, a.steps, a.seed)
    open(a.out, 'wb').write(np.array([a.n, a.n], np.int32).tobytes() + c.tobytes())
    if a.png:
        from PIL import Image
        x = c * 0.8; y = np.clip(x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14), 0, 1) ** (1 / 2.2)
        Image.fromarray((y * 255).astype(np.uint8)).save(a.png)


if __name__ == '__main__':
    main()
