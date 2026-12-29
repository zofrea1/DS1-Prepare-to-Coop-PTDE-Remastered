// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 zofrea1. Prepare to Co-op Edition; see LICENSE and NOTICE.md.
#include "config.h"

#include "settings.h"  // the Remastered FPS Unlock's INI reader (fps-unlock/src/dsr/settings.h)

#include "../shared/levelcap.h"  // InvaderLevelGap's values (both editions)

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

using startmode::Word;

Word word_of(std::string v) {
    for (char& ch : v) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (v == startmode::kLauncherWord) return Word::launcher;
    if (v == "1" || v == "true" || v == "yes" || v == "on") return Word::on;
    if (v == "0" || v == "false" || v == "no" || v == "off") return Word::off;
    return Word::unclear;
}

// What PrepareToCoop said, line by line: two lines that differ are a mistake, as is a word of its own.
struct Switch {
    Word word = Word::launcher;  // an INI without the key
    bool named = false;
    std::string problem;

    void take(const std::string& val) {
        const Word w = word_of(val);
        if (w == Word::unclear) {
            std::string said;
            for (char ch : val.substr(0, 40)) said += ch >= 0x20 && ch < 0x7F ? ch : '?';
            problem = "the INI (DSR-Coop-FPS-Unlock.ini) says PrepareToCoop = " + said +
                      ", and it can only be launcher, true or false. Write PrepareToCoop = launcher and start the game again.";
        } else if (named && w != word && problem.empty()) {
            problem = "the INI (DSR-Coop-FPS-Unlock.ini) says PrepareToCoop more than once, and not the same. Leave one line of "
                      "them, PrepareToCoop = launcher, and start the game again.";
        }
        word = problem.empty() ? w : Word::unclear;
        named = true;
    }
};

void take_start(bool read, Switch s, bool launched, CoopConfig* c) {
    if (!read) {
        s.word = Word::unclear;
        s.problem = "DSR-Coop-FPS-Unlock.ini is not next to dinput8.dll, or cannot be read. Put the one of the download there, set "
                    "your Password in it and start the game again.";
    } else if (launched && s.word == Word::off) {
        s.problem = "the game was started to play co-op, and the INI (DSR-Coop-FPS-Unlock.ini) says PrepareToCoop = false. Write "
                    "PrepareToCoop = launcher and start the game again.";
    }
    c->start = startmode::choose(launched, s.word);
    if (c->start.run == startmode::Run::nothing) c->start.run = startmode::Run::alone;  // (config.h)
    c->enabled = c->start.run == startmode::Run::coop || c->start.run == startmode::Run::refused;
    if (c->start.run == startmode::Run::refused) c->start_problem = s.problem;
}

}  // namespace

CoopConfig coop_config_load(const wchar_t* dll_path, bool launched) {
    CoopConfig c;
    Switch mod;
    const bool read = settings_read_keys(dll_path, [&c, &mod](const std::string& key, const std::string& val) {
        if (key == "preparetocoop" || key == "seamlesscoop") {  // old name kept
            mod.take(val);
        } else if (key == "password" || key == "cooppassword") {
            std::strncpy(c.password, val.c_str(), sizeof(c.password) - 1);
        } else if (key == "steamappid") {
            c.app_id = std::atoi(val.c_str());
        } else if (key == "allowinvaders") {
            c.allow_invaders = settings_parse_bool(val);
        } else if (key == "invasionrewards") {
            c.invasion_rewards = settings_parse_bool(val);
        } else if (key == "darkmoonprotectors") {
            const int n = std::atoi(val.c_str());
            c.darkmoon_protectors = n < 0 ? 0 : n > 4 ? 4 : n;
        } else if (key == "covenantsummons") {
            c.covenant_summons = settings_parse_bool(val);
        } else if (key == "covenantitems") {
            c.covenant_items = settings_parse_bool(val);
        } else if (key == "invasioncooldown") {
            // Minutes, fractions allowed (1.5 = 90 s), 0 to 10.
            const double minutes = std::atof(val.c_str());
            c.invasion_cooldown_s = minutes <= 0 ? 0 : minutes >= 10 ? 600 : static_cast<int>(minutes * 60 + 0.5);
        } else if (key == "invaderlevelgap") {
            // 10% plus this many soul levels above the world's strongest co-op player; 20 at the least, off: none.
            c.invader_level_gap = levelcap::parse_gap(val);
        } else if (key == "extrainvaders") {
            c.extra_invaders = std::atoi(val.c_str());  // 1 at the least (session.cpp)
        } else if (key == "sealbossfogsduringinvasions") {
            c.seal_boss_fogs = settings_parse_bool(val);
        } else if (key == "invasiondiscoverybonus") {
            c.invasion_bonus = settings_parse_bool(val);
        } else if (key == "bloodymary") {
            c.bloody_mary = settings_parse_bool(val);
        } else if (key == "deathdebuffs") {
            c.death_debuffs = settings_parse_bool(val);
        } else if (key == "guestworldevents") {
            c.guest_world_events = settings_parse_bool(val);
        } else if (key == "bonfireanimations") {
            c.bonfire_animations = settings_parse_bool(val);
        } else if (key == "jollycooperation") {
            c.jolly_cooperation = settings_parse_bool(val);
        } else if (key == "jollytest") {
            c.jolly_test = settings_parse_bool(val);
        } else if (key == "ridesync") {
            c.ride_sync = settings_parse_bool(val);
        } else if (key == "spectatestreaming") {
            c.spectate_streaming = settings_parse_bool(val);
        } else if (key == "enemiesnearotherplayers") {
            c.enemies_near_others = settings_parse_bool(val);
        } else if (key == "deathknellsoullevel") {
            c.knell_soul_level = settings_parse_bool(val);
        } else if (key == "sharedroppeditems") {
            c.share_items = settings_parse_bool(val);
        } else if (key == "onetimedrops") {
            // inventory (the default, and anything unknown), floor, off (drops.h Mode).
            std::string w;
            for (char ch : val) {
                if (!std::isspace(static_cast<unsigned char>(ch))) {
                    w += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                }
            }
            c.one_time_drops = w == "floor" ? 1 : (w == "off" || w == "false" || w == "0") ? 2 : 0;
        } else if (key == "footikplayers") {
            c.foot_ik_players = settings_parse_bool(val);
        } else if (key == "playerlights") {
            c.player_lights = settings_parse_bool(val);
        } else if (key == "phantomlights") {
            c.phantom_lights = settings_parse_bool(val);
        } else if (key == "overheadplayerdisplay") {
            c.overhead_display = std::atoi(val.c_str());
        } else if (key == "networktickrate") {
            c.net_rate = std::atoi(val.c_str());
        } else if (key == "networksmoothing") {
            c.net_smoothing = std::atoi(val.c_str());
        } else if (key == "maxplayers") {
            c.max_players = std::atoi(val.c_str());
        } else if (key == "freeplay") {
            c.free_play = settings_parse_bool(val);
        } else if (key == "lastpassword") {
            std::strncpy(c.last_password, val.c_str(), sizeof(c.last_password) - 1);
        } else if (key == "showactivity") {
            c.show_activity = settings_parse_bool(val);
        } else if (key == "showfriends") {
            c.show_friends = settings_parse_bool(val);
        } else if (key == "friendsjoin") {
            c.friends_join = settings_parse_bool(val);
        } else if (key == "friendsonly") {
            c.friends_only = settings_parse_bool(val);
        } else if (key == "freeplayrealm") {
            std::strncpy(c.free_realm, val.c_str(), sizeof(c.free_realm) - 1);
        } else if (key == "gamelanguage") {
            std::strncpy(c.game_language, val.c_str(), sizeof(c.game_language) - 1);
        } else if (key == "dynamicsmoothing") {
            c.dynamic_smoothing = settings_parse_bool(val);
        } else if (key == "vicinityscaling") {
            c.vicinity_scaling = settings_parse_bool(val);
        } else if (key == "enemyhealthscaling") {
            c.enemy_health = std::atoi(val.c_str());
        } else if (key == "enemydamagescaling") {
            c.enemy_damage = std::atoi(val.c_str());
        } else if (key == "enemyposturescaling") {
            c.enemy_posture = std::atoi(val.c_str());
        } else if (key == "bosshealthscaling") {
            c.boss_health = std::atoi(val.c_str());
        } else if (key == "bossdamagescaling") {
            c.boss_damage = std::atoi(val.c_str());
        } else if (key == "bossposturescaling") {
            c.boss_posture = std::atoi(val.c_str());
        } else if (key == "savefileextension") {
            std::string ext = val;
            if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
            std::string clean;
            for (char ch : ext) {
                if (std::isalnum(static_cast<unsigned char>(ch))) clean += ch;
            }
            if (!clean.empty()) {
                std::memset(c.save_extension, 0, sizeof(c.save_extension));
                std::strncpy(c.save_extension, clean.c_str(), sizeof(c.save_extension) - 1);
            }
        } else if (key == "coophotkeys") {
            c.hotkeys = settings_parse_bool(val);
        } else if (key == "checkforupdates") {
            c.check_updates = settings_parse_bool(val);
        } else if (key == "uploadlogs") {
            c.upload_logs = settings_parse_bool(val);
        } else if (key == "uploadlogsto") {
            std::strncpy(c.upload_logs_to, val.c_str(), sizeof(c.upload_logs_to) - 1);
        } else if (key == "uploadlogsname") {
            std::strncpy(c.upload_logs_name, val.c_str(), sizeof(c.upload_logs_name) - 1);
        } else if (key == "messagesptdespeed") {
            c.messages_ptde_speed = settings_parse_bool(val);
        } else if (key == "gamenetlog") {
            c.game_net_log = settings_parse_bool(val);
        } else if (key == "networkeventlog") {
            c.network_event_log = settings_parse_bool(val);
        } else if (key == "linkunmoddedgames") {
            c.link_unmodded_games = settings_parse_bool(val);
        } else if (key == "crossplay") {
            // Read only with kCrossPlaySetting (config.h, U1); else a CrossPlay = false is only noted for the log.
            if (kCrossPlaySetting) {
                c.cross_play = settings_parse_bool(val);
            } else {
                c.cross_play_key_off = !settings_parse_bool(val);
            }
        } else if (key == "vagrantwanders") {
            c.vagrant_wanders = std::atoi(val.c_str());
        } else if (key == "vagrantstay") {
            c.vagrant_stay = std::atoi(val.c_str());
        } else if (key == "vagrantpassonatquit") {
            c.vagrant_pass_on_at_quit = settings_parse_bool(val);
        } else if (key == "vagrantspotsfirelink") {
            c.vagrant_spots_firelink = settings_parse_bool(val);
        } else if (key == "vagrantcooldown") {
            c.vagrant_cooldown = std::atoi(val.c_str());
        } else if (key == "vagranthumanity") {
            c.vagrant_humanity = std::atoi(val.c_str());
        } else if (key == "vagrantcheckonarrival") {
            c.vagrant_check_on_arrival = settings_parse_bool(val);
        } else if (key == "steamachievements") {
            c.steam_achievements = settings_parse_bool(val);
        } else if (key == "testprotocol") {
            c.test_protocol = std::atoi(val.c_str());
        } else if (key == "testversion") {
            std::strncpy(c.test_version, val.c_str(), sizeof(c.test_version) - 1);
        } else if (key == "testrefusal") {  // Remastered only (config.h)
            for (size_t i = 0; i < val.size() && i + 1 < sizeof(c.test_refusal); ++i) {
                c.test_refusal[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(val[i])));
            }
        } else if (key == "testimport") {  // Remastered only (config.h)
            for (size_t i = 0; i < val.size() && i + 1 < sizeof(c.test_import); ++i) {
                c.test_import[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(val[i])));
            }
        }
    });
    take_start(read, mod, launched, &c);
    return c;
}
