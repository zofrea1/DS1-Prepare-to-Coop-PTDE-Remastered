// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
// The invasion of Lautrec's world in a session, both editions' code (npcfight_play.h). The including npcfight.cpp has
// the edition's types and offsets before it: Chr, read_health(), set_health(), move_player().
//
// The map's scripts (m15_01, the same in both editions):
//  11510543  waits for flag 11510700; then three fogs stand, three knights of the hall go, and Lautrec (6302) and his
//            companions (6490, 6500) are there.
//  11510541  waits for that flag and one of 1572, 1573, 1577 (which 11510543 has just set); holds the three still until
//            his words are over (11510598, set by his talk script) or our player hits one of them.
//  11510542  his death: 1575 (he is dead) and 8102 (won).
//  11510544  waits until 11510700 is off again with 8102 on: pays the Fire Keeper Soul and his ring, takes the orb, and
//            lays his body there.
//
// They ask flag_answer(), and what the first two write of his story (1570 to 1599: he stays at 1578, "in Anor Londo") and
// 11510598 is not written at all (keeps_flag). So the fight itself changes nothing in any world; his death does.

namespace coop::npcfight {

namespace {

constexpr int kStartFlag = 11510700, kTalkedFlag = 11510598;
constexpr int kInAnorLondo = 1578, kDeadFlag = 1575, kStoryFirst = 1570, kStoryLast = 1599, kStoryBegins = 1572;
constexpr int kWonFlag = 8102;
constexpr int kEventHolds = 11510541, kEventBegins = 11510543, kEventPays = 11510544;
constexpr int kThree[] = {6302, 6490, 6500};
constexpr int kFogs[] = {1511750, 1511752, 1511754};
constexpr uint32_t kMap = 0x0F010000;
// Whom the scripts turn against the player they give this team ("Hostile Ally"): every co-op player's foe, nobody else's.
constexpr int kHostileTeam = 9;
// The hall before Ornstein and Smough, wall to wall.
constexpr float kHallMinX = 440, kHallMaxX = 524, kHallMinZ = 239, kHallMaxZ = 271, kHallMinY = 133, kHallMaxY = 165;
// The game's black invasion point there, for a player who stands where the map has none (1514022).
constexpr game::Vec3 kArrival{520.0f, 136.2f, 255.0f};
constexpr double kInFight = 5.0;    // a player hurt within this long is in a fight
constexpr double kAnswerIn = 6.0;   // the host's answer

Part g_part;
Table g_table;            // the host's
Session g_session;
void (*g_send)(protocol::NpcFightMsg&, uint64_t) = nullptr;
void (*g_say)(Line, const std::wstring&) = nullptr;
uint16_t g_next = 0;      // the host: the next fight's number
uint64_t g_by = 0;
game::Vec3 g_point{};     // where the players arrive
double g_began = 0, g_said_on = 0, g_told_at = 0, g_asked = 0, g_hurt_at = -100;
uint8_t g_told = 0;
int g_last_health = 0;
bool g_awake = false;     // his talk is over, or one of the three was hit: they fight
bool g_won_here = false;  // won in this session
#if FPSU_DIAGNOSTICS
volatile long g_test = 0, g_test_value = 0;  // "npcfight orb" 1, "npcfight hurt N" 2
#endif

double now() { return GetTickCount64() / 1000.0; }

const Mate* mate(uint64_t id) {
    for (const Mate& m : g_session.mates) {
        if (m.id == id) return &m;
    }
    return nullptr;
}
std::wstring name_of(uint64_t id) {
    if (id == g_session.self) return {};
    const Mate* m = mate(id);
    return m && !m->name.empty() ? m->name : L"?";
}
std::string log_name(uint64_t id) {
    if (id == g_session.self) return "us";
    char s[160] = "";
    WideCharToMultiByte(CP_UTF8, 0, name_of(id).c_str(), -1, s, sizeof(s) - 1, nullptr, nullptr);
    return s;
}

protocol::NpcFightMsg message(protocol::NpcFightWhat what, uint16_t fight) {
    protocol::NpcFightMsg m{};
    m.h.magic = protocol::kMagic;
    m.h.type = protocol::kNpcFight;
    m.what = what;
    m.fight = fight;
    return m;
}

Line line_of(No n) {
    switch (n) {
        case No::Invader: return Line::Invader;
        case No::Boss: return Line::Boss;
        case No::Old: return Line::Old;
        case No::Stale: return Line::Stale;
        case No::Travel: return Line::Travel;
        case No::Already: return Line::Already;
        default: return Line::NotHere;
    }
}

bool in_hall(const game::Vec3& p) {
    return p.x > kHallMinX && p.x < kHallMaxX && p.z > kHallMinZ && p.z < kHallMaxZ && p.y > kHallMinY && p.y < kHallMaxY;
}

Sight look() {
    Sight s;
    const Chr me = game::player();
    s.loading = game::loading() || !game::in_game() || !me;
    if (s.loading) return s;
    game::Vec3 at{};
    s.in_map = (static_cast<uint32_t>(game::map_id()) & 0xFFFF0000u) == kMap;
    s.in_hall = game::position(&at, nullptr) && in_hall(at);
    s.standing = !world::local_dead();
    int health = 0, most = 0;
    if (read_health(me, &health, &most)) {
        if (health < g_last_health) g_hurt_at = now();
        g_last_health = health;
    }
    s.at_rest = s.standing && now() - g_hurt_at > kInFight && !world::menu_open() && !world::in_limbo() && !world::reset_pending() &&
                !rules::cutscene_playing() && !rules::cutscene_loading() && !motion::held_event_anim(me) &&
                !spectate::holding() && !knell::viewing();
    if (const Chr him = rules::chr_of_entity(kThree[0]); him && read_health(him, &health, &most)) s.health = std::max(health, 0);
    return s;
}

// Our place among the players of the session, the same in every game.
int our_place() {
    int n = 0;
    for (const Mate& m : g_session.mates) n += m.id < g_session.self ? 1 : 0;
    return n;
}

void arrive() {
    // Side by side across the way to him, looking at him.
    const game::Vec3 him{464.0f, g_point.y, 255.0f};
    const float dx = him.x - g_point.x, dz = him.z - g_point.z;
    const float d = std::max(std::sqrt(dx * dx + dz * dz), 0.1f), ax = dx / d, az = dz / d;
    const Spot spot = spot_of(our_place());
    const game::Vec3 to{g_point.x + ax * spot.ahead - az * spot.across, g_point.y, g_point.z + az * spot.ahead + ax * spot.across};
    const bool done = move_player(to, std::atan2(-ax, -az));
    LOG_INFO("[coop] Lautrec's world: we are put at (%.1f, %.1f, %.1f): %s", to.x, to.y, to.z, done ? "done" : "failed");
}

void take_fight_away() {
    for (int id : kFogs) rules::take_wall_down(id);
    for (int e : kThree) {
        const Chr chr = rules::chr_of_entity(e);
        int health = 0, most = 0;
        if (chr && read_health(chr, &health, &most) && health > 0) rules::put_chr_away(chr);
    }
}

// The fight is over in this game.
void over(End e) {
    const bool here = rules::chr_of_entity(kThree[0]) != 0 && !game::loading();
    LOG_INFO("[coop] Lautrec's world: fight %u is over: %s%s", g_part.id(), e == End::Won ? "won" : e == End::Lost ? "lost" : "called off",
             here ? "" : " (we are in another map)");
    if (e == End::Won) {
        g_won_here = true;
        // His death goes home with everybody; what it pays is each player's own, once (drops_table.inc, by this flag).
        if (!game::flag(kWonFlag)) {
            game::set_flag(kWonFlag, true);
            items::remove_all(kOrb);
        }
    }
    // Whoever has fallen in it loads the map again anyway, and sees him stand there until then.
    if (here && (e == End::Won || !world::local_dead())) take_fight_away();
    for (int id : {kEventBegins, kEventHolds}) rules::clear_event_end(id);
    if (g_say) g_say(e == End::Won ? Line::Won : e == End::Lost ? Line::Lost : Line::Off, {});
}

void begins(uint16_t id, bool gathers, uint64_t by, const float (&at)[3]) {
    if (!g_part.heard(id, gathers, now())) return;
    g_by = by;
    g_point = {at[0], at[1], at[2]};
    g_awake = false;
    g_asked = 0;
    g_told_at = 0;
    LOG_INFO("[coop] Lautrec's world: fight %u begins, by %s; the players arrive at (%.1f, %.1f, %.1f)%s", id, log_name(by).c_str(),
             at[0], at[1], at[2], gathers ? "" : " (it goes on already)");
    if (g_say) g_say(Line::Begins, name_of(by));
}

void say_on(bool first) {
    protocol::NpcFightMsg m = message(protocol::kFightOn, g_part.id());
    m.arg = first || now() - g_began < kGather ? 1 : 0;
    m.by = g_by;
    m.pos[0] = g_point.x;
    m.pos[1] = g_point.y;
    m.pos[2] = g_point.z;
    g_said_on = now();
    g_send(m, 0);
}

// The host: a player's orb. Why not, or None and it has begun. `who`: whose game is too old, or must load first.
No begin(uint64_t by, const float (&at)[3], std::wstring* who) {
    if (g_part.on()) return No::Already;
    if (g_session.hold != No::None) return g_session.hold;
    if (!game::flag(kInAnorLondo) || game::flag(kDeadFlag)) return No::NotHere;
    for (const Mate& m : g_session.mates) {
        if (m.knows) continue;
        *who = m.name;
        return No::Old;
    }
    bool again = stale();
    for (const Mate& m : g_session.mates) again |= m.stale;
    if (again) return No::Stale;
    if (!g_next) g_next = static_cast<uint16_t>(GetTickCount64() / 1000);
    if (!++g_next) ++g_next;
    g_table.begin(now());
    g_began = now();
    begins(g_next, true, by, at);
    say_on(true);
    return No::None;
}

void answer(uint64_t to, No no, const std::wstring& who) {
    LOG_INFO("[coop] Lautrec's world: the Black Eye Orb, used by %s: not now (%d)", log_name(to).c_str(), static_cast<int>(no));
    if (to == g_session.self) {
        if (g_say) g_say(line_of(no), no == No::Old ? who : std::wstring());
        return;
    }
    protocol::NpcFightMsg m = message(protocol::kFightNo, 0);
    m.arg = static_cast<uint8_t>(no);
    for (const Mate& p : g_session.mates) {
        if (no == No::Old && p.name == who) m.by = p.id;
    }
    g_send(m, to);
}

// Where the game's own invasion would stand a player who uses the orb here.
void arrival_point(float (&out)[3]) {
    game::Vec3 at{};
    game::InvasionPoint ip{};
    const bool found = game::position(&at, nullptr) && game::invasion_point(game::play_region(), at, static_cast<int>(kMap), 60.0f, 10.0f, &ip) &&
                       in_hall(ip.pos);
    const game::Vec3 p = found ? ip.pos : kArrival;
    out[0] = p.x;
    out[1] = p.y;
    out[2] = p.z;
}

// The three while it goes on: against the players, and awake in every game as soon as they are in one.
void keep_three() {
    for (int e : kThree) {
        const Chr chr = rules::chr_of_entity(e);
        int health = 0, most = 0;
        if (!chr || !read_health(chr, &health, &most)) continue;
        rules::set_chr_team(chr, kHostileTeam);
        // Not while his scaling comes: his health and his max do not belong together then.
        if (!g_awake && world::share_known(chr) && most > 0 && health < most - most / 100) {
            g_awake = true;
            LOG_INFO("[coop] Lautrec's world: %d is hurt (%d of %d): they fight", e, health, most);
        }
    }
}

}  // namespace

bool on() { return g_part.on(); }
bool in() { return g_part.in(); }
bool stale() { return g_part.stale(); }
bool our_death() { return g_part.our_death(); }
bool lost_with_us() { return g_part.lost_with_us(); }

int flag_answer(int id, bool event_test) {
    if (id != kStartFlag && id != kTalkedFlag && id != kStoryBegins) return 0;
    if (!g_part.on()) return 0;
    if (id == kStartFlag) return 1;
    if (id == kTalkedFlag) return g_awake ? 1 : 2;
    // 1572, for 11510541, the only event of Anor Londo that waits for it: only where that map is loaded.
    return event_test && rules::chr_of_entity(kThree[0]) ? 1 : 0;
}

bool keeps_flag(int id, bool value, int event) {
    if (!g_part.on()) return false;
    if (id == kTalkedFlag) {
        if (value && !g_awake) {
            g_awake = true;
            LOG_INFO("[coop] Lautrec's world: his words are over here: they fight");
            if (g_send) {
                protocol::NpcFightMsg m = message(protocol::kFightAwake, g_part.id());
                g_send(m, 0);
            }
        }
        return true;
    }
    return id >= kStoryFirst && id <= kStoryLast && (event == kEventBegins || event == kEventHolds);
}

bool own_event(int event) { return event == kEventBegins || event == kEventHolds || event == kEventPays; }
bool leaves_no_end(int event) { return event == kEventBegins || event == kEventHolds; }
bool may_be_paid(int event) { return event != kEventPays || g_won_here; }

const int* characters(int* count) {
    *count = static_cast<int>(sizeof(kThree) / sizeof(kThree[0]));
    return kThree;
}

bool use_orb() {
    if (!g_session.on || !g_send) return false;
    float at[3];
    arrival_point(at);
    if (g_session.host) {
        std::wstring who;
        const No no = begin(g_session.self, at, &who);
        if (no != No::None) answer(g_session.self, no, who);
        return true;
    }
    const Mate* host = mate(g_session.host_id);
    if (g_part.on()) {
        if (g_say) g_say(Line::Already, {});
    } else if (!host || !host->knows) {
        if (g_say) g_say(host ? Line::Old : Line::NoAnswer, host ? host->name : std::wstring());
    } else {
        protocol::NpcFightMsg m = message(protocol::kFightAsk, 0);
        std::copy(std::begin(at), std::end(at), m.pos);
        g_asked = now();
        g_send(m, g_session.host_id);
        LOG_INFO("[coop] Lautrec's world: the Black Eye Orb, the host is asked");
    }
    return true;
}

void told(uint64_t from, const protocol::NpcFightMsg& m) {
    if (!g_session.on || !g_send || !mate(from)) return;
    const bool by_host = !g_session.host && from == g_session.host_id;
    const float at[3] = {m.pos[0], m.pos[1], m.pos[2]};
    switch (m.what) {
        case protocol::kFightAsk: {
            if (!g_session.host || !in_hall({at[0], at[1], at[2]})) return;
            std::wstring who;
            const No no = begin(from, at, &who);
            if (no != No::None) answer(from, no, who);
            break;
        }
        case protocol::kFightNo:
            if (!by_host || g_asked == 0) return;
            g_asked = 0;
            if (g_say) g_say(line_of(static_cast<No>(m.arg)), m.by ? m.by == g_session.self ? L"?" : name_of(m.by) : std::wstring());
            break;
        case protocol::kFightOn:
            if (!by_host || !m.fight || !in_hall({at[0], at[1], at[2]})) return;
            begins(m.fight, m.arg != 0, m.by, at);
            break;
        case protocol::kFightPart:
            if (g_session.host && m.fight == g_part.id()) g_table.told(from, m.arg, now());
            break;
        case protocol::kFightAwake:
            if (g_part.on() && m.fight == g_part.id()) g_awake = true;
            break;
        case protocol::kFightOver:
            if (by_host && m.arg >= 1 && m.arg <= 3) g_part.ended(m.fight, static_cast<End>(m.arg), now());
            break;
        default:
            break;
    }
}

void tick(const Session& s, void (*send)(protocol::NpcFightMsg&, uint64_t), void (*say)(Line, const std::wstring&)) {
    const bool same = s.on && g_session.on && s.host == g_session.host && s.host_id == g_session.host_id;
    if (!same) {
        // Another session, or none: nothing of a fight goes on in it.
        g_part.drop();
        g_table.stop();
        g_won_here = false;
        g_asked = 0;
    }
    if (g_session.host) {
        for (const Mate& m : g_session.mates) {
            if (std::none_of(s.mates.begin(), s.mates.end(), [&](const Mate& n) { return n.id == m.id; })) g_table.left(m.id);
        }
    }
    g_session = s;
    g_send = send;
    g_say = say;
    const double t = now();
#if FPSU_DIAGNOSTICS
    if (const long what = InterlockedExchange(&g_test, 0)) {
        if (what == 1) {
            LOG_INFO("[coop] npcfight orb: %s", use_orb() ? "used" : "the game's own way (no session)");
        } else if (const Chr him = rules::chr_of_entity(kThree[0])) {
            set_health(him, static_cast<int>(g_test_value));
            LOG_INFO("[coop] npcfight hurt: Lautrec's health is %ld here", g_test_value);
        }
    }
#endif
    if (g_part.step(look(), t)) arrive();
    if (const End e = g_part.take_end(); e != End::None) over(e);
    if (g_asked > 0 && t - g_asked > kAnswerIn) {
        g_asked = 0;
        g_say(Line::NoAnswer, {});
    }
    if (!g_part.on()) return;
    if (!game::loading()) keep_three();
    const uint8_t tells = g_part.tells();
    if (tells != g_told || t - g_told_at >= 1.0) {
        if (tells != g_told) LOG_INFO("[coop] Lautrec's world: our part is now %02X", tells);
        g_told = tells;
        g_told_at = t;
        if (s.host) {
            g_table.told(s.self, tells, t);
        } else {
            protocol::NpcFightMsg m = message(protocol::kFightPart, g_part.id());
            m.arg = tells;
            send(m, s.host_id);
        }
    }
    if (!s.host || !g_table.on()) return;
    const End e = g_table.step(t);
    if (e != End::None) {
        protocol::NpcFightMsg m = message(protocol::kFightOver, g_part.id());
        m.arg = static_cast<uint8_t>(e);
        send(m, 0);
        g_part.ended(g_part.id(), e, t);
    } else if (t - g_said_on >= 1.0) {
        say_on(false);
        g_part.heard(g_part.id(), false, t);
    }
}

#if FPSU_DIAGNOSTICS
bool command(const char* line, char* reply, size_t size) {
    char cmd[16] = "", what[16] = "";
    int n = 0;
    const int got = sscanf_s(line, "%15s %15s %d", cmd, static_cast<unsigned>(sizeof(cmd)), what, static_cast<unsigned>(sizeof(what)), &n);
    if (got < 1 || std::strcmp(cmd, "npcfight") != 0) return false;
    if (std::strcmp(what, "orb") == 0 || (std::strcmp(what, "hurt") == 0 && got == 3)) {
        g_test_value = n;
        InterlockedExchange(&g_test, what[0] == 'o' ? 1 : 2);
        std::snprintf(reply, size, "npcfight %s: in the log", what);
        return true;
    }
    std::snprintf(reply, size, "npcfight: session %d (host %d), fight %u on %d, we in %d, tells %02X, awake %d, stale %d, won here %d, standing %d",
                  g_session.on, g_session.host, g_part.id(), g_part.on(), g_part.in(), g_part.tells(), g_awake, g_part.stale(), g_won_here,
                  g_table.standing(now()));
    return true;
}
#else
bool command(const char*, char*, size_t) { return false; }
#endif

}  // namespace coop::npcfight
