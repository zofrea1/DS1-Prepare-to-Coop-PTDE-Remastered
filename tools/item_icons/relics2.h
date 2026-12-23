// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The Pilgrim's Lantern (join) and the Hearth Bell (host); relics.h has the other two and what they share.
#pragma once

// ---------------------------------------------------------------- the Pilgrim's Lantern (join)
// Six-sided and forged by hand, rusted through in places; the flame in it is pale and still.
Scene pilgrims_lantern() {
    Scene s;
    const V3 mid(0.0f, -0.05f, 0);
    s.pose = [mid](V3 p) { return rot_y(rot_x(rot_z(p - mid, 0.13f), 0.24f), 0.17f); };
    auto hex = [](V3 p) {  // the distance across the flats, and along the flat from its middle
        const float a = std::atan2(p.x, p.z), seg = kPi / 3, f = a - seg * std::floor(a / seg + 0.5f), r = hyp(p.x, p.z);
        return std::make_pair(r * std::cos(f), r * std::sin(f));
    };
    auto slab = [hex](V3 p, float r, float y, float h, float round) {
        const float q = hex(p).first - r + round, v = std::fabs(p.y - y) - h + round;
        return hyp(std::max(q, 0.0f), std::max(v, 0.0f)) + std::min(std::max(q, v), 0.0f) - round;
    };
    s.add(1, V3(0, -0.60f, 0), 0.50f, [slab](V3 p) {  // the foot
        float d = std::min(slab(p, 0.375f, -0.655f, 0.030f, 0.012f), slab(p, 0.325f, -0.605f, 0.030f, 0.010f));
        d = std::min(d, slab(p, 0.275f, -0.560f, 0.022f, 0.008f));
        if (d > 0.05f) return d - 0.02f;
        return (d - worn(p, 0.024f, 0.007f, 0.002f)) * 0.7f;
    });
    s.add(1, V3(0, -0.21f, 0), 0.56f, [hex](V3 p) {  // the corner posts, and a pointed arch in every side
        const auto h = hex(p); const float R = 0.292f;
        const float a = std::atan2(p.x, p.z), seg = kPi / 3, f = a - seg * std::floor(a / seg) - seg * 0.5f, r = hyp(p.x, p.z);
        const float x = r * std::sin(f), z = r * std::cos(f) - R * 1.1547f;
        float d = std::max(hyp(x, z) - 0.027f - 0.007f * (band(p.y, -0.500f, 0.020f) + band(p.y, 0.090f, 0.020f) + band(p.y, -0.150f, 0.016f)), std::fabs(p.y + 0.215f) - 0.36f);
        const float in = std::fabs(h.first - R), t = std::fabs(h.second), y0 = -0.110f, w = 0.118f, c = 0.075f;
        const float arch = p.y < y0 ? t - w : hyp(t + c, p.y - y0) - (w + c);               // < 0 where it is open
        const float plate = std::max(std::max(in - 0.011f, -arch), std::max(p.y - 0.140f, -0.545f - p.y)), rim = hyp(in * 0.8f, arch) - 0.0145f;
        d = std::min(d, std::max(std::min(plate, std::max(rim, -0.545f - p.y)), t - R * 0.577f));
        d = std::min(d, std::max(std::max(in - 0.022f, std::fabs(p.y + 0.525f) - 0.028f), t - R * 0.577f));
        if (d > 0.05f) return (d - 0.02f) * 0.8f;
        return (d - worn(p, 0.007f, 0.006f, 0.0020f)) * 0.62f;
    });
    for (int i = 0; i < 6; ++i) {  // a thorn at each corner of the eaves
        const float a = (i + 0.5f) * kPi / 3, q = 0.415f * 1.1547f;
        const V3 e(q * std::sin(a), 0.165f, q * std::cos(a)), t = e + V3(0.035f * std::sin(a), 0.085f, 0.035f * std::cos(a));
        s.add(1, e + V3(0, 0.035f, 0), 0.085f, [e, t](V3 p) { return (sd_capsule(p, e - V3(0, 0.012f, 0), t, 0.024f, 0.005f) - worn(p, 0.006f, 0.003f, 0.001f)) * 0.8f; });
    }
    auto roof = [](float y) {  // half across the flats at a height
        const float t = clamp01((y - 0.150f) / 0.315f);
        return mix(0.395f, 0.085f, std::pow(t, 0.62f)) + 0.025f * step01(0.12f, 0.0f, t);
    };
    s.add(1, V3(0, 0.30f, 0), 0.52f, [hex, roof](V3 p) {
        const auto h = hex(p);
        const float a = std::atan2(p.x, p.z), seg = kPi / 3, f = std::fabs(a - seg * std::floor(a / seg) - seg * 0.5f) * hyp(p.x, p.z);
        float d = (h.first - roof(p.y)) * 0.72f;
        d = std::max(d, -(h.first - roof(p.y) + 0.040f) * 0.72f);  // a shell
        const float ends = std::max(0.140f - p.y, p.y - 0.47f);
        if (std::max(d, ends) > 0.07f) return std::max(d, ends) - 0.03f;
        d -= 0.013f * step01(0.030f, 0.014f, f) + 0.012f * band(p.y, 0.170f, 0.018f);  // the hips and the eaves
        // a slot in every side, a cross above it: the smoke's way out
        const float x = h.second, y = p.y - 0.285f;
        const float slot = std::min(std::max(std::fabs(x) - 0.013f, std::fabs(y) - 0.046f), std::max(std::fabs(x) - 0.034f, std::fabs(y - 0.012f) - 0.011f));
        d = std::max(smax(d, -slot, 0.006f), ends);
        return (d - worn(p, 0.024f, 0.007f, 0.002f)) * 0.58f;
    });
    s.add(1, V3(0, 0.52f, 0), 0.22f, [](V3 p) {  // the cap, the knob and the eye for the ring
        const float r = hyp(p.x, p.z);
        float d = smin(sd_capsule(p, V3(0, 0.455f, 0), V3(0, 0.505f, 0), 0.105f, 0.060f), len(p - V3(0, 0.560f, 0)) - 0.050f, 0.03f);
        d = std::max(d, 0.44f - p.y) - 0.010f * band(p.y, 0.475f, 0.013f) * step01(0.05f, 0.09f, r);
        const V3 q = p - V3(0, 0.625f, 0);
        d = std::min(d, hyp(hyp(q.x, q.y) - 0.040f, q.z) - 0.0145f);
        return (d - worn(p, 0.010f, 0.005f, 0.0015f)) * 0.68f;
    });
    s.add(1, V3(-0.045f, 0.785f, 0.02f), 0.22f, [](V3 p) {  // the ring, fallen a little to the side
        const V3 q = rot_y(rot_z(p - V3(-0.045f, 0.785f, 0.02f), -0.28f), 0.10f);
        return (hyp(hyp(q.x, q.y) - 0.150f, q.z) - 0.0205f - worn(p, 0.006f, 0.005f, 0.0015f)) * 0.7f;
    });
    // the dish with the wick, and what is burnt about it
    s.add(2, V3(0, -0.50f, 0), 0.24f, [](V3 p) {
        const float r = hyp(p.x, p.z);
        return (std::max(r - 0.165f, std::fabs(p.y + 0.520f) - 0.030f + 0.018f * step01(0.15f, 0.05f, r)) - 0.030f * (fbm(p * 15.0f, 4) - 0.5f)) * 0.6f;
    });
    s.lamp = V3(0, -0.33f, 0); s.lamp_r = 0.085f; s.lamp_c = V3(7.0f, 10.0f, 13.5f); s.lamp_mat = 9;
    s.material = [](int m, V3 p, V3, float cav) {
        if (m == 2) { Mat b; b.base = V3(0.10f, 0.095f, 0.095f) * (0.4f + 1.2f * fbm(p * 30.0f, 3)); b.rough = 0.95f; b.bump = 0.9f; b.bump_scale = 50; return b; }
        Mat b = iron(p, cav, V3(0.62f, 0.58f, 0.54f), V3(0.075f, 0.066f, 0.060f), 0.50f);
        // rust that has run down from the seams
        const float a = std::atan2(p.x, p.z), run = step01(0.52f, 0.74f, fbr(V3(std::sin(a) * 5, p.y * 1.6f, std::cos(a) * 5), 3) * 0.7f + 0.4f * fbr(p * 11.0f, 4));
        b.base = mix(b.base, V3(0.24f, 0.090f, 0.034f) * (0.4f + 1.1f * fbr(p * 40.0f, 3)), run * 0.60f);
        b.metal *= 1 - 0.45f * run; b.rough = mix(b.rough, 0.88f, run);
        b.bump = 0.42f; b.bump_scale = 38; b.turned = true;
        return b;
    };
    auto fire = std::make_shared<Card>("build/item_icons/flame_soul.raw", mid + V3(-0.010f, -0.060f, 0.10f), V3(0.80f, 0.0f, 0), V3(0.0f, 0.55f, 0));
    s.glow = [fire](V3 w) { return fire->light(w, 0.030f) * 0.62f; };
    s.ambient = 0.75f; s.fill = 0.7f; s.rim = 0.8f; s.key = 2.1f;
    return s;
}

// ---------------------------------------------------------------- the Hearth Bell (host)
// Old bronze gone nearly black, cracked at the lip, and the fire it carries comes out at the mouth.
Scene hearth_bell() {
    Scene s;
    auto pr = std::make_shared<Profile>(std::vector<std::pair<float, float>>{{0.01f, 0.445f}, {0.16f, 0.435f}, {0.245f, 0.375f}, {0.275f, 0.27f}, {0.292f, 0.10f},
                                         {0.325f, -0.07f}, {0.385f, -0.21f}, {0.465f, -0.315f}, {0.500f, -0.355f}}, 0.026f, 0.046f);
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(0.05f, -0.16f, 0), 0.36f), 0.30f), 0.35f); };
    s.add(1, V3(0, 0.03f, 0), 0.72f, [pr](V3 p) {
        const float r = hyp(p.x, p.z), a = std::atan2(p.z, p.x);
        float d = pr->d(r, p.y);
        if (d > 0.08f) return (d - 0.03f) * 0.9f;
        if (d < 0.05f && r > pr->radius_at(p.y)) {
            d -= 0.015f * (band(p.y, 0.300f, 0.020f) + band(p.y, -0.125f, 0.017f) + band(p.y, -0.250f, 0.028f)) + 0.009f * (band(p.y, 0.255f, 0.010f) + band(p.y, -0.165f, 0.010f));
            // a braid between two lines, worn off in places
            const float y = p.y - 0.060f, wave = 0.040f * std::sin(a * 9), left = step01(0.38f, 0.50f, fbr(p * 4.0f + V3(2.0f), 3));
            const float one = std::fabs(y - wave) / (1 + 0.6f * std::fabs(std::cos(a * 9))), two = std::fabs(y + wave) / (1 + 0.6f * std::fabs(std::cos(a * 9)));
            const float over = std::cos(a * 9) > 0 ? 1.0f : 0.55f;
            d -= 0.013f * left * std::max(over * step01(0.0165f, 0.0090f, one), (1.55f - over) * step01(0.0165f, 0.0090f, two));
            d -= 0.008f * (band(y, 0.078f, 0.008f) + band(y, -0.078f, 0.008f)) * (0.4f + 0.6f * left);
        }
        // the lip is chipped, and split on this side
        d += 0.040f * step01(0.58f, 0.78f, noise(V3(a * 3.1f, 4, 1))) * step01(-0.28f, -0.38f, p.y);
        const float cx = a - 1.05f - 0.10f * std::sin(p.y * 17) - 0.05f * (noise(V3(p.y * 30, 1, 1)) - 0.5f);
        if (p.y < -0.02f && std::fabs(cx) < 0.3f) d = smax(d, -(std::fabs(cx) * r - 0.011f * step01(-0.03f, -0.30f, p.y)), 0.005f);
        return (d - worn(p, 0.022f, 0.008f, 0.0018f)) * 0.60f;
    });
    s.add(1, V3(0, 0.54f, 0), 0.24f, [](V3 p) {
        const float cap = sd_capsule(p, V3(0, 0.44f, 0), V3(0, 0.475f, 0), 0.115f, 0.075f);
        const V3 q = p - V3(0, 0.570f, 0);
        return (smin(cap, hyp(hyp(q.x, q.y) - 0.090f, q.z) - 0.031f, 0.05f) - worn(p, 0.016f, 0.007f, 0.0015f)) * 0.7f;
    });
    // coals packed in the mouth, whole ones, and the bed that glows behind them
    auto coals = [pr](V3 p) {
        const float r = hyp(p.x, p.z), k = 9.5f, lump = heap(p * k, 0.60f, [&](V3 c) { const float y = c.y / k; return y > -0.320f && y < -0.14f && hyp(c.x, c.z) / k < pr->radius_at(y) - 0.070f; }) / k;
        const float bed = std::max(r - pr->radius_at(p.y) + 0.045f, std::fabs(p.y + 0.170f) - 0.030f);
        return std::min(lump, bed) - 0.020f * (fbr(p * 20.0f, 3) - 0.5f);
    };
    s.add(3, V3(0, -0.27f, 0), 0.42f, [coals](V3 p) {
        const float away = std::max(hyp(p.x, p.z) - 0.42f, std::fabs(p.y + 0.25f) - 0.17f);
        return away > 0.03f ? away : coals(p) * 0.62f;
    });
    part_rope(s, 4, {V3(0.02f, 0.53f, 0.10f), V3(0.0f, 0.620f, 0.05f), V3(-0.01f, 0.635f, -0.03f), V3(-0.02f, 0.575f, -0.10f)}, 0.031f, 6);
    part_rope(s, 4, {V3(0.0f, 0.630f, 0.0f), V3(-0.02f, 0.72f, 0.03f), V3(-0.10f, 0.86f, 0.05f), V3(-0.25f, 0.95f, 0.04f), V3(-0.40f, 0.90f, 0.02f), V3(-0.42f, 0.75f, 0.0f),
                     V3(-0.29f, 0.67f, 0.02f), V3(-0.12f, 0.68f, 0.05f), V3(0.03f, 0.700f, 0.06f)}, 0.031f, 6);
    {
        std::vector<V3> g;
        for (int i = 0; i <= 24; ++i) { const float a = 2 * kPi * i / 9; g.push_back(V3(-0.010f + 0.050f * std::cos(a), 0.655f + 0.0026f * i, 0.03f + 0.050f * std::sin(a))); }
        part_rope(s, 4, g, 0.0165f, 9);
    }
    part_fray(s, 4, V3(0.03f, 0.700f, 0.06f), V3(0.8f, -0.35f, 0.25f), 0.21f, 30, 0.0052f, 5);
    auto pose = s.pose;
    s.material = [coals, pose](int m, V3 p, V3 n, float cav) {
        if (m == 1) {
            Mat b = bronze(p, cav, V3(0.86f, 0.55f, 0.27f), V3(0.115f, 0.068f, 0.040f), 0.45f);
            const float soot = step01(-0.05f, -0.34f, p.y + 0.16f * (fbm(p * 7.0f, 4) - 0.5f));
            b.base = b.base * mix(1.0f, 0.55f, soot); b.rough = mix(b.rough, 0.72f, soot * 0.7f);
            b.bump = 0.36f; b.bump_scale = 40; b.turned = true;
            return b;
        }
        if (m == 3) {
            // coals: they glow where they lie against each other, ash on what stands out
            Mat e; const V3 on = pose(n) - pose(V3(0.0f)); const float open = coals(p + on * 0.030f) / 0.030f, gap = step01(0.95f, 0.25f, open), v = fbr(p * 13.0f, 4), c = clamp01(gap * 0.95f + 0.70f * step01(0.54f, 0.68f, v));
            e.base = mix(V3(0.030f, 0.024f, 0.022f), V3(0.20f, 0.18f, 0.17f), step01(0.55f, 0.72f, fbr(p * 26.0f, 3)) * (1 - gap)); e.rough = 0.92f; e.bump = 0.6f; e.bump_scale = 40; e.turned = true;
            e.emit = mix(V3(0.22f, 0.012f, 0.001f), V3(2.5f, 0.55f, 0.035f), c * c) * (0.06f + 0.94f * c);
            return e;
        }
        return hemp(p, cav, V3(0.36f, 0.24f, 0.13f));
    };
    s.lamp = V3(0.02f, -0.46f, 0.06f); s.lamp_r = 0.12f; s.lamp_c = V3(2.4f, 0.70f, 0.085f); s.lamp_mat = 3;
    // the fire is drawn for this picture (flame.py, lick): the sheet covers it, in front of the bell
    const float near_ = 0.62f, half = (7 - near_) / 7 / 1.04f;
    auto fire = std::make_shared<Card>("build/item_icons/flame_lick.raw", V3(0, 0, near_), V3(half, 0, 0), V3(0, half, 0));
    s.glow = [fire](V3 w) { return fire->light(w, 0.030f) * 0.85f; };
    s.ambient = 0.75f; s.fill = 0.7f; s.rim = 0.8f; s.key = 1.9f;
    s.zoom = 1.04f;
    return s;
}
