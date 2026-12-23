// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
//
// A small path tracer over distance fields, for the co-op items' icons (render.cpp has the items, finish.py makes the
// textures). An object is a list of parts, each a distance function with a bounding sphere and a material number. One
// lobe-shaped key light from the upper left, a cool one from behind on the right, as the game's own icons are lit.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <vector>

constexpr float kPi = 3.14159265f;

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() = default;
    V3(float a) : x(a), y(a), z(a) {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 operator*(float s, V3 a) { return a * s; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { return a * (1.0f / std::max(1e-9f, len(a))); }
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline float step01(float a, float b, float v) {  // a smooth step from a to b
    const float t = clamp01((v - a) / (b - a));
    return t * t * (3 - 2 * t);
}
inline float smin(float a, float b, float k) {
    const float h = std::max(k - std::fabs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}
inline float smax(float a, float b, float k) { return -smin(-a, -b, k); }
inline float hyp(float a, float b) { return std::sqrt(a * a + b * b); }

inline V3 rot_x(V3 p, float a) { const float c = std::cos(a), s = std::sin(a); return {p.x, c * p.y - s * p.z, s * p.y + c * p.z}; }
inline V3 rot_y(V3 p, float a) { const float c = std::cos(a), s = std::sin(a); return {c * p.x + s * p.z, p.y, -s * p.x + c * p.z}; }
inline V3 rot_z(V3 p, float a) { const float c = std::cos(a), s = std::sin(a); return {c * p.x - s * p.y, s * p.x + c * p.y, p.z}; }

// ---------------------------------------------------------------- noise
inline uint32_t hash3(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return h * 2654435769u;
}
inline float hashf(int x, int y, int z) { return static_cast<float>(hash3(x, y, z) >> 8) * (1.0f / 16777216.0f); }
inline float noise(V3 p) {  // 0..1
    const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y)), iz = static_cast<int>(std::floor(p.z));
    float fx = p.x - ix, fy = p.y - iy, fz = p.z - iz;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    float v[2];
    for (int k = 0; k < 2; ++k) {
        const float a = mix(hashf(ix, iy, iz + k), hashf(ix + 1, iy, iz + k), fx);
        const float b = mix(hashf(ix, iy + 1, iz + k), hashf(ix + 1, iy + 1, iz + k), fx);
        v[k] = mix(a, b, fy);
    }
    return mix(v[0], v[1], fz);
}
inline float fbm(V3 p, int oct = 5) {  // about 0..1, mean 0.5
    float s = 0, a = 0.5f, t = 0;
    for (int i = 0; i < oct; ++i) { s += a * noise(p); t += a; a *= 0.5f; p = p * 2.03f + V3(17.1f, 3.7f, 9.2f); }
    return s / t;
}
inline float ridge(V3 p, int oct = 4) {  // thin bright veins
    float s = 0, a = 0.5f, t = 0;
    for (int i = 0; i < oct; ++i) { const float n = 1 - std::fabs(2 * noise(p) - 1); s += a * n * n; t += a; a *= 0.5f; p = p * 2.1f + V3(5.3f, 11.9f, 2.4f); }
    return s / t;
}

// The same, each octave turned against the last: no lattice to be seen in it.
inline V3 spin(V3 p) { return {0.80f * p.y + 0.60f * p.z, -0.80f * p.x + 0.36f * p.y - 0.48f * p.z, -0.60f * p.x - 0.48f * p.y + 0.64f * p.z}; }
inline float fbr(V3 p, int oct = 5) {
    float s = 0, a = 0.5f, t = 0;
    p = spin(p);
    for (int i = 0; i < oct; ++i) { s += a * noise(p); t += a; a *= 0.5f; p = spin(p) * 2.03f + V3(17.1f, 3.7f, 9.2f); }
    return s / t;
}
inline float ridger(V3 p, int oct = 4) {
    float s = 0, a = 0.5f, t = 0;
    p = spin(p);
    for (int i = 0; i < oct; ++i) { const float n = 1 - std::fabs(2 * noise(p) - 1); s += a * n * n; t += a; a *= 0.5f; p = spin(p) * 2.1f + V3(5.3f, 11.9f, 2.4f); }
    return s / t;
}
// Round holes strewn about: 1 in the middle of one, 0 between them. share: how many cells have one.
inline float pits(V3 p, float share) {
    const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y)), iz = static_cast<int>(std::floor(p.z));
    float m = 0;
    for (int k = -1; k < 2; ++k) for (int j = -1; j < 2; ++j) for (int i = -1; i < 2; ++i) {
        const int x = ix + i, y = iy + j, z = iz + k;
        if (hashf(x, y, z + 7000) > share) continue;
        const float r = 0.16f + 0.34f * hashf(x + 3000, y, z);
        const V3 c(x + hashf(x, y + 1000, z), y + hashf(x, y + 2000, z), z + hashf(x, y + 4000, z));
        m = std::max(m, 1 - len(p - c) / r);
    }
    return m <= 0 ? 0 : m * (2 - m);
}

// A heap of round stones: how far it is to the nearest one. keep(middle): whether that one is there.
template <class F> float heap(V3 p, float r, F keep) {
    const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y)), iz = static_cast<int>(std::floor(p.z));
    float m = 1.0f;
    for (int k = -1; k < 2; ++k) for (int j = -1; j < 2; ++j) for (int i = -1; i < 2; ++i) {
        const int x = ix + i, y = iy + j, z = iz + k;
        const V3 c(x + 0.15f + 0.7f * hashf(x, y + 1000, z), y + 0.15f + 0.7f * hashf(x, y + 2000, z), z + 0.15f + 0.7f * hashf(x, y + 4000, z));
        if (!keep(c)) continue;
        m = std::min(m, len(p - c) - r * (0.75f + 0.5f * hashf(x + 3000, y, z)));
    }
    return m;
}

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t>(s >> 32); }
    float f() { return (next() >> 8) * (1.0f / 16777216.0f); }
};

// ---------------------------------------------------------------- shapes
inline float sd_sphere(V3 p, float r) { return len(p) - r; }
inline float sd_box(V3 p, V3 b, float r = 0) {
    const V3 q{std::fabs(p.x) - b.x + r, std::fabs(p.y) - b.y + r, std::fabs(p.z) - b.z + r};
    const V3 m{std::max(q.x, 0.0f), std::max(q.y, 0.0f), std::max(q.z, 0.0f)};
    return len(m) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f) - r;
}
inline float sd_torus(V3 p, float R, float r) { return hyp(hyp(p.x, p.z) - R, p.y) - r; }  // about the y axis
inline float sd_capsule(V3 p, V3 a, V3 b, float ra, float rb) {
    const V3 pa = p - a, ba = b - a;
    const float h = clamp01(dot(pa, ba) / dot(ba, ba));
    return len(pa - ba * h) - mix(ra, rb, h);
}

// A smooth curve through points (Catmull-Rom), kept as a polyline with a frame that does not twist.
struct Curve {
    std::vector<V3> p, n, b;     // points and the frame's two cross axes
    std::vector<float> s;        // length up to the point
    V3 c;                        // bounding sphere
    float r = 0;
    Curve() = default;
    explicit Curve(const std::vector<V3>& k, int per = 10) {
        for (size_t i = 0; i + 1 < k.size(); ++i) {
            const V3 a = i ? k[i - 1] : k[i] * 2 - k[i + 1], d = i + 2 < k.size() ? k[i + 2] : k[i + 1] * 2 - k[i];
            for (int j = 0; j < per; ++j) {
                const float t = static_cast<float>(j) / per, t2 = t * t, t3 = t2 * t;
                p.push_back((k[i] * 2 + (k[i + 1] - a) * t + (a * 2 - k[i] * 5 + k[i + 1] * 4 - d) * t2 +
                             (k[i] * 3 - a - k[i + 1] * 3 + d) * t3) * 0.5f);
            }
        }
        p.push_back(k.back());
        V3 up = std::fabs(norm(p[1] - p[0]).y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0);
        float l = 0;
        for (size_t i = 0; i < p.size(); ++i) {
            const V3 t = norm(i + 1 < p.size() ? p[i + 1] - p[i] : p[i] - p[i - 1]);
            up = norm(up - t * dot(up, t));
            n.push_back(up); b.push_back(cross(t, up));
            if (i) l += len(p[i] - p[i - 1]);
            s.push_back(l);
            c = c + p[i];
        }
        c = c * (1.0f / p.size());
        for (const V3& q : p) r = std::max(r, len(q - c));
    }
    float length() const { return s.back(); }
    // The nearest place: how far along (0..length), and the offset in the frame (u along n, v along b).
    float near_at(V3 q, float* along, float* u, float* v) const {
        float best = 1e9f; size_t bi = 0; float bh = 0;
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            const V3 pa = q - p[i], ba = p[i + 1] - p[i];
            const float h = clamp01(dot(pa, ba) / dot(ba, ba));
            const V3 d = pa - ba * h;
            const float dd = dot(d, d);
            if (dd < best) { best = dd; bi = i; bh = h; }
        }
        const V3 at = mix(p[bi], p[bi + 1], bh), d = q - at;
        *along = mix(s[bi], s[bi + 1], bh);
        *u = dot(d, norm(mix(n[bi], n[bi + 1], bh)));
        *v = dot(d, norm(mix(b[bi], b[bi + 1], bh)));
        return std::sqrt(best);
    }
};
// A laid rope of three strands along a curve.
inline float sd_rope(const Curve& c, V3 q, float r, float turns_per_unit, float* along = nullptr) {
    float s, u, v;
    const float d = c.near_at(q, &s, &u, &v);
    if (along) *along = s;
    if (d > r * 2.2f) return d - r * 1.2f;
    const float a = s * turns_per_unit * 2 * kPi, k = r * 0.52f, w = r * 0.56f;
    float m = 1e9f;
    for (int i = 0; i < 3; ++i) {
        const float g = a + i * 2 * kPi / 3;
        m = std::min(m, hyp(u - k * std::cos(g), v - k * std::sin(g)) - w);
    }
    // the ends are rounded off: d alone counts beyond them
    return std::max(m, d - r * 1.25f) * 0.75f;
}

// ---------------------------------------------------------------- the scene
struct Mat {
    V3 base{0.5f};
    float metal = 0, rough = 0.5f, bump = 0, bump_scale = 20;
    bool turned = false;  // the bumps from fbr, not fbm
    V3 emit{0.0f};
    float sheen = 0;  // light seen through thin things (petals, cloth): the share of diffuse light passed to the far side
};
struct Part {
    int mat;
    V3 c;
    float r;
    std::function<float(V3)> d;
};
struct Scene {
    std::vector<Part> parts;
    std::function<Mat(int, V3, V3, float)> material;        // number, place, normal, cavity (0 deep .. 1 edge)
    std::function<V3(V3)> glow;                             // light given off by the air (flames), per unit length
    std::function<V3(V3)> pose;                             // from the picture's space to the object's (a turn, a shift)
    float zoom = 1;
    float key = 1, rim = 1, fill = 1, ambient = 1;          // the lights: how much of each
    // A small round lamp inside the object (an ember), in the object's space: sampled by itself, so its light has no grain.
    V3 lamp{0.0f}, lamp_c{0.0f};
    float lamp_r = 0;
    int lamp_mat = -1;                                      // the material that is the lamp: seen, not counted twice
    void add(int mat, V3 c, float r, std::function<float(V3)> d) { parts.push_back({mat, c, r, std::move(d)}); }
    V3 own(V3 p) const { return pose ? pose(p) : p; }
    V3 world(V3 q) const {  // the way back (a turn and a shift only)
        const V3 o = own(V3(0.0f)), x = own(V3(1, 0, 0)) - o, y = own(V3(0, 1, 0)) - o, z = own(V3(0, 0, 1)) - o, d = q - o;
        return {dot(d, x), dot(d, y), dot(d, z)};
    }
    float map(V3 p, int* mat = nullptr) const {
        p = own(p);
        float best = 1e9f; int m = 0;
        for (const Part& q : parts) {
            const float db = len(p - q.c) - q.r;
            if (db > best) continue;
            const float d = db > 0.08f ? db + 0.02f : q.d(p);
            if (d < best) { best = d; m = q.mat; }
        }
        if (mat) *mat = m;
        return best;
    }
    V3 normal(V3 p, float e = 0.0012f) const {
        const V3 a(1, -1, -1), b(-1, -1, 1), c(-1, 1, -1), d(1, 1, 1);
        return norm(a * map(p + a * e) + b * map(p + b * e) + c * map(p + c * e) + d * map(p + d * e));
    }
};

// ---------------------------------------------------------------- light
struct Lobe { V3 d; float n; V3 c; };
inline float g_light[4] = {1, 1, 1, 1};  // key, rim, fill, the rest (the scene's, set by render)
inline const Lobe* lobes() {
    static const Lobe l[3] = {{norm(V3(-0.60f, 0.70f, 0.62f)), 70, V3(13.5f, 12.8f, 11.6f)},   // the key
                              {norm(V3(0.80f, 0.45f, -0.55f)), 26, V3(4.2f, 4.9f, 6.0f)},      // the cool rim
                              {norm(V3(-0.85f, 0.05f, 0.35f)), 14, V3(1.5f, 1.4f, 1.25f)}};    // a low fill
    return l;
}
inline V3 env(V3 d) {
    V3 r = (V3(0.045f, 0.045f, 0.05f) + V3(0.16f, 0.155f, 0.15f) * std::max(0.0f, d.y) + V3(0.10f, 0.09f, 0.08f) * std::max(0.0f, d.z)) * g_light[3];
    for (int i = 0; i < 3; ++i) { const Lobe& l = lobes()[i]; const float c = dot(d, l.d); if (c > 0) r = r + l.c * (g_light[i] * std::pow(c, l.n)); }
    return r * (0.72f + 0.56f * noise(d * 3.1f + V3(4.0f)));
}
inline void basis(V3 n, V3* t, V3* b) { *t = norm(std::fabs(n.y) < 0.95f ? cross(V3(0, 1, 0), n) : cross(V3(1, 0, 0), n)); *b = cross(n, *t); }
inline V3 around(V3 n, float ct, float ph) { V3 t, b; basis(n, &t, &b); const float st = std::sqrt(std::max(0.0f, 1 - ct * ct)); return t * (st * std::cos(ph)) + b * (st * std::sin(ph)) + n * ct; }

struct Surf { V3 n, v; Mat m; V3 f0; float a; float ps; };
inline float ggx_d(float nh, float a) { const float a2 = a * a, k = nh * nh * (a2 - 1) + 1; return a2 / (kPi * k * k); }
inline float ggx_g(float nx, float a) { const float k = a * 0.5f; return nx / (nx * (1 - k) + k); }
// The reflected share times the cosine, and the chance bsdf_sample has of choosing l.
inline V3 bsdf(const Surf& s, V3 l, float* pdf) {
    const float nl = dot(s.n, l), nv = std::max(0.02f, dot(s.n, s.v));
    *pdf = 0;
    if (nl <= 0) {
        if (s.m.sheen > 0) { *pdf = (1 - s.ps) * s.m.sheen * -nl / kPi; return s.m.base * (s.m.sheen * -nl / kPi); }
        return V3(0.0f);
    }
    const V3 h = norm(l + s.v);
    const float nh = std::max(0.0f, dot(s.n, h)), vh = std::max(1e-4f, dot(s.v, h));
    const float d = ggx_d(nh, s.a), g = ggx_g(nl, s.a) * ggx_g(nv, s.a);
    const V3 f = s.f0 + (V3(1.0f) - s.f0) * std::pow(1 - vh, 5.0f);
    const V3 spec = f * (d * g / (4 * nv));
    const V3 diff = s.m.base * ((1 - s.m.metal) * (1 - s.m.sheen) * nl / kPi);
    *pdf = s.ps * d * nh / (4 * vh) + (1 - s.ps) * (1 - s.m.sheen) * nl / kPi;
    return spec + diff;
}
inline V3 bsdf_sample(const Surf& s, Rng& r) {
    if (r.f() < s.ps) {
        const float u = r.f(), ct = std::sqrt((1 - u) / (1 + (s.a * s.a - 1) * u));
        const V3 h = around(s.n, ct, 2 * kPi * r.f());
        return h * (2 * dot(s.v, h)) - s.v;
    }
    const V3 n = r.f() < s.m.sheen ? -s.n : s.n;
    return around(n, std::sqrt(1 - r.f()), 2 * kPi * r.f());
}

inline bool march(const Scene& sc, V3 o, V3 d, float tmax, float* t_hit, int* mat) {
    float t = 0.0f;
    {   // from far away: straight to the ball about the object
        const float b = dot(o, d), c = dot(o, o) - 1.7f;
        if (c > 0) { const float q = b * b - c; if (b > 0 || q < 0) return false; t = -b - std::sqrt(q); }
    }
    for (int i = 0; i < 260 && t < tmax; ++i) {
        const float h = sc.map(o + d * t, mat);
        if (h < 0.0006f) { *t_hit = t; return true; }
        t += std::max(0.0008f, h * 0.85f);
        const V3 p = o + d * t;
        if (dot(p, d) > 0 && dot(p, p) > 1.7f) return false;
    }
    return false;
}

inline Surf surface(const Scene& sc, V3 p, V3 d, int mat) {
    Surf s;
    s.n = sc.normal(p);
    if (dot(s.n, d) > 0) s.n = -s.n;  // thin things seen from behind
    const float e = 0.035f;
    const float cav = clamp01(0.5f + (sc.map(p + s.n * e) - e) / e * 0.9f + (sc.map(p - s.n * e) + e) / e * -0.35f);
    const V3 op = sc.own(p);
    s.m = sc.material(mat, op, s.n, cav);
    if (s.m.bump > 0) {
        const float q = 0.0035f, f = s.m.bump_scale;
        const auto h = s.m.turned ? fbr : fbm;
        const float h0 = h(p * f, 4);
        const V3 g{h((p + V3(q, 0, 0)) * f, 4) - h0, h((p + V3(0, q, 0)) * f, 4) - h0, h((p + V3(0, 0, q)) * f, 4) - h0};
        const V3 k = g * (s.m.bump / (q * f));
        s.n = norm(s.n - (k - s.n * dot(k, s.n)));
    }
    s.v = -d;
    if (dot(s.n, s.v) < 0.03f) s.n = norm(s.n + s.v * (0.03f - dot(s.n, s.v)));
    s.f0 = mix(V3(0.04f), s.m.base, s.m.metal);
    s.a = std::max(0.03f, s.m.rough * s.m.rough);
    s.ps = s.m.metal > 0.5f ? 0.92f : 0.35f;
    return s;
}

struct Seen { V3 n, base; };  // what the first hit was: the noise filter's guide
inline V3 trace(const Scene& sc, V3 o, V3 d, Rng& r, bool* hit, Seen* seen) {
    V3 sum(0.0f), w(1.0f);
    float last_pdf = -1;
    const V3 lamp_at = sc.lamp_r > 0 ? sc.world(sc.lamp) : V3(0.0f);
    for (int k = 0; k < 4; ++k) {
        float t; int mat = 0;
        const bool h = march(sc, o, d, 4.0f, &t, &mat);
        if (k == 0) {
            *hit = h;
            if (sc.glow) {  // the air's light, in front of what is hit
                const float end = h ? t : 4.0f, st = 0.02f;
                for (float q = r.f() * st; q < end; q += st) sum = sum + sc.glow(o + d * q) * st;
            }
        }
        if (!h) {
            if (k == 0) break;
            // the lobes were sampled by themselves too: the balance of the two
            float pl = 0;
            for (int i = 0; i < 2; ++i) { const Lobe& l = lobes()[i]; const float c = dot(d, l.d); if (c > 0) pl += 0.5f * (l.n + 1) / (2 * kPi) * std::pow(c, l.n); }
            sum = sum + w * env(d) * (last_pdf / (last_pdf + pl));
            break;
        }
        const V3 p = o + d * t;
        const Surf s = surface(sc, p, d, mat);
        if (k == 0) { seen->n = s.n; seen->base = s.m.base; }
        if (k == 0 || mat != sc.lamp_mat) sum = sum + w * s.m.emit;
        const V3 off = p + s.n * 0.0025f;
        {   // one of the two strong lights
            const Lobe& l = lobes()[r.f() < 0.5f ? 0 : 1];
            const V3 ld = around(l.d, std::pow(r.f(), 1.0f / (l.n + 1)), 2 * kPi * r.f());
            float pb; const V3 f = bsdf(s, ld, &pb);
            if (pb > 0) {
                float th; int mm;
                if (!march(sc, dot(ld, s.n) > 0 ? off : p - s.n * 0.012f, ld, 4.0f, &th, &mm)) {
                    float pl = 0;
                    for (int i = 0; i < 2; ++i) { const Lobe& q = lobes()[i]; const float c = dot(ld, q.d); if (c > 0) pl += 0.5f * (q.n + 1) / (2 * kPi) * std::pow(c, q.n); }
                    sum = sum + w * f * env(ld) * (1 / (pl + pb));
                }
            }
        }
        if (sc.lamp_r > 0 && mat != sc.lamp_mat) {  // the lamp
            const V3 to = lamp_at + norm(V3(r.f() - 0.5f, r.f() - 0.5f, r.f() - 0.5f)) * (sc.lamp_r * 0.8f) - p;
            const float dist = len(to);
            const V3 ld = to * (1 / dist);
            float pb, th;
            int mm = -1;
            const V3 f = bsdf(s, ld, &pb);
            if (pb > 0 && (!march(sc, dot(ld, s.n) > 0 ? off : p - s.n * 0.012f, ld, dist, &th, &mm) || mm == sc.lamp_mat)) {
                sum = sum + w * f * sc.lamp_c * (kPi * sc.lamp_r * sc.lamp_r / std::max(0.004f, dist * dist));
            }
        }
        const V3 nd = bsdf_sample(s, r);
        float pb; const V3 f = bsdf(s, nd, &pb);
        if (pb <= 1e-6f) break;
        w = w * f * (1 / pb);
        const float top = std::max(w.x, std::max(w.y, w.z));
        if (k > 1) { const float q = std::min(0.95f, top); if (r.f() > q) break; w = w * (1 / q); }
        w = V3(std::min(w.x, 4.0f), std::min(w.y, 4.0f), std::min(w.z, 4.0f));
        o = dot(nd, s.n) > 0 ? off : p - s.n * 0.012f;
        d = nd;
        last_pdf = pb;
    }
    const float m = std::max(sum.x, std::max(sum.y, sum.z));
    return m > 12 ? sum * (12 / m) : sum;
}

// Renders to linear RGB (premultiplied: light that reaches the eye) and the object's cover, as raw floats:
// int32 width, int32 height, then height * width * {r, g, b, cover, normal x y z, colour r g b, and
// the light of the air alone where the object was missed, r g b}.
inline void render(const Scene& sc, const std::string& out, int size, int spp, int threads) {
    std::vector<float> px(static_cast<size_t>(size) * size * 13);
    g_light[0] = sc.key; g_light[1] = sc.rim; g_light[2] = sc.fill; g_light[3] = sc.ambient;
    std::atomic<int> row{0};
    auto work = [&] {
        for (int y; (y = row++) < size;) {
            for (int x = 0; x < size; ++x) {
                Rng r(static_cast<uint64_t>(y) * size + x + 1);
                V3 c(0.0f), nn(0.0f), bb(0.0f), air(0.0f); int hits = 0;
                for (int i = 0; i < spp; ++i) {
                    const float fx = ((x + r.f()) / size * 2 - 1) / sc.zoom, fy = (1 - (y + r.f()) / size * 2) / sc.zoom;
                    // a long lens: the eye 7 away
                    V3 eye(0, 0, 7), at(fx, fy, 0);
                    V3 d = norm(at - eye), o = eye + d * 5.2f;
                    bool hit = false;
                    Seen seen;
                    const V3 got = trace(sc, o, d, r, &hit, &seen);
                    if (hit) c = c + got; else air = air + got;  // the lights stay with the picture: the object is turned
                    hits += hit;
                    if (hit) { nn = nn + seen.n; bb = bb + seen.base; }
                    if (i == 11 && !hits && air.x + air.y + air.z == 0) break;  // nothing here
                }
                float* q = &px[(static_cast<size_t>(y) * size + x) * 13];
                q[0] = c.x / spp; q[1] = c.y / spp; q[2] = c.z / spp; q[3] = static_cast<float>(hits) / spp;
                const float k = 1.0f / std::max(1, hits);
                q[4] = nn.x * k; q[5] = nn.y * k; q[6] = nn.z * k; q[7] = bb.x * k; q[8] = bb.y * k; q[9] = bb.z * k;
                q[10] = air.x / spp; q[11] = air.y / spp; q[12] = air.z / spp;
            }
        }
    };
    std::vector<std::thread> t;
    for (int i = 0; i < threads; ++i) t.emplace_back(work);
    for (auto& i : t) i.join();
    FILE* f = nullptr;
    fopen_s(&f, out.c_str(), "wb");
    if (!f) { std::printf("cannot write %s\n", out.c_str()); std::exit(1); }
    const int32_t head[2] = {size, size};
    std::fwrite(head, 4, 2, f);
    std::fwrite(px.data(), 4, px.size(), f);
    std::fclose(f);
}
