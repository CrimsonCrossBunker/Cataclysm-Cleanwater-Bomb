#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_DISPLAY_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_DISPLAY_H

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_structures.h" // IWYU pragma: export
#include "domains/systems/type_id.h"

struct oter_t;

// A small LRU cache: most oter_id's occur in clumps like forests of swamps.
// This cache helps avoid much more costly lookups in the full hashmap.
struct oter_display_lru {
    static constexpr size_t cache_size = 8; // used below to calculate the next index
    std::array < std::pair < oter_id, oter_t const *>, cache_size > cache;
    size_t cache_next = 0;

    std::pair < std::string, nc_color > get_symbol_and_color( const oter_id &cur_ter,
            om_vision_level, bool show_land_use_codes = false );
};

// "arguments" to oter_symbol_and_color that do not change between calls in a batch
struct oter_display_options {
    struct npc_coloring {
        nc_color color;
        size_t count = 0;
    };

    oter_display_options( tripoint_abs_omt orig, int sight_range ) :
        center( orig ), sight_points( sight_range ) {}

    // Needs a better name
    // Whether or not to draw all sorts of overlays that can blink on the overmap
    bool blink = true;
    // Show debug scent symbols
    bool debug_scent = false;
    // Show mission location by drawing a red background instead of overwriting the tile
    bool hilite_mission = false;
    // Draw the PC location with `hilite()` (blue bg-ish) on terrain at loc instead of '@'
    bool hilite_pc = false;
    // If false, and there is a mission, draw an indicator towards the mission target on an edge
    bool mission_inbounds = true;
    // Darken explored tiles
    bool show_explored = true;
    bool showhordes = true;
    //Highlight others revealed by map use
    bool show_map_revealed = false;
    // Draw anything for the PC (assumed to be at center)
    bool show_pc = true;
    // Draw the weather tiles instead of terrain
    bool show_weather = false;

    // Where the PC is/the center of the map
    tripoint_abs_omt center;
    // How far the PC can see
    int sight_points;

    std::optional < tripoint_abs_omt > mission_target = std::nullopt;
    // Locations of NPCs to draw
    std::unordered_map < tripoint_abs_omt, npc_coloring > npc_color;
    // NPC/player paths to draw
    std::unordered_set < tripoint_abs_omt > npc_path_route;
    std::unordered_map < point_abs_omt, int > player_path_route;

    // Zone to draw and location
    std::string sZoneName;
    tripoint_abs_omt tripointZone = tripoint_abs_omt( -1, -1, -1 );

    // Internal bookkeeping value - only draw edge mission indicator once
    mutable bool drawn_mission = false;
};

// arguments for oter_symbol_and_color pertaining to a single point
struct oter_display_args {

    explicit oter_display_args( om_vision_level vis ) : vision( vis ) {}

    // Can the/has the PC seen this tile
    om_vision_level vision;
    // If this tile is on the edge of the drawn tiles, we may draw a mission indicator on it
    bool edge_tile = false;
    // Check if location is within player line-of-sight
    // These ints are treated as unassigned booleans. Use get_and_assign_los() to reference
    // This allows for easy re-use of these variables without the unnecessary lookups if they aren't used
    int los = -1;
    int los_sky = -1;
};

// Symbol and color to display a overmap tile as - depending on notes, overlays, etc...
// args are updated per call, opts are generated before a batch of calls.
// A pointer to lru may be provided for possible speed improvements.
std::pair < std::string, nc_color > oter_symbol_and_color( ccb::sim::WorldRuntime &rt,
        const tripoint_abs_omt &omp, oter_display_args &args, const oter_display_options &opts,
        oter_display_lru *lru = nullptr );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
std::pair < std::string, nc_color > oter_symbol_and_color( const tripoint_abs_omt &omp,
        oter_display_args &args, const oter_display_options &opts, oter_display_lru *lru = nullptr );

bool is_river( const oter_id &ter );
bool is_water_body( const oter_id &ter );
bool is_water_body_not_shore( const oter_id &ter );
bool is_lake_or_river( const oter_id &ter );
bool is_ocean( const oter_id &ter );
bool is_road( const oter_id &ter );
bool is_highway( const oter_id &ter );
bool is_highway_reserved( const oter_id &ter );
bool is_highway_special( const oter_id &ter );

/**
* Determine if the provided name is a match with the provided overmap terrain
* based on the specified match type.
* @param name is the name we're looking for.
* @param oter is the overmap terrain id we're comparing our name with.
* @param match_type is the matching rule to use when comparing the two values.
*/
bool is_ot_match( const std::string &name, const oter_id &oter,
                  ot_match_type match_type );

/**
* Gets a collection of sectors and their width for usage in placing overmap specials.
* @param sector_width used to divide the OMAPX by OMAPY map into sectors.
*/
om_special_sectors get_sectors( int sector_width,
                                const ccb::sim::WorldRuntime *world = nullptr );

/**
* Returns the string of oter without any directional suffix
*/
std::string_view oter_no_dir( const oter_id &oter );

/**
* Returns the string of oter without any directional, connection, or line suffix
*/
std::string_view oter_no_dir_or_connections( const oter_id &oter );

/**
* Return 0, 1, 2, 3 respectively if the suffix is _north, _west, _south, _east
* Return 0 if there's no suffix
*/
int oter_get_rotation( const oter_id &oter );

/**
* Return the directional suffix or "" if there isn't one.
*/
std::string oter_get_rotation_string( const oter_id &oter );

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_DISPLAY_H
