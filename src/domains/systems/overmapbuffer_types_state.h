#pragma once
#ifndef CATA_SRC_OVERMAPBUFFER_TYPES_STATE_H
#define CATA_SRC_OVERMAPBUFFER_TYPES_STATE_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_worldgen.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;
class basecamp;
class npc;
enum class oter_travel_cost_type : int;

enum class platform_npc_lookup_status {
    found,
    authoritative_not_found,
    unknown,
    ambiguous
};

struct platform_npc_lookup_result {
    platform_npc_lookup_status status = platform_npc_lookup_status::unknown;
    shared_ptr_fast<npc> value;
};

namespace om_direction
{
enum class type : int;
}  // namespace om_direction
struct horde_entity;
struct map_data_summary;
struct mapgen_arguments;
struct mongroup;
struct region_settings;

struct overmap_path_params {
    std::map<oter_travel_cost_type, int> travel_cost_per_type;
    bool avoid_danger = true;
    bool avoid_cities = false;
    bool only_known_by_player = true;
    bool allow_diagonal = false;

    void set_cost( const oter_travel_cost_type &type, int v ) {
        travel_cost_per_type.emplace( type, v );
    }
    int get_cost( const oter_travel_cost_type &type ) const {
        auto it = travel_cost_per_type.find( type );
        return it != travel_cost_per_type.end() ? it->second : -1;
    }
    static constexpr int standard_cost = 10;
    static overmap_path_params for_player();
    static overmap_path_params for_npc();
    static overmap_path_params for_land_vehicle( float offroad_coeff, bool tiny, bool amphibious );
    static overmap_path_params for_watercraft();
    static overmap_path_params for_aircraft();
    static overmap_path_params flatten_pathfinding_costs( overmap_path_params orig );
};

struct radio_tower_reference {
    /** The radio tower itself, points into @ref overmap::radios */
    radio_tower *tower;
    /** The global absolute position of the tower (in submap coordinates) */
    point_abs_sm abs_sm_pos;
    /** Perceived signal strength (tower output strength minus distance) */
    int signal_strength;
    explicit operator bool() const {
        return tower != nullptr;
    }
};

struct city_reference {
    static const city_reference invalid;
    /** The city itself, points into @ref overmap::cities */
    const struct city *city;
    /** The global absolute position of the city (in submap coordinates!) */
    tripoint_abs_sm abs_sm_pos;
    /** Distance to center of the search */
    int distance;

    explicit operator bool() const {
        return city != nullptr;
    }

    int get_distance_from_bounds() const;
};

struct camp_reference {
    static const camp_reference invalid;
    /** The camp itself, points into @ref overmap::camps */
    basecamp *camp;
    /** The global absolute position of the camp (in submap coordinates!) */
    tripoint_abs_sm abs_sm_pos;
    /** Distance to center of the search */
    int distance;

    explicit operator bool() const {
        return camp != nullptr;
    }

    int get_distance_from_bounds() const;
};

struct overmap_with_local_coords {
    overmap *om;
    tripoint_om_omt local;

    bool operator!() const {
        return !om;
    }

    explicit operator bool() const {
        return !!om;
    }
};

/*
 * Standard arguments for finding overmap terrain
 * @param origin Location of search
 * @param types vector of Terrain type/matching rule to use to find the type
 * @param search_range The maximum search distance.  If 0, OMAPX is used.
 * @param min_distance Matches within min_distance are ignored.
 * @param must_see If true, only terrain seen by the player should be searched.
 * @param cant_see If true, only terrain not seen by the player should be searched
 * @param existing_overmaps_only If true, will restrict searches to existing overmaps only. This
 * is particularly useful if we want to attempt to add a missing overmap special to an existing
 * overmap rather than creating many overmaps in an attempt to find it.
 * @param om_special If set, the terrain must be part of the specified overmap special.
*/
struct omt_find_params {
    std::vector<std::pair<std::string, ot_match_type>> types;
    int search_range = 0;
    int min_distance = 0;
    bool must_see = false;
    bool cant_see = false;
    bool existing_only = false;
    int min_z = -OVERMAP_DEPTH;
    int max_z = OVERMAP_HEIGHT;
    std::optional<overmap_special_id> om_special = std::nullopt;
};

// Draw-without-replacement deck for unique special spawn rate control.
// Virtual deck of Y cards with X successes, drawn once per eligible overmap.
// Resets on exhaustion. Drawing pauses while to_place > 0. See issue #73618.
struct unique_special_deck_state {
    int successes = 0;       // source total: occurrences.min when deck was created
    int deck_size = 0;       // source total: occurrences.max when deck was created
    int successes_remain = 0; // success cards remaining in current deck cycle
    int cards_remain = 0;    // total cards remaining in current deck cycle
    int to_place = 0;        // successful draws awaiting placement

    bool operator==( const unique_special_deck_state &rhs ) const noexcept {
        return successes == rhs.successes &&
               deck_size == rhs.deck_size &&
               successes_remain == rhs.successes_remain &&
               cards_remain == rhs.cards_remain &&
               to_place == rhs.to_place;
    }

    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &json );
};

struct overmap_tracked_pet {
    int64_t uid = 0;
    character_id owner;
    tripoint_abs_omt position;
    std::string name;

    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &json );
};

/**
* Helper struct for dynamic data about the world's overmaps (not including overmap objects themselves).
* For example: unique overmap special counts, highway intersection locations.
*/
struct overmap_global_state {
    // Set of globally unique overmap specials that have already been placed
    std::unordered_set<overmap_special_id> placed_unique_specials;
    // This tracks the overmap unique specials we have placed. It is used to
    // Adjust weights of special spawns to correct for things like failure to spawn.
    std::unordered_map<overmap_special_id, int> unique_special_count;
    // Deck states for unique special spawn frequency control.
    // Keyed by special ID. Lazily initialized on first access.
    std::unordered_map<overmap_special_id, unique_special_deck_state> unique_special_decks;
    // Global count of number of overmaps generated for this world.
    int overmap_count = 0;
    // Global count of major rivers generated for this world
    int major_river_count = 0;
    // all highway intersections
    highway_intersection_grid highway_intersections;
    // placed regions by overmap
    std::unordered_map<tripoint_abs_om, region_settings_id> placed_regions;
    std::vector<overmap_tracked_pet> tracked_pets;

    void clear();
    void reset();
    void deserialize( const JsonObject &json );
    void serialize( JsonOut &json ) const;
};

struct preloaded_overmap_entry {
    std::string ter_payload;
    cata_path ter_path;
    bool has_ter = false;
    std::string view_payload;
    cata_path view_path;
    bool has_view = false;
};

#endif // CATA_SRC_OVERMAPBUFFER_TYPES_STATE_H
