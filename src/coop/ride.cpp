// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "ride.h"

#include "fpsu_buildcfg.h"
#include "game.h"
#include "hook.h"
#include "log.h"
#include "remote.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// How the game shows a player who stands on a moving object (read in a PTDE game on Anor Londo's lift by the first
// bonfire, object 1511050, 2026-12-18):
//
// The character controller's ground ([[chr+0x28]+0x1C]+0x1C8) is the map object itself while the character stands on
// one, and the player's character keeps which collision part of it (+0x6A0, -1 on anything else) and where it stands
// on that part (+0x6B0: the position in the part's own frame, x along its first axis and so on). Each part is a Havok
// rigid body ([[[obj+0x94]+0x14]+8][part]): its world transform at +0xF0 (three axis columns of four floats, then the
// translation at +0x120), its centre of mass at +0x140, its linear velocity at +0x1B0 and angular velocity at +0x1C0.
// On the lift the player stood at (1.382, 0.5, 0.244) on part 0 the whole way, the lift moving at up to 7.2 m/s.
//
// The player's update (PadManipulator 0xE1DC60) carries that on-part position (sample +0x18/+0x1C, three 13-bit
// fields, 0xD2F1F0) and the part (+0x20) beside the world position, flagged by +0x24. The receiving game (0xE1EDC0)
// uses them only while its copy of the character stands on an object of its own (that copy's ground, the same test):
// it then moves the copy in the part's frame, and the copy rides along. A copy that is not on the object, because
// the object here is a little out of step or has moved on while the copy was still reaching the last update, gets the
// world position alone: an update a fifth of a second old on a lift at 7 m/s is more than a metre off, and the copy
// stands in the air beside the lift or inside it, where no contact brings it back. The game never names the object.
//
// Here each game names it (kRide, on change and every 2 s), and the receiving game turns each update's on-part
// position into a world position on its own copy of that part, led by the part's own motion over the time the
// character takes to reach it.
//
// The game's own ride does not follow the part an update names. 0xE1EDC0 tests only that the copy's ground has
// that part (0xECF0E0: [[obj+0x94]+0x14]+8, the same list); the ride itself (0xE73893, ride mode 1) moves the copy
// in the frame of the part its own contact here reports ([chr+0x28]+0x244, or +0x54, vtable +0x8C). On Firelink's
// lift (2026-12-18, three PCs, both games' cages in step to 0.1 m) a player riding one cage down was drawn on the
// other cage going up in both other games, 34 m off on average and 73 m at most, the game's own ride on in every
// frame of it; the two players on the other cage were drawn right. So while an update is placed on our copy here,
// the game's own ride is kept off for that copy (the update's flag +0x24 and the manipulator's +0x2CC cleared): the
// copy goes to the world positions placed here, which follow the part each update names.

namespace coop::ride {

namespace {

constexpr uint32_t kObjMan = 0x0137D5F8;     // the map object manager
constexpr uint32_t kObjByEntity = 0x00D6B830;  // eax = entity -> map object or 0 (ecx, edx clobbered)
constexpr uint32_t kDecodeLocal = 0x00D2F390;  // edi = out (4 floats), stdcall(sample): the on-part position
constexpr uint32_t kRigidBody = 0x011214D0;    // hkpRigidBody's vtable
constexpr uint32_t kRidePart = 0x6A0;          // PlayerIns: the part of the object it stands on, -1 none
constexpr uint32_t kChrMover = 0x2C;           // a character's manipulator now (another player's: its network one)
constexpr uint32_t kChrRideMode = 0x37C;       // the game's own ride of a copy: 0 off, 1 or 2 on
constexpr uint32_t kSampleRiding = 0x24;       // an update's "on a part" flag (a byte)
constexpr uint32_t kManipRode = 0x2CC;         // the network manipulator: its copy rode on the last update (a byte)
// The manager's blocks (+0x1C count, +0x20 array of 0xEC-byte records): each with its objects (+0x3C count, +0x40
// array of 0xC0-byte ObjIns) and a table sorted by entity id (+0x54 count, +0x58 {entity, handle}); a handle is
// block << 20 | index, with type bits above.
constexpr uint32_t kBlockSize = 0xEC, kObjSize = 0xC0;

bool g_enabled = true;

struct Pose {
    float axis[3][4];  // the part's axes in the world (columns)
    float t[4];
    float com[4];
    float v[4];
    float w[4];
};

bool read_pose(uint32_t body, Pose* out) {
    __try {
        if (*ptr<uint32_t>(body) != kRigidBody) return false;
        std::memcpy(out->axis, ptr<void>(body + 0xF0), sizeof(out->axis));
        std::memcpy(out->t, ptr<void>(body + 0x120), sizeof(out->t));
        std::memcpy(out->com, ptr<void>(body + 0x140), sizeof(out->com));
        std::memcpy(out->v, ptr<void>(body + 0x1B0), sizeof(out->v));
        std::memcpy(out->w, ptr<void>(body + 0x1C0), sizeof(out->w));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    for (float f : out->t) {
        if (!std::isfinite(f)) return false;
    }
    return true;
}

uint32_t object_of(int32_t entity) {
    uint32_t obj = 0;
    __try {
        __asm {
            mov eax, entity
            mov edx, kObjByEntity
            call edx
            mov obj, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        obj = 0;
    }
    return obj;
}

// The rigid body of part `part` of a map object, 0 none.
uint32_t part_body(uint32_t obj, int part) {
    uint32_t hit = 0, list = 0, arr = 0, n = 0, body = 0;
    if (!obj || part < 0 || !read32(obj + 0x94, &hit) || !hit || !read32(hit + 0x14, &list) || !list ||
        !read32(list + 8, &arr) || !arr || !read32(list + 0xC, &n) || static_cast<uint32_t>(part) >= n || n > 4096 ||
        !read32(arr + 4u * static_cast<uint32_t>(part), &body)) {
        return 0;
    }
    return body;
}

// The entity id of a map object, 0 when it is not one with an id.
int32_t entity_of(uint32_t obj) {
    uint32_t man = 0, nb = 0, blocks = 0;
    if (!obj || !read32(kObjMan, &man) || !man || !read32(man + 0x1C, &nb) || !read32(man + 0x20, &blocks) ||
        !blocks || nb > 64) {
        return 0;
    }
    for (uint32_t b = 0; b < nb; ++b) {
        const uint32_t blk = blocks + b * kBlockSize;
        uint32_t n = 0, arr = 0;
        if (!read32(blk + 0x3C, &n) || !read32(blk + 0x40, &arr) || !arr || obj < arr || obj >= arr + n * kObjSize) {
            continue;
        }
        if ((obj - arr) % kObjSize) return 0;
        const uint32_t handle = b << 20 | (obj - arr) / kObjSize;
        uint32_t tn = 0, tab = 0;
        if (!read32(blk + 0x54, &tn) || !read32(blk + 0x58, &tab) || !tab || tn > 65536) return 0;
        for (uint32_t i = 0; i < tn; ++i) {
            uint32_t id = 0, h = 0;
            if (!read32(tab + 8 * i, &id) || !read32(tab + 8 * i + 4, &h)) return 0;
            if ((h & 0x0FFFFFFFu) == handle) return static_cast<int32_t>(id);
        }
        return 0;
    }
    return 0;
}

bool decode_local(uint32_t sample, float out[4]) {
    float buf[4] = {};
    float* p = buf;
    __try {
        __asm {
            push edi
            mov edi, p
            push sample
            mov eax, kDecodeLocal
            call eax
            pop edi
        }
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

bool chr_pos(uint32_t chr, float out[3]) {
    uint32_t mods = 0, ctrl = 0;
    if (!chr || !read32(chr + 0x28, &mods) || !mods || !read32(mods + 0x1C, &ctrl) || !ctrl) return false;
    __try {
        std::memcpy(out, ptr<void>(ctrl + 0x10), 3 * sizeof(float));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

uint32_t chr_ground(uint32_t chr) {
    uint32_t mods = 0, ctrl = 0, ground = 0;
    if (!chr || !read32(chr + 0x28, &mods) || !mods || !read32(mods + 0x1C, &ctrl) || !ctrl ||
        !read32(ctrl + 0x1C8, &ground)) {
        return 0;
    }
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
// ran a trip the other did not, or late; Firelink's lift in Remastered 2026-12-18, a host who had not yet taken its
// first ride down from the Undead Parish and a guest who had, 73 m). The copy is then drawn where they are, the
// game's own ride kept off as well (it would draw them on our copy too), and placed on our copy again once within
// kTogether.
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
    uint32_t chr = 0;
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
// hkpRigidBody's shape at +0x10; the shape's half extents, centre, vertices, planes.
constexpr uint32_t kBodyShape = 0x10, kShapeHalf = 0x20, kShapeCenter = 0x30, kShapeFour = 0x40, kShapeFours = 0x44,
                   kShapeVerts = 0x4C, kShapePlanes = 0x58, kShapePlaneCount = 0x5C;

struct TallBlock {
    float four[4][12];  // hkpConvexVerticesShape's vertices, four at a time: x x x x, y y y y, z z z z
    float planes[kTallPlanes][4];
    float half[4], center[4];
};
bool g_cut_tall = true;
uint32_t g_tall_shape = 0;
TallBlock g_tall_was;

bool tall_block_at(uint32_t body, uint32_t* shape, float** four, float** planes) {
    __try {
        if (!body || *ptr<uint32_t>(body) != kRigidBody) return false;
        const uint32_t s = *ptr<uint32_t>(body + kBodyShape);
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

void cut_tall_block(uint32_t shape, float* four, float* planes) {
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
    const uint32_t chr = game::player();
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
    std::snprintf(cmd, sizeof(cmd), "walkto %.3f %.3f 300", to[0], to[2]);
    remote_queue(cmd);
}
#else
void climb_tick() {}
#endif

}  // namespace

bool own(int32_t* entity, int32_t* part) {
    static uint32_t last_ground = 0;
    static int32_t last_entity = 0;
    const uint32_t chr = game::player();
    uint32_t idx = 0xFFFFFFFFu;
    if (!chr || game::loading()) {
        last_ground = 0;  // a load frees the objects: the same address may hold another one after it
        return false;
    }
    if (!read32(chr + kRidePart, &idx) || static_cast<int32_t>(idx) < 0) return false;
    const uint32_t ground = chr_ground(chr);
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

void set_character(uint64_t from, uint32_t chr) {
    Rider* r = find(from, false);
    if (r) r->chr = chr;
}

void on_update(uint32_t sample, uint32_t manip, double cover) {
    if (!sample || !manip) return;
    Rider* r = nullptr;
    for (Rider& c : g_riders) {
        uint32_t mover = 0;
        if (c.id && c.entity > 0 && c.chr && read32(c.chr + kChrMover, &mover) && mover == manip) {
            r = &c;
            break;
        }
    }
    if (!r) return;
    const double now = clock_s();
    if (now - r->heard_at > kHeardFor) return;
    uint8_t riding = 0, part8 = 0xFF;
    if (!read8(sample + kSampleRiding, &riding) || !riding || !read8(sample + 0x20, &part8)) return;
    const int part = static_cast<int8_t>(part8);
    float local[4];
    if (part < 0 || !decode_local(sample, local)) return;
    const uint32_t body = part_body(object_of(r->entity), part);
    Pose p{};
    if (!body || !read_pose(body, &p)) return;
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
    const double lead = cover > 0 ? (cover < kMaxLead ? cover : kMaxLead) : 0.0;
    float to[3];
    for (int i = 0; i < 3; ++i) {
        to[i] = static_cast<float>(spot[i] + vel[i] * lead);
        if (!std::isfinite(to[i])) return;
    }
    __try {
        std::memcpy(ptr<void>(sample), to, sizeof(to));
        // The game's own ride would move the copy on the part its contact here names (the header): kept off.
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
            const uint32_t obj = object_of(r.entity);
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

void lift_tick() {
    static ULONGLONG next = 0;
    const ULONGLONG t = GetTickCount64();
    climb_tick();
    if (t < next || game::loading() || !game::player()) return;
    next = t + 250;
    if ((static_cast<uint32_t>(game::map_id()) & 0xFFFF0000u) != 0x0F010000u) return;
    uint32_t shape = 0;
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
