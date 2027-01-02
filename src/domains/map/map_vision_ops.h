#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_VISION_OPS_H
#define CATA_SRC_DOMAINS_MAP_MAP_VISION_OPS_H

// Domain service declarations for map lighting, line-of-sight, and visibility cache operations.

#include <bitset>
#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/map/map_types.h"
#include "domains/systems/enums.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/mdarray.h"
#include "domains/map/shadowcasting.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class item;
class item_stack;
struct fragment_cloud;
struct level_cache;

namespace ccb::domains::maps
{
void set_lightmap_cache_dirty( map &map_self, int zlev );
void set_lightmap_cache_dirty_below( map &map_self, int zlev );
bool memory_cache_dec_is_dirty( const map &map_self, const tripoint_bub_ms &p );
bool memory_cache_ter_is_dirty( const map &map_self, const tripoint_bub_ms &p );
bool memory_cache_itm_is_dirty( const map &map_self, const tripoint_bub_ms &p );
void memory_cache_dec_set_dirty( const map &map_self, const tripoint_bub_ms &p, bool value );
void memory_cache_ter_set_dirty( const map &map_self, const tripoint_bub_ms &p, bool value );
void memory_cache_itm_set_dirty( const map &map_self, const tripoint_bub_ms &p, bool value );
void memory_clear_vehicle_points( const map &map_self, const vehicle &veh );
void invalidate_map_memory_cache( map &map_self );
void update_map_memory( map &map_self, Character &you );
bool has_potential_los( const map &map_self, const tripoint_bub_ms &from,
                        const tripoint_bub_ms &to );
apparent_light_info apparent_light_helper( const map &here, const level_cache &map_cache,
        const tripoint_bub_ms &p, bool include_wall_surfaces = false );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
apparent_light_info apparent_light_helper( const level_cache &map_cache, const tripoint_bub_ms &p,
        bool include_wall_surfaces = false );
lit_level apparent_light_at( const map &map_self, const tripoint_bub_ms &p,
                             const visibility_variables &cache );
lit_level apparent_light_on_wall_at( const map &map_self, const tripoint_bub_ms &p,
                                     const visibility_variables &cache );
visibility_type get_visibility( const map &map_self, lit_level ll,
                                const visibility_variables &cache );
const_maptile maptile_at_internal( const map &map_self, const tripoint_bub_ms &p );
maptile maptile_at_internal( map &map_self, const tripoint_bub_ms &p );
point sees_cache_key( const map &map_self, const tripoint_bub_ms &from, const tripoint_bub_ms &to );
int obstacle_coverage( const map &map_self, const tripoint_bub_ms &loc1,
                       const tripoint_bub_ms &loc2 );
int ledge_coverage( const map &map_self, const Creature &viewer, const tripoint_bub_ms &target_p );
int ledge_coverage( const map &map_self, const tripoint_bub_ms &viewer_p,
                    const tripoint_bub_ms &target_p, const float &eye_level = 1.0f );
int coverage( const map &map_self, const tripoint_bub_ms &p );
void do_vehicle_caching( map &map_self, int z );
void build_map_cache( map &map_self, int zlev, bool skip_lightmap = false );
void build_obstacle_cache( map &map_self, const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                           cata::mdarray<fragment_cloud, point_bub_ms> &obstacle_cache );
float light_transparency( const map &map_self, const tripoint_bub_ms &p );
bool is_transparent( const map &map_self, const tripoint_bub_ms &p );
bool is_transparent_wo_fields( const map &map_self, const tripoint_bub_ms &p );
bool build_transparency_cache( map &map_self, int zlev );
bool build_vision_transparency_cache( map &map_self, int zlev );
void build_sunlight_cache( map &map_self, int pzlev );
void build_outside_cache( map &map_self, int zlev );
std::bitset<OVERMAP_LAYERS> get_inter_level_visibility( const map &map_self, int origin_zlevel );
bool build_floor_cache( map &map_self, int zlev );
void build_floor_caches( map &map_self );
void seen_cache_process_ledges( const map &map_self, array_of_grids_of<float> &seen_caches,
                                const array_of_grids_of<const bool> &floor_caches,
                                const std::optional<tripoint_bub_ms> &override_p );
void generate_lightmap( map &map_self, int zlev );
void build_seen_cache( map &map_self, const tripoint_bub_ms &origin, int target_z,
                       int extension_range = MAX_VIEW_DISTANCE, bool cumulative = false, bool camera = false,
                       int penalty = 0 );
void apply_character_light( map &map_self, Character &p );
void apply_light_source( map &map_self, const tripoint_bub_ms &p, float luminance );
void add_light_source( map &map_self, const tripoint_bub_ms &p, float luminance,
                       const light_color_rgb &color = {} );
void apply_directional_light( map &map_self, const tripoint_bub_ms &p, int direction,
                              float luminance, const light_color_rgb &color = {} );
void apply_light_arc( map &map_self, const tripoint_bub_ms &p, const units::angle &angle,
                      float luminance, const units::angle &wideangle = 30_degrees, const light_color_rgb &color = {} );
void apply_light_ray( map &map_self, cata::mdarray<bool, point_bub_ms, MAPSIZE_X, MAPSIZE_Y> &lit,
                      const tripoint_bub_ms &s, const tripoint_bub_ms &e, float luminance );
void add_light_from_items( map &map_self, const tripoint_bub_ms &p, const item_stack &items,
                           bool *emitted = nullptr );
void add_item_light_recursive( map &map_self, const tripoint_bub_ms &p, const item &it,
                               bool *emitted = nullptr );
tripoint_bub_ms observer_position( const map &map_self, const Creature &observer );
bool observer_standing( const map &map_self, const Character &observer );
int observer_z_range( const map &map_self, const Creature &observer );
std::optional < map_viewpoint > observer_viewpoint( const map &map_self, const Creature &observer );
bool dont_draw_lower_floor( const map &map_self, const tripoint_bub_ms &p );
} // namespace ccb::domains::maps

#endif // CATA_SRC_DOMAINS_MAP_MAP_VISION_OPS_H
