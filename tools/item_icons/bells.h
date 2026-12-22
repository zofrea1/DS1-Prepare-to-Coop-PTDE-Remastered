// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// Three of the four main items: the Pilgrim's Chime, the Baleful Tocsin and the Vesper Bell (the Hearth Bell is in
// render.cpp with what they share).
#pragma once

// ---------------------------------------------------------------- the Pilgrim's Chime (join)
// A scallop shell, the pilgrims' badge, with slim silver tubes hung from its rim.
Scene pilgrims_chime() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(0.0f, 0.45f, 0), -0.10f), 0.10f), -0.42f); };
    // the shell: a fan from its hinge, ribbed, domed towards us
    s.add(1, V3(0, -0.10f, 0.03f), 0.52f, [](V3 p) {
        const V3 q = p - V3(0, 0.20f, 0);
        const float r = hyp(q.x, q.y), a = std::atan2(q.x, -q.y);  // 0 downwards
        const float rib = std::cos(a * 13.5f), t = clamp01(r / 0.46f);
        const float R = 0.445f + 0.022f * rib * step01(0.5f, 1.0f, t);
        const float dome = 0.15f * std::sin(std::min(1.0f, t * 0.92f) * kPi) * std::cos(a * 0.95f) + 0.022f * rib * t;
        const float sheet = std::fabs(q.z - dome) - mix(0.020f, 0.012f, t);
        const float side = (std::fabs(a) - 1.22f) * std::max(r, 0.05f);
        const float fan = smax(smax(sheet, r - R, 0.02f), side, 0.02f);
        const float ear = sd_box(q - V3(0, -0.035f, 0.01f), V3(0.125f, 0.050f, 0.014f), 0.012f);
        return std::min(fan, ear) * 0.55f;
    });
    // the tubes, each on its cord
    struct Tube { float x, top, l, r, z, sway; };
    static const Tube tubes[5] = {{-0.285f, -0.27f, 0.60f, 0.036f, 0.02f, 0.05f}, {-0.150f, -0.325f, 0.80f, 0.040f, 0.05f, 0.02f}, {0.0f, -0.34f, 0.98f, 0.044f, 0.07f, -0.01f},
                                  {0.150f, -0.325f, 0.72f, 0.040f, 0.05f, -0.03f}, {0.285f, -0.27f, 0.52f, 0.036f, 0.02f, -0.07f}};
    for (const Tube& t : tubes) {
        const V3 a(t.x, t.top, t.z), b(t.x + t.sway * t.l, t.top - t.l, t.z), k = norm(b - a);
        s.add(2, (a + b) * 0.5f, t.l * 0.5f + 0.06f, [a, b, k, t](V3 p) {
            const float h = dot(p - a, k), rr = len(p - a - k * h);
            float d = std::fabs(rr - t.r) - 0.0075f;
            d -= 0.006f * (band(h, 0.035f, 0.016f) + band(h, t.l - 0.030f, 0.016f) + 0.8f * band(h, 0.075f, 0.010f));
            // the lower end is cut aslant
            return smax(smax(d, -h, 0.01f), h - t.l + 0.5f * (dot(p - a, V3(1, 0, 0)) - (b.x - a.x) * h / t.l), 0.01f) * 0.85f;
        });
        part_rope(s, 3, {a + V3(-0.004f, 0.085f, 0.055f), a + V3(-0.012f, 0.03f, 0.048f), a + V3(-t.r * 0.5f, -0.035f, t.r), a + V3(t.r * 0.2f, -0.05f, t.r + 0.008f)}, 0.0105f, 14);
        part_rope(s, 3, {a + V3(-0.004f, 0.085f, 0.055f), a + V3(0.006f, 0.05f, 0.0f), a + V3(t.r * 0.6f, -0.03f, -t.r * 0.6f)}, 0.0105f, 14);
    }
    // the cord it hangs by
    part_rope(s, 3, {V3(-0.055f, 0.155f, 0.035f), V3(-0.07f, 0.235f, 0.01f), V3(-0.055f, 0.36f, 0.0f), V3(0.035f, 0.435f, 0.0f), V3(0.10f, 0.36f, 0.0f), V3(0.075f, 0.235f, 0.01f), V3(0.055f, 0.155f, 0.035f)}, 0.0185f, 9);
    s.material = [](int m, V3 p, V3, float cav) {
        if (m == 1) {
            Mat b; const float g = fbm(p * 6.0f, 5), f = fbm(p * 40.0f, 3), r = hyp(p.x, p.y - 0.20f);
            b.base = mix(V3(0.95f, 0.91f, 0.82f), V3(0.74f, 0.60f, 0.47f), step01(0.42f, 0.66f, g));
            b.base = b.base * (0.80f + 0.25f * std::cos(r * 62.0f + 5 * g)) * (0.72f + 0.5f * f);  // the years' rings
            b.base = mix(b.base, V3(0.10f, 0.085f, 0.07f), step01(0.60f, 0.28f, cav) * 0.9f);
            b.rough = 0.42f; b.bump = 0.5f; b.bump_scale = 34;
            return b;
        }
        if (m == 2) {
            Mat b = bronze(p, cav, V3(0.97f, 0.98f, 1.0f), V3(0.20f, 0.22f, 0.26f), 0);
            b.rough *= 0.80f; b.bump = 0.16f;
            return b;
        }
        return hemp(p, cav, V3(0.17f, 0.25f, 0.40f));
    };
    auto pose = s.pose;
    s.glow = [pose](V3 w) {  // a pale breath of light where the tubes ring
        const V3 p = pose(w);
        V3 sum(0.0f);
        for (const Tube& t : tubes) {
            const V3 e(t.x + t.sway * t.l, t.top - t.l - 0.02f, t.z);
            const V3 q = (p - e) * V3(1, 0.72f, 1);
            const float r = len(q);
            if (r > 0.15f) continue;
            sum = sum + V3(0.20f, 0.42f, 0.80f) * (std::pow(step01(0.15f, 0.0f, r), 1.8f) * step01(0.42f, 0.74f, fbm(p * V3(17, 6, 17), 4)) * 1.25f);
        }
        return sum;
    };
    s.zoom = 0.92f;
    return s;
}

// ---------------------------------------------------------------- the Baleful Tocsin (invade)
// Black iron with eight sides and thorns, split from the lip up; what is inside is red.
float jag(float y) {  // the crack's line: straight pieces that turn
    static const float k[8][2] = {{-0.50f, 0.06f}, {-0.33f, 0.015f}, {-0.24f, 0.075f}, {-0.10f, -0.035f}, {-0.02f, 0.030f}, {0.09f, -0.040f}, {0.16f, 0.005f}, {0.27f, -0.050f}};
    for (int i = 0; i < 7; ++i) if (y < k[i + 1][0]) return mix(k[i][1], k[i + 1][1], clamp01((y - k[i][0]) / (k[i + 1][0] - k[i][0])));
    return k[7][1];
}
Scene baleful_tocsin() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(-0.02f, -0.13f, 0), -0.20f), 0.10f), 0.12f); };
    auto pr = std::make_shared<Profile>(std::vector<std::pair<float, float>>{{0.01f, 0.45f}, {0.19f, 0.43f}, {0.275f, 0.35f}, {0.30f, 0.20f}, {0.325f, 0.0f},
                                         {0.375f, -0.18f}, {0.455f, -0.32f}, {0.50f, -0.40f}}, 0.030f, 0.046f);
    s.add(1, V3(0, 0.0f, 0), 0.74f, [pr](V3 p) {
        // eight sides: the radius is measured across the flats
        const float a = std::atan2(p.x, p.z), seg = kPi / 4, f = a - seg * std::floor(a / seg + 0.5f);
        const float r0 = hyp(p.x, p.z);
        { const float away = pr->d(r0, p.y); if (away > 0.12f) return (away - 0.06f) * 0.9f; }
        const float r = mix(r0, r0 * std::cos(f) * 1.035f, 0.85f);
        float d = pr->d(r, p.y);
        if (d < 0.06f && r > pr->radius_at(p.y)) {
            d -= 0.016f * (band(p.y, 0.30f, 0.022f) + band(p.y, -0.24f, 0.030f)) + 0.011f * step01(0.030f, 0.010f, std::fabs(std::fabs(f) - seg * 0.5f) * r0);
            // scratched runes between the bands
            const float cell = a * 16 / (2 * kPi), id = std::floor(cell), u = frac(cell) - 0.5f, v = (p.y - 0.03f) / 0.14f;
            if (std::fabs(v) < 1) {
                const float h1 = hashf(static_cast<int>(id), 1, 0), h2 = hashf(static_cast<int>(id), 2, 0), h3 = hashf(static_cast<int>(id), 3, 0);
                float g = std::fabs(u - 0.18f * (h1 - 0.5f));
                g = std::min(g, std::max(std::fabs(u + (v - h2 + 0.3f) * 0.45f), std::fabs(v - h2 + 0.4f) - 0.45f));
                g = std::min(g, std::max(std::fabs(u - (v + h3 - 0.4f) * 0.5f), std::fabs(v + h3 - 0.5f) - 0.4f));
                d += 0.012f * step01(0.07f, 0.02f, g) * step01(1.0f, 0.9f, std::fabs(v));
            }
        }
        d -= 0.020f * (fbm(p * 6.0f, 4) - 0.5f);
        // the split
        const float up = step01(-0.46f, 0.30f, p.y), w = 0.062f * std::pow(1 - up, 0.9f);
        if (p.z > 0) {
            const float c = std::fabs(p.x - jag(p.y)) - w - 0.012f * (noise(p * 30.0f) - 0.3f);
            const float c2 = std::fabs(p.x - 0.070f - 0.62f * (p.y + 0.25f) - 0.05f * (noise(V3(p.y * 16, 1, 1)) - 0.5f)) - 0.018f * step01(0.02f, -0.22f, p.y);
            if (p.y < 0.26f) d = smax(d, -std::max(c, p.y - 0.25f), 0.008f);
            if (p.y > -0.26f && p.y < 0.02f) d = smax(d, -std::max(c2, std::max(-p.y - 0.25f, p.y - 0.01f)), 0.006f);
        }
        return d * 0.62f;
    });
    // thorns about the lip and the crown
    for (int i = 0; i < 8; ++i) {
        const float a = kPi / 4 * (i + 0.5f), c = std::sin(a), z = std::cos(a);
        const V3 b(0.49f * c, -0.37f, 0.49f * z), t(0.70f * c, -0.49f, 0.70f * z), m(0.585f * c, -0.385f, 0.585f * z);
        s.add(1, m, 0.17f, [b, m, t](V3 p) { return smin(sd_capsule(p, b, m, 0.048f, 0.027f), sd_capsule(p, m, t, 0.027f, 0.003f), 0.02f) * 0.9f; });
        const V3 b2(0.20f * c, 0.42f, 0.20f * z), t2(0.31f * c, 0.65f, 0.31f * z);
        s.add(1, (b2 + t2) * 0.5f, 0.16f, [b2, t2](V3 p) { return sd_capsule(p, b2, t2, 0.034f, 0.003f) * 0.9f; });
    }
    s.add(1, V3(0, 0.53f, 0), 0.20f, [](V3 p) {
        const V3 q = p - V3(0, 0.555f, 0);
        return smin(sd_capsule(p, V3(0, 0.43f, 0), V3(0, 0.48f, 0), 0.085f, 0.05f), hyp(hyp(q.x, q.y) - 0.075f, q.z) - 0.025f, 0.04f) * 0.9f;
    });
    // the chain
    const Curve path({V3(0.0f, 0.60f, 0.0f), V3(0.03f, 0.76f, 0.02f), V3(0.16f, 0.89f, 0.03f), V3(0.33f, 0.88f, 0.02f), V3(0.43f, 0.74f, 0.0f), V3(0.47f, 0.56f, 0.0f)}, 12);
    const float step = 0.088f; int n = 0;
    for (float at = 0.02f; at < path.length(); at += step, ++n) {
        size_t i = 0; while (i + 2 < path.p.size() && path.s[i + 1] < at) ++i;
        const V3 t = norm(path.p[i + 1] - path.p[i]), c = path.p[i] + t * (at - path.s[i]);
        const V3 u = n % 2 ? path.n[i] : path.b[i], w = cross(t, u);
        s.add(4, c, 0.075f, [c, t, u, w](V3 p) {
            const V3 q = p - c; const float x = dot(q, t), y = dot(q, u), z = dot(q, w);
            const float e = std::max(std::fabs(x) - 0.026f, 0.0f);
            return (hyp(hyp(e, y) - 0.031f, z) - 0.0125f) * 0.9f;
        });
    }
    // what burns inside
    s.add(3, V3(0, -0.06f, 0), 0.34f, [](V3 p) { return (len((p - V3(0, -0.06f, 0)) * V3(1, 0.62f, 1)) - 0.17f - 0.05f * (fbm(p * 7.0f, 4) - 0.5f)) * 0.6f; });
    s.lamp = V3(0, -0.06f, 0); s.lamp_r = 0.18f; s.lamp_c = V3(4.8f, 0.16f, 0.05f); s.lamp_mat = 3;
    s.material = [](int m, V3 p, V3, float cav) {
        if (m == 3) { Mat e; const float v = ridge(p * 7.0f, 4); e.base = V3(0.05f, 0.0f, 0.0f); e.emit = mix(V3(1.5f, 0.045f, 0.015f), V3(3.6f, 0.36f, 0.09f), step01(0.30f, 0.90f, v)); return e; }
        Mat b = iron(p, cav, V3(0.86f, 0.83f, 0.85f), V3(0.105f, 0.095f, 0.098f), m == 4 ? 0.6f : 0.36f);
        if (m == 1) {  // blood dried on it, in runs from above
            const float a = std::atan2(p.x, p.z);
            const float run = step01(0.74f, 0.84f, noise(V3(a * 7, p.y * 1.3f, 5.0f)) * 0.75f + 0.35f * fbm(p * 6.0f, 3));
            b.base = mix(b.base, V3(0.16f, 0.008f, 0.006f), run * 0.8f); b.metal = mix(b.metal, 0, run * 0.8f); b.rough = mix(b.rough, 0.28f, run * 0.8f);
        }
        return b;
    };
    auto pose = s.pose;
    s.glow = [pose](V3 w) {
        const V3 p = pose(w); const float r = len(p * V3(1, 0.7f, 1) - V3(0.02f, -0.12f, 0.36f));
        if (r > 0.30f) return V3(0.0f);
        return V3(1.7f, 0.05f, 0.02f) * (step01(0.30f, 0.0f, r) * (0.2f + 1.4f * step01(0.4f, 0.75f, fbm(p * V3(9, 5, 9) + V3(3.0f), 4))) * 1.1f);
    };
    s.zoom = 0.96f;
    return s;
}

// ---------------------------------------------------------------- the Vesper Bell (leave)
// Dark silver with a crescent, its mouth muffled in linen tied with a cord.
Scene vesper_bell() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(-0.02f, -0.13f, 0), 0.10f), 0.13f), 0.0f); };
    auto pr = std::make_shared<Profile>(std::vector<std::pair<float, float>>{{0.01f, 0.46f}, {0.17f, 0.44f}, {0.30f, 0.35f}, {0.355f, 0.20f}, {0.37f, 0.02f},
                                         {0.40f, -0.16f}, {0.46f, -0.29f}, {0.50f, -0.36f}}, 0.024f, 0.036f);
    s.add(1, V3(0, 0.03f, 0), 0.70f, [pr](V3 p) {
        const float r = hyp(p.x, p.z);
        float d = pr->d(r, p.y);
        if (d < 0.06f && r > pr->radius_at(p.y)) {
            d -= 0.011f * (band(p.y, 0.385f, 0.013f) + band(p.y, 0.350f, 0.010f) + band(p.y, 0.035f, 0.016f));
            // the crescent, and stars about the shoulder
            const float x = std::atan2(p.x, p.z) * 0.36f, y = p.y - 0.195f;
            const float moon = std::max(hyp(x, y) - 0.108f, 0.088f - hyp(x - 0.048f, y - 0.026f));
            d -= 0.017f * step01(0.006f, -0.010f, moon);
            const float a = std::atan2(p.x, p.z) * 14 / (2 * kPi), u = (frac(a + 0.5f) - 0.5f) * 0.16f, v = p.y - 0.30f;
            const float star = std::fabs(u) + std::fabs(v) - 0.017f;
            if (std::fabs(a) > 0.9f) d -= 0.009f * step01(0.004f, -0.006f, star);
        }
        return d * 0.72f;
    });
    s.add(1, V3(0, 0.56f, 0), 0.24f, [](V3 p) {
        const V3 q = p - V3(0, 0.585f, 0);
        return smin(sd_capsule(p, V3(0, 0.45f, 0), V3(0, 0.49f, 0), 0.10f, 0.06f), hyp(hyp(q.x, q.y) - 0.085f, q.z) - 0.026f, 0.05f) * 0.9f;
    });
    // the linen: about the lower half, gathered at the cord, ragged below
    s.add(2, V3(0, -0.24f, 0), 0.76f, [pr](V3 p) {
        const float r = hyp(p.x, p.z), a = std::atan2(p.x, p.z);
        { const float mid = p.y > -0.355f ? pr->radius_at(std::min(p.y, 0.05f)) : 0.50f, away = std::fabs(r - mid - 0.06f) - 0.09f; if (away > 0.05f) return away * 0.6f; }
        const float down = clamp01((0.02f - p.y) / 0.55f), gather = std::fabs(p.y + 0.085f);
        const float n = fbm(V3(std::sin(a) * 2.2f, std::cos(a) * 2.2f, p.y * 1.6f + 7), 3);
        const float fold = std::sin(a * 11 + 5.5f * n + 2.2f * p.y) * 0.60f + std::sin(a * 23 + 9 * n - 3 * p.y) * 0.25f;
        const float wall = p.y > -0.36f ? pr->radius_at(std::max(p.y, -0.355f)) : 0.50f + 0.02f * down;
        const float R = wall + 0.052f + 0.036f * down + fold * (0.010f + 0.040f * down) - 0.024f * step01(0.075f, 0.0f, gather);
        const float hem = -0.50f - 0.055f * std::sin(a * 3 + 1.0f) - 0.10f * (fbm(V3(a * 5, 1.5f, 2.0f), 4) - 0.5f) - 0.045f * (noise(V3(a * 38, 0, 9)) - 0.5f);
        const float top = 0.018f + 0.030f * (fbm(V3(a * 4, 4.0f, 1.0f), 4) - 0.5f) + 0.022f * std::sin(a * 11 + 5 * n);
        return smax(std::fabs(r - R) - 0.011f, std::max(p.y - top, hem - p.y), 0.012f) * 0.55f;
    });
    // the cord that ties it, twice round, with two ends
    for (int k = 0; k < 2; ++k) {
        std::vector<V3> ring;
        const float y = -0.070f - 0.036f * k, R = 0.428f;
        for (int i = 0; i <= 16; ++i) { const float a = 2 * kPi * i / 16; ring.push_back({R * std::sin(a), y + 0.007f * std::sin(a * 3 + k), R * std::cos(a)}); }
        part_rope(s, 3, ring, 0.021f, 7);
    }
    s.add(3, V3(0.16f, -0.085f, 0.415f), 0.08f, [](V3 p) { return (len((p - V3(0.16f, -0.085f, 0.415f)) * V3(1, 0.85f, 1)) - 0.042f - 0.012f * noise(p * 40.0f)) * 0.8f; });
    part_rope(s, 3, {V3(0.16f, -0.09f, 0.44f), V3(0.13f, -0.17f, 0.49f), V3(0.145f, -0.29f, 0.545f), V3(0.12f, -0.38f, 0.585f)}, 0.019f, 8);
    part_rope(s, 3, {V3(0.17f, -0.09f, 0.44f), V3(0.215f, -0.15f, 0.48f), V3(0.225f, -0.23f, 0.52f), V3(0.245f, -0.31f, 0.55f)}, 0.019f, 8);
    part_fray(s, 3, V3(0.12f, -0.38f, 0.585f), V3(-0.05f, -1, 0.05f), 0.12f, 14, 0.0055f, 11);
    part_fray(s, 3, V3(0.245f, -0.31f, 0.55f), V3(0.10f, -1, 0.05f), 0.11f, 14, 0.0055f, 12);
    // the cord it hangs by
    part_rope(s, 3, {V3(0.0f, 0.60f, 0.06f), V3(-0.03f, 0.70f, 0.03f), V3(-0.11f, 0.83f, 0.0f), V3(-0.02f, 0.94f, 0.0f), V3(0.10f, 0.86f, 0.0f), V3(0.05f, 0.71f, -0.02f), V3(0.0f, 0.62f, -0.05f)}, 0.022f, 7);
    s.material = [](int m, V3 p, V3, float cav) {
        if (m == 1) {
            Mat b = bronze(p, cav, V3(0.66f, 0.71f, 0.86f), V3(0.07f, 0.08f, 0.12f), 0);
            const float x = std::atan2(p.x, p.z) * 0.36f, y = p.y - 0.195f;
            const float moon = std::max(hyp(x, y) - 0.108f, 0.088f - hyp(x - 0.048f, y - 0.026f));
            if (p.z > 0 && moon < 0.0f) { b.base = mix(b.base, V3(1.0f, 0.93f, 0.76f), 0.85f); b.rough = 0.26f; }
            return b;
        }
        if (m == 2) {
            Mat c; const float a = std::atan2(p.x, p.z), g = fbm(p * 5.0f, 5);
            const float weave = 0.86f + 0.14f * std::sin(a * 420) * std::sin(p.y * 900);
            c.base = mix(V3(0.60f, 0.55f, 0.62f), V3(0.34f, 0.29f, 0.37f), step01(0.38f, 0.66f, g)) * weave * (0.7f + 0.6f * fbm(p * 33.0f, 3));
            c.base = c.base * mix(0.35f, 1.1f, clamp01(cav * 1.25f));
            c.base = mix(c.base, V3(0.10f, 0.075f, 0.075f), step01(-0.38f, -0.56f, p.y + 0.05f * g) * 0.65f);  // soiled at the hem
            c.rough = 0.95f; c.bump = 0.5f; c.bump_scale = 70; c.sheen = 0.12f;
            return c;
        }
        return hemp(p, cav, V3(0.30f, 0.24f, 0.20f));
    };
    s.zoom = 0.99f;
    return s;
}
