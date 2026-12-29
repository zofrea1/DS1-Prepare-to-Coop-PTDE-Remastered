// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// The invasion of Knight Lautrec's world (the Black Eye Orb in Anor Londo) with others in the session: who takes part,
// and when it is won or lost. No game code: tests/npcfight_test.cpp plays it. The game's side is npcfight_play.inc.
//
// The game's own way takes the player into a world of its own, by a phantom's load, and a session cannot live beside
// that. But all the fight needs there is one flag, which the map's scripts wait for. So in a session it happens where the
// players are: every co-op game answers that flag "on" while the host says that the fight goes on. Nobody ever writes
// it: nothing of it is saved or sent, and a game that crashes or leaves has nothing left of it.
//
// The host's game decides (Table): it lets the fight begin, hears from each player how they stand in it, and says how it
// ended. Every game, the host's too, keeps its own part (Part).

#include <cstdint>
#include <map>
#include <vector>

namespace coop::npcfight {

constexpr double kGather = 2.5;      // a busy player in the map is tried this long; then they stay where they are
constexpr double kNobodyFor = 1.5;   // nobody has stood for this long: lost
constexpr double kSilent = 6.0;      // a player not heard for this long (they tell every second) counts for nothing
constexpr double kHostSilent = 15.0; // the host's word (every second) not heard for this long: over
constexpr double kWinHold = 4.0;     // his death, then the flag goes and the script pays

// What each player's game tells of its own player (NpcFightMsg::flags).
enum Tells : uint8_t {
    kComing = 1,   // in the map, busy, still tried
    kStands = 2,   // takes part and stands
    kFell = 4,     // fell in this fight
    kSawDeath = 8, // saw him die
};
enum class End : uint8_t { None = 0, Won = 1, Lost = 2, Off = 3 };

// The host's word on a request.
enum class No : uint8_t { None = 0, Invader = 1, Boss = 2, NotHere = 3, Old = 4, Stale = 5, Travel = 6, Already = 7 };

// The host's: who stands in the fight.
class Table {
public:
    void begin(double now) {
        *this = Table{};
        on_ = true;
        began_ = now;
    }
    bool on() const { return on_; }
    void stop() { on_ = false; }
    void told(uint64_t who, uint8_t tells, double now) {
        if (!on_) return;
        who_[who] = {tells, now};
        fell_ |= (tells & kFell) != 0;
        dead_ |= (tells & kSawDeath) != 0;
    }
    void left(uint64_t who) { who_.erase(who); }
    int standing(double now) const {
        int n = 0;
        for (const auto& [id, p] : who_) n += now - p.at <= kSilent && (p.tells & (kComing | kStands)) ? 1 : 0;
        return n;
    }
    // None while it goes on. A death seen in any game wins, also in the moment in which the last one falls.
    End step(double now) {
        if (!on_) return End::None;
        if (dead_) return finish(End::Won);
        if (standing(now) > 0) {
            nobody_ = 0;
            return End::None;
        }
        if (now - began_ < kGather) return End::None;  // the first words are still on the way
        if (nobody_ == 0) nobody_ = now;
        return now - nobody_ >= kNobodyFor ? finish(fell_ ? End::Lost : End::Off) : End::None;
    }

private:
    struct Told {
        uint8_t tells = 0;
        double at = 0;
    };
    End finish(End e) {
        on_ = false;
        return e;
    }
    std::map<uint64_t, Told> who_;
    double began_ = 0, nobody_ = 0;
    bool on_ = false, fell_ = false, dead_ = false;
};

// What a game sees of its own player and of him, each frame.
// What a co-op player's game has told of itself (InfoMore4.caps).
struct Word {
    bool heard = false;  // it has spoken at all
    bool knows = false;  // it says kCapNpcFight
};

// Whether the people who fight the players (rules::human_foes) are scaled, `now` being the answer so far. Health goes
// between the games as a number: the host's, which every other game cuts to its own max for that character. Up to 3.8.0
// no game scaled a person. With one such game in the session he would stand whole there until he is below his own max,
// and could die there of one strong blow while he lives in the host's; in a 3.8.0 host's world he would begin with a
// third of his health. So all co-op players' games scale him, or none. A game not heard yet changes nothing.
inline bool people_scaled(bool now, const std::vector<Word>& mates) {
    bool waits = false;
    for (const Word& w : mates) {
        if (w.heard && !w.knows) return false;
        waits |= !w.heard;
    }
    return waits ? now : true;
}

struct Sight {
    bool loading = false;   // a load, or no character
    bool in_map = false;    // our player is in the fight's map
    bool in_hall = false;   // ... in the hall
    bool standing = false;  // our player is alive
    bool at_rest = false;   // ... and may be moved: no menu, talk, seat, scene
    int health = -1;        // his health here; -1: his map is not loaded here
};

class Part {
public:
    // The host's word that fight `id` goes on. `gathers`: it has only begun. True when this is news.
    bool heard(uint16_t id, bool gathers, double now) {
        if (on_ && id == id_) heard_ = now;
        if (id == over_ || (on_ && id == id_)) return false;
        id_ = id;
        began_ = heard_ = now;
        on_ = true;
        coming_ = gathers;
        in_ = stands_ = fell_ = alive_ = saw_death_ = false;
        end_ = End::None;
        return true;
    }
    // The host's word that it is over.
    void ended(uint16_t id, End e, double now) {
        if (!on_ || id != id_ || end_ != End::None) return;
        coming_ = false;
        end_ = e;
        until_ = e == End::Won ? now + kWinHold : now;
    }
    // The session ended under it.
    void drop() {
        if (on_) close(End::Off);
    }
    // Each frame. True: our player is to be moved to the hall now.
    bool step(const Sight& s, double now) {
        if (s.loading) {
            ran_ = in_ = stands_ = coming_ = alive_ = false;
        } else {
            if (s.health < 0) ran_ = false;
            else if (on_) ran_ = true;  // the map's scripts have seen the flag
            if (s.standing) our_death_ = false;
            if (!s.in_map) in_ = coming_ = false;
        }
        if (on_ && end_ == End::None && now - heard_ > kHostSilent) ended(id_, End::Off, now);
        if (on_ && end_ != End::None && now >= until_) close(end_);
        if (!on_ || s.loading) return false;
        if (in_ && !s.standing) fell_ = our_death_ = true;
        stands_ = in_ && s.standing;
        if (end_ != End::None) return false;
        if (s.health > 0) alive_ = true;
        if (alive_ && s.health == 0) saw_death_ = true;
        bool move = false;
        if (coming_) {
            if (!s.standing || now - began_ > kGather) {
                coming_ = false;
            } else if (s.at_rest) {
                coming_ = false;
                in_ = stands_ = move = true;
            }
        }
        if (!in_ && !coming_ && s.in_hall && s.in_map && s.standing) in_ = stands_ = true;
        return move;
    }
    // The end of a fight, once.
    End take_end() {
        const End e = news_;
        news_ = End::None;
        return e;
    }
    uint8_t tells() const {
        return static_cast<uint8_t>((coming_ ? kComing : 0) | (stands_ ? kStands : 0) | (fell_ ? kFell : 0) |
                                    (saw_death_ ? kSawDeath : 0));
    }
    bool on() const { return on_; }          // the flag's answer
    bool in() const { return on_ && in_; }   // our player takes part, standing or fallen: a boss fight of ours
    uint16_t id() const { return id_; }
    // The death our player lies in (or the one whose load runs) came in the fight: it costs nothing.
    bool our_death() const { return our_death_; }
    // ... and the fight is over without a win: his and his companions' wounds end with it.
    bool lost_with_us() const { return our_death_ && !on_ && last_ != End::Won; }
    // The map's scripts ran the fight in this load, and it was not won: only a load makes a new try.
    bool stale() const { return ran_ && !on_ && last_ != End::Won; }

private:
    void close(End e) {
        on_ = coming_ = in_ = stands_ = false;
        over_ = id_;
        news_ = last_ = e;
    }
    uint16_t id_ = 0, over_ = 0;
    double began_ = 0, heard_ = 0, until_ = 0;
    bool on_ = false, coming_ = false, in_ = false, stands_ = false, fell_ = false;
    bool alive_ = false, saw_death_ = false, our_death_ = false;
    bool ran_ = false;  // the flag was on in this load of the map
    End end_ = End::None, news_ = End::None, last_ = End::None;
};

// Where the n-th player of a fight arrives: side by side across `angle`'s way, each row two metres further on.
struct Spot {
    float across = 0, ahead = 0;
};
inline Spot spot_of(int n) {
    static constexpr float kAcross[] = {0.0f, 1.5f, -1.5f, 3.0f, -3.0f};
    constexpr int kRow = sizeof(kAcross) / sizeof(kAcross[0]);
    if (n < 0) n = 0;
    return {kAcross[n % kRow], 2.0f * static_cast<float>((n / kRow) % 4)};
}

}  // namespace coop::npcfight
