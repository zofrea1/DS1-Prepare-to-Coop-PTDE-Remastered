// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#pragma once

// Game rule changes for seamless co-op: the hooks that keep a session alive through boss kills, deaths,
// map changes and warps, keep the guest in their own body, carry the guest's progress home, and apply
// Remastered Seamless Co-op's world rules (teams, world tendency, bonfire warps and lighting).

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace coop::rules {

struct State {
    bool active = false;      // a seamless session is running (we host or we are a guest)
    bool host = false;        // we host
    bool guest = false;       // we are a co-op guest in someone's world
    bool invader = false;     // we invade (vanilla invader rules apply to us)
    bool leaving = false;     // we are leaving on purpose: the game's own leave code may run
    bool closing = false;     // host: the session is being disbanded; the guests are on their way out
    bool invader_present = false;  // an invader is in the session (vanilla multiplayer limits apply)
    bool invader_about = false;    // an invader was let into the session and has not left it: also one still loading,
                                   // whose character no game has yet (session.cpp g_invader_ids)
    bool rest_open = false;        // ... for three minutes: the bonfires work again, and a rest ends the invasion
                                   // (3.1.0; the host's word, session.cpp set_rest_state)
    bool teammate_boss_fight = false;  // a living co-op teammate has a boss gauge up: no rest, no travel
    bool team_invasion = false;  // we invade, undecided, another invader stands: our fall waits (spectate.cpp)
    int own_chr_type = -1;    // guest: our chr type at home (0 human, 8 hollow)
    bool protector = false;   // guest: a blade of the Darkmoon (2.8.0): arrives as a white phantom (hk_arrival)
    // The host's world rules (the host decides, guests mirror them).
    int world_rules = 0;      // Ominous Tome: 0 none, 1 allies are hostile, 2 allies fight in teams, 3 free for all
                              // (1.4.0: allies hostile and locked on to)
    bool taunt = false;       // Dried Fingers: invaders find this world first
    bool infection = false;   // Cursed Pendant: the world we are in counts as pure black World Tendency
    bool duel = false;        // free play (3.1.0): our duel switch is on (the Ominous Tome there; wanted_team)
    int host_map = -1;        // guest: the host's map as last reported (kept while the host's game loads)
};

State& state();
// The invasion bonus (3.1.0, session.cpp): +50 item discovery on top of the game's own figure while it is on.
void set_discovery_bonus(int points);  // 50: +50 (0 none)
// The Cursed Pendant's curse is lifted, or a curse of a previous game left disasters in the saved flags: the maps'
// disasters end. Every map's disaster flag is cleared and the current map's black phantoms die, as the game's own
// events do when a disaster ends. cursed_here: the current map was cursed while we were in it, whatever its flag
// says now. Returns how many maps had a disaster. Game thread.
// The Death Knell's price (2.8.0): our bloodstain, when one lies in the world, keeps half its souls and humanity
// (rounded down). False when there is none with anything in it; otherwise the values before and after.
bool halve_bloodstain(int* souls_was, int* humanity_was, int* souls_now, int* humanity_now);

int end_disasters(bool cursed_here);
// Whether any map's disaster flag is on (the current world's store).
bool disasters_active();
// Installs every hook; returns the number that failed (0 = all in place).
int install();
// Guests run the world's events in their own game (Remastered Seamless Co-op's rule; default on).
void set_guest_world_events(bool on);
// An event's wait for a character's animation ended in this game, which moves that character: `fn` tells the others,
// whose copies never end it themselves (rules.cpp, follow_wait).
void set_anim_done_listener(void (*fn)(int entity, int anim));
// Another player's game said so: a wait of ours for that animation on our copy of the character ends.
void remote_anim_done(int entity, int anim);
// Per-frame upkeep (the room timer, the lock), game thread.
void tick();
// Flags that change in a session's world while seamless rules apply (game thread, value really changed).
void set_flag_listener(void (*fn)(int id, bool on));
// Called after the game's own join copy of the host's flags, which empties our copy of the host's other maps.
void set_join_copy_listener(void (*fn)());
// This character died here since the last load began as one that had died before: by a list of the world's dead
// (the game's at a load, or deadlist.cpp's later) or by its map's script without souls. Says by what, or nullptr.
const char* died_before(uint32_t chr);
// Diagnostics: the caller (return address) that last put this character at 0 since the load began, or 0.
uint32_t zeroed_by(uint32_t chr);
// Our game's runs of map events are not sent to the other players while on (a co-op guest whose copy of the host's
// world is not the host's yet; session.cpp).
void hold_event_runs(bool on);
// The runs held back since the last call.
uint32_t take_held_runs();
// A rest (ours or another player's) is about to reset the world's characters.
void note_world_reset();
// A cutscene is about to move our player into another map (map id, the cutscene's point entity).
void set_cutscene_listener(void (*fn)(int map, int point));
// A trip of our own into another map began at home while our join is under way (once): the join is to be called off.
bool take_trip_first();
void test_trip_first(int ms);  // `tripjoin` (diagnostics): the next join meets such a trip, ms after the Welcome
// Our copy of such a cutscene could not take us there, not even after loading its map here: the map and point,
// once. The session then takes us there itself.
bool take_failed_cutscene(int* map, int* point);
// Our copy of such a cutscene is loading its map to play once the map is there, or is waiting to move us.
bool cutscene_loading();
// The game's cutscene manager has a cutscene queued or playing.
bool cutscene_playing();
// The map the world has us in (FieldArea's WorldRes +0x7E8), -1 unknown. A cutscene's in-place move into another
// map sets it at once; the player's own map id (game::map_id) follows a few seconds later.
int world_map();
// Sets a flag another player changed, without reporting it back.
void apply_remote_flag(int id, bool on);
// ... that the host's world set before we were in it: for our copy of that world, and nothing we witnessed.
void apply_early_flag(int id, bool on);
// Whether another player's game may set this flag in the shared world at all (what apply_remote_flag goes by).
bool flag_from_others(int id);
// Host: the world's map flags (groups 1 and 6 of every map) for a co-op guest who arrived; empty if unreadable.
std::vector<uint8_t> world_flag_snapshot();
// Guest: the host's snapshot replaces those groups in the visited world's store. Returns the blocks written,
// or -1 for a snapshot that does not fit this store (nothing is written then).
int apply_world_flag_snapshot(const uint8_t* data, size_t size);
// Diagnostics: what the last snapshot changed in our copy (flags turned on, off; "group/area/sub-block:bit+" each),
// and how many flags of those groups the visited world's store holds now (-1 unreadable), with its first block.
void last_snapshot_change(int* on, int* off, std::string* examples);
int visited_flag_count(uint32_t* first_block);
// The flags in use are our copy of another player's world, not our own world's.
bool in_visited_store();
// Host: the world's state below the map flags (flags 0-1999: bosses, bells, NPCs) for a co-op guest; empty if
// unreadable.
std::vector<uint8_t> world_global_snapshot();
// Guest: the host's world state replaces ours in the visited world's store, but for the flags that belong to the
// player (kept from our own world). Returns how many flags changed (the first few in `changes`), -1 if unreadable.
int apply_world_globals(const uint8_t* data, size_t size, std::string* changes);
// A boss gauge's character is here and dead (a gauge left up after its fight).
bool gauge_boss_dead(uint32_t handle);
// The characters of the bosses with a health bar that are in this world now.
void gauge_boss_chrs(std::vector<uint32_t>* out);
// The character of a handle (0x10000000 | block << 14 | index), 0 if it is not in this world.
uint32_t chr_of_handle(uint32_t handle);
// RemoteControl `chrstate ENTITY` (tests): the character's state in the log (HP, the disabled bit, flags, AI, mover).
void log_chr_state(int entity);
// RemoteControl `native 1|0` (tests): who moves each enemy goes by the game's own rules alone (rules.cpp
// g_native_rules), for comparing ours with them; `bosstrace ENTITY MS`: that character's rows in the trace file every
// MS ms (0: off).
void set_native_rules(bool on);
bool native_rules();
void set_boss_trace(int entity, int ms);
bool boss_trace_on();
// RemoteControl `hitlog on|off` (tests): each of our player's hits on an enemy in the log, with the gate of the game's
// hit (EnemyIns vt+0x22C) that stopped it or that it was applied. Off, the game's pointer is back. Returns the reply.
const char* hit_log(bool on);
// The character of an enemy's net handle (chr+0x78: block << 11 | place, the same in every game), 0 if none here.
uint32_t chr_by_net_handle(uint32_t handle);
// A guest: the host's last report of this character's HP (the game's HP sync, 0xE40FE0), -1 none.
int host_hp_report(uint32_t chr);

// Bonfire travel (WarpNextStage_Bonfire; `bonfire` is the warp's point, the bonfire object - 980): the host's own
// warp goes ahead and `fn(bonfire)` tells the guests, who follow; a guest's own warp does not go ahead, `fn(bonfire)`
// asks the host to take everyone there. Neither goes while a living teammate fights a boss.
void set_bonfire_warp_listener(void (*fn)(int bonfire));
// Our own world's travel (the host's checks of a guest's request): we own the Lordvessel; the warp list's bonfires
// we have rested at (bit i = entry i); the bonfire is one of them.
bool own_lordvessel();
// A co-op guest rested at this bonfire (its object) in the host's world: it joins the guest's own warp list too (3.9.0).
void open_own_warp(int object_id, const char* why);
uint32_t own_warps();
bool warp_destination(int bonfire);
// A guest: what the host's world has (known: the host reported it). The bonfire menu then offers the warp only
// when the host owns the Lordvessel, and the warp list only the bonfires of the host's world.
void set_host_world(bool known, bool lordvessel, uint32_t warps);
// A bonfire was lit for the first time (Util_RequestLevelUpFirst): `fn(bonfire)` tells the others.
void set_bonfire_lit_listener(void (*fn)(int bonfire));
// A co-op guest kindled a bonfire in the host's world (Util_RequestLevelUp): `fn(bonfire)` tells the host.
void set_bonfire_kindle_listener(void (*fn)(int bonfire));
// The same, on behalf of another player (does not report back). Remastered's own bonfire's warp point (a Remastered
// host's warp, crossplay::stand_in): our game travels to its stand-in point and the load stands us at its spot.
void remote_bonfire_warp(int bonfire);
// Free play, the host's own journey by bonfire, Homeward Bone, miracle or Darksign, right before it goes.
void keep_world_for_others();
void remote_bonfire_lit(int bonfire);
// The local player used a Black Separation Crystal in a seamless session (game thread, inside the player's
// update): `fn(true)` the host closes their world, `fn(false)` a guest goes home. The game's own separation
// (the host's phantom menu, the guest's Lua leave) is skipped.
void set_separation_listener(void (*fn)(bool host));

// WarpNextStageKick is about to run. A dead guest is aimed at their respawn bonfire (the host's, until the
// guest rests). WarpSelfBloodMark's map 0x01000000 has no collision; that kick is not started. Returns true
// when the kick itself must not run.
bool prepare_warp_kick(bool dead);
// The Death Knell's load (knell.cpp): the next load into `map` (area << 24 | block << 16) stands the player at (x, y, z)
// facing `angle` (radians), host or guest, instead of the bonfire, warp point or join point the game would choose. A
// death's respawn still goes to its bonfire. Dropped by that load's placement, or by one into another map.
void place_next_load_at(int map, float x, float y, float z, float angle);
// The same for the way home (1.9.0, session.cpp): where an invader stood when its invasion was accepted. Not a load of
// the invasion (the Death Knell's keeps the session's leaves away for its load; this one must not).
void place_next_load_home(int map, float x, float y, float z, float angle);
// Neither happens any more: the load they were for did not come before the title screen (3.8.0).
void drop_next_placement(const char* why);
// The join's load (a co-op guest's, session.cpp): stands the player where the game stands a player at `bonfire` (the
// host's last bonfire) when it loads that bonfire's map in the host's world; -1 lets the game use the join point.
// Remastered's own bonfire (crossplay::stand_in): at its spot, with its stand-in as the game's bonfire.
void arm_join_bonfire(int bonfire);
// Loads that reached their placement step (the player is put in the loaded map) since the game started.
int placements();

// A boss with a health bar whose fight began in this game since its last load and that still lives (its entity),
// else 0. After a rest it means the fight was lost: only a load puts it back to sleep (world.cpp).
int awake_boss();
// The characters of the boss fights that go on in this game, whoever of them is dead (lostfight.h): their addresses.
std::set<uint32_t> fight_characters();
// The people of the maps who fight the players: Lautrec and his two companions in Anor Londo and the NPC invaders, those of
// them that are here. A person is no EnemyIns (the players' class), so whoever goes through the enemies misses them.
void human_foes(std::vector<uint32_t>* out);
// For the invasion of Lautrec's world (npcfight.cpp): a character by its entity id (0: not here), put away as the maps'
// scripts disable one, its team, and a fog wall taken down.
uint32_t chr_of_entity(int entity);
void put_chr_away(uint32_t chr);
void set_chr_team(uint32_t chr, int team);
void take_wall_down(int id);
// The mark that a map event has ended, off again in this world alone, told to nobody.
void clear_event_end(int id);
// The boss of our boss gauge (its entity), 0 none: the player report passes it on.
int own_gauge_boss();
// A teammate reports this boss on their gauge: if our world holds it, its fight has begun here too.
void note_teammate_boss(int entity);

// Crystal lizards that escaped (2.8.0). A lizard that burrows away (its action 3000) is disabled where it stands, alive;
// only a load of its map brings it back (a rest does not). In a session each game loads on its own (a death's reload,
// the Death Knell's load, a map it walks into), and there the lizard stood again while it stayed gone in the games that
// saw it go (2026-11-29: the Darkroot Basin lizard 1200400 was gone for the host and back for the guest after the
// guest's reload; the guest's copy, moved by the host's game, stood in the open). Each game now tells the others of a
// lizard it sees go, and a game whose copy of one stands hides it as the escape does (and stops its AI, which would
// walk it off with no collision). The list is dropped when our load starts the world over (not a load that keeps it)
// or we are in no session.
// The session's own respawn rule (the user's, 2026-11-29): at any co-op player's rest or death's respawn, the session
// host's game brings back every escaped lizard that no standing player is within sight of (its NpcThinkParam eye_dist,
// 30 m for every lizard), in every game at once: no camping it at its spot.
// Per frame, game thread: true when our list grew (an escape seen here).
bool lizards_tick(bool in_session);
std::vector<int> escaped_lizards();
// Another co-op game's list: added to ours.
void note_escaped_lizards(const int32_t* entities, size_t count, const char* from);
void clear_escaped_lizards(const char* why);
// Host: the escaped lizards no standing player is within sight of now (they come back), and how many stay gone.
std::vector<int> lizards_free_to_return(int* kept);
// The host's word: these lizards come back. Off our list now; each of our copies that is gone is made again from the
// map, as a rest makes the world's enemies, on the next frame (lizards_tick).
void lizards_return(const int32_t* entities, size_t count, const char* why);
// RemoteControl `remake ENTITY` (tests): that character made again from the map now, as a rest makes an enemy.
void test_remake(int entity);
// The next load is a living guest's reload at its bonfire in the host's world after a lost boss fight: it is placed
// and its copy of the host's world starts over as after a death.
void arm_reset_reload();
// The next load follows the host's Homeward Bone or Darksign: the host's world's temporary flags start over in it.
void arm_trip_reload();
// Spectating: this frame's world is drawn as from the floor `chr` stands on (the draw groups, the area's light, the
// connected blocks), instead of ours. With `stream`, what that floor shows is streamed in too (map pieces, objects,
// characters), besides what ours keeps. Null when done, else why not (no floor, its block not loaded here).
// `streamed`: the floor added to what is streamed (a collision that does not leaves it to ours).
const char* draw_from(uint32_t chr, bool stream = false, bool* streamed = nullptr);
// The same from a floor collision (HitIns) of a block in use here: the Death Knell's view on a summon sign.
const char* draw_from_hit(uint32_t hit, bool stream = false, bool* streamed = nullptr);
// Spectating: `map` (a teammate's, as they report it) is kept loaded while this is called every frame, as a floor
// under them connecting to it would: its block is wanted on every WorldRes update. -1 lets it go (so does a second
// without a call). The block's state (7 in use), -1 when this world cannot load that map.
int view_map(int map);
void test_view_one(bool on);  // `viewtour` (diagnostics): off, the view asks for a map while the one before is still here
// The character stands on a floor of a block the view loaded for itself (not in use before it asked), as long as that
// block stays loaded and we have not come into it ourselves.
bool view_only_floor(uint32_t chr);
// The same for a floor collision: a summon sign's.
bool view_only_hit(uint32_t hit);
// The same of a map (area << 24 | block << 16).
bool view_only_map(int map);
// The view's own blocks forgotten (the session ended, or the trip home began: the loads that follow are ours).
void view_loaded_clear();
// A collision (HitIns) loaded enough to stand on, as the game asks of the floor after a load (0xDE3000).
bool floor_ready(uint32_t hit);
// A floor collision named the same way in every game: its map (area << 24 | block << 16) and its place among that
// map's collisions. floor_id: false when the collision is none of a block in use here. floor_by_id: the collision, 0
// when its map is not in use here (or the place is not one of its collisions).
bool floor_id(uint32_t hit, int* map, int* index);
uint32_t floor_by_id(int map, int index);
// The character given `hit` as its floor (SetFloor, as find_floor does). Null when it has it (`changed` when given
// just now), else why not.
const char* give_floor(uint32_t chr, uint32_t hit, bool* changed);
// Spectating: the collision under another player's character (a shape cast down from it, as the game finds the local
// player's floor), given to it as its floor (SetFloor) when it is a block's in use and not its floor already. Null when
// it has that floor (`changed` when it was given just now), else why not.
const char* find_floor(uint32_t chr, bool* changed);
// The character's floor taken away again (SetFloor(0), as the game does to the party's characters at a map switch).
void clear_floor(uint32_t chr);
// The health our character has lost to its lasting effects' ticks (poison, toxic, lava...) since the game started.
long tick_loss();
// The collision under a point (x, y, z) of a block in use here, by the same cast; 0 none.
uint32_t floor_at(const float* pos);
// A lasting effect of the game's (id: 100 a white summon sign) at a point, held by `handle` (0x18 bytes that must stay
// where they are while it lasts); true when it was made. effect_end ends it (nothing when it is gone already) and
// takes the handle out of the game's lists: only then may the handle be used again or its memory freed.
bool effect_at(uint8_t* handle, int id, const float* pos);
void effect_end(uint8_t* handle);
// The map's block (area << 24 | block << 16) is loaded and in use in our game.
bool map_in_use(int map);
// The index of the map's block (area << 24 | block << 16, any lower bits ignored) in this world (WorldRes's block list:
// the index net handles carry, and floors at HitIns +0xF), -1 when it has none. D81 takes another player's own map
// (Info.map) to the map index of their arrival with it.
int map_index(int map);
// An event animation starts on a character other than ours (motion.cpp's hook): bosses and watched enemies are
// followed for a few seconds in the log (diagnostic), and the game whose own event run began it moves the character
// until it ends (the others are told through set_event_lead_listener).
void note_event_anim(uint32_t chr, int anim, bool loop);
// Our game began (start) or ended a scripted move of a character (its net handle, the same in every game): `fn`
// tells the others, who follow ours meanwhile.
void set_event_lead_listener(void (*fn)(uint32_t handle, int entity, int anim, bool start));
// Another player's game (Steam id `leader`) said so.
void remote_event_lead(uint32_t handle, int entity, int anim, bool start, uint64_t leader);

// Per-frame record of where the local player stood, for the bloodstain of a guest who dies in the host's world.
void track_safe_position();

// The other players' characters in our world, for the teams (world rules, invaders).
struct RemotePlayer {
    uint32_t chr = 0;
    bool known = false;    // matched to a session player
    bool invader = false;  // that player invades
    bool blade = false;    // a blade of the Darkmoon (3.2.0): in the world without its password, as an invader is
    bool friendly_fire = false;  // their game puts invaders on the invader team in each other's games (2.8.0)
    bool duel = false;     // free play (3.1.0): a co-op player of the free play world whose duel switch is on
    bool host = false;     // that player hosts (we are a guest)
    int map = -1;          // the map that player last reported standing in (-1 unknown)
    bool away = false;     // their game plays a cutscene or loads (kReportCutscene / kReportLoading): nobody's to hit
};
void set_remote_players(const std::vector<RemotePlayer>& players);
// Our player's chr type (0 human, 2 black, 8 hollow ...), set as the game's arrival in another world sets it (0xEA15B0
// calls 0x455FC0 on the PlayerGameData of a character already standing there). False without a character.
bool set_player_chr_type(int chr_type);

// The Demon Ruins lift that the Centipede Demon's death starts (event 11410400) moves for one game at a time (rules.cpp,
// "one game moves the Demon Ruins lift"); session.cpp picks it among the players standing in its map. `someone`: a
// player is there; `ours`: it is this game; `chr`: that player's character here when it is another game's (0 none
// yet); `who`: their name, for the log.
uint32_t driven_lift_map();  // the lift's map (the map id's high 16 bits)
bool at_lift_top(int map, uint32_t chr);  // this character stands at its top, in Quelaag's Domain (3.9.0)
// Map objects that loop an animation for good (Anor Londo's lifts that run by themselves; rules.cpp kLoopObjects),
// kept in step: the time of each such object loaded here in that map (the map id's high 16 bits), whether a map has
// any, and our object set to another game's time (`from` names it for the log).
// How a player's character is drawn (2.8.0, session.cpp own_look): the game's own, or a phantom of one of these
// colours whatever its chr type (0xF65E00's choice at 0xE4F65E, and 0xF65F10's "drawn as a phantom" at 0xE4F5E0).
enum Look : uint8_t { kLookGame = 0, kLookBlue = 1, kLookWhite = 2, kLookDark = 3 };
struct ChrLook {
    uint32_t chr;
    uint8_t look;
};
void set_looks(const std::vector<ChrLook>& looks);
// The look set for a character by set_looks (kLookGame when none: the game's own drawing).
uint8_t chr_look(uint32_t chr);
struct LoopPhase {
    int entity;
    float time;
    float duration;  // 0: the sender has only its sync part
    bool since380;  // for games of 3.8.0 and later only
};
std::vector<LoopPhase> loop_phases(uint32_t map);
bool loop_map(uint32_t map);
void set_loop_phase(int entity, float time, float duration, const char* from);
void loop_drive_tick();  // each frame (it works ten times a second)
void obj_sync_state(const char* line, char* out, size_t size);  // the test command "objsync"
// The lifts between two maps an invader may call (2.8.0; rules.cpp kInvaderLifts): its event, its own map and the map
// of its other end. session.cpp picks the one co-op game that calls each for the invaders standing in its call areas.
struct InvaderLift {
    int event;
    uint32_t map;
    uint32_t other_map;
};
const InvaderLift* invader_lifts(size_t* n);

// Where a lift stands (its event's own flag): what a host takes of a blade of the Darkmoon's flags.
bool lift_place_flag(int id);
void set_invader_lift_caller(int event, bool ours);
// An invader's game: its player pulled a lever of such a lift (ObjAct id), for the session to pass on. The co-op game
// that calls the lift: an invader pulled that lever (the message from their game).
void set_lever_listener(void (*fn)(int objact));
// Asks the session for a co-op player whose game runs that map's scripts now (the map id's high 16 bits; `fight`: one
// fighting a boss there): their name for the log, null when nobody does (rules.cpp kStartClears).
void set_map_run_query(const char* (*fn)(uint32_t map, bool fight));
// Called as the ending begins in our own game (flag 20 or 21 on), before the game takes its first step of it.
void set_ending_listener(void (*fn)());
void invader_pulled_lever(int objact);
void set_lift_driver(bool someone, bool ours, uint32_t chr, const std::string& who);

// Where the other session players stand, as their own games last reported it (alive, heard from lately).
struct PeerSpot {
    float pos[3] = {};
    int map = -1;
    bool dead = false;  // fallen (spectating, or on the way to their bonfire): their game still runs
    bool invader = false;  // invades: no one an enemy fights, and their game moves no enemy a co-op game would
    bool loading = false;  // their game loads: it moves nothing until it is back
    uint64_t id = 0;       // Steam id
};
void set_peer_spots(const std::vector<PeerSpot>& spots);
// What this game bids for an enemy now (the game's bid with the session's rules on it), for the log.
uint32_t bid_for(uint32_t chr);
// How far the nearest co-op player of another game (not an invader, in our area) stands from a point; -1 with none.
float nearest_coop_player(float x, float y, float z);
// The enemy's AI is off in this game (Set Character AI State, ChrCtrl+0xC0 bit 0).
bool enemy_ai_off(uint32_t chr);

}  // namespace coop::rules
