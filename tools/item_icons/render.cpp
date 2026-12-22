// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// The co-op items of Dark Souls III, modelled as distance fields (engine.h) for their icons.
// usage: render ITEM OUT.raw [size 512] [samples 192] [threads 4]; then finish.py makes the pictures and textures.
#include "engine.h"

#include <cstring>
#include <memory>
#include <map>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

// ---------------------------------------------------------------- what bells are made of
// A body of revolution: a wall along a line of (radius, height), thicker towards its lower end.
struct Profile {
    std::vector<float> r, y, w;
    Profile(const std::vector<std::pair<float, float>>& k, float wall, float lip) {
        std::vector<V3> q;
        for (auto& a : k) q.push_back({a.first, a.second, 0});
        const Curve c(q, 6);
        for (size_t i = 0; i < c.p.size(); ++i) {
            r.push_back(c.p[i].x); y.push_back(c.p[i].y);
            const float t = c.s[i] / c.length();
            w.push_back(mix(wall, lip, step01(0.72f, 0.97f, t)));
        }
    }
    float d(float pr, float py, float* along = nullptr) const {
        float best = 1e9f, at = 0;
        for (size_t i = 0; i + 1 < r.size(); ++i) {
            const float ax = pr - r[i], ay = py - y[i], bx = r[i + 1] - r[i], by = y[i + 1] - y[i];
            const float h = clamp01((ax * bx + ay * by) / (bx * bx + by * by));
            const float v = hyp(ax - bx * h, ay - by * h) - mix(w[i], w[i + 1], h);
            if (v < best) { best = v; at = (i + h) / (r.size() - 1); }
        }
        if (along) *along = at;
        return best;
    }
    float radius_at(float py) const {  // of the wall's middle, the lowest place at this height
        for (size_t i = r.size() - 1; i > 0; --i) {
            const float a = std::min(y[i], y[i - 1]), b = std::max(y[i], y[i - 1]);
            if (py >= a && py <= b && b > a) return mix(r[i - 1], r[i], (py - y[i - 1]) / (y[i] - y[i - 1]));
        }
        return 0;
    }
};
float band(float y, float at, float half) { return 1 - step01(half * 0.55f, half, std::fabs(y - at)); }
float frac(float v) { return v - std::floor(v); }

Mat bronze(V3 p, float cav, V3 bright, V3 dark, float green) {
    Mat m;
    const float g = fbm(p * 7.0f, 5), f = fbm(p * 31.0f + V3(3.0f), 4);
    const float dirt = clamp01(step01(0.62f, 0.28f, cav) * 0.9f + step01(0.50f, 0.68f, g) * 0.55f);
    m.base = mix(bright, dark, dirt);
    m.base = m.base * (0.70f + 0.6f * f);
    m.metal = 1; m.rough = mix(0.30f, 0.62f, clamp01(dirt + (f - 0.5f)));
    const float v = step01(0.56f, 0.70f, fbm(p * 5.0f + V3(9.0f, 1.0f, 4.0f), 5)) * step01(0.75f, 0.45f, cav) * green;
    m.base = mix(m.base, V3(0.17f, 0.25f, 0.20f) * (0.6f + 0.8f * f), v);
    m.metal = 1 - v * 0.9f; m.rough = mix(m.rough, 0.85f, v);
    const float edge = step01(0.70f, 0.95f, cav);  // worn edges shine
    m.base = mix(m.base, bright * 1.35f, edge * 0.7f); m.rough = mix(m.rough, 0.26f, edge * 0.6f);
    m.bump = 0.38f; m.bump_scale = 26;
    return m;
}
Mat iron(V3 p, float cav, V3 bright, V3 dark, float rust) {
    Mat m = bronze(p, cav, bright, dark, 0);
    const float f = fbm(p * 24.0f + V3(8.0f), 4);
    const float v = step01(0.50f, 0.66f, fbm(p * 6.0f + V3(2.0f, 7.0f, 1.0f), 5)) * rust;
    m.base = mix(m.base, V3(0.20f, 0.085f, 0.04f) * (0.5f + f), v);
    m.metal = 1 - 0.85f * v; m.rough = mix(m.rough + 0.06f, 0.9f, v);
    m.bump = 0.62f; m.bump_scale = 22;
    return m;
}
Mat hemp(V3 p, float cav, V3 c) {
    Mat m;
    const float f = fbm(p * 60.0f, 3), g = fbm(p * 9.0f, 4);
    m.base = c * (0.45f + 0.75f * f) * mix(0.35f, 1.15f, clamp01(cav * 1.2f)) * (0.7f + 0.6f * g);
    m.rough = 0.9f; m.bump = 0.8f; m.bump_scale = 90;
    return m;
}

void part_rope(Scene& s, int mat, const std::vector<V3>& k, float r, float turns) {
    auto c = std::make_shared<Curve>(k, 10);
    s.add(mat, c->c, c->r + r * 1.4f, [c, r, turns](V3 p) { return sd_rope(*c, p, r, turns); });
}
// The frayed end of a rope: strands that fall apart.
void part_fray(Scene& s, int mat, V3 at, V3 dir, float l, int n, float r, uint32_t seed) {
    Rng g(seed);
    auto cs = std::make_shared<std::vector<Curve>>();
    V3 t, b; basis(norm(dir), &t, &b);
    V3 mid(0.0f); float rad = 0;
    for (int i = 0; i < n; ++i) {
        const float a = 2 * kPi * g.f(), o = (0.15f + 0.5f * g.f()), e = l * (0.65f + 0.5f * g.f());
        const V3 out = t * std::cos(a) + b * std::sin(a), d = norm(dir);
        cs->push_back(Curve({at + out * (r * 1.5f * o), at + d * (e * 0.4f) + out * (l * 0.12f * o), at + d * (e * 0.75f) + out * (l * 0.34f * o) + V3(0, -0.02f, 0),
                             at + d * e + out * (l * 0.5f * o) + V3(0.03f * (g.f() - 0.5f), -0.05f, 0)}, 4));
    }
    mid = at + norm(dir) * (l * 0.5f); rad = l * 0.85f;
    s.add(mat, mid, rad, [cs, r](V3 p) {
        float m = 1e9f;
        for (const Curve& c : *cs) {
            if (len(p - c.c) - c.r - r > m) continue;
            float a, u, v; const float d = c.near_at(p, &a, &u, &v);
            m = std::min(m, d - r * mix(1.0f, 0.45f, a / c.length()));
        }
        return m * 0.8f;
    });
}

// ---------------------------------------------------------------- the Hearth Bell (host)
// Bronze, a frieze of flames about it, and an ember for a clapper.
Scene hearth_bell() {
    Scene s;
    auto pr = std::make_shared<Profile>(std::vector<std::pair<float, float>>{{0.01f, 0.47f}, {0.15f, 0.465f}, {0.235f, 0.41f}, {0.265f, 0.30f}, {0.28f, 0.12f},
                                         {0.315f, -0.06f}, {0.385f, -0.22f}, {0.475f, -0.335f}, {0.515f, -0.375f}}, 0.022f, 0.036f);
    const float turn = 0.35f;
    s.pose = [](V3 p) { return rot_y(rot_x(rot_z(p - V3(0.02f, -0.15f, 0), 0.30f), 0.50f), 0.35f); };
    s.add(1, V3(0, 0.04f, 0), 0.72f, [pr, turn](V3 p) {
        const float r = hyp(p.x, p.z), a = std::atan2(p.z, p.x) + turn;
        float d = pr->d(r, p.y);
        if (d > 0.08f) return (d - 0.03f) * 0.9f;
        if (d < 0.05f && r > pr->radius_at(p.y)) {
            d -= 0.013f * (band(p.y, 0.315f, 0.020f) + band(p.y, -0.135f, 0.016f) + band(p.y, -0.185f, 0.024f) + 0.7f * band(p.y, 0.262f, 0.010f));
            // flames: broad below, a tongue that leans above
            const float q = clamp01((p.y + 0.105f) / 0.32f), n = 9;
            const float t = frac(a * n / (2 * kPi) + 0.10f * std::sin(q * 5.5f)) - 0.5f;
            const float w = 0.44f * std::pow(1 - q, 0.75f) + 0.02f;
            const float in = step01(w, w - 0.12f, std::fabs(t)) * step01(-0.112f, -0.095f, p.y) * step01(1.0f, 0.93f, q);
            const float core = step01(w * 0.5f, w * 0.5f - 0.10f, std::fabs(t)) * step01(0.72f, 0.62f, q);
            d -= 0.016f * in - 0.010f * core * in;
        }
        d -= 0.010f * (fbm(p * 8.0f, 3) - 0.5f);  // cast by hand
        return d * 0.72f;
    });
    // the crown: a cap and a loop
    s.add(1, V3(0, 0.56f, 0), 0.24f, [](V3 p) {
        const float cap = sd_capsule(p, V3(0, 0.46f, 0), V3(0, 0.50f, 0), 0.10f, 0.065f);
        const V3 q = p - V3(0, 0.595f, 0);
        const float loop = hyp(hyp(q.x, q.y) - 0.092f, q.z) - 0.030f;
        return smin(cap, loop, 0.05f) * 0.9f;
    });
    // the clapper: an iron rod and the ember
    s.add(2, V3(0, 0.05f, 0), 0.45f, [](V3 p) { return sd_capsule(p, V3(0, 0.42f, 0), V3(0, -0.20f, 0), 0.016f, 0.020f); });
    s.add(3, V3(0, -0.29f, 0), 0.19f, [](V3 p) {
        const V3 q = p - V3(0, -0.29f, 0);
        return (len(q * V3(1, 0.88f, 1)) - 0.128f - 0.05f * (fbm(p * 9.0f, 4) - 0.5f)) * 0.7f;
    });
    // the cord through the loop, and its frayed ends
    part_rope(s, 4, {V3(0.02f, 0.56f, 0.10f), V3(0.0f, 0.645f, 0.05f), V3(-0.01f, 0.66f, -0.03f), V3(-0.02f, 0.60f, -0.10f)}, 0.030f, 6);
    part_rope(s, 4, {V3(0.0f, 0.655f, 0.0f), V3(-0.03f, 0.76f, 0.03f), V3(-0.14f, 0.90f, 0.05f), V3(-0.30f, 0.93f, 0.04f), V3(-0.40f, 0.83f, 0.02f), V3(-0.36f, 0.70f, 0.0f),
                     V3(-0.22f, 0.66f, 0.02f), V3(-0.08f, 0.70f, 0.05f), V3(0.03f, 0.735f, 0.06f)}, 0.030f, 6);
    part_fray(s, 4, V3(0.03f, 0.735f, 0.06f), V3(0.8f, -0.25f, 0.2f), 0.20f, 22, 0.0065f, 5);
    s.material = [](int m, V3 p, V3, float cav) {
        if (m == 1) {
            Mat b = bronze(p, cav, V3(0.86f, 0.56f, 0.27f), V3(0.13f, 0.075f, 0.04f), 0.8f);
            return b;
        }
        if (m == 2) return iron(p, cav, V3(0.4f, 0.38f, 0.36f), V3(0.08f, 0.07f, 0.06f), 0.5f);
        if (m == 3) {
            Mat e; const float v = ridge(p * 8.0f, 4);
            const float hot = step01(0.42f, 0.80f, v);
            e.base = V3(0.05f, 0.035f, 0.03f); e.rough = 0.8f;
            e.emit = mix(V3(0.85f, 0.10f, 0.008f), V3(4.2f, 1.45f, 0.20f), hot) * (0.10f + 1.1f * hot);
            return e;
        }
        return hemp(p, cav, V3(0.40f, 0.27f, 0.15f));
    };
    s.lamp = V3(0, -0.29f, 0); s.lamp_r = 0.13f; s.lamp_c = V3(3.4f, 1.15f, 0.22f); s.lamp_mat = 3;
    auto pose = s.pose;
    s.glow = [pose](V3 w) {  // small flames about the ember
        const V3 p = pose(w), q = p - V3(0, -0.28f, 0);
        const float r = len(q);
        if (r > 0.34f) return V3(0.0f);
        const float n = fbm(V3(p.x * 9, p.y * 5 - 3, p.z * 9) + V3(2.0f), 4);
        const float d = clamp01(step01(0.34f, 0.10f, r) * 1.5f - 1.05f + n * 0.9f);
        return mix(V3(2.4f, 0.42f, 0.03f), V3(6.0f, 2.7f, 0.5f), d) * (d * 1.5f);
    };
    s.zoom = 1.06f;
    return s;
}

#include "bells.h"
#include "others.h"

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("usage: render ITEM OUT.raw [size] [samples] [threads]\n"); return 1; }
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    const std::map<std::string, Scene (*)()> items = {{"hearth_bell", hearth_bell}, {"pilgrims_chime", pilgrims_chime}, {"baleful_tocsin", baleful_tocsin}, {"vesper_bell", vesper_bell},
                                                          {"death_knell", death_knell}, {"vigil_soapstone", vigil_soapstone}, {"ominous_tome", ominous_tome},
                                                          {"crimson_blossom", crimson_blossom}, {"bloody_mary", bloody_mary}};
    const auto it = items.find(argv[1]);
    if (it == items.end()) { std::printf("no item %s\n", argv[1]); return 1; }
    render(it->second(), argv[2], argc > 3 ? std::atoi(argv[3]) : 512, argc > 4 ? std::atoi(argv[4]) : 192, argc > 5 ? std::atoi(argv[5]) : 4);
    return 0;
}
