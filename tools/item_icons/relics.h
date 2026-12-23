// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The four main items as they are since 2026-12-23, in the manner of Dark Souls III's own multiplayer items: the Baleful
// Eye Orb (invade) and the Vesper Crystal (leave) here, the Pilgrim's Lantern (join) and the Hearth Bell (host) in
// relics2.h. Rough, dark and lit hard, with the wear in the shapes themselves; fire is flame.py's, hung into the scene
// as a sheet.
#pragma once

// ---------------------------------------------------------------- fire on a sheet
struct Card {
    int n = 0;
    std::vector<float> c;
    V3 at, right, up;  // the picture's middle, and half its width and height as vectors
    Card(const char* file, V3 at_, V3 right_, V3 up_) : at(at_), right(right_), up(up_) {
        FILE* f = nullptr;
        fopen_s(&f, file, "rb");
        int32_t h[2] = {};
        if (!f || std::fread(h, 4, 2, f) != 2) { std::printf("no fire: %s (flame.py makes it)\n", file); std::exit(1); }
        n = h[0]; c.resize(static_cast<size_t>(n) * n * 3);
        if (std::fread(c.data(), 4, c.size(), f) != c.size()) std::exit(1);
        std::fclose(f);
    }
    V3 light(V3 p, float thick) const {  // per unit length
        const V3 q = p - at, z = norm(cross(right, up));
        const float d = dot(q, z) / thick;
        if (std::fabs(d) > 2.2f) return V3(0.0f);
        const float x = (dot(q, right) / dot(right, right) * 0.5f + 0.5f) * n - 0.5f, y = (0.5f - dot(q, up) / dot(up, up) * 0.5f) * n - 0.5f;
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        if (ix < 0 || iy < 0 || ix + 1 >= n || iy + 1 >= n) return V3(0.0f);
        auto px = [&](int i, int j) { const float* k = &c[(static_cast<size_t>(j) * n + i) * 3]; return V3(k[0], k[1], k[2]); };
        const V3 v = mix(mix(px(ix, iy), px(ix + 1, iy), x - ix), mix(px(ix, iy + 1), px(ix + 1, iy + 1), x - ix), y - iy);
        return v * (std::exp(-d * d) / (thick * 1.772f));
    }
};

// What years do to metal, as a depth: dents, pits, and scale that has flaked off.
float worn(V3 p, float dents, float holes, float scale) {
    float d = dents * (fbr(p * 3.6f, 4) - 0.5f);
    d -= holes * pits(p * 15.0f, 0.30f * step01(0.40f, 0.60f, fbr(p * 4.0f + V3(3.0f), 2)));
    d -= holes * 0.45f * pits(p * 34.0f + V3(9.0f), 0.35f);
    d += scale * step01(0.47f, 0.53f, fbr(p * 7.0f + V3(5.0f, 1.0f, 2.0f), 5));
    return d;
}

// ---------------------------------------------------------------- the Baleful Eye Orb (invade)
// The Red Eye Orb's angrier sibling: the same raw flesh about the same eye, but this one weeps blood.
struct EyeSpace {
    V3 c{0.0f, -0.150f, 0.0f}, x, y, z;
    float R = 0.590f;
    static constexpr float kHalf = 0.435f;
    EyeSpace() {
        z = norm(V3(0.27f, 0.27f, 0.92f));
        x = norm(cross(V3(-0.13f, 1, 0), z));  // the outer corner stands higher
        y = cross(z, x);
    }
    // where p lies on the ball: u to the right of the eye's middle, v above it (radians), and the lids' gap (> 0 open)
    void at(V3 p, float* u, float* v, float* gap) const {
        const V3 q = norm(p - c);
        const float a = dot(q, x), b = dot(q, y), k = dot(q, z);
        *u = std::atan2(a, k); *v = std::asin(std::max(-1.0f, std::min(1.0f, b)));
        if (k < 0) { *gap = -1.5f; return; }
        const float s = *u / kHalf, e = std::max(0.0f, 1 - s * s);
        const float top = 0.182f * std::pow(e, 0.80f) * (1 + 0.22f * s) - 0.012f * (1 - s) * e, low = -0.128f * std::pow(e, 0.90f) * (1 - 0.10f * s);
        const float side = kHalf - std::fabs(*u);
        *gap = side < 0 ? -hyp(side, *v) : std::min(std::min(top - *v, *v - low), side * 0.8f);
    }
    // the blood that runs from the lower lid: 1 in the middle of a run
    static float blood(float u, float v) {
        static const float k[3][4] = {{-0.290f, -0.052f, -0.74f, 0.0250f}, {-0.030f, -0.112f, -0.52f, 0.0215f}, {0.215f, -0.080f, -0.33f, 0.0160f}};
        float m = 0;
        for (const auto& r : k) {
            const float c = r[0] + 0.022f * std::sin(v * 9 + r[0] * 20) + 0.030f * (r[1] - v) + 0.012f * std::sin(v * 23 + 1);
            const float end = step01(r[2] + 0.13f, r[2] + 0.03f, v), w = r[3] * (0.75f + 0.95f * end + 0.5f * step01(r[1] - 0.05f, r[1], v)) * (0.85f + 0.3f * noise(V3(v * 25, r[0] * 50, 1)));
            const float over = std::max(0.0f, r[2] - v), d = hyp((u - c) / w, over / w);
            if (v < r[1] + 0.02f) m = std::max(m, 1 - d * d);
        }
        return m;
    }
};
Scene baleful_eye_orb() {
    Scene s;
    auto es = std::make_shared<EyeSpace>();
    const EyeSpace& e0 = *es;
    s.add(1, e0.c, e0.R + 0.10f, [es](V3 p) {
        const EyeSpace& e = *es;
        const float r = len(p - e.c);
        if (r > e.R + 0.12f) return r - e.R - 0.07f;
        float u, v, gap; e.at(p, &u, &v, &gap);
        const float out = std::max(0.0f, -gap);  // away from the lids' edge
        const V3 q = p - e.c;
        const V3 bend = V3(fbr(q * 3.0f, 3), fbr(q * 3.0f + V3(7.0f), 3), fbr(q * 3.0f + V3(13.0f), 3)) - V3(0.5f);
        float h = 0.135f * (fbr(q * 2.3f + V3(4.0f), 3) - 0.5f);                                      // never round
        h += 0.026f * (fbr(q * 5.0f + bend * 3.0f, 3) - 0.5f);                                        // flesh
        h += 0.017f * (ridger(q * V3(4.0f, 9.0f, 4.0f) + bend * 5.0f, 3) - 0.42f) * step01(0.04f, 0.22f, out);  // sinews
        h += 0.0034f * (ridger(q * 30.0f + bend * 6.0f, 3) - 0.42f);                                  // its grain
        // the brow hangs over the eye and runs down to the inner corner; a crease lies between it and the lid
        const float arc = v - (0.255f - 0.55f * u * u + 0.17f * u), along = step01(0.74f, 0.42f, std::fabs(u + 0.06f));
        h += 0.058f * std::exp(-arc * arc / 0.0085f) * along;
        const float fold = v - (0.182f * std::pow(std::max(0.0f, 1 - u * u / 0.27f), 0.7f) * (1 + 0.4f * u) + 0.052f);
        h -= 0.017f * std::exp(-fold * fold / 0.00020f) * step01(0.56f, 0.38f, std::fabs(u));
        // under it the bag, and a line from the inner corner down across the cheek
        const float bag = v + 0.205f - 0.75f * u * u;
        h += 0.022f * std::exp(-bag * bag / 0.0022f) * step01(0.48f, 0.25f, std::fabs(u));
        const float line = v + 0.265f - 0.80f * u * u + 0.03f * bend.x;
        h -= 0.018f * std::exp(-line * line / 0.00035f) * step01(0.50f, 0.25f, std::fabs(u));
        const float tear = v + 0.02f - 0.55f * (u + EyeSpace::kHalf) * (u + EyeSpace::kHalf) + 0.14f * step01(-0.40f, -0.75f, u);
        h -= 0.030f * std::exp(-tear * tear / 0.0006f) * step01(-0.38f, -0.46f, u) * step01(-0.78f, -0.55f, u);
        h -= 0.017f * step01(0.16f, 0.01f, out);                                                      // the socket
        h += 0.017f * std::exp(-(out - 0.014f) * (out - 0.014f) / 0.00022f);                          // the lids' rims
        h += 0.012f * step01(0.0f, 0.6f, EyeSpace::blood(u, v));
        float d = r - e.R - h;
        if (gap > -0.05f) d = smax(d, std::min(gap * e.R, 0.10f), 0.008f);                            // open
        return d * 0.55f;
    });
    const float re = 0.225f;
    const V3 ec = e0.c + e0.z * (e0.R - re - 0.030f);
    s.add(2, ec, re + 0.01f, [ec, re](V3 p) { return len(p - ec) - re; });
    const V3 gaze = norm(V3(0.16f, 0.14f, 1.0f));
    s.material = [es, ec, gaze](int m, V3 p, V3 n, float cav) {
        const EyeSpace& e = *es;
        Mat b; b.turned = true;
        float u, v, gap; e.at(p, &u, &v, &gap);
        if (m == 2) {
            const V3 q = norm(p - ec);
            const V3 t1 = norm(cross(V3(-0.13f, 1, 0), gaze)), t2 = cross(gaze, t1);
            const float gx = dot(q, t1), gy = dot(q, t2), r = std::acos(std::min(1.0f, std::max(-1.0f, dot(q, gaze)))), a = std::atan2(gy, gx);
            const float vein = ridger(V3(std::cos(a) * 2.2f, std::sin(a) * 2.2f, r * 1.6f) + V3(0.5f * fbr(q * 9.0f, 3)), 4);
            b.base = mix(V3(1.0f, 0.60f, 0.13f), V3(0.78f, 0.13f, 0.02f), clamp01(step01(0.60f, 0.86f, vein) * 0.75f + step01(0.70f, 1.10f, r) + 0.45f * fbr(q * 6.0f, 3) - 0.15f));
            b.rough = 0.13f;
            const float ri = 0.455f, slit = hyp(gx / 0.082f, gy / 0.215f) + 0.10f * (noise(V3(a * 5, 1, 1)) - 0.5f);
            const float w = step01(ri + 0.018f, ri - 0.018f, r), in = clamp01(r / ri);
            const float f = ridge(V3(std::cos(a) * 8, std::sin(a) * 8, r * 2.2f), 3);
            V3 iris = mix(V3(1.0f, 0.20f, 0.030f), V3(0.92f, 0.030f, 0.012f), step01(0.25f, 0.70f, in)) * (0.60f + 0.75f * f);
            iris = iris * mix(1.0f, 0.08f, step01(0.82f, 1.0f, in));
            b.base = mix(b.base, iris, w);
            const float open = step01(0.92f, 1.12f, slit);
            b.base = b.base * mix(0.01f, 1.0f, open);
            const float sh = step01(0.0f, 0.075f, gap) * mix(0.35f, 1.0f, step01(0.150f, 0.01f, v));  // the lids' shade upon it
            b.base = b.base * (0.10f + 0.90f * sh);
            b.emit = b.base * mix(0.16f, 0.85f, w);
            // the light caught in it
            const float g1 = hyp(gx + 0.150f, gy - 0.155f), g2 = hyp(gx - 0.17f, gy + 0.19f);
            b.emit = b.emit + V3(3.2f, 2.9f, 2.4f) * step01(0.066f, 0.040f, g1) + V3(0.55f, 0.30f, 0.15f) * step01(0.070f, 0.02f, g2);
            return b;
        }
        const V3 q = p - e.c;
        const float g = fbr(q * 5.0f, 5), f = fbr(q * 36.0f, 3), crack = ridger(q * 24.0f + V3(fbr(q * 8.0f, 3) * 3.0f), 4), low = step01(-0.05f, 0.75f, dot(norm(q), norm(V3(0.45f, -0.80f, 0.15f))));
        const float dark = step01(0.62f, 0.36f, fbr(q * 3.4f + V3(6.0f), 4)), dust = fbr(q * 80.0f, 2);
        b.base = mix(V3(0.40f, 0.007f, 0.012f), V3(0.86f, 0.034f, 0.034f), step01(0.38f, 0.66f, g)) * (0.25f + 1.05f * f) * (0.35f + 1.30f * dust);
        b.base = b.base * mix(1.0f, 0.34f, dark);  // mottled
        b.base = mix(b.base, V3(0.030f, 0.001f, 0.004f), clamp01(step01(0.52f, 0.80f, crack) * (0.34f + 0.60f * low + 0.25f * dark) + 0.55f * step01(0.38f, 0.05f, cav)));  // black in its cracks, more of it below
        b.base = b.base * mix(1.0f, 0.50f, low);
        b.base = mix(b.base, V3(1.0f, 0.085f, 0.060f), step01(0.70f, 1.0f, cav) * 0.45f);
        const float rim = step01(-0.034f, -0.004f, gap);
        b.base = mix(b.base, V3(0.065f, 0.004f, 0.004f), rim * 0.9f);                                 // the lids' edge is dark
        b.metal = 0.42f;
        b.rough = mix(0.64f, 0.44f, clamp01(step01(0.45f, 0.65f, fbr(q * 9.0f + V3(2.0f), 3)) + rim)) + 0.12f * dark;
        b.bump = 0.50f; b.bump_scale = 66;
        const float run = step01(0.05f, 0.45f, EyeSpace::blood(u, v));
        if (run > 0) { b.base = mix(b.base, V3(0.20f, 0.001f, 0.002f), run); b.metal = mix(b.metal, 0.0f, run); b.rough = mix(b.rough, 0.11f, run); b.bump *= 1 - run; }
        return b;
    };
    s.ambient = 0.60f; s.fill = 0.7f; s.rim = 0.28f; s.key = 2.4f;
    return s;
}

// ---------------------------------------------------------------- the Vesper Crystal (leave)
// A smoky quartz with the last of the evening in it, bound in a dark shroud: the Black Separation Crystal's kin.
struct Quartz {
    std::vector<Facet> f;
    Quartz() {
        const float a0 = 0.30f, r[6] = {0.292f, 0.258f, 0.308f, 0.280f, 0.264f, 0.300f};
        for (int i = 0; i < 6; ++i) { const float a = a0 + i * kPi / 3; f.push_back({norm(V3(std::sin(a), 0.035f, std::cos(a))), r[i]}); }
        const float t[6] = {0.600f, 0.56f, 0.625f, 0.61f, 0.545f, 0.620f}, up[6] = {0.62f, 0.95f, 0.50f, 0.78f, 0.95f, 0.70f};
        for (int i = 0; i < 6; ++i) { const float a = a0 + i * kPi / 3 + 0.10f * (i % 2 ? 1 : -1); f.push_back({norm(V3(std::sin(a), up[i], std::cos(a))), t[i]}); }
        f.push_back({norm(V3(-0.62f, 0.55f, 0.60f)), 0.500f});  // a corner struck off
    }
    float d(V3 p, int* which = nullptr, float* second = nullptr) const {
        float m = -1e9f, n = -1e9f; int w = 0;
        for (size_t i = 0; i < f.size(); ++i) {
            const float q = dot(p, f[i].n) - f[i].d;
            if (q > m) { n = m; m = q; w = static_cast<int>(i); } else if (q > n) n = q;
        }
        if (which) *which = w;
        if (second) *second = n;
        return m;
    }
};
Scene vesper_crystal() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_z(rot_x(p - V3(0.05f, -0.03f, 0), 0.10f), 0.30f), 0.15f); };
    auto k = std::make_shared<Quartz>();
    s.add(1, V3(0, 0.12f, 0), 0.92f, [k](V3 p) {
        float d = std::max(k->d(p) + 0.10f * step01(-0.02f, -0.22f, p.y), -0.40f - p.y);
        if (d > 0.05f) return d * 0.95f;
        if (d > -0.03f) d += 0.0045f * step01(0.62f, 0.80f, noise(p * V3(13, 5, 13))) + 0.0016f * (noise(p * V3(60, 9, 60)) - 0.5f);  // chips, and the growth's steps
        return d * 0.8f;
    });
    // the shroud: wound tightly about the stone in slanting swathes, drawn in by the cord, its hem hanging
    auto cloth = [](V3 p) {
        const float a = std::atan2(p.x, p.z), r = hyp(p.x, p.z), turn = a / (2 * kPi);
        const V3 on(std::sin(a), 0, std::cos(a));
        const float tie = -0.255f, below = std::max(0.0f, tie - p.y), above = std::max(0.0f, p.y - tie), tight = step01(0.0f, 0.13f, std::fabs(p.y - tie));
        const float warp = fbm(V3(on.x * 1.5f, p.y * 1.9f + 3, on.z * 1.5f), 2) - 0.5f;
        auto folds = [](float s) { const float f = 2 * frac(s) - 1; return 1 - std::pow(std::fabs(f), 1.6f); };  // rounded over, sharp between
        float f;
        if (p.y > tie) {
            // each turn lies upon the last: it rises slowly to its edge and falls off there
            const float t = turn * 5 - above * 1.45f + warp * 0.55f, x = frac(t), lap = std::pow(x, 1.4f) * step01(1.0f, 0.93f, x);
            const float t2 = turn * 14 - above * 4.6f + warp * 1.7f, t3 = turn * 33 - above * 10.0f + warp * 3.4f;
            f = 0.044f * lap + (0.017f * folds(t2) * (0.35f + 0.65f * noise(V3(std::floor(t2) * 1.7f, 1, 1))) + 0.0045f * folds(t3)) * (0.45f + 0.55f * x);
        } else {
            const float t = turn * 9 + below * 0.8f + warp * 1.6f, t2 = turn * 23 + below * 1.5f + warp * 3.0f;
            f = 0.046f * folds(t) * (0.55f + 0.45f * std::sin(std::floor(t) * 2.4f)) * step01(0.0f, 0.22f, below) + 0.014f * folds(t2);
        }
        const float body = mix(0.300f, 0.352f, step01(0.0f, 0.24f, above)) + 0.010f * std::cos(a * 6 - 1.8f) * step01(0.05f, 0.25f, above) - 0.030f * step01(0.0f, 0.30f, below);
        const float R = body - 0.010f + f * (0.25f + 0.75f * tight) + 0.048f * step01(0.22f, 0.46f, below);
        const float hem = 0.055f + 0.105f * std::sin(a + 0.7f) + 0.022f * std::sin(a * 3 + 2);
        const float foot = -0.665f + 0.050f * std::sin(a * 3.0f + 0.5f) + 0.024f * std::sin(a * 8.0f + 2.0f) + 0.030f * (fbr(V3(on.x * 9, 2, on.z * 9), 3) - 0.5f);
        float d = std::fabs(r - R) - 0.009f - 0.009f * step01(hem - 0.040f, hem - 0.012f, p.y);
        return smax(smax(d, p.y - hem, 0.014f), foot - p.y, 0.007f);
    };
    s.add(2, V3(0, -0.28f, 0), 0.66f, [cloth](V3 p) {
        const float r = hyp(p.x, p.z), away = std::max(std::fabs(r - 0.335f) - 0.115f, std::max(p.y - 0.20f, -0.79f - p.y));
        if (away > 0.03f) return away;
        return cloth(p) * 0.52f;
    });
    // the cord: three turns, a knot, its ends
    {
        std::vector<V3> g;
        for (int i = 0; i <= 40; ++i) { const float a = 2 * kPi * i / 12.5f + 0.3f, R = 0.322f + 0.007f * std::sin(a * 2.3f); g.push_back(V3(R * std::sin(a), -0.300f + 0.095f * i / 40 + 0.014f * std::sin(a * 1.3f + 1), R * std::cos(a))); }
        part_rope(s, 3, g, 0.0185f, 9);
    }
    part_rope(s, 3, {V3(-0.02f, -0.225f, 0.340f), V3(0.045f, -0.245f, 0.372f), V3(0.075f, -0.32f, 0.378f), V3(0.060f, -0.43f, 0.372f), V3(0.085f, -0.53f, 0.392f)}, 0.0165f, 9);
    part_rope(s, 3, {V3(0.03f, -0.22f, 0.340f), V3(-0.025f, -0.25f, 0.376f), V3(-0.050f, -0.34f, 0.376f), V3(-0.030f, -0.44f, 0.376f)}, 0.0165f, 9);
    s.add(3, V3(0.01f, -0.242f, 0.362f), 0.07f, [](V3 p) { const V3 q = p - V3(0.01f, -0.242f, 0.362f); return (len(q * V3(1, 1.25f, 1)) - 0.034f - 0.006f * std::sin((q.x + q.y) * 160)) * 0.7f; });
    part_fray(s, 3, V3(0.085f, -0.53f, 0.392f), V3(0.1f, -1, 0.05f), 0.095f, 12, 0.0045f, 3);
    part_fray(s, 3, V3(-0.030f, -0.44f, 0.376f), V3(-0.05f, -1, 0.05f), 0.085f, 12, 0.0045f, 4);
    s.material = [k](int m, V3 p, V3, float cav) {
        Mat b;
        if (m == 1) {
            int w; float second; k->d(p, &w, &second);
            const V3 fn = k->f[w].n;
            const float edge = step01(-0.0085f, -0.0010f, second), h = hashf(w, 3, 1), low = step01(0.50f, 0.04f, p.y);
            // seen into: veils and cracks that lie deeper, each face looking another way
            const V3 night(0.010f, 0.010f, 0.020f), dusk(0.150f, 0.085f, 0.250f), last(0.70f, 0.235f, 0.080f), pale(0.66f, 0.62f, 0.80f);
            V3 c = night;
            float lit = 0;
            for (int i = 0; i < 3; ++i) {  // three depths, the deepest first
                const float deep = 0.21f - 0.085f * i;
                const V3 in = p - fn * deep + V3(0.17f * h, 0.11f * h, 0.07f * i);
                const V3 w = in + V3(0.10f * (fbr(in * 5.0f, 3) - 0.5f));
                const float haze = step01(0.52f, 0.72f, fbr(w * V3(5.0f, 2.8f, 5.0f) + V3(h * 5 + i, 2, 1), 5));
                // cracks: flat, so they end sharply
                const V3 k1 = norm(V3(hashf(w.x > 0 ? 1 : 2, i, 5) - 0.5f, 0.75f, hashf(i, 8, 1) - 0.5f));
                const float s1 = dot(w, k1) * 5.5f + 0.35f * fbr(w * 4.0f, 3), sheet = step01(0.20f, 0.0f, frac(s1)) * step01(0.40f, 0.62f, fbr(w * 8.0f + V3(std::floor(s1) * 3.1f), 4));
                const float grit = step01(0.46f, 0.68f, fbr(w * V3(30, 17, 30), 5));
                const float amount = clamp01(haze * (0.18f + 0.55f * h) + sheet * 0.75f) * (0.38f + 0.95f * grit) * (0.55f + 0.22f * i) * (0.30f + 1.25f * h);
                c = mix(c, mix(mix(dusk, last, low * 0.9f), pale, clamp01(-0.05f + 0.33f * i + 0.6f * sheet) * (1 - 0.72f * low)), clamp01(amount));
                lit = std::max(lit, amount);
            }
            const float scratch = step01(0.70f, 0.90f, noise(spin(p) * V3(90, 7, 90))) * step01(0.45f, 0.65f, fbr(p * 6.0f + V3(3.0f), 3));
            c = mix(c, pale * 0.8f, scratch * 0.50f);
            // scuffed and frosted along the edges
            const float scuff = step01(-0.040f, -0.003f, second) * step01(0.50f, 0.66f, fbr(p * 28.0f, 4)) * step01(0.36f, 0.60f, fbr(p * 5.0f + V3(8.0f), 3));
            c = mix(c, pale, scuff * 0.50f);
            c = mix(c, V3(0.92f, 0.90f, 0.98f), edge * step01(0.44f, 0.64f, fbr(p * 15.0f, 3)) * 0.70f);
            b.base = c; b.metal = 0.51f; b.rough = mix(0.17f, 0.36f, clamp01(lit * 0.6f + edge));
            b.emit = c * (0.12f + 0.22f * lit) + last * (0.30f * low * lit);
            b.bump = 0.12f; b.bump_scale = 26; b.turned = true;
            return b;
        }
        if (m == 2) {
            const float g = fbr(p * 5.0f, 5), weave = 0.5f + 0.25f * std::sin(p.y * 420 + 3 * g) + 0.25f * std::sin(std::atan2(p.x, p.z) * 132 + 3 * g);
            b.base = mix(V3(0.66f, 0.60f, 0.67f), V3(0.47f, 0.42f, 0.48f), step01(0.40f, 0.66f, g)) * (0.87f + 0.20f * weave) * (0.80f + 0.38f * fbr(p * 30.0f, 3));
            b.base = b.base * mix(0.26f, 1.25f, clamp01(cav * 1.15f));
            b.base = mix(b.base, V3(0.085f, 0.060f, 0.045f), step01(-0.42f, -0.70f, p.y + 0.12f * (g - 0.5f)) * 0.75f);  // the hem's dirt
            b.rough = 0.88f; b.bump = 0.14f; b.bump_scale = 70; b.sheen = 0.10f; b.turned = true;
            return b;
        }
        return hemp(p, cav, V3(0.40f, 0.30f, 0.17f));
    };
    s.ambient = 0.7f; s.fill = 0.6f; s.rim = 0.9f; s.key = 1.6f;
    s.zoom = 1.06f;
    return s;
}
