#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H

#include "domains/map/cube_direction.h" // IWYU pragma: export
#include "domains/worldgen/omdata.h" // IWYU pragma: export
#include "domains/worldgen/overmap.h" // IWYU pragma: export
#include "domains/worldgen/north_america.h" // IWYU pragma: export
#include "domains/worldgen/north_america_ecology.h" // IWYU pragma: export
#include "domains/worldgen/north_america_elevation.h" // IWYU pragma: export
#include "domains/worldgen/north_america_transport.h" // IWYU pragma: export

#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/worldgen/city.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/systems/common_types.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/creatures/horde_map.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/systems/mapgendata.h" // IWYU pragma: export
#include "domains/systems/mdarray.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <sstream> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/auto_note.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/systems/cata_path.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/map/cuboid_rectangle.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/systems/filesystem.h" // IWYU pragma: export
#include "domains/map/flood_fill.h" // IWYU pragma: export
#include "domains/creatures/horde_entity.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "domains/map/map_extras.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/mapbuffer.h" // IWYU pragma: export
#include "domains/worldgen/mapgen_post_process.h" // IWYU pragma: export
#include "domains/systems/math_defines.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/worldgen/overmap_connection.h" // IWYU pragma: export
#include "domains/worldgen/overmap_map_data_cache.h" // IWYU pragma: export
#include "domains/worldgen/overmap_noise.h" // IWYU pragma: export
#include "domains/worldgen/overmap_types.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/systems/path_info.h" // IWYU pragma: export
#include "domains/worldgen/regional_settings.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/rotatable_symbols.h" // IWYU pragma: export
#include "domains/systems/sets_intersect.h" // IWYU pragma: export
#include "domains/map/simple_pathfinding.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/systems/text_snippets.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/game/worldfactory.h" // IWYU pragma: export
#include <bitset>
#include "domains/systems/zzip.h" // IWYU pragma: export

struct overmap_road_cell_scratch {
    std::uint8_t state = 0;
    bool existing_connection = false;
    bool is_water = false;
    bool is_bridge = false;
    const overmap_connection::subtype *subtype = nullptr;
    oter_id id;
};

struct overmap_gen_scratch {
    std::array<bool, 2> controlled_highway_ready{ false, false };
    std::array<std::vector<unsigned char>, 2> controlled_highway_grid;
    std::array<bool, 4> building_blocked_ready{ false, false, false, false };
    std::array<std::shared_ptr<const std::vector<unsigned char>>, 4> building_blocked_grid;
    bool surface_corners_ready = false;
    std::vector<double> surface_corners;
    std::vector<std::uint32_t> road_cell_stamps;
    std::vector<overmap_road_cell_scratch> road_cells;
    std::uint32_t road_cell_stamp = 0;
    std::vector<std::uint32_t> bfs_visited_stamps;
    std::uint32_t bfs_visited_stamp = 0;
    std::vector<point_om_omt> bfs_queue;
    bool placed_specials_valid = true;
    std::unordered_set<overmap_special_id> placed_special_ids;
    std::uint32_t safe_worldgen_z_mask = 0;
    std::array<std::unique_ptr<std::bitset<OMAPX * OMAPY>>, OVERMAP_LAYERS> safe_worldgen_bits;

    void mark_safe_worldgen( const tripoint_om_omt &p ) {
        const int z_idx = p.z() + OVERMAP_DEPTH;
        if( z_idx < 0 || z_idx >= OVERMAP_LAYERS ||
            p.x() < 0 || p.x() >= OMAPX || p.y() < 0 || p.y() >= OMAPY ) {
            return;
        }
        std::unique_ptr<std::bitset<OMAPX * OMAPY>> &bits = safe_worldgen_bits[z_idx];
        if( !bits ) {
            bits = std::make_unique<std::bitset<OMAPX * OMAPY>>();
        }
        bits->set( static_cast<std::size_t>( p.y() * OMAPX + p.x() ) );
        safe_worldgen_z_mask |= ( 1U << static_cast<unsigned>( z_idx ) );
    }

    void rebuild_safe_worldgen( const std::unordered_set<tripoint_om_omt> &tiles ) {
        safe_worldgen_z_mask = 0;
        for( auto &bits : safe_worldgen_bits ) {
            if( bits ) {
                bits->reset();
            }
        }
        for( const tripoint_om_omt &p : tiles ) {
            mark_safe_worldgen( p );
        }
    }
};

namespace ccb::internal::overmap_split
{
bool allows_atlas_military_base( const ccb::sim::WorldRuntime *world,
                                 const overmap_special &special );
bool can_place_on_atlas_wilderness_lot( const overmap &om,
                                        const overmap_special_locations &elem,
                                        const tripoint_om_omt &rp, const oter_id &tid );
bool rural_special_site_suitable( const overmap &om, const overmap_special &special,
                                  point_abs_omt base, const tripoint_om_omt &p,
                                  om_direction::type dir );
std::uint64_t hash_overmap_payload( const std::string &payload ) noexcept;
bool is_static_ter_cache_clean( const overmap &om, const overmap_save_cache &cache ) noexcept;
void record_saved_dynamic_signature( const overmap &om );
void save_overmap_view_sync( const overmap &om, const cata_path &plr_path );
void save_overmap_terrain_sync( const overmap &om, const cata_path &overmaps_folder,
                                const cata_path &zzip_path,
                                const std::filesystem::path &terfilename_path,
                                const cata_path &uncompressed_ter, bool compressed );
} // namespace ccb::internal::overmap_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_INTERNAL_H
