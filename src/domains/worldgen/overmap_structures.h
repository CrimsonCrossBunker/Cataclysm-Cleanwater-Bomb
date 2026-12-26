#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_STRUCTURES_H
#define CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_STRUCTURES_H

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/systems/enums.h"
#include "domains/systems/hash_utils.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/mdarray.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/overmap_types.h" // IWYU pragma: keep
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/type_id.h"

class JsonArray;
class JsonObject;
class JsonOut;
class JsonValue;
class cata_path;
class character_id;
class monster;
class npc;
class overmap_connection;
struct horde_entity;
struct pp_resolved_generator;
struct map_data_summary;
struct region_settings;
namespace north_america
{
enum class terrain;
struct road_cell;
} // namespace north_america
template <typename T> struct enum_traits;

struct om_note {
    std::string text;
    point_om_omt p;
    bool dangerous = false;
    int danger_radius = 0;
};

struct om_map_extra {
    map_extra_id id;
    point_om_omt p;
};

namespace om_lines
{
struct type {
    uint32_t symbol;
    size_t mapgen;
    MULTITILE_TYPE subtile;
    int rotation;
    std::string suffix;
};

const std::array<std::string, 5> mapgen_suffixes = { {
        "_straight", "_curved", "_end", "_tee", "_four_way"
    }
};

const std::array < type, 1 + om_direction::bits > all = { {
        { UTF8_getch( LINE_XXXX_S ), 4, unconnected,  0, "_isolated"  }, // 0  ----
        { UTF8_getch( LINE_XOXO_S ), 2, end_piece,    2, "_end_south" }, // 1  ---n
        { UTF8_getch( LINE_OXOX_S ), 2, end_piece,    1, "_end_west"  }, // 2  --e-
        { UTF8_getch( LINE_XXOO_S ), 1, corner,       1, "_ne"        }, // 3  --en
        { UTF8_getch( LINE_XOXO_S ), 2, end_piece,    0, "_end_north" }, // 4  -s--
        { UTF8_getch( LINE_XOXO_S ), 0, edge,         0, "_ns"        }, // 5  -s-n
        { UTF8_getch( LINE_OXXO_S ), 1, corner,       0, "_es"        }, // 6  -se-
        { UTF8_getch( LINE_XXXO_S ), 3, t_connection, 1, "_nes"       }, // 7  -sen
        { UTF8_getch( LINE_OXOX_S ), 2, end_piece,    3, "_end_east"  }, // 8  w---
        { UTF8_getch( LINE_XOOX_S ), 1, corner,       2, "_wn"        }, // 9  w--n
        { UTF8_getch( LINE_OXOX_S ), 0, edge,         1, "_ew"        }, // 10 w-e-
        { UTF8_getch( LINE_XXOX_S ), 3, t_connection, 2, "_new"       }, // 11 w-en
        { UTF8_getch( LINE_OOXX_S ), 1, corner,       3, "_sw"        }, // 12 ws--
        { UTF8_getch( LINE_XOXX_S ), 3, t_connection, 3, "_nsw"       }, // 13 ws-n
        { UTF8_getch( LINE_OXXX_S ), 3, t_connection, 0, "_esw"       }, // 14 wse-
        { UTF8_getch( LINE_XXXX_S ), 4, center,       0, "_nesw"      } // 15 wsen
    }
};

const size_t size = all.size();
const size_t invalid = 0;

inline constexpr size_t rotate( size_t line, om_direction::type dir )
{
    if( dir == om_direction::type::invalid ) {
        return line;
    }
    // Bitwise rotation to the left.
    return ( ( line << static_cast<size_t>( dir ) ) |
             ( line >> ( om_direction::size - static_cast<size_t>( dir ) ) ) ) & om_direction::bits;
}

inline constexpr size_t set_segment( size_t line, om_direction::type dir )
{
    if( dir == om_direction::type::invalid ) {
        return line;
    }
    return line | 1 << static_cast<int>( dir );
}

inline constexpr bool has_segment( size_t line, om_direction::type dir )
{
    if( dir == om_direction::type::invalid ) {
        return false;
    }
    return static_cast<bool>( line & 1 << static_cast<int>( dir ) );
}

inline constexpr bool is_straight( size_t line )
{
    return line == 1
           || line == 2
           || line == 4
           || line == 5
           || line == 8
           || line == 10;
}

size_t from_dir( om_direction::type dir );

} // namespace om_lines

struct om_vehicle {
    tripoint_om_omt p; // overmap coordinates of tracked vehicle
    std::string name;
};

enum class radio_type : int {
    MESSAGE_BROADCAST,
    WEATHER_RADIO
};

extern std::map<radio_type, std::string> radio_type_names;

constexpr int RADIO_MIN_STRENGTH = 120;
constexpr int RADIO_MAX_STRENGTH = 360;
/*
* Indentation from edge of overmap where neighbouring rivers and nodes aren't checked
* to avoid corners, where starts/ends would be arbitrary
* TODO: could be smaller?
*/
constexpr int RIVER_BORDER = 10;
constexpr int RIVER_Z = 0;
constexpr int HIGHWAY_MAX_CONNECTIONS = 4;

struct radio_tower {
    // local (to the containing overmap) submap coordinates
    point_om_sm pos;
    int strength;
    radio_type type;
    std::string message;
    int frequency;
    explicit radio_tower( const point_om_sm &p, int S = -1, const std::string &M = "",
                          radio_type T = radio_type::MESSAGE_BROADCAST,
                          const ccb::sim::WorldRuntime *world = nullptr ) :
        pos( p ), strength( S ), type( T ), message( M ) {
        frequency = ccb::sim::random::range( world, 0, INT_MAX );
    }
};

enum class om_vision_level : int8_t {
    unseen = 0,
    // Vague details from a quick glance
    // Broad geographical features - forest,field,buildings,water
    vague,
    // A scan from a distance
    // Track roads, distinguish obvious features (farms from fields)
    outlines,
    // Detailed scan from a distance
    // General building types, some hard to spot features become clear
    details,
    // Full knowledge of the tile
    full,
    last
};

template<>
struct enum_traits<om_vision_level> {
    static constexpr om_vision_level last = om_vision_level::last;
};

struct map_layer {
    cata::mdarray<oter_id, point_om_omt> terrain;
    cata::mdarray<om_vision_level, point_om_omt> visible;
    cata::mdarray<bool, point_om_omt> explored;
    cata::mdarray<std::shared_ptr<map_data_summary>, point_om_omt> map_cache;
    std::vector<om_note> notes;
    std::vector<om_map_extra> extras;
    bool has_custom_map_data = false; // NOLINT(cata-serialize)
};

struct om_special_sectors {
    std::vector<point_om_omt> sectors;
    int sector_width;
};

// Wrapper around an overmap special to track progress of placing specials.
struct overmap_special_placement {
    int instances_placed;
    const overmap_special *special_details;
};

// Wrapper around a river node to contain river data.
// Could be used to determine entry/exit points for boats across overmaps.
// Could also contain name.
struct overmap_river_node {
    const point_om_omt river_start;
    const point_om_omt river_end;
    point_om_omt control_p1 = point_om_omt::invalid; // control points for the Bezier curve
    point_om_omt control_p2 = point_om_omt::invalid;
    const size_t size = 0; // total omt of this river
    bool is_branch = false; //was this river placed by place_rivers(), or place_river()?
};

// River data gathered from an existing adjacent overmap
struct overmap_river_border {
    std::vector<point_om_omt> border_river_omt; // OMT river points from the adjacent overmap's border
    std::vector<point_om_omt>
    border_river_nodes_omt; // OMT river node points from the adjacent overmap's border
    std::vector<const overmap_river_node *>
    border_river_nodes; //river nodes from the adjacent overmap's border
};

// Contains positions of highway entries, exits, and intersections for an overmap
struct overmap_highway_node {
    std::array<point_om_omt, HIGHWAY_MAX_CONNECTIONS> highway_ends;
};

// A batch of overmap specials to place.
class overmap_special_batch
{
    public:
        explicit overmap_special_batch( const point_abs_om &origin ) : origin_overmap( origin ) {}
        overmap_special_batch( const point_abs_om &origin,
                               const std::vector<const overmap_special *> &specials ) :
            origin_overmap( origin ) {
            std::transform( specials.begin(), specials.end(),
            std::back_inserter( placements ), []( const overmap_special * elem ) {
                return overmap_special_placement{ 0, elem };
            } );
        }

        // Wrapper methods that make overmap_special_batch act like
        // the underlying vector of overmap placements.
        std::vector<overmap_special_placement>::iterator begin() {
            return placements.begin();
        }
        std::vector<overmap_special_placement>::const_iterator begin() const {
            return placements.begin();
        }
        std::vector<overmap_special_placement>::iterator end() {
            return placements.end();
        }
        std::vector<overmap_special_placement>::const_iterator end() const {
            return placements.end();
        }
        std::vector<overmap_special_placement>::iterator erase(
            std::vector<overmap_special_placement>::iterator pos ) {
            return placements.erase( pos );
        }
        bool empty() {
            return placements.empty();
        }

        point_abs_om get_origin() const {
            return origin_overmap;
        }

    private:
        std::vector<overmap_special_placement> placements;
        point_abs_om origin_overmap;
};

// a point on an overmap_feature_grid that has base point `grid_pos` and its realized offset `offset_pos`
class overmap_feature_grid_node
{
        //grid point; used to bound any given overmap
        point_abs_om grid_pos = point_abs_om::invalid;
        //offset position from grid_pos; effectively where the feature is placed
        point_abs_om offset_pos = point_abs_om::invalid;
        //existing N/E/S/W adjacent features for this node on grid
        std::array<point_abs_om, HIGHWAY_MAX_CONNECTIONS> adjacent_features =
        { point_abs_om::invalid, point_abs_om::invalid, point_abs_om::invalid, point_abs_om::invalid };
    public:
        overmap_feature_grid_node() = default;
        explicit overmap_feature_grid_node( point_abs_om grid_pos ) : grid_pos( grid_pos ) {};
        point_abs_om get_grid_pos() const {
            return grid_pos;
        }
        point_abs_om get_offset_pos() const {
            return offset_pos;
        }
        void set_offset_pos( const point_abs_om &pos ) {
            offset_pos = pos;
        }
        point_abs_om get_adjacent_pos( int dir ) {
            return adjacent_features[dir];
        }
        void set_adjacent_pos( const point_abs_om &pos, int dir ) {
            adjacent_features[dir] = pos;
        }
        void serialize( JsonOut &out ) const;
        void deserialize( const JsonObject &obj );
};

/**
* For overmap features that spawn in grids independent of terrain/specials/etc.
* The structure is a grid of overmap points centered on `grid_origin`
* separated by row/column_separation, where the points can vary in row/column
* no more than `max_offset_variance`.
*
* This is a base class and should be extended.
*/
class overmap_feature_grid
{

    protected:
        std::map<std::string, overmap_feature_grid_node> feature_grid;
        point_abs_om grid_origin = point_abs_om::invalid;
        int row_separation = 0; // NOLINT(cata-serialize)
        int column_separation = 0; // NOLINT(cata-serialize)
        int max_offset_variance = 0; // NOLINT(cata-serialize)
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
    public:
        overmap_feature_grid() = default;
        virtual ~overmap_feature_grid() = default;
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        void set_grid_origin( const point_abs_om &p );
        point_abs_om get_grid_origin() const;
        // given an overmap point, finds and generates cardinal-adjacent feature points
        std::vector<overmap_feature_grid_node> find_grid_adjacent_features( const point_abs_om
                &generated_om_pos );
        void generate_feature_point( const point_abs_om &generated_om_pos );
        //DO NOT USE; for legacy loading only
        void set_feature_grid( const std::map<std::string, overmap_feature_grid_node> &grid ) {
            feature_grid = grid;
        }
        bool feature_point_exists( const point_abs_om &intersection_om ) const;
        overmap_feature_grid_node get_feature_point(
            const point_abs_om &p ) const {
            return feature_grid.at( p.to_string_writable() );
        }
        void set_feature_point( const point_abs_om &p,
                                const overmap_feature_grid_node &intersection ) {
            feature_grid[p.to_string_writable()] = intersection;
        }
        //resets origin, clears all feature points
        void clear();
        void serialize( JsonOut &out ) const;
        void deserialize( const JsonObject &obj );
        /**
        * given an overmap point, finds and generates the feature grid points boxing it in,
        * aligning to the top-left-most point; this point is always last in the returned list
        * NOTE: this function can be generalized if necessary
        */
        std::vector<point_abs_om> find_feature_point_bounds( const point_abs_om &generated_om_pos );
        //set offset_pos for the given node
        virtual void generate_offset( overmap_feature_grid_node &node,
                                      const ccb::sim::WorldRuntime *world = nullptr ) = 0;
};

class highway_intersection_grid : public overmap_feature_grid
{
    public:
        // cannot be placed in constructor because options are loaded after overmapbuffer
        void set_options();
        void generate_offset( overmap_feature_grid_node &node,
                              const ccb::sim::WorldRuntime *world = nullptr ) override;
    private:
        std::unordered_map<point_abs_om, bool> om_has_lake_cache;
};

/*
* Contains pre - generated data for where and in what direction highway
* segments/specials get placed on the scale of one overmap.
* also contains whether the piece of highway is a segment or a special,
* and (if applicable) if the segment is a ramp or not
*/
struct intrahighway_node {
    pf::directed_node<tripoint_om_omt> path_node =
        pf::directed_node<tripoint_om_omt>( tripoint_om_omt::invalid, om_direction::type::invalid );
    overmap_special_id placed_special = overmap_special_id::NULL_ID();
    bool is_segment = true;
    bool is_ramp = false;
    bool is_interchange = false;
    //whether to flip ramp direction
    bool ramp_down = false;
    explicit intrahighway_node( tripoint_om_omt pos, om_direction::type dir,
                                overmap_special_id placed_spec, bool is_seg = true ) {
        path_node = pf::directed_node<tripoint_om_omt>( pos, dir );
        placed_special = placed_spec;
        is_segment = is_seg;
    }

    //highways segments are locked to N/E in placement
    om_direction::type get_effective_dir() const {
        return is_segment ?
               om_direction::type( static_cast<int>( path_node.dir ) % 2 ) :
               om_direction::type( static_cast<int>( path_node.dir ) );
    }
};

struct overmap_save_cache {
    std::array<bool, OVERMAP_LAYERS> layer_terrain_dirty{};
    bool layers_dirty = true;
    bool map_data_dirty = true;
    bool mongroups_dirty = true;
    bool city_tiles_dirty = true;
    bool specials_dirty = true;
    bool mapgen_args_dirty = true;
    bool pp_decisions_dirty = true;
    bool predecessors_dirty = true;
    bool riot_damage_dirty = true;
    bool view_dirty = true;
    bool has_saved_ter_hash = false;
    bool has_saved_view_hash = false;
    bool has_saved_dynamic_hash = false;
    bool clean_loaded_ter_on_disk = false;
    bool clean_loaded_view_on_disk = false;
    bool has_serialized_dynamic_hash = false;
    bool loaded_had_migrations = false;
    bool loaded_view_had_migrations = false;
    int last_loaded_save_version = 0;
    int last_loaded_view_version = 0;
    std::uint64_t cached_horde_version = 0;
    std::uint64_t clean_loaded_horde_version = 0;
    std::uint64_t static_sections_version = 0;
    std::uint64_t last_saved_static_version = 0;
    std::uint64_t last_saved_ter_hash = 0;
    std::uint64_t last_saved_view_hash = 0;
    std::uint64_t last_saved_dynamic_hash = 0;
    std::uint64_t last_serialized_dynamic_hash = 0;
    std::size_t last_saved_ter_size = 0;
    std::size_t last_saved_view_size = 0;
    std::size_t last_saved_dynamic_size = 0;
    std::size_t last_serialized_dynamic_size = 0;
    std::size_t last_saved_ter_failed_ops = 0;
    std::size_t last_saved_view_failed_ops = 0;
    std::filesystem::path last_saved_ter_path;
    std::filesystem::path last_saved_view_path;
    std::array<std::string, OVERMAP_LAYERS> cached_layer_json;
    std::string cached_layers_json;
    std::string cached_map_data_json;
    std::string cached_mongroups_json;
    std::string cached_horde_map_json;
    std::string cached_city_tiles_json;
    std::string cached_specials_json;
    std::string cached_mapgen_arg_storage_json;
    std::string cached_mapgen_arg_index_json;
    std::string cached_omt_stack_args_json;
    std::string cached_pp_decision_storage_json;
    std::string cached_pp_decisions_index_json;
    std::string cached_joins_used_json;
    std::string cached_predecessors_json;
    std::string cached_riot_damage_json;
    std::string cached_view_payload;

    overmap_save_cache() {
        layer_terrain_dirty.fill( true );
    }

    bool all_cached_sections_clean( std::uint64_t current_horde_version ) const noexcept {
        return !layers_dirty && !map_data_dirty && !mongroups_dirty && !city_tiles_dirty &&
               !specials_dirty && !mapgen_args_dirty && !pp_decisions_dirty &&
               !predecessors_dirty && !riot_damage_dirty &&
               !cached_layers_json.empty() && !cached_map_data_json.empty() &&
               !cached_mongroups_json.empty() && !cached_horde_map_json.empty() &&
               cached_horde_version == current_horde_version;
    }

    void mark_layer_terrain_dirty( int z_idx ) noexcept {
        if( z_idx >= 0 && z_idx < OVERMAP_LAYERS ) {
            layer_terrain_dirty[z_idx] = true;
        } else {
            layer_terrain_dirty.fill( true );
        }
        layers_dirty = true;
        clean_loaded_ter_on_disk = false;
    }

    void mark_ter_flag_dirty( bool &flag ) noexcept {
        flag = true;
        clean_loaded_ter_on_disk = false;
    }

    void mark_static_meta_dirty() noexcept {
        specials_dirty = true;
        mapgen_args_dirty = true;
        pp_decisions_dirty = true;
        predecessors_dirty = true;
        riot_damage_dirty = true;
        clean_loaded_ter_on_disk = false;
    }

    void mark_view_dirty() noexcept {
        view_dirty = true;
        clean_loaded_view_on_disk = false;
    }

    void invalidate_all() {
        layer_terrain_dirty.fill( true );
        layers_dirty = true;
        map_data_dirty = true;
        mongroups_dirty = true;
        city_tiles_dirty = true;
        mark_static_meta_dirty();
        mark_view_dirty();
        has_saved_ter_hash = false;
        has_saved_view_hash = false;
        has_saved_dynamic_hash = false;
        has_serialized_dynamic_hash = false;
        loaded_had_migrations = false;
        loaded_view_had_migrations = false;
        last_loaded_save_version = 0;
        last_loaded_view_version = 0;
        cached_horde_version = 0;
        clean_loaded_horde_version = 0;
        last_saved_static_version = 0;
        last_saved_ter_hash = 0;
        last_saved_view_hash = 0;
        last_saved_dynamic_hash = 0;
        last_serialized_dynamic_hash = 0;
        last_saved_ter_size = 0;
        last_saved_view_size = 0;
        last_saved_dynamic_size = 0;
        last_serialized_dynamic_size = 0;
        last_saved_ter_failed_ops = 0;
        last_saved_view_failed_ops = 0;
        last_saved_ter_path.clear();
        last_saved_view_path.clear();
        for( std::string &zjson : cached_layer_json ) {
            zjson.clear();
        }
        cached_layers_json.clear();
        cached_map_data_json.clear();
        cached_mongroups_json.clear();
        cached_horde_map_json.clear();
        cached_city_tiles_json.clear();
        cached_specials_json.clear();
        cached_mapgen_arg_storage_json.clear();
        cached_mapgen_arg_index_json.clear();
        cached_omt_stack_args_json.clear();
        cached_pp_decision_storage_json.clear();
        cached_pp_decisions_index_json.clear();
        cached_joins_used_json.clear();
        cached_predecessors_json.clear();
        cached_riot_damage_json.clear();
        cached_view_payload.clear();
    }
};

using Highway_path = std::vector<intrahighway_node>;

template<typename Tripoint>
// NOLINTNEXTLINE(cert-dcl58-cpp)
struct std::hash<pos_dir<Tripoint>> {
    std::size_t operator()( const pos_dir<Tripoint> &p ) const {
        cata::tuple_hash h;
        return h( std::make_tuple( p.p, p.dir ) );
    }
};

#endif // CATA_SRC_DOMAINS_WORLDGEN_OVERMAP_STRUCTURES_H
