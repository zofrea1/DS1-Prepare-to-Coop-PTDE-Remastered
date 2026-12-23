// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The Death Knell and the Vigil Soapstone (as Dark Souls 1's edition draws them, now modelled), the Ominous Tome, the
// Crimson Blossom and Bloody Mary.
#pragma once

// ---------------------------------------------------------------- ribbons: feathers and petals
struct Ribbon {
    Curve c;
    float w;           // half the width at its widest
    float thick, cup;  // the cup: how far the sides rise
    float wave, k;     // the edge's waves
    float seed;
    int kind;          // 0 feather, 1 petal
    float half(float t) const {  // half the width along it (t 0..1)
        if (kind == 0) return w * std::pow(std::max(0.0f, std::sin(kPi * clamp01(0.10f + 0.88f * t))), 0.55f) * step01(0.04f, 0.20f, t);
        return w * std::pow(std::max(0.0f, std::sin(kPi * std::pow(clamp01(t), 0.80f))), 0.70f) + 0.006f * (1 - t);
    }
    float d(V3 p, float* t, float* v) const {
        float s, u, vv;
        const float dist = c.near_at(p, &s, &u, &vv);
        *t = s / c.length();
        if (dist > w * 1.6f + 0.05f) { *v = 2; return (dist - w * 1.25f) * 0.62f; }
        float h = half(*t);
        if (kind == 0) h *= 0.84f + 0.16f * noise(V3(s * 95 + (vv > 0 ? 40 : 0), seed, 0)) - 0.35f * step01(0.80f, 0.86f, noise(V3(s * 17 + (vv > 0 ? 9 : 0), seed, 3)));
        else h *= 0.93f + 0.14f * noise(V3(s * 26 + (vv > 0 ? 40 : 0), seed, 1));
        const float q = vv / std::max(0.02f, w);
        const float mid = cup * q * q + wave * std::sin(s * k + seed * 3 + (vv > 0 ? 1.3f : 0)) * q * q;
        *v = vv / std::max(0.004f, h);
        float tk = thick;
        if (kind == 0) tk += 0.0022f * std::sin((s - std::fabs(vv) * 1.1f) * 230) * step01(0.0f, 0.3f, std::fabs(*v));
        float m = hyp(std::max(std::fabs(vv) - h, 0.0f), std::max(std::fabs(u - mid) - tk, 0.0f));
        if (m == 0) m = std::max(std::fabs(u - mid) - tk, std::fabs(vv) - h);
        if (kind == 0) m = std::min(m, hyp(u, vv) - mix(0.013f, 0.004f, *t));  // the quill
        const float past = dist * dist - u * u - vv * vv;  // beyond an end: along the curve's direction
        if ((*t <= 0.0f || *t >= 1.0f) && past > 1e-7f) m = hyp(std::max(m, 0.0f), std::sqrt(past));
        return m * 0.62f;
    }
};
using Ribbons = std::shared_ptr<std::vector<Ribbon>>;
void part_ribbon(Scene& s, int mat, const Ribbons& all, Ribbon r) {
    all->push_back(std::move(r));
    const size_t i = all->size() - 1;
    const Ribbon& q = (*all)[i];
    s.add(mat, q.c.c, q.c.r + q.w + 0.03f, [all, i](V3 p) { float t, v; return (*all)[i].d(p, &t, &v); });
}
const Ribbon* ribbon_at(const Ribbons& all, V3 p, float* t, float* v) {
    float best = 1e9f; const Ribbon* r = nullptr;
    for (const Ribbon& q : *all) {
        if (len(p - q.c.c) > q.c.r + q.w + 0.05f) continue;
        float a, b; const float d = q.d(p, &a, &b);
        if (d < best) { best = d; r = &q; *t = a; *v = b; }
    }
    return r;
}
// A feather that hangs from `at`, `lean` to the side, its face towards the eye.
Ribbon feather(V3 at, V3 tip, float bow, float w, float seed) {
    const V3 d = tip - at, side = norm(cross(d, V3(0, 0, 1)));
    Ribbon r{Curve({at, at + d * 0.35f + side * (bow * 0.8f) + V3(0, 0, 0.02f), at + d * 0.70f + side * bow + V3(0, 0, 0.035f), tip}, 9), w, 0.0055f, 0.020f, 0.0f, 0.0f, seed, 0};
    // the frame's first axis is the face's normal: turned towards the eye
    for (size_t i = 0; i < r.c.p.size(); ++i) {
        const V3 t = norm(i + 1 < r.c.p.size() ? r.c.p[i + 1] - r.c.p[i] : r.c.p[i] - r.c.p[i - 1]);
        const V3 z = norm(V3(0.35f * std::sin(seed * 5), 0.25f, 1));
        r.c.n[i] = norm(z - t * dot(z, t)); r.c.b[i] = cross(t, r.c.n[i]);
    }
    return r;
}
Mat feather_mat(const Ribbon* r, float t, float v, V3 p, float cav) {
    Mat m; m.rough = 0.62f; m.sheen = 0.15f;
    const float bars = std::sin((t * 7.2f - std::fabs(v) * 0.55f + 0.25f * fbm(p * 11.0f, 3)) * 2 * kPi);
    m.base = mix(V3(0.055f, 0.048f, 0.045f), V3(0.66f, 0.62f, 0.55f), step01(-0.15f, 0.25f, bars));
    if (r && std::fabs(v) < 0.10f) m.base = V3(0.42f, 0.33f, 0.22f);
    m.base = m.base * (0.65f + 0.6f * fbm(p * 45.0f, 3)) * mix(0.45f, 1.1f, cav);
    m.bump = 0.3f; m.bump_scale = 90;
    return m;
}

// ---------------------------------------------------------------- the Death Knell
// An old round iron bell on a cord, with a tail of barred feathers.
Scene death_knell() {
    Scene s;
    auto rs = std::make_shared<std::vector<Ribbon>>(); rs->reserve(16);
    const V3 c(0.17f, -0.16f, 0);
    auto turn = [c](V3 p) { return rot_y(rot_x(rot_z(p - c, 0.22f), 0.42f), 0.20f); };
    s.add(1, c, 0.60f, [turn](V3 p) {
        const V3 q = turn(p);
        const float r = len(q);
        float d = std::fabs(r - 0.415f) - 0.022f;
        if (r > 0.50f) return d - 0.045f;
        const float lip = std::fabs(q.y + 0.01f);
        if (r > 0.40f) d -= 0.020f * step01(0.062f, 0.048f, lip) - 0.014f * step01(0.014f, 0.004f, lip) + 0.010f * (band(q.y, 0.20f, 0.014f) + band(q.y, 0.235f, 0.010f));
        // the slit below, with a round eye at its end
        if (q.y < 0.0f) {
            const float slot = std::max(std::fabs(q.x) - 0.026f, q.y + 0.145f);
            const float eye = hyp(q.x, q.y + 0.145f) - 0.072f;
            const float hole = q.z > 0 ? std::min(slot, eye) : slot;
            d = smax(d, -hole, 0.018f);
        }
        d -= 0.018f * (fbm(q * 7.0f, 4) - 0.5f);
        return d * 0.75f;
    });
    s.add(2, c + V3(0.02f, -0.22f, 0.05f), 0.16f, [c](V3 p) { return len(p - c - V3(0.02f, -0.22f, 0.05f)) - 0.13f; });
    s.add(1, c + V3(0.09f, 0.42f, -0.19f), 0.17f, [turn](V3 p) {
        const V3 q = turn(p) - V3(0, 0.475f, 0);
        return smin(hyp(hyp(q.x, q.y) - 0.068f, q.z) - 0.022f, sd_capsule(q, V3(0, -0.09f, 0), V3(0, -0.06f, 0), 0.07f, 0.045f), 0.04f) * 0.9f;
    });
    // the cord: through the loop, up and over, then down to the feathers
    const V3 l = c + V3(0.10f, 0.445f, -0.19f), knot(-0.40f, 0.10f, 0.06f);
    part_rope(s, 3, {l + V3(0.02f, 0.03f, -0.09f), l + V3(0.02f, 0.045f, 0.0f), l + V3(0.01f, 0.09f, 0.07f), l + V3(-0.05f, 0.27f, 0.05f), l + V3(-0.22f, 0.41f, 0.03f), l + V3(-0.42f, 0.33f, 0.03f),
                     l + V3(-0.56f, 0.10f, 0.05f), knot + V3(0.03f, 0.12f, 0.0f), knot}, 0.032f, 5);
    for (int k = 0; k < 4; ++k) {  // the winding above the feathers
        std::vector<V3> g; const V3 at = knot + V3(0.012f * (k - 1), 0.052f * (k - 1.4f), 0);
        for (int i = 0; i <= 10; ++i) { const float a = 2 * kPi * i / 10; g.push_back(at + V3(0.050f * std::cos(a), 0.012f * std::sin(a + 1), 0.050f * std::sin(a))); }
        part_rope(s, 3, g, 0.019f, 9);
    }
    const struct { float x, y, bow, w; } f[8] = {{-0.76f, -0.18f, 0.05f, 0.062f}, {-0.73f, -0.42f, 0.05f, 0.066f}, {-0.62f, -0.60f, 0.04f, 0.070f}, {-0.46f, -0.73f, 0.02f, 0.072f},
                                                  {-0.30f, -0.70f, -0.03f, 0.068f}, {-0.17f, -0.55f, -0.05f, 0.060f}, {-0.56f, -0.36f, 0.05f, 0.056f}, {-0.36f, -0.42f, -0.02f, 0.056f}};
    for (int i = 0; i < 8; ++i) part_ribbon(s, 4, rs, feather(knot + V3(0.012f * (i % 3 - 1), -0.05f, i < 6 ? -0.012f * (i % 2) : 0.045f), V3(f[i].x, f[i].y, i < 6 ? -0.03f * (i % 2) : 0.08f), f[i].bow, f[i].w, i + 1.0f));
    s.material = [rs](int m, V3 p, V3, float cav) {
        if (m == 1) return iron(p, cav, V3(0.74f, 0.70f, 0.64f), V3(0.085f, 0.077f, 0.070f), 0.42f);
        if (m == 2) { Mat b; b.base = V3(0.02f); return b; }
        if (m == 3) return hemp(p, cav, V3(0.42f, 0.29f, 0.17f));
        float t = 0, v = 0; const Ribbon* r = ribbon_at(rs, p, &t, &v);
        return feather_mat(r, t, v, p, cav);
    };
    s.zoom = 0.98f;
    return s;
}

// ---------------------------------------------------------------- the Vigil Soapstone
struct Facet { V3 n; float d; };
float sd_stone(V3 p) {
    static const std::vector<Facet> f = [] {
        std::vector<Facet> k; Rng r(77);
        for (int i = 0; i < 7; ++i) { const float a = 2 * kPi * (i + 0.6f * (r.f() - 0.5f)) / 7; k.push_back({norm(V3(std::cos(a), 0.10f * (r.f() - 0.5f), 0.82f * std::sin(a))), 0.150f + 0.035f * r.f()}); }
        for (int i = 0; i < 5; ++i) { const float a = 2 * kPi * (i + 0.7f * (r.f() - 0.5f)) / 5; k.push_back({norm(V3(std::cos(a), -0.42f - 0.25f * r.f(), std::sin(a))), 0.300f + 0.03f * r.f()}); }
        for (int i = 0; i < 4; ++i) { const float a = 2 * kPi * (i + 0.7f * (r.f() - 0.5f)) / 4 + 0.5f; k.push_back({norm(V3(std::cos(a), 0.85f + 0.5f * r.f(), std::sin(a))), 0.440f + 0.05f * r.f()}); }
        return k;
    }();
    float d = -1e9f;
    for (const Facet& i : f) d = smax(d, dot(p, i.n) - i.d, 0.010f);
    if (d > 0.06f) return d - 0.03f;
    return d - 0.016f * (fbm(p * 9.0f, 4) - 0.5f) + 0.012f * step01(0.70f, 0.80f, ridge(p * 3.2f + V3(4.0f), 3));
}
Scene vigil_soapstone() {
    Scene s;
    auto rs = std::make_shared<std::vector<Ribbon>>(); rs->reserve(16);
    const float lean = -0.62f;
    auto own = [lean](V3 p) { return rot_y(rot_z(p - V3(0.10f, 0.03f, 0), -lean), 0.5f); };   // the stone's space
    auto out = [lean](V3 q) { return rot_z(rot_y(q, -0.5f), lean) + V3(0.10f, 0.03f, 0); };    // and back
    s.add(1, V3(0.10f, 0.03f, 0), 0.92f, [own](V3 p) { return sd_stone(own(p)) * 0.8f; });
    // cords laid on the stone: every place of a turn is drawn in until it touches
    auto wind = [&](float y0, float y1, float turns, float r) {
        std::vector<V3> g; const int n = static_cast<int>(turns * 12);
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / n, a = 2 * kPi * turns * t, y = mix(y0, y1, t) + 0.018f * std::sin(a * 1.5f);
            float R = 0.45f; while (R > 0.02f && sd_stone(V3(R * std::cos(a), y, R * std::sin(a))) > r * 0.75f) R -= 0.004f;
            g.push_back(out(V3(R * std::cos(a), y, R * std::sin(a))));
        }
        part_rope(s, 3, g, r, 8);
        return g;
    };
    wind(0.10f, 0.40f, 4.0f, 0.021f);
    wind(0.36f, 0.13f, 3.0f, 0.019f);
    const auto low = wind(0.045f, 0.12f, 2.0f, 0.020f);
    // the end that hangs, with the feathers
    V3 from = low[0]; for (const V3& q : low) if (q.x - q.z * 0.3f < from.x - from.z * 0.3f) from = q;
    const V3 knot(-0.44f, -0.06f, 0.10f);
    part_rope(s, 3, {from, from + V3(-0.09f, 0.05f, 0.05f), (from + knot) * 0.5f + V3(-0.02f, 0.06f, 0.05f), knot + V3(0.01f, 0.06f, 0), knot + V3(0, -0.03f, 0)}, 0.022f, 7);
    for (int k = 0; k < 3; ++k) {
        std::vector<V3> g; const V3 at = knot + V3(0, 0.038f * (k - 1), 0);
        for (int i = 0; i <= 10; ++i) { const float a = 2 * kPi * i / 10; g.push_back(at + V3(0.036f * std::cos(a), 0.010f * std::sin(a + 1), 0.036f * std::sin(a))); }
        part_rope(s, 3, g, 0.015f, 10);
    }
    const struct { float x, y, bow, w; } f[5] = {{-0.76f, -0.40f, 0.05f, 0.056f}, {-0.66f, -0.60f, 0.03f, 0.060f}, {-0.50f, -0.70f, 0.01f, 0.062f}, {-0.34f, -0.62f, -0.03f, 0.056f}, {-0.55f, -0.42f, 0.02f, 0.048f}};
    for (int i = 0; i < 5; ++i) part_ribbon(s, 4, rs, feather(knot + V3(0.010f * (i % 3 - 1), -0.03f, i < 4 ? -0.012f * (i % 2) : 0.035f), V3(f[i].x, f[i].y, i < 4 ? 0.06f - 0.03f * (i % 2) : 0.13f), f[i].bow, f[i].w, i + 11.0f));
    s.material = [rs, own](int m, V3 p, V3, float cav) {
        if (m == 1) {
            const V3 q = own(p); Mat b; const float g = fbm(q * 5.0f, 5), v = ridge(q * 4.0f + V3(7.0f), 4);
            b.base = mix(V3(0.80f, 0.77f, 0.69f), V3(0.50f, 0.43f, 0.30f), step01(0.40f, 0.66f, g));
            b.base = mix(b.base, V3(0.46f, 0.36f, 0.22f), step01(0.72f, 0.92f, v) * 0.6f);
            b.base = b.base * (0.80f + 0.35f * fbm(q * 40.0f, 3)) * mix(0.55f, 1.08f, cav);
            b.rough = 0.48f; b.bump = 0.35f; b.bump_scale = 24;
            return b;
        }
        if (m == 3) return hemp(p, cav, V3(0.38f, 0.255f, 0.145f));
        float t = 0, v = 0; const Ribbon* r = ribbon_at(rs, p, &t, &v);
        return feather_mat(r, t, v, p, cav);
    };
    s.zoom = 1.02f;
    return s;
}

// ---------------------------------------------------------------- the Ominous Tome (rules)
// Loose pages between boards, laced at the back; the first one shows the rite.
float ink(float x, float z, float* red) {  // 0..1; the page is x -0.34..0.34, z -0.46 (away) .. 0.46
    float k = 0; *red = 0;
    const float cx = x - 0.02f, cz = z + 0.115f, r = hyp(cx, cz), a = std::atan2(cx, -cz);
    auto line = [](float d, float w) { return step01(w, w * 0.35f, std::fabs(d)); };
    float c = std::max(line(r - 0.225f, 0.0075f), line(r - 0.180f, 0.0055f));
    if (r > 0.185f && r < 0.220f) {  // signs between the rings
        const float n = a * 22 / (2 * kPi), id = std::floor(n), u = frac(n) - 0.5f, v = (r - 0.2025f) / 0.014f;
        const float h = hashf(static_cast<int>(id), 7, 1), g = hashf(static_cast<int>(id), 8, 1);
        c = std::max(c, step01(0.16f, 0.06f, std::fabs(u - 0.3f * (h - 0.5f))) * step01(1.1f, 0.9f, std::fabs(v)));
        c = std::max(c, step01(0.35f, 0.15f, std::fabs(v - (g - 0.5f))) * step01(0.40f, 0.30f, std::fabs(u)));
    }
    for (int i = 0; i < 3; ++i) {  // a triangle in the inner ring
        const float t = i * 2 * kPi / 3, d = cx * std::sin(t) - cz * std::cos(t) + 0.088f;
        if (r < 0.180f) c = std::max(c, line(d, 0.0055f));
    }
    // the eye, open
    const float up = hyp(cx, cz - 0.062f) - 0.105f, lo = hyp(cx, cz + 0.062f) - 0.105f, lid = std::max(up, lo);
    c = std::max(c, line(lid, 0.0065f));
    if (lid < 0) c = std::max(c, std::max(line(r - 0.030f, 0.0055f), step01(0.016f, 0.010f, r)));
    *red = c;
    // lines of writing, faded
    for (int i = 0; i < 7; ++i) {
        const float y = 0.165f + 0.040f * i, end = 0.27f - (i == 6 ? 0.25f : 0.05f * hashf(i, 5, 5));
        if (std::fabs(z - y) > 0.016f || x < -0.265f || x > end) continue;
        const float n = x * 62, id = std::floor(n), u = frac(n) - 0.5f, h = hashf(static_cast<int>(id), i, 9), g = hashf(static_cast<int>(id), i, 10);
        if (h < 0.16f) continue;
        const float v = (z - y) / 0.011f + 0.5f * (g - 0.5f);
        float q = step01(0.24f, 0.08f, std::fabs(u - 0.25f * (g - 0.5f) + 0.15f * v)) * step01(1.0f, 0.8f, std::fabs(v));
        q = std::max(q, step01(0.36f, 0.16f, std::fabs(v - 1.2f * (h - 0.6f))) * step01(0.46f, 0.36f, std::fabs(u)));
        k = std::max(k, q * 0.72f);
    }
    const float fade = 0.45f + 0.75f * fbm(V3(x * 6, 3, z * 6), 4);
    *red *= clamp01(fade * 1.15f);
    return k * clamp01(fade);
}
Scene ominous_tome() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(-0.02f, -0.12f, 0), 0.02f), -0.98f), 0.42f); };
    struct Leaf { float y, turn, dx, dz, curl, cut; };
    auto lf = std::make_shared<std::vector<Leaf>>(); Rng r(9);
    const int n = 13;
    for (int i = 0; i < n; ++i) lf->push_back({-0.10f + 0.0175f * i, i == n - 1 ? 0.03f : 0.17f * (r.f() - 0.5f), 0.05f * (r.f() - 0.5f), 0.05f * (r.f() - 0.5f), i == n - 1 ? 0.7f : r.f(), r.f() * 50});
    auto leaf_y = [](const Leaf& l, float x, float z) {  // the sheet is never flat
        const float e = std::max(0.0f, std::fabs(x) / 0.34f - 0.45f), f = std::max(0.0f, std::fabs(z) / 0.46f - 0.55f);
        return l.y + 0.020f * (fbm(V3(x * 3, l.cut, z * 3), 3) - 0.5f) + (x > 0 ? 0.13f : 0.02f) * l.curl * e * e + 0.16f * l.curl * (z > 0 ? 1.0f : 0.5f) * f * f * (x > 0 ? 1.0f : 0.4f);
    };
    for (int i = 0; i < n; ++i) {
        s.add(1 + (i == n - 1), V3(0, -0.06f + 0.0175f * i * 0.5f, 0), 0.70f, [lf, i, leaf_y](V3 p) {
            const Leaf& l = (*lf)[i];
            V3 q = rot_y(p - V3(l.dx, 0, l.dz), l.turn);
            const float away = std::max(std::fabs(q.y - l.y - 0.06f) - 0.13f, std::max(std::fabs(q.x) - 0.37f, std::fabs(q.z) - 0.49f));
            if (away > 0.02f) return away;
            const float edge = 0.022f * (fbm(V3(q.x * 9, l.cut, q.z * 9), 4) - 0.5f) + 0.030f * step01(0.66f, 0.80f, noise(V3(q.x * 8, l.cut, q.z * 8)));
            const float side = std::max(std::fabs(q.x) - 0.34f, std::fabs(q.z) - 0.46f) + edge;
            return smax(std::fabs(q.y - leaf_y(l, q.x, q.z)) - 0.0042f, side, 0.004f) * 0.62f;
        });
    }
    // the board below, and the lacing at the left
    s.add(3, V3(0, -0.135f, 0), 0.68f, [](V3 p) {
        const V3 q = p - V3(-0.01f, -0.140f, 0);
        const float away = sd_box(q, V3(0.40f, 0.035f, 0.52f)); if (away > 0.02f) return away;
        return (sd_box(q, V3(0.385f, 0.022f, 0.505f), 0.014f) - 0.010f * (fbm(p * 8.0f, 4) - 0.5f)) * 0.8f;
    });
    for (int k = 0; k < 4; ++k) {
        const float z = -0.36f + 0.24f * k;
        part_rope(s, 4, {V3(-0.20f, -0.17f, z), V3(-0.40f, -0.165f, z), V3(-0.425f, -0.03f, z + 0.01f), V3(-0.385f, 0.125f, z + 0.015f), V3(-0.27f, 0.145f, z + 0.03f), V3(-0.225f, 0.115f, z + 0.03f)}, 0.0145f, 11);
        if (k < 3) part_rope(s, 4, {V3(-0.225f, 0.12f, z + 0.03f), V3(-0.245f, 0.147f, z + 0.10f), V3(-0.27f, 0.147f, z + 0.18f), V3(-0.30f, 0.135f, z + 0.25f)}, 0.0145f, 11);
    }
    part_rope(s, 4, {V3(-0.225f, 0.12f, 0.39f), V3(-0.26f, 0.15f, 0.44f), V3(-0.20f, 0.13f, 0.53f), V3(-0.24f, -0.02f, 0.60f), V3(-0.20f, -0.12f, 0.64f)}, 0.0145f, 11);
    s.material = [lf](int m, V3 p, V3, float cav) {
        if (m == 3) {
            Mat b; b.base = mix(V3(0.17f, 0.10f, 0.065f), V3(0.05f, 0.033f, 0.028f), fbm(p * 7.0f, 5)) * (0.7f + 0.7f * fbm(p * 50.0f, 3)); b.rough = 0.55f; b.bump = 0.7f; b.bump_scale = 45; return b;
        }
        if (m == 4) return hemp(p, cav, V3(0.33f, 0.085f, 0.06f));
        Mat b; const float g = fbm(p * 5.0f + V3(p.y * 60, 0, 0), 5), f = fbm(p * V3(70, 40, 70), 3);
        b.base = mix(V3(0.70f, 0.58f, 0.40f), V3(0.40f, 0.28f, 0.15f), step01(0.36f, 0.68f, g)) * (0.72f + 0.45f * f);
        const float rim = std::max(std::fabs(p.x) / 0.34f, std::fabs(p.z) / 0.46f);
        b.base = mix(b.base, V3(0.16f, 0.09f, 0.045f), step01(0.80f, 1.02f, rim + 0.25f * (g - 0.5f)) * 0.85f);
        b.base = b.base * mix(0.45f, 1.08f, cav);
        b.rough = 0.8f; b.bump = 0.30f; b.bump_scale = 40; b.sheen = 0.08f;
        if (m == 2) {
            const Leaf& l = lf->back(); const V3 q = rot_y(p - V3(l.dx, 0, l.dz), l.turn);
            float red; const float k = ink(q.x, q.z, &red);
            b.base = mix(b.base, V3(0.075f, 0.045f, 0.03f), k);
            b.base = mix(b.base, V3(0.30f, 0.022f, 0.014f), red);
        }
        return b;
    };
    s.zoom = 1.12f;
    return s;
}

// ---------------------------------------------------------------- the Crimson Blossom
// It grows out of the Darksign: a ring of burnt matter that still smoulders.
Ribbon petal(V3 at, float az, float rise, float open, float l, float w, float cup, float wave, float seed) {
    // from `at`, first up by `rise` (radians over the level), then bent outwards by `open`
    std::vector<V3> k; V3 p = at; const V3 o(std::sin(az), 0, std::cos(az)); const int n = 5;
    for (int i = 0; i <= n; ++i) {
        k.push_back(p);
        const float e = rise - open * std::pow((i + 0.5f) / n, 1.3f);
        p = p + (o * std::cos(e) + V3(0, std::sin(e), 0)) * (l / n);
    }
    Ribbon r{Curve(k, 5), w, 0.0060f, cup, wave, 34, seed, 1};
    const V3 side(std::cos(az), 0, -std::sin(az));
    for (size_t i = 0; i < r.c.p.size(); ++i) {
        const V3 t = norm(i + 1 < r.c.p.size() ? r.c.p[i + 1] - r.c.p[i] : r.c.p[i] - r.c.p[i - 1]);
        r.c.b[i] = side; r.c.n[i] = cross(side, t);
        if (r.c.n[i].y * std::cos(rise) + dot(r.c.n[i], o) * -std::sin(rise) < 0) r.c.n[i] = -r.c.n[i];  // the inner face
    }
    return r;
}
Scene crimson_blossom() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(p - V3(0.0f, -0.02f, 0), -0.55f), 0.2f); };
    auto rs = std::make_shared<std::vector<Ribbon>>(); rs->reserve(40);
    const V3 at(0, -0.02f, 0);
    Rng r(4);
    for (int i = 0; i < 8; ++i) part_ribbon(s, 1, rs, petal(at, 2 * kPi * (i + 0.12f * r.f()) / 8, 0.50f, 0.75f + 0.25f * r.f(), 0.66f, 0.165f, 0.055f, 0.018f, i + 1.0f));
    for (int i = 0; i < 7; ++i) part_ribbon(s, 1, rs, petal(at + V3(0, 0.02f, 0), 2 * kPi * (i + 0.35f + 0.12f * r.f()) / 7, 0.95f, 0.60f + 0.2f * r.f(), 0.55f, 0.145f, 0.060f, 0.014f, i + 20.0f));
    for (int i = 0; i < 6; ++i) part_ribbon(s, 1, rs, petal(at + V3(0, 0.03f, 0), 2 * kPi * (i + 0.15f * r.f()) / 6, 1.30f, 0.35f + 0.2f * r.f(), 0.43f, 0.115f, 0.060f, 0.010f, i + 40.0f));
    for (int i = 0; i < 16; ++i) {  // its heart
        const float a = 2 * kPi * i / 16 + r.f(), q = 0.05f + 0.05f * r.f();
        const V3 b = at + V3(0, 0.03f, 0), t = b + V3(q * std::sin(a), 0.24f + 0.05f * r.f(), q * std::cos(a));
        s.add(3, (b + t) * 0.5f, 0.17f, [b, t](V3 p) { return std::min(sd_capsule(p, b, t, 0.005f, 0.004f), len(p - t) - 0.013f) * 0.9f; });
    }
    s.add(2, at + V3(0, -0.12f, 0), 0.22f, [at](V3 p) { return smin(sd_capsule(p, at + V3(0, 0.0f, 0), at + V3(0, -0.22f, 0), 0.060f, 0.034f), len(p - at) - 0.075f, 0.05f) * 0.85f; });
    // the ring, and the roots that hold it
    s.add(4, V3(0, -0.36f, 0), 0.72f, [](V3 p) { const V3 q = p - V3(0, -0.36f, 0); const float away = sd_torus(q, 0.56f, 0.075f); if (away > 0.02f) return away; return (sd_torus(q, 0.56f, 0.046f) - 0.045f * (fbm(p * 9.0f, 4) - 0.5f)) * 0.7f; });
    for (int i = 0; i < 9; ++i) {
        const float a = 2 * kPi * (i + 0.5f * r.f()) / 9, b = a + 0.5f * (r.f() - 0.5f), c = b + 0.6f * (r.f() - 0.5f);
        auto g = std::make_shared<Curve>(std::vector<V3>{at + V3(0, -0.18f, 0), V3(0.17f * std::sin(a), -0.27f, 0.17f * std::cos(a)), V3(0.36f * std::sin(b), -0.27f - 0.04f * r.f(), 0.36f * std::cos(b)),
                                                          V3(0.55f * std::sin(b), -0.295f, 0.55f * std::cos(b)), V3(0.63f * std::sin(c), -0.36f, 0.63f * std::cos(c)), V3(0.60f * std::sin(c + 0.15f), -0.43f, 0.60f * std::cos(c + 0.15f))}, 6);
        s.add(2, g->c, g->r + 0.05f, [g](V3 p) { float q, u, v; const float d = g->near_at(p, &q, &u, &v); return (d - mix(0.030f, 0.007f, q / g->length()) - 0.012f * (noise(p * 24.0f) - 0.5f)) * 0.75f; });
    }
    s.material = [rs](int m, V3 p, V3, float cav) {
        if (m == 1) {
            float t = 0, v = 0; ribbon_at(rs, p, &t, &v);
            Mat b; const float vein = std::fabs(std::sin(v * 9 + 1.5f * fbm(p * 8.0f, 3))) , g = fbm(p * 12.0f, 4);
            b.base = mix(V3(0.66f, 0.020f, 0.022f), V3(0.24f, 0.004f, 0.010f), step01(0.3f, 0.75f, g));
            b.base = b.base * (0.62f + 0.45f * std::pow(vein, 0.6f));
            b.base = mix(V3(0.045f, 0.004f, 0.006f), b.base, step01(0.05f, 0.42f, t));
            b.base = mix(b.base, V3(0.85f, 0.10f, 0.07f), step01(0.80f, 1.02f, std::max(std::fabs(v), t)) * 0.45f);
            b.base = b.base * mix(0.55f, 1.05f, cav);
            b.rough = 0.40f; b.sheen = 0.30f; b.bump = 0.22f; b.bump_scale = 36;
            return b;
        }
        if (m == 3) { Mat b; b.base = V3(0.62f, 0.33f, 0.07f); b.rough = 0.5f; return b; }
        Mat b; const float g = fbm(p * 20.0f, 4);
        b.base = mix(V3(0.10f, 0.075f, 0.065f), V3(0.025f, 0.020f, 0.020f), g); b.rough = 0.6f; b.bump = 0.9f; b.bump_scale = 28;
        if (m == 4) {
            const float v = ridge(p * 6.5f + V3(2.0f), 4), hot = step01(0.60f, 0.90f, v) * (0.35f + 0.65f * step01(0.4f, 0.6f, fbm(p * 3.0f, 3)));
            b.emit = mix(V3(0.7f, 0.07f, 0.01f), V3(5.0f, 1.7f, 0.25f), hot) * hot;
        }
        return b;
    };
    auto pose = s.pose;
    s.glow = [pose](V3 w) {  // small flames on the ring
        const V3 p = pose(w), q = p - V3(0, -0.36f, 0); const float r = hyp(q.x, q.z);
        if (std::fabs(r - 0.56f) > 0.12f || q.y < -0.03f || q.y > 0.20f) return V3(0.0f);
        const float a = std::atan2(q.x, q.z), n = ridger(V3(std::sin(a) * 7, q.y * 6 - 4, std::cos(a) * 7), 4);
        const float d = clamp01(step01(0.10f, 0.0f, std::fabs(r - 0.56f)) * step01(0.19f, 0.0f, q.y) * 1.25f + n * 1.6f - 1.62f);
        return mix(V3(2.2f, 0.35f, 0.03f), V3(5.0f, 2.0f, 0.28f), d) * (d * 5.5f);
    };
    s.zoom = 1.12f;
    return s;
}

// ---------------------------------------------------------------- Bloody Mary
// A spider lily, wet, that drips.
Scene bloody_mary() {
    Scene s;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(0.02f, 0.03f, 0), -0.12f), -0.42f), 0.15f); };
    auto rs = std::make_shared<std::vector<Ribbon>>(); rs->reserve(40);
    const V3 at(0, 0.12f, 0);
    Rng r(21);
    std::vector<V3> tips;
    for (int i = 0; i < 14; ++i) {
        const float a = 2 * kPi * (i + 0.35f * (r.f() - 0.5f)) / 14;
        part_ribbon(s, 1, rs, petal(at + V3(0, i % 2 ? 0.02f : 0.0f, 0), a, (i % 2 ? 1.25f : 0.85f) + 0.12f * r.f(), 2.9f + 0.8f * r.f(), 0.88f + 0.14f * r.f(), 0.082f, 0.030f, 0.026f, i + 1.0f));
        tips.push_back(rs->back().c.p[rs->back().c.p.size() * 6 / 10]);
    }
    for (int i = 0; i < 18; ++i) {  // the long threads
        const float a = 2 * kPi * (i + 0.6f * r.f()) / 18, l = 0.60f + 0.14f * r.f(), up = 0.28f + 0.30f * r.f();
        const V3 o(std::sin(a), 0, std::cos(a));
        auto g = std::make_shared<Curve>(std::vector<V3>{at, at + o * (l * 0.35f) + V3(0, 0.05f, 0), at + o * (l * 0.80f) + V3(0, 0.06f + 0.24f * up, 0), at + o * (l * 1.10f) + V3(0, 0.08f + up * 0.62f, 0), at + o * (l * 1.17f) + V3(0, 0.10f + up * 0.98f, 0)}, 6);
        const V3 e = g->p.back(), t = norm(e - g->p[g->p.size() - 2]);
        s.add(2, g->c, g->r + 0.03f, [g](V3 p) { float q, u, v; return (g->near_at(p, &q, &u, &v) - mix(0.0085f, 0.0050f, q / g->length())) * 0.85f; });
        const V3 x = norm(cross(t, V3(0.3f, 0.2f, 1)));
        s.add(3, e, 0.05f, [e, x](V3 p) { return sd_capsule(p, e - x * 0.017f, e + x * 0.017f, 0.0105f, 0.0080f); });
    }
    // the stem
    auto st = std::make_shared<Curve>(std::vector<V3>{at + V3(0, 0.02f, 0), V3(-0.01f, -0.20f, 0), V3(0.02f, -0.46f, 0.0f), V3(-0.015f, -0.74f, 0)}, 8);
    s.add(4, st->c, st->r + 0.07f, [st, at](V3 p) { float q, u, v; const float d = st->near_at(p, &q, &u, &v); return smin(d - 0.030f - 0.006f * (noise(p * 14.0f) - 0.5f), len((p - at) * V3(1, 0.7f, 1)) - 0.050f, 0.05f) * 0.85f; });
    // blood: beads and falling drops
    for (int i = 0; i < 9; ++i) {
        const V3 b = tips[i * 3 % tips.size()] + V3(0, -0.02f, 0); const float l = 0.035f + 0.05f * r.f(), k = 0.022f + 0.012f * r.f();
        s.add(5, b + V3(0, -l * 0.5f, 0), l + 0.05f, [b, l, k](V3 p) { return smin(sd_capsule(p, b, b + V3(0, -l, 0), k * 0.35f, k), len(p - b) - k * 0.7f, 0.02f) * 0.9f; });
        if (i % 2 == 0) { const V3 f = b + V3(0, -l - 0.10f - 0.14f * r.f(), 0); s.add(5, f, 0.05f, [f, k](V3 p) { return smin(len(p - f) - k * 0.85f, len(p - f - V3(0, k * 1.3f, 0)) - k * 0.25f, 0.02f) * 0.9f; }); }
    }
    {   // a run of it down the stem
        const V3 b(0.012f, 0.03f, 0.022f);
        s.add(5, b + V3(0, -0.16f, 0), 0.24f, [b](V3 p) { return smin(sd_capsule(p, b, b + V3(0.004f, -0.30f, 0.004f), 0.012f, 0.009f), len(p - b - V3(0.004f, -0.31f, 0.006f)) - 0.018f, 0.02f) * 0.9f; });
    }
    s.material = [rs](int m, V3 p, V3, float cav) {
        Mat b;
        if (m == 1) {
            float t = 0, v = 0; ribbon_at(rs, p, &t, &v); const float g = fbm(p * 13.0f, 4);
            b.base = mix(V3(0.72f, 0.012f, 0.018f), V3(0.26f, 0.003f, 0.010f), step01(0.34f, 0.74f, g)) * (0.75f + 0.35f * std::fabs(std::sin(v * 7)));
            b.base = b.base * mix(0.6f, 1.05f, cav); b.rough = 0.24f; b.sheen = 0.22f; b.bump = 0.18f; b.bump_scale = 30;
            return b;
        }
        if (m == 2) { b.base = V3(0.62f, 0.035f, 0.04f); b.rough = 0.3f; return b; }
        if (m == 3) { b.base = V3(0.23f, 0.060f, 0.022f); b.rough = 0.6f; return b; }
        if (m == 4) { b.base = mix(V3(0.075f, 0.085f, 0.045f), V3(0.10f, 0.03f, 0.025f), fbm(p * 7.0f, 4)); b.rough = 0.4f; b.bump = 0.4f; return b; }
        b.base = V3(0.30f, 0.002f, 0.003f); b.rough = 0.10f; return b;
    };
    s.zoom = 0.98f;
    return s;
}
