// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "ride.h"

#include "fpsu_buildcfg.h"
#include "game.h"
#include "hook.h"
#include "log.h"
#include "patches.h"
#include "remote.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// Remastered's twin of PTDE's src/coop/ride.cpp, which tells the whole story (read in PTDE games on Anor Londo's lift
// by the first bonfire and on Firelink's two-cage lift, 2026-12-18). In short: a player's update carries where on a
// collision part of a moving object their character stands and which part, but never the object; the receiving game
// moves its copy of the character on its own ride, in the frame of the object the copy itself stands on here. A copy
// not on it gets the world position alone, and on Firelink's lift, one object with both cages as its parts, a rider
// on the other cage was drawn on ours in PTDE, 34 m off on average. So each game names the object (kRide), the
// receiving game places every update on its own copy of the part the update names, and keeps the game's own ride off
// for that copy.
//
// Remastered's own ride did not draw the wrong cage (Firelink's lift, this PC and the 5600x3d, 2026-12-18, RideSync
// off on one game: the rider on the other cage drawn 0.06 m from their spot at most, riding up and riding down); with
// RideSync on, 0.01 m. Here it is kept for the same behaviour in both editions and for riders while the two copies of
// the object stand apart (kApart), which the game's own ride would draw on our copy. A PTDE player it did draw on the
// wrong cage (39 m off on average, 2026-12-21): the other edition's riders were only measured until then, in case its
// objects numbered their parts otherwise. They do not: the 404 collision files of the maps' objects with an entity id
// hold the same 3989 parts, by name, order and place, in both editions, and no id names another object there.
//
// Remastered's code is the same, with its own offsets (decomp of the receiver 0x3953F0 / decode 0x395950, PTDE
// 0xE1F950 / 0xE1EDC0, and of the ride 0x32DE80, PTDE 0xE73893's function, 2026-12-18):
// * The update (0x28 bytes; crossplay-design.md 3.1): world position +0; the on-part position in three 13-bit fields
//   of +0x1C/+0x20 (decoded by 0x5048B0, PTDE 0xD2F390); the part +0x24 (a byte, getter 0x5048A0; PTDE +0x20); the
//   riding flag +0x19 (PTDE +0x24). The sender (0x3976E0) fills them from PlayerIns +0x94C (the part, vtable +0x4D0)
//   and +0x950 (the position on it, vtable +0x4E0); PTDE +0x6A0 and +0x6B0.
// * The NetworkManipulator (vtable 0x132ECB0) keeps its sample at +0x270 (PTDE +0x254), the ride mode it gave the
//   copy at +0x2E8 (+0x2C8) and "rode on the last update" at +0x2EC (+0x2CC); the copy's ride mode is chr+0x4A4
//   (+0x37C), the first ride frame's position on the part chr+0x480 (+0x360).
// * A character's ground: [[chr+0x68]+0x28]+0x1E8 (PTDE [[chr+0x28]+0x1C]+0x1C8), its position +0x10 of the same.
// * A map object's collision is +0xB8 (PTDE +0x94); its parts [[col+0x28]+0x10][part], [[col+0x28]+0x18] of them
//   (0x2AC980, PTDE 0xECDAB0: [[col+0x14]+8], +0xC), each an hkpRigidBody (vtable 0x145BA88) with its world
//   transform at +0x170 (PTDE +0xF0) and the rest of the motion after it as on PTDE: the centre of mass +0x1C0, the
//   linear velocity +0x230, the angular velocity +0x240.
// * The world object manager [0x1C75DD8]: blocks +0x28 (count) and +0x30 (0x160 bytes each), each with its objects
//   (+0x48 count, +0x50 array of 0x120-byte ObjIns) and its table sorted by entity id (+0x78 count, +0x80 {entity,
//   handle}); a handle is block << 20 | index (0x30C290 / 0x305C50).

namespace coop::ride {

namespace {

constexpr uintptr_t kWorldObjManVar = 0x1C75DD8;
constexpr uintptr_t kObjHandleOf = 0x30C1B0;  // (WorldObjMan, entity) -> handle
constexpr uintptr_t kObjOfHandle = 0x30C290;  // (WorldObjMan, handle) -> object or 0
constexpr uintptr_t kDecodeLocal = 0x5048B0;  // (sample, out) -> out: the on-part position (PTDE 0xD2F390)
constexpr uintptr_t kRigidBodyVt = 0x145BA88;
constexpr uintptr_t kNetManipVt = 0x132ECB0;
constexpr uintptr_t kRidePart = 0x94C;       // PlayerIns: the part of the object it stands on, -1 none (PTDE 0x6A0)
constexpr uintptr_t kChrRideMode = 0x4A4;    // the game's own ride of a copy: 0 off, 1 or 2 on (PTDE 0x37C)
constexpr uintptr_t kManipSample = 0x270;    // the network manipulator's sample (PTDE 0x254)
constexpr uintptr_t kManipRode = 0x2EC;      // its copy rode on the last update (a byte; PTDE 0x2CC)
constexpr uintptr_t kSampleRiding = 0x19;    // an update's "on a part" flag (a byte; PTDE 0x24)
constexpr uintptr_t kSamplePart = 0x24;      // the part (a signed byte; PTDE 0x20)
constexpr uintptr_t kChrCtrl = 0x68, kCtrlBody = 0x28, kBodyGround = 0x1E8;  // PTDE 0x28, 0x1C, 0x1C8
constexpr uintptr_t kObjCollision = 0xB8;    // PTDE 0x94
constexpr uintptr_t kColParts = 0x28, kPartsArray = 0x10, kPartsCount = 0x18;  // PTDE 0x14, 8, 0xC
constexpr uintptr_t kBodyTransform = 0x170, kBodyCom = 0x1C0, kBodyVel = 0x230, kBodyAngVel = 0x240;
constexpr uintptr_t kBlocksCount = 0x28, kBlocksArray = 0x30, kBlockSize = 0x160;
constexpr uintptr_t kObjsCount = 0x48, kObjsArray = 0x50, kObjSize = 0x120;
constexpr uintptr_t kIdsCount = 0x78, kIdsArray = 0x80;

using ObjHandleFn = uint32_t (*)(uintptr_t wom, int entity);
using ObjOfFn = uintptr_t (*)(uintptr_t wom, uint32_t handle);
using DecodeLocalFn = float* (*)(uintptr_t sample, float* out);

bool g_enabled = true;

struct Pose {
    float axis[3][4];  // the part's axes in the world (columns)
    float t[4];
    float com[4];
    float v[4];
    float w[4];
};

bool read_pose(uintptr_t body, Pose* out) {
    if (!body) return false;
    __try {
        if (*ptr<uintptr_t>(body) != va(kRigidBodyVt)) return false;
        std::memcpy(out->axis, ptr<void>(body + kBodyTransform), sizeof(out->axis));
        std::memcpy(out->t, ptr<void>(body + kBodyTransform + 0x30), sizeof(out->t));
        std::memcpy(out->com, ptr<void>(body + kBodyCom), sizeof(out->com));
        std::memcpy(out->v, ptr<void>(body + kBodyVel), sizeof(out->v));
        std::memcpy(out->w, ptr<void>(body + kBodyAngVel), sizeof(out->w));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(out->t[i]) || !std::isfinite(out->com[i]) || !std::isfinite(out->v[i]) ||
            !std::isfinite(out->w[i]) || std::fabs(out->v[i]) > 200.0f || std::fabs(out->w[i]) > 50.0f) {
            return false;
        }
    }
    return true;
}

uintptr_t object_of(int32_t entity) {
    uintptr_t wom = 0;
    if (entity <= 0 || !read_ptr(va(kWorldObjManVar), &wom) || !wom) return 0;
    __try {
        const uint32_t handle = reinterpret_cast<ObjHandleFn>(va(kObjHandleOf))(wom, entity);
        return reinterpret_cast<ObjOfFn>(va(kObjOfHandle))(wom, handle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The rigid body of part `part` of a map object, 0 none.
uintptr_t part_body(uintptr_t obj, int part) {
    uintptr_t col = 0, list = 0, arr = 0, body = 0;
    uint32_t n = 0;
    if (!obj || part < 0 || !read_ptr(obj + kObjCollision, &col) || !col || !read_ptr(col + kColParts, &list) ||
        !list || !read_ptr(list + kPartsArray, &arr) || !arr || !read32(list + kPartsCount, &n) ||
        static_cast<uint32_t>(part) >= n || n > 4096 || !read_ptr(arr + 8u * static_cast<uint32_t>(part), &body)) {
        return 0;
    }
    return body;
}

// The entity id of a map object, 0 when it is not one with an id.
int32_t entity_of(uintptr_t obj) {
    uintptr_t wom = 0, blocks = 0;
    uint32_t nb = 0;
    if (!obj || !read_ptr(va(kWorldObjManVar), &wom) || !wom || !read32(wom + kBlocksCount, &nb) ||
        !read_ptr(wom + kBlocksArray, &blocks) || !blocks || nb > 256) {
        return 0;
    }
    for (uint32_t b = 0; b < nb; ++b) {
        const uintptr_t blk = blocks + b * kBlockSize;
        uintptr_t arr = 0;
        uint32_t n = 0;
        if (!read32(blk + kObjsCount, &n) || !read_ptr(blk + kObjsArray, &arr) || !arr || obj < arr ||
            obj >= arr + n * kObjSize) {
            continue;
        }
        if ((obj - arr) % kObjSize) return 0;
        const uint32_t handle = b << 20 | static_cast<uint32_t>((obj - arr) / kObjSize);
        uintptr_t tab = 0;
        uint32_t tn = 0;
        if (!read32(blk + kIdsCount, &tn) || !read_ptr(blk + kIdsArray, &tab) || !tab || tn > 65536) return 0;
        for (uint32_t i = 0; i < tn; ++i) {
            uint32_t id = 0, h = 0;
            if (!read32(tab + 8 * i, &id) || !read32(tab + 8 * i + 4, &h)) return 0;
            if ((h & 0x0FFFFFFFu) == handle) return static_cast<int32_t>(id);
        }
        return 0;
    }
    return 0;
}

bool decode_local(uintptr_t sample, float out[4]) {
    alignas(16) float buf[4] = {};
    __try {
        reinterpret_cast<DecodeLocalFn>(va(kDecodeLocal))(sample, buf);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(buf[i]) || std::fabs(buf[i]) > 1000.0f) return false;
        out[i] = buf[i];
    }
    out[3] = 0;
    return true;
}

void to_world(const Pose& p, const float local[3], float out[3]) {
    for (int r = 0; r < 3; ++r) {
        out[r] = p.t[r] + p.axis[0][r] * local[0] + p.axis[1][r] * local[1] + p.axis[2][r] * local[2];
    }
}

double dist(const float a[3], const float b[3]) {
    const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

uintptr_t chr_body(uintptr_t chr) {
    uintptr_t ctrl = 0, body = 0;
    if (!chr || !read_ptr(chr + kChrCtrl, &ctrl) || !ctrl || !read_ptr(ctrl + kCtrlBody, &body)) return 0;
    return body;
}

bool chr_pos(uintptr_t chr, float out[3]) {
    const uintptr_t body = chr_body(chr);
    if (!body) return false;
    __try {
        std::memcpy(out, ptr<void>(body + 0x10), 3 * sizeof(float));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

uintptr_t chr_ground(uintptr_t chr) {
    const uintptr_t body = chr_body(chr);
    uintptr_t ground = 0;
    if (!body || !read_ptr(body + kBodyGround, &ground)) return 0;
    return ground;
}

double clock_s() {
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(freq.QuadPart);
}

constexpr double kHeardFor = 5.0;     // a ride named this long ago without a word since is no longer believed
constexpr double kRidingFor = 0.5;    // an update on the object this recently: still riding
constexpr double kLinePeriod = 10.0;  // a rider's line while it rides
constexpr double kMaxLead = 0.5;
// Their own position this far from their spot on our copy: our copy of the object and theirs stand apart (one game
// ran a trip the other did not, or late; Firelink's lift 2026-12-18, a host who had not yet taken its first ride down
// from the Undead Parish and a guest who had, 73 m). The copy is then drawn where they are, the game's own ride kept
// off as well (it would draw them on our copy too), and placed on our copy again once within kTogether.
constexpr double kApart = 4.0;
constexpr double kTogether = 2.0;
// Two copies on the same trip, one of them started late (a stutter as the trip began), are not apart: at the lift's
// 7.2 m/s half a second is 4 m already, and the rider was drawn off the cage for that (a Remastered rider seen from
// PTDE, 2026-12-21). So the limit grows with the part's speed by this much time. And two cages on different trips are
// within kTogether for a moment as they pass each other (0.6 s at most, one of them standing): together again only
// after kTogetherFor of it.
constexpr double kLate = 0.5;
constexpr double kTogetherFor = 1.0;

struct Rider {
    uint64_t id = 0;
    std::string name;
    int32_t entity = 0;
    int32_t part = -1;
    double heard_at = 0;
    uintptr_t chr = 0;
    // The last update on the object.
    float local[3] = {};
    int sample_part = -1;
    double update_at = 0;
    bool apart = false;  // our copy of the object stands apart from theirs (kApart)
    double near_at = 0;  // since when it is within kTogether again, 0: it is not
    // For the line.
    double since = 0;  // the ride's start, or the last line
    int32_t line_entity = 0;
    int updates = 0, placed = 0, left = 0;
    double their_sum = 0, their_max = 0;  // their own position from their spot on our copy, at each update
    int frames = 0, on_ours = 0, native = 0;
    double drawn_sum = 0, drawn_max = 0;  // the character here from their spot on our copy, each frame
};
constexpr int kRiders = 64;  // every other player of the largest session (a place is kept until its player leaves)
Rider g_riders[kRiders];
int g_lines = 0;

Rider* find(uint64_t id, bool make) {
    for (Rider& r : g_riders) {
        if (r.id == id) return &r;
    }
    if (!make) return nullptr;
    for (Rider& r : g_riders) {
        if (r.id == 0) {
            r = Rider{};
            r.id = id;
            return &r;
        }
    }
    return nullptr;
}

void line(Rider& r, double now, bool ended) {
    if (r.updates > 0 || r.frames > 0) {
        if (++g_lines <= 80) {
            char left[96] = "";
            if (r.left > 0) {
                std::snprintf(left, sizeof(left), ", %d left at their own position (our copy apart from theirs)",
                              r.left);
            }
            LOG_INFO("[coop] %s on object %d here, last %.0f s%s: drawn %.2f m from their spot on our copy of it on "
                     "average (at most %.2f m) in %d frames, on our copy %d%% of them and in the game's own ride %d%%; "
                     "their own position was %.2f m from that spot on average (at most %.2f m), %d of %d updates "
                     "placed on our copy%s%s",
                     r.name.c_str(), static_cast<int>(r.line_entity), now - r.since, ended ? " (off it now)" : "",
                     r.frames ? r.drawn_sum / r.frames : 0.0, r.drawn_max, r.frames,
                     r.frames ? 100 * r.on_ours / r.frames : 0, r.frames ? 100 * r.native / r.frames : 0,
                     r.updates ? r.their_sum / r.updates : 0.0, r.their_max, r.placed, r.updates, left,
                     g_enabled ? "" : " (RideSync off: measured only)");
        }
    }
    r.since = now;
    r.updates = r.placed = r.left = r.frames = r.on_ours = r.native = 0;
    r.their_sum = r.their_max = r.drawn_sum = r.drawn_max = 0;
}

// Anor Londo's turning lift (object 1511300, lever and all) carries its collision twice: standing, three still pieces of
// the map (1513301-1513303, one for each of its stops), one mesh with the stairs in it; turning, object 1511310, 68
// solid blocks, which its events (m15_01 11515320, 11515330) put in for the trip and take out after it. One of those,
// o5610_78 (part 66 of 68, the filling below the stairs), is too tall: it stands up through the stairs a third of a turn
// up, from the column to all but the outer 1.5 m, 1.7 m high at the column and 0.2 m at its far end. The still pieces
// have nothing there. So nobody climbs past it while the lift turns, and everybody does once it stands (2026-12-23, a
// player's report; the same block in both editions' o5611.hkx, read there). It is cut off just below the stairs here.
constexpr int32_t kTurningLift = 1511310;
constexpr int kTallPart = 66;
constexpr float kTallTop = 31.1f;  // in the lift's own frame; the stairs above the block are at 31.33 at the lowest
constexpr uint32_t kTallVerts = 16, kTallPlanes = 21;
// Remastered's: hkpRigidBody's shape at +0x20; the shape's half extents, centre, vertices, planes.
constexpr uintptr_t kBodyShape = 0x20, kShapeHalf = 0x30, kShapeCenter = 0x40, kShapeFour = 0x50, kShapeFours = 0x58,
                    kShapeVerts = 0x60, kShapePlanes = 0x68, kShapePlaneCount = 0x70;

struct TallBlock {
    float four[4][12];  // hkpConvexVerticesShape's vertices, four at a time: x x x x, y y y y, z z z z
    float planes[kTallPlanes][4];
    float half[4], center[4];
};
bool g_cut_tall = true;
uintptr_t g_tall_shape = 0;
TallBlock g_tall_was;

bool tall_block_at(uintptr_t body, uintptr_t* shape, float** four, float** planes) {
    __try {
        if (!body || *ptr<uintptr_t>(body) != va(kRigidBodyVt)) return false;
        const uintptr_t s = *ptr<uintptr_t>(body + kBodyShape);
        if (!s || *ptr<uint32_t>(s + kShapeFours) != kTallVerts / 4 || *ptr<uint32_t>(s + kShapeVerts) != kTallVerts ||
            *ptr<uint32_t>(s + kShapePlaneCount) != kTallPlanes) {
            return false;
        }
        *shape = s;
        *four = *ptr<float*>(s + kShapeFour);
        *planes = *ptr<float*>(s + kShapePlanes);
        // The block itself: its far lower corner and its foot, which the cut leaves alone.
        const float* f = *four;
        return std::fabs(f[36 + 2] + 7.394f) < 0.01f && std::fabs(f[36 + 4 + 3] - 25.33f) < 0.01f &&
               std::fabs(f[4] - 25.597f) < 0.01f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void cut_tall_block(uintptr_t shape, float* four, float* planes) {
    TallBlock b;
    __try {
        std::memcpy(b.four, four, sizeof(b.four));
        std::memcpy(b.planes, planes, sizeof(b.planes));
        std::memcpy(b.half, ptr<void>(shape + kShapeHalf), sizeof(b.half));
        std::memcpy(b.center, ptr<void>(shape + kShapeCenter), sizeof(b.center));
        float low = 1e9f, high = -1e9f;
        for (const auto& f : b.four) {
            for (int i = 4; i < 8; ++i) {
                low = f[i] < low ? f[i] : low;
                high = f[i] > high ? f[i] : high;
            }
        }
        if (high <= kTallTop + 0.001f) return;  // cut already
        g_tall_was = b;
        g_tall_shape = shape;
        for (auto& f : b.four) {
            for (int i = 4; i < 8; ++i) f[i] = f[i] < kTallTop ? f[i] : kTallTop;
        }
        for (auto& p : b.planes) {
            if (p[1] < 0.5f) continue;
            p[0] = p[2] = 0.0f;
            p[1] = 1.0f;
            p[3] = -kTallTop;
        }
        b.half[1] = (kTallTop - low) / 2;
        b.center[1] = (kTallTop + low) / 2;
        std::memcpy(four, b.four, sizeof(b.four));
        std::memcpy(planes, b.planes, sizeof(b.planes));
        std::memcpy(ptr<void>(shape + kShapeHalf), b.half, sizeof(b.half));
        std::memcpy(ptr<void>(shape + kShapeCenter), b.center, sizeof(b.center));
        static int lines = 0;
        if (++lines <= 5) {
            LOG_INFO("[coop] Anor Londo's turning lift: the block that stands up through its stairs while it turns "
                     "(part %d, up to %.2f) ends below them now (%.2f)", kTallPart, high, kTallTop);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

#if FPSU_DIAGNOSTICS
int own_part_now() {
    uint32_t idx = 0xFFFFFFFFu;
    const uintptr_t chr = game::player();
    return chr && read32(chr + kRidePart, &idx) ? static_cast<int>(idx) : -1;
}

// The test command "liftclimb ANGLE RADIUS HEIGHT MS": our character is put on the turning lift's stairs (its own frame:
// degrees about its axis, the stairs rise as they fall from -24) and walks up them for MS ms; where it is in that frame
// goes to the log ten times a second.
struct Climb {
    float angle = 0, radius = 0, height = 0;
    int ms = 0;
    volatile bool start = false;
    ULONGLONG from = 0, next = 0;
};
Climb g_climb;

void climb_tick() {
    const ULONGLONG t = GetTickCount64();
    if (!g_climb.start && !g_climb.from) return;
    Pose p{};
    float here[3];
    if (!read_pose(part_body(object_of(kTurningLift), kTallPart), &p) || !chr_pos(game::player(), here)) {
        if (g_climb.start || g_climb.from) LOG_INFO("[coop] liftclimb: the turning lift's blocks or our character are not here");
        g_climb.start = false;
        g_climb.from = 0;
        return;
    }
    char cmd[96];
    if (g_climb.start) {
        g_climb.start = false;
        g_climb.from = t;
        g_climb.next = t + 300;
        const float a = g_climb.angle * 0.01745329f;
        const float local[4] = {g_climb.radius * std::cos(a), g_climb.height, g_climb.radius * std::sin(a), 0};
        float to[3];
        to_world(p, local, to);
        std::snprintf(cmd, sizeof(cmd), "tp %.3f %.3f %.3f 0", to[0], to[1], to[2]);
        remote_queue(cmd);
        return;
    }
    if (t < g_climb.next) return;
    g_climb.next = t + 100;
    const float d[3] = {here[0] - p.t[0], here[1] - p.t[1], here[2] - p.t[2]};
    float l[3];
    for (int i = 0; i < 3; ++i) l[i] = p.axis[i][0] * d[0] + p.axis[i][1] * d[1] + p.axis[i][2] * d[2];
    const float r = std::sqrt(l[0] * l[0] + l[2] * l[2]), a = std::atan2(l[2], l[0]);
    LOG_INFO("[coop] liftclimb %.1f s: angle %.1f, radius %.2f, height %.2f; the lift %.2f m/s up, %.1f degrees/s; part %d",
             (t - g_climb.from) / 1000.0, a / 0.01745329f, r, l[1], p.v[1], p.w[1] / 0.01745329f, own_part_now());
    if (t - g_climb.from > static_cast<ULONGLONG>(g_climb.ms)) {
        g_climb.from = 0;
        return;
    }
    const float b = a - 0.25f;
    const float local[4] = {g_climb.radius * std::cos(b), l[1], g_climb.radius * std::sin(b), 0};
    float to[3];
    to_world(p, local, to);
    // The stick is read against the camera (Trace = true); turned round when that leads down the stairs three times.
    CameraTrace cam;
    if (!camera_trace(&cam)) return;
    static float turned = 0.0f, was = 0.0f;
    static int down = 0;
    const float back = std::remainder(a - was, 6.2831853f);
    down = back > 0.02f && back < 0.5f && t - g_climb.from > 600 ? down + 1 : 0;
    if (down >= 3) {
        turned = turned == 0.0f ? 3.14159265f : 0.0f;
        down = 0;
    }
    was = a;
    float want[2] = {to[0] - here[0], to[2] - here[2]};
    const float len = std::sqrt(want[0] * want[0] + want[1] * want[1]);
    if (len < 0.01f) return;
    want[0] /= len;
    want[1] /= len;
    const float y = cam.yaw + turned;
    std::snprintf(cmd, sizeof(cmd), "stick %.3f %.3f 300", want[0] * std::cos(y) - want[1] * std::sin(y),
                  want[0] * std::sin(y) + want[1] * std::cos(y));
    remote_queue(cmd);
}
#else
void climb_tick() {}
#endif

}  // namespace

bool own(int32_t* entity, int32_t* part) {
    static uintptr_t last_ground = 0;
    static int32_t last_entity = 0;
    const uintptr_t chr = game::player();
    uint32_t idx = 0xFFFFFFFFu;
    if (!chr || game::loading()) {
        last_ground = 0;  // a load frees the objects: the same address may hold another one after it
        return false;
    }
    if (!read32(chr + kRidePart, &idx) || static_cast<int32_t>(idx) < 0) return false;
    const uintptr_t ground = chr_ground(chr);
    if (!ground) return false;
    if (ground != last_ground) {
        last_ground = ground;
        last_entity = entity_of(ground);
    }
    if (last_entity <= 0) return false;
    *entity = last_entity;
    *part = static_cast<int32_t>(idx);
    return true;
}

void heard(uint64_t from, int32_t entity, int32_t part, const char* name) {
    Rider* r = find(from, entity != 0);
    if (!r) return;
    const double now = clock_s();
    if (name) r->name = name;
    if (entity != r->entity) {
        if (r->entity != 0) line(*r, now, entity == 0);
        r->since = now;
        r->line_entity = entity;
        r->apart = false;
        r->near_at = 0;
    }
    r->entity = entity;
    r->part = part;
    r->heard_at = now;
}

void forget(uint64_t from) {
    Rider* r = find(from, false);
    if (!r) return;
    if (r->entity != 0) line(*r, clock_s(), true);
    *r = Rider{};
}

void keep(bool (*present)(uint64_t id)) {
    for (Rider& r : g_riders) {
        if (r.id && !present(r.id)) forget(r.id);
    }
}

bool wants(uint64_t from) {
    const Rider* r = find(from, false);
    return r && r->entity != 0;
}

void set_character(uint64_t from, uintptr_t chr) {
    Rider* r = find(from, false);
    if (r) r->chr = chr;
}

void on_update(uintptr_t sample, double (*cover_of)(uintptr_t manip)) {
    if (!sample) return;
    Rider* r = nullptr;
    uintptr_t manip = 0;
    for (Rider& c : g_riders) {
        if (!c.id || c.entity <= 0 || !c.chr) continue;
        const uintptr_t m = game::manipulator(c.chr);
        uintptr_t vt = 0, s = 0;
        if (m && read_ptr(m, &vt) && vt == va(kNetManipVt) && read_ptr(m + kManipSample, &s) && s == sample) {
            r = &c;
            manip = m;
            break;
        }
    }
    if (!r) return;
    const double now = clock_s();
    if (now - r->heard_at > kHeardFor) return;
    uint8_t riding = 0, part8 = 0xFF;
    if (!read8(sample + kSampleRiding, &riding) || !riding || !read8(sample + kSamplePart, &part8)) return;
    const int part = static_cast<int8_t>(part8);
    float local[4];
    if (part < 0 || !decode_local(sample, local)) return;
    Pose p{};
    if (!read_pose(part_body(object_of(r->entity), part), &p)) return;
    float spot[3];
    to_world(p, local, spot);
    float theirs[3];
    __try {
        std::memcpy(theirs, ptr<void>(sample), sizeof(theirs));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    std::memcpy(r->local, local, sizeof(r->local));
    r->sample_part = part;
    r->update_at = now;
    ++r->updates;
    const double off = dist(theirs, spot);
    r->their_sum += off;
    if (off > r->their_max) r->their_max = off;
    if (!g_enabled) return;
    // The part's motion at that spot: its velocity plus the turn about its centre of mass.
    const float arm[3] = {spot[0] - p.com[0], spot[1] - p.com[1], spot[2] - p.com[2]};
    const float vel[3] = {p.v[0] + p.w[1] * arm[2] - p.w[2] * arm[1], p.v[1] + p.w[2] * arm[0] - p.w[0] * arm[2],
                          p.v[2] + p.w[0] * arm[1] - p.w[1] * arm[0]};
    const double speed = std::sqrt(static_cast<double>(vel[0]) * vel[0] + static_cast<double>(vel[1]) * vel[1] +
                                   static_cast<double>(vel[2]) * vel[2]);
    bool apart = r->apart;
    if (!apart) {
        apart = off > kApart + speed * kLate;
        r->near_at = 0;
    } else if (off > kTogether) {
        r->near_at = 0;
    } else if (r->near_at == 0) {
        r->near_at = now;
    } else {
        apart = now - r->near_at < kTogetherFor;
    }
    if (apart != r->apart) {
        r->apart = apart;
        static int told = 0;
        if (++told <= 40) {
            if (apart) {
                LOG_INFO("[coop] %s on object %d: their own position is %.1f m from their spot on our copy of it, "
                         "our copy stands apart from theirs: drawn where they are until within %.0f m",
                         r->name.c_str(), static_cast<int>(r->entity), off, kTogether);
            } else {
                LOG_INFO("[coop] %s on object %d: within %.1f m of their spot on our copy of it again: placed on it",
                         r->name.c_str(), static_cast<int>(r->entity), off);
            }
        }
    }
    if (apart) {
        __try {
            *ptr<uint8_t>(sample + kSampleRiding) = 0;
            *ptr<uint8_t>(manip + kManipRode) = 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return;
        }
        ++r->left;
        return;
    }
    // That motion over the time the character takes to reach the update.
    const double cover = cover_of ? cover_of(manip) : 0.0;
    const double lead = cover > 0 ? (cover < kMaxLead ? cover : kMaxLead) : 0.0;
    float to[3];
    for (int i = 0; i < 3; ++i) {
        to[i] = static_cast<float>(spot[i] + vel[i] * lead);
        if (!std::isfinite(to[i])) return;
    }
    __try {
        std::memcpy(ptr<void>(sample), to, sizeof(to));
        // The game's own ride would move the copy in the frame of what it stands on here (the header): kept off.
        *ptr<uint8_t>(sample + kSampleRiding) = 0;
        *ptr<uint8_t>(manip + kManipRode) = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    ++r->placed;
}

void tick() {
    const double now = clock_s();
    for (Rider& r : g_riders) {
        if (!r.id || r.entity <= 0) continue;
        const bool riding = r.update_at > 0 && now - r.update_at < kRidingFor && r.sample_part >= 0;
        if (riding && r.chr && !game::loading()) {
            const uintptr_t obj = object_of(r.entity);
            Pose p{};
            float here[3];
            if (obj && read_pose(part_body(obj, r.sample_part), &p) && chr_pos(r.chr, here)) {
                float spot[3];
                to_world(p, r.local, spot);
                const double d = dist(here, spot);
                ++r.frames;
                r.drawn_sum += d;
                if (d > r.drawn_max) r.drawn_max = d;
                if (chr_ground(r.chr) == obj) ++r.on_ours;
                uint32_t mode = 0;
                if (read32(r.chr + kChrRideMode, &mode) && mode != 0) ++r.native;
            }
        }
        if (now - r.since >= kLinePeriod && (r.updates > 0 || r.frames > 0)) line(r, now, false);
    }
}

void describe(int32_t entity, char* reply, size_t size) {
    const uintptr_t obj = object_of(entity);
    uintptr_t col = 0, list = 0;
    uint32_t n = 0;
    if (!obj || !read_ptr(obj + kObjCollision, &col) || !col || !read_ptr(col + kColParts, &list) || !list ||
        !read32(list + kPartsCount, &n)) {
        std::snprintf(reply, size, "rideparts %d: object %llX, no collision here", static_cast<int>(entity),
                      static_cast<unsigned long long>(obj));
        return;
    }
    int at = std::snprintf(reply, size, "rideparts %d: object %llX, %u part(s)", static_cast<int>(entity),
                           static_cast<unsigned long long>(obj), n);
    for (uint32_t i = 0; i < n && i < 16; ++i) {
        const uintptr_t body = part_body(obj, static_cast<int>(i));
        Pose p{};
        if (!read_pose(body, &p)) {
            LOG_INFO("[coop] rideparts %d part %u: body %llX not a rigid body here", static_cast<int>(entity), i,
                     static_cast<unsigned long long>(body));
            continue;
        }
        LOG_INFO("[coop] rideparts %d part %u: body %llX at %.3f %.3f %.3f, axes (%.3f %.3f %.3f) (%.3f %.3f %.3f) "
                 "(%.3f %.3f %.3f), centre of mass %.3f %.3f %.3f, velocity %.3f %.3f %.3f, turn %.4f %.4f %.4f",
                 static_cast<int>(entity), i, static_cast<unsigned long long>(body), p.t[0], p.t[1], p.t[2],
                 p.axis[0][0], p.axis[0][1], p.axis[0][2], p.axis[1][0], p.axis[1][1], p.axis[1][2], p.axis[2][0],
                 p.axis[2][1], p.axis[2][2], p.com[0], p.com[1], p.com[2], p.v[0], p.v[1], p.v[2], p.w[0], p.w[1],
                 p.w[2]);
        if (at > 0 && static_cast<size_t>(at) < size) {
            at += std::snprintf(reply + at, size - at, " | %u: %.2f %.2f %.2f v %.2f %.2f %.2f", i, p.t[0], p.t[1],
                                p.t[2], p.v[0], p.v[1], p.v[2]);
        }
    }
}

void lift_tick() {
    static ULONGLONG next = 0;
    const ULONGLONG t = GetTickCount64();
    climb_tick();
    if (t < next || game::loading() || !game::player()) return;
    next = t + 250;
    if ((static_cast<uint32_t>(game::map_id()) & 0xFFFF0000u) != 0x0F010000u) return;
    uintptr_t shape = 0;
    float *four = nullptr, *planes = nullptr;
    if (!tall_block_at(part_body(object_of(kTurningLift), kTallPart), &shape, &four, &planes)) return;
    if (g_cut_tall) {
        cut_tall_block(shape, four, planes);
    } else if (shape == g_tall_shape) {
        __try {
            std::memcpy(four, g_tall_was.four, sizeof(g_tall_was.four));
            std::memcpy(planes, g_tall_was.planes, sizeof(g_tall_was.planes));
            std::memcpy(ptr<void>(shape + kShapeHalf), g_tall_was.half, sizeof(g_tall_was.half));
            std::memcpy(ptr<void>(shape + kShapeCenter), g_tall_was.center, sizeof(g_tall_was.center));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        g_tall_shape = 0;
    }
}

void set_lift_cut(bool on) { g_cut_tall = on; }

#if FPSU_DIAGNOSTICS
void climb(float angle, float radius, float height, int ms) {
    g_climb.angle = angle;
    g_climb.radius = radius;
    g_climb.height = height;
    g_climb.ms = ms;
    g_climb.start = true;
}
#else
void climb(float, float, float, int) {}
#endif

void set_enabled(bool on) { g_enabled = on; }
bool enabled() { return g_enabled; }

}  // namespace coop::ride
