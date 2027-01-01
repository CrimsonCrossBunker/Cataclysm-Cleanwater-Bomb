#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_PLAYER_SESSION_STATE_H
#define CATA_SRC_DOMAINS_CHARACTER_PLAYER_SESSION_STATE_H

#include <cstdint>
#include <array>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/crafting/tracked_recipe_types.h"
#include "domains/systems/coordinates.h"
#include "domains/character/character_types.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/player_identity.h"
#include "domains/map/point.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class cata_path;
class diary;
class map_memory;
class memorized_tile;
class monster;
class npc;
class talker;
struct mtype;

namespace ccb::domains::items
{
class ExploredItemMemory;
} // namespace ccb::domains::items

// Monster visible in different directions (safe mode & compass)
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
struct monster_visible_info {
    std::vector<shared_ptr_fast<monster>> new_seen_mon;

    // 7 0 1 / 6 8 2 / 5 4 3 (8 = local monsters)
    std::array<std::vector<safe_reference<Creature>>, 9> unique_types;
    std::array<std::vector<std::pair<const mtype *, int>>, 9> unique_mons;
    std::array<bool, 8> dangerous = {};
    bool has_dangerous_creature_in_proximity = false;

    void remove_npc( npc *n );
};

struct point_of_interest {
    tripoint_abs_omt pos = tripoint_abs_omt::invalid;
    std::string text;
};

enum class avatar_talk_to_result {
    not_started,
    rejected,
    completed
};

namespace ccb::domains::character
{

struct PlayerSessionState {
    struct daily_calories {
        int spent = 0;
        int gained = 0;
        int ingested = 0;
        int total() const noexcept {
            return gained - spent;
        }
        std::map<float, int> activity_levels; // NOLINT(cata-serialize)

        daily_calories();

        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );

        void save_activity( JsonOut &json ) const;
        void read_activity( const JsonObject &data );
    };

    PlayerSessionState();
    ~PlayerSessionState();
    PlayerSessionState( const PlayerSessionState & ) = delete;
    PlayerSessionState &operator=( const PlayerSessionState & ) = delete;
    PlayerSessionState( PlayerSessionState && ) noexcept;
    PlayerSessionState &operator=( PlayerSessionState && ) noexcept;

    zone_sort_viewport_t zone_sort_viewport; // NOLINT(cata-serialize)
    teleporter_list translocators;

    bool dialogue_by_radio = false;
    bool overmap_travel_direct = false;
    bool overmap_travel_driving = false;
    bool overmap_travel_avoid_cities = false;
    std::string dialogue_remote_name;
    std::string preferred_aiming_mode;

    int movecounter = 0;
    units::energy power_prev_turn = 0_kJ;
    units::energy power_balance = 0_kJ;

    vproto_id starting_vehicle = vproto_id::NULL_ID();
    std::vector<mtype_id> starting_pets;
    std::set<character_id> follower_ids;

    mutable bool aim_cache_dirty = true;
    uint64_t aim_cache_generation = 0;

    std::string save_id;
    player_id local_player_id;

    std::unique_ptr<map_memory> player_map_memory;
    std::unique_ptr<ccb::domains::items::ExploredItemMemory> explored_items;
    std::vector<point_of_interest> points_of_interest;
    point_of_interest active_point_of_interest;
    std::unique_ptr<diary> a_diary;
    std::list<daily_calories> calorie_diary;
    std::set<snippet_id> snippets_read;
    std::vector<ccb::domains::crafting::tracked_recipe_entry> tracked_recipes;
    monster_visible_info mon_visible;
    std::unique_ptr<npc> shadow_npc;
    mutable cata::mdarray<bool, point_bub_ms> aim_cache;
    mutable std::optional<mood_face_id> mood_face_cache;
    mutable bool mood_face_horizontal = false;
};

bool has_player_session( const Character &who ) noexcept;
PlayerSessionState *player_session_ptr( Character &who ) noexcept;
const PlayerSessionState *player_session_ptr( const Character &who ) noexcept;
PlayerSessionState &player_session( Character &who );
const PlayerSessionState &player_session( const Character &who );

std::string get_save_id( const Character &who );
void set_save_id( Character &who, const std::string &id );
const player_id &get_player_id( const Character &who );
void assign_new_player_id( Character &who );
void ensure_player_id( Character &who );

void control_npc( Character &who, npc &np, bool debug = false );
void control_npc_menu( Character &who, bool debug = false );

bool should_show_map_memory( const Character &who );
bool save_map_memory( Character &who );
void load_map_memory( Character &who );
void clear_map_memory( Character &who );
void use_guest_map_memory( Character &who, const cata_path &directory );
void use_local_map_memory( Character &who );
bool has_guest_map_memory( const Character &who );
void prepare_map_memory_region( Character &who, const tripoint_abs_ms &p1,
                                const tripoint_abs_ms &p2 );
const memorized_tile &get_memorized_tile( const Character &who, const tripoint_abs_ms &p );
bool has_map_memory_in_region( const Character &who, const tripoint_abs_ms &p1,
                               const tripoint_abs_ms &p2 );
void memorize_terrain( Character &who, const tripoint_abs_ms &p, std::string_view id,
                       int subtile, int rotation );
void memorize_decoration( Character &who, const tripoint_abs_ms &p, std::string_view id,
                          int subtile, int rotation,
                          const std::vector<vehicle_part_sprite> &parts = {} );
void memorize_symbol( Character &who, const tripoint_abs_ms &p, char32_t symbol );
void memorize_clear_decoration( Character &who, const tripoint_abs_ms &p,
                                std::string_view prefix = "" );

std::vector<point_of_interest> get_points_of_interest( const Character &who );
point_of_interest get_active_point_of_interest( const Character &who );
tripoint_abs_omt get_active_mission_target( const Character &who );
void set_active_point_of_interest( Character &who, const point_of_interest &poi );
void add_point_of_interest( Character &who, const point_of_interest &poi );
void delete_point_of_interest( Character &who, tripoint_abs_omt pos );

diary *get_avatar_diary( Character &who );
avatar_talk_to_result talk_to( Character &who, std::unique_ptr<talker> talk_with,
                               bool radio_contact = false,
                               bool is_computer = false,
                               bool is_not_conversation = false,
                               const std::string &debug_topic = "",
                               const std::string &remote_name = "",
                               bool force_debug_topic = true );

void set_pos_abs_only( Character &who, const tripoint_abs_ms &loc );
void add_snippet( Character &who, snippet_id snippet );
bool has_seen_snippet( const Character &who, const snippet_id &snippet );
const std::set<snippet_id> &get_snippets( const Character &who );

void refresh_grab_memory( Character &who, bool erase = true );
void rebuild_aim_cache( const Character &who );
uint64_t aim_generation( const Character &who );
monster_visible_info &get_mon_visible( Character &who );
const monster_visible_info &get_mon_visible( const Character &who );

void add_ingested_kcal( Character &who, int kcal );
std::string total_daily_calories_string( const Character &who );
std::set<character_id> get_followers( const Character &who );
std::set<character_id> get_known_faction_representatives( const Character &who );
const mood_face_id &character_mood_face( const Character &who, bool clear_cache = false );

npc &get_shadow_npc( Character &who );
void export_as_npc( Character &who, const cata_path &path );

teleporter_list &translocators( Character &who );
const teleporter_list &translocators( const Character &who );
std::set<character_id> &follower_ids( Character &who );
const std::set<character_id> &follower_ids( const Character &who );
int &movecounter( Character &who );
int movecounter( const Character &who );
units::energy &power_prev_turn( Character &who );
units::energy power_prev_turn( const Character &who );
units::energy &power_balance( Character &who );
units::energy power_balance( const Character &who );
vproto_id &starting_vehicle( Character &who );
std::vector<mtype_id> &starting_pets( Character &who );
bool &dialogue_by_radio( Character &who );
std::string &dialogue_remote_name( Character &who );
bool &aim_cache_dirty( const Character &who );

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_PLAYER_SESSION_STATE_H
