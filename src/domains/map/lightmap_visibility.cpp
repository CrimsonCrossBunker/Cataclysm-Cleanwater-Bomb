#include "domains/map/lightmap.h"
#include "domains/systems/vision_preparation.h"
#include <system_error> // IWYU pragma: associated
#include "domains/map/shadowcasting.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: keep
#include "domains/items/item_stack.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map_visibility.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/profiling.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/map/submap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_types.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/map/lightmap_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const half_open_rectangle<point_bub_ms> lightmap_boundaries(
    lightmap_boundary_min, lightmap_boundary_max );


namespace
{
// This snapshot belongs to one synchronous grid calculation. It is never kept
// across observer movement, perception changes or a map-cache invalidation.
struct light_observer {
    const Character &character;
    const tripoint_bub_ms position;
    const int unimpaired_range;

    light_observer( const map &here, const Character &u ) :
        character( u ), position( ccb::domains::maps::observer_position( here,  u ) ),
        unimpaired_range( ccb::domains::character::unimpaired_range( u ) ) {}
};

ccb::domains::maps::apparent_light_info apparent_light_helper( const level_cache &map_cache,
        const tripoint_bub_ms &p, const light_observer &observer, const int dist,
        const bool include_wall_surfaces = false )
{
    const Character &u = observer.character;
    const float wall_vis = include_wall_surfaces ?
                           map_cache.floor_blocked_seen_cache[p.x()][p.y()] : 0.0f;
    const float abs_vis = std::max( { map_cache.seen_cache[p.x()][p.y()],
                                      map_cache.camera_cache[p.x()][p.y()], wall_vis } );
    const float vis = dist > observer.unimpaired_range ? map_cache.camera_cache[p.x()][p.y()] : abs_vis;
    const bool obstructed = vis <= LIGHT_TRANSPARENCY_SOLID + 0.1;
    const bool abs_obstructed = abs_vis <= LIGHT_TRANSPARENCY_SOLID + 0.1;

    auto is_opaque = [&map_cache]( const point_bub_ms & p ) {
        return map_cache.transparency_cache[p.x()][p.y()] <= LIGHT_TRANSPARENCY_SOLID &&
               map_cache.vision_transparency_cache[p.x()][p.y()] <= LIGHT_TRANSPARENCY_SOLID;
    };

    // possibly reduce view if aiming (also blocks light)
    if( u.body_state().recoil < MAX_RECOIL ) {
        if( u.cant_see( p ) ) {
            return { true, true, 0.0 };
        }
    }


    const bool p_opaque = is_opaque( p.xy() );
    float apparent_light;

    if( p_opaque && vis > 0 ) {
        // This is the complicated case.  We want to check which quadrants the
        // player can see the tile from, and only count light values from those
        // quadrants.
        struct offset_and_quadrants {
            point offset;
            std::array<quadrant, 2> quadrants;
        };
        static constexpr std::array<offset_and_quadrants, 8> adjacent_offsets = {{
                { point::south,      {{ quadrant::SE, quadrant::SW }} },
                { point::north,      {{ quadrant::NE, quadrant::NW }} },
                { point::east,       {{ quadrant::SE, quadrant::NE }} },
                { point::south_east, {{ quadrant::SE, quadrant::SE }} },
                { point::north_east, {{ quadrant::NE, quadrant::NE }} },
                { point::west,       {{ quadrant::SW, quadrant::NW }} },
                { point::south_west, {{ quadrant::SW, quadrant::SW }} },
                { point::north_west, {{ quadrant::NW, quadrant::NW }} },
            }
        };

        four_quadrants seen_from( 0 );
        unsigned qmask = 0;
        // Hoist loop-invariant player position and vision range out of the
        // 8-neighbour loop (player does not move within a single helper call).
        const point_bub_ms u_xy = observer.position.xy();
        const int u_range = observer.unimpaired_range;
        for( const offset_and_quadrants &oq : adjacent_offsets ) {
            const unsigned bit0 = 1U << static_cast<int>( oq.quadrants[0] );
            const unsigned bit1 = 1U << static_cast<int>( oq.quadrants[1] );
            if( ( qmask & ( bit0 | bit1 ) ) == ( bit0 | bit1 ) ) {
                continue;
            }
            const point_bub_ms neighbour = p.xy() + oq.offset;

            if( !lightmap_boundaries.contains( neighbour ) ) {
                continue;
            }
            // Cheapest rejection first: a neighbour that is neither directly
            // seen nor camera-covered contributes nothing, so skip it before
            // the more expensive is_opaque (two cache reads) and rl_dist.
            const float n_camera = map_cache.camera_cache[neighbour.x()][neighbour.y()];
            const float n_seen = map_cache.seen_cache[neighbour.x()][neighbour.y()];
            if( n_seen == 0 && n_camera == 0 ) {
                continue;
            }
            if( n_camera == 0 && rl_dist( u_xy, neighbour ) > u_range ) {
                continue;
            }
            if( is_opaque( neighbour ) ) {
                continue;
            }
            // This is a non-opaque visible neighbour, so count visibility from the relevant
            // quadrants
            seen_from[oq.quadrants[0]] = vis;
            seen_from[oq.quadrants[1]] = vis;
            qmask |= bit0 | bit1;
            if( qmask == 0xFU ) {
                break;
            }
        }

        apparent_light = ( seen_from * map_cache.lm[p.x()][p.y()] ).max();
    } else {
        // This is the simple case, for a non-opaque tile light from all
        // directions is equivalent
        apparent_light = vis * map_cache.lm[p.x()][p.y()].max();
    }
    return { obstructed, abs_obstructed, apparent_light };
}

bool clairvoyance_applies( const map &here, const tripoint_bub_ms &p,
                           const visibility_variables &cache, const int dist )
{
    return ( cache.u_clairvoyance > 0 && dist <= cache.u_clairvoyance ) ||
           ( cache.clairvoyance_field && here.field_at( p ).find_field( *cache.clairvoyance_field ) );
}

lit_level apparent_light_at( const level_cache &map_cache, const tripoint_bub_ms &p,
                             const visibility_variables &cache, const light_observer &observer,
                             const int dist, const bool include_wall_surfaces = false )
{
    const bool wall_visible = include_wall_surfaces &&
                              map_cache.floor_blocked_seen_cache[p.x()][p.y()] > 0.0f;
    if( map_cache.seen_cache[p.x()][p.y()] == 0.0f &&
        map_cache.camera_cache[p.x()][p.y()] == 0.0f && !wall_visible ) {
        // With neither visibility path, both obstruction flags are true and
        // lighting cannot make this cell visible. Clairvoyance was handled by
        // the caller. Preserve the helper's lazy aiming-cache side effect.
        if( observer.character.body_state().recoil < MAX_RECOIL ) {
            static_cast<void>( observer.character.cant_see( p ) );
        }
        return lit_level::BLANK;
    }
    const ccb::domains::maps::apparent_light_info a = apparent_light_helper( map_cache, p, observer,
            dist,
            include_wall_surfaces );

    // Unimpaired range is an override to strictly limit vision range based on various conditions,
    // but the player can still see light sources
    if( dist > observer.unimpaired_range && map_cache.camera_cache[p.x()][p.y()] == 0.0 ) {
        if( !a.abs_obstructed && map_cache.sm[p.x()][p.y()] > 0.0 ) {
            return lit_level::BRIGHT_ONLY;
        }
        return lit_level::BLANK;
    }

    if( a.obstructed ) {
        if( a.apparent_light > LIGHT_AMBIENT_LIT ) {
            if( a.apparent_light > cache.g_light_level ) {
                // This represents too hazy to see detail,
                // but enough light getting through to illuminate.
                return lit_level::BRIGHT_ONLY;
            }
        }
        return lit_level::BLANK;
    }
    // Then we just search for the light level in descending order.
    if( a.apparent_light > LIGHT_SOURCE_BRIGHT || map_cache.sm[p.x()][p.y()] > 0.0 ) {
        return lit_level::BRIGHT;
    }
    if( a.apparent_light > LIGHT_AMBIENT_LIT ) {
        return lit_level::LIT;
    }
    if( a.apparent_light >= cache.vision_threshold ) {
        return lit_level::LOW;
    } else {
        return lit_level::BLANK;
    }
}

} // namespace

ccb::domains::maps::apparent_light_info ccb::domains::maps::apparent_light_helper( const map &here,
        const level_cache &map_cache, const tripoint_bub_ms &p, const bool include_wall_surfaces )
{
    const Character *const observer_char = here.world() != nullptr ? here.world()->primary_character() :
                                           nullptr;
    if( observer_char == nullptr ) {
        return { true, true, 0.0f };
    }
    const light_observer observer( here, *observer_char );
    return ::apparent_light_helper( map_cache, p, observer, rl_dist( observer.position, p ),
                                    include_wall_surfaces );
}


lit_level ccb::domains::maps::apparent_light_at( const map &map_self,  const tripoint_bub_ms &p,
        const visibility_variables &cache )
{
    if( map_self.world() == nullptr ) {
        return lit_level::DARK;
    }
    const light_observer observer( map_self, map_self.world()->player() );
    const int dist = rl_dist( observer.position, p );
    // Preserve the override's early return, including avoiding a lazy cache
    // allocation for a clairvoyant query on an otherwise uncached level.
    if( clairvoyance_applies( map_self, p, cache, dist ) ) {
        return lit_level::BRIGHT;
    }
    return ::apparent_light_at( map_self.get_cache_ref( p.z() ), p, cache, observer, dist );
}

lit_level ccb::domains::maps::apparent_light_on_wall_at( const map &map_self,
        const tripoint_bub_ms &p,
        const visibility_variables &cache )
{
    if( map_self.world() == nullptr ) {
        return lit_level::DARK;
    }
    const light_observer observer( map_self, map_self.world()->player() );
    const int dist = rl_dist( observer.position, p );
    if( clairvoyance_applies( map_self, p, cache, dist ) ) {
        return lit_level::BRIGHT;
    }
    return ::apparent_light_at( map_self.get_cache_ref( p.z() ), p, cache, observer, dist, true );
}

lit_level map::apparent_light_on_wall_at( const tripoint_bub_ms &p,
        const visibility_variables &cache ) const
{
    return ccb::domains::maps::apparent_light_on_wall_at( *this, p, cache );
}

void rebuild_visibility_cache_grid( const map &here, level_cache &map_cache, const int zlev,
                                    const visibility_variables &variables,
                                    const cata::mdarray<const submap *, point_bub_sm> &field_submaps,
                                    cata::mdarray<int, point_bub_sm> &sm_squares_seen )
{
    CATA_PROFILE_SCOPE();
    if( here.world() == nullptr ) {
        return;
    }
    const light_observer observer( here, here.world()->player() );
    const bool is_aiming = observer.character.body_state().recoil < MAX_RECOIL;
    const bool has_clairvoyance = variables.u_clairvoyance > 0;
    const bool has_clairvoyance_field = variables.clairvoyance_field.has_value();
    const bool simple_unseen_skip = !is_aiming && !has_clairvoyance && !has_clairvoyance_field;
    const auto has_clairvoyant_field = [&]( const tripoint_bub_ms & p ) {
        const submap *const sm = field_submaps[p.x() / SEEX][p.y() / SEEY];
        // Preserve the point-query fallback for small maps and unloaded cells,
        // including its existing null-field and diagnostic behavior.
        const field &fields = sm != nullptr ?
                              sm->get_field( point_sm_ms( p.x() % SEEX, p.y() % SEEY ) ) :
                              here.field_at( p );
        return fields.find_field( *variables.clairvoyance_field ) != nullptr;
    };
    const auto &seen_cache = map_cache.seen_cache;
    const auto &camera_cache = map_cache.camera_cache;
    auto &visibility_cache = map_cache.visibility_cache;
    for( int smx = 0; smx < MAPSIZE; ++smx ) {
        const int x0 = smx * SEEX;
        for( int smy = 0; smy < MAPSIZE; ++smy ) {
            const int y0 = smy * SEEY;
            int seen_count = 0;
            for( int sx = 0; sx < SEEX; ++sx ) {
                const int x = x0 + sx;
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const int y = y0 + sy;
                    if( simple_unseen_skip && seen_cache[x][y] == 0.0f &&
                        camera_cache[x][y] == 0.0f ) {
                        visibility_cache[x][y] = lit_level::BLANK;
                        continue;
                    }
                    const tripoint_bub_ms p( x, y, zlev );
                    const int dist = rl_dist( observer.position, p );
                    const bool clairvoyant = ( has_clairvoyance &&
                                               dist <= variables.u_clairvoyance ) ||
                                             ( has_clairvoyance_field && has_clairvoyant_field( p ) );
                    const lit_level ll = clairvoyant ? lit_level::BRIGHT :
                                         ::apparent_light_at( map_cache, p, variables, observer, dist );
                    visibility_cache[x][y] = ll;
                    seen_count += ( ll == lit_level::BRIGHT || ll == lit_level::LIT );
                }
            }
            sm_squares_seen[smx][smy] += seen_count;
        }
    }
}

bool map::pl_sees( const tripoint_bub_ms &t, const int max_range ) const
{
    if( !inbounds( t ) || world() == nullptr ) {
        return false;
    }

    const level_cache &map_cache = get_cache_ref( t.z() );
    Character &player_character = world()->player();
    if( max_range >= 0 &&
        square_dist( t, ccb::domains::maps::observer_position( *this,  player_character ) ) > max_range &&
        map_cache.camera_cache[t.x()][t.y()] == 0 ) {
        return false;    // Out of range!
    }

    const light_observer observer( *this, player_character );
    const ccb::domains::maps::apparent_light_info a = ::apparent_light_helper( map_cache, t, observer,
            rl_dist( observer.position, t ) );
    // avatar might not be on *this* map
    const map &player_map = ( player_character.world() != nullptr &&
                              player_character.world()->active_map_context() != nullptr ) ?
                            player_character.world()->current_map() :
                            ( world()->active_map_context() != nullptr ?
                              world()->current_map() : *this );
    const float light_at_player = player_map.ambient_light_at(
                                      ccb::domains::maps::observer_position( player_map, player_character ) );
    return !a.obstructed &&
           ( a.apparent_light >= ccb::domains::character::get_vision_threshold( player_character,
                   light_at_player ) ||
             map_cache.sm[t.x()][t.y()] > 0.0 );
}


template<typename T, typename Out, T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         void( *update_output )( Out &, const T &, quadrant ),
         T( *accumulate )( const T &, const T &, const int & )>
void castLightAll( cata::mdarray<Out, point_bub_ms> &output_cache,
                   const cata::mdarray<T, point_bub_ms> &input_array,
                   const point_bub_ms &offset, int offsetDistance, T numerator )
{
    castLight<0, 1, 1, 0, T, Out, calc, check, update_output, accumulate>(
        output_cache, input_array, offset, offsetDistance, numerator );
    castLight<1, 0, 0, 1, T, Out, calc, check, update_output, accumulate>(
        output_cache, input_array, offset, offsetDistance, numerator );

    castLight < 0, -1, 1, 0, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );
    castLight < -1, 0, 0, 1, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );

    castLight < 0, 1, -1, 0, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );
    castLight < 1, 0, 0, -1, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );

    castLight < 0, -1, -1, 0, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );
    castLight < -1, 0, 0, -1, T, Out, calc, check, update_output, accumulate > (
        output_cache, input_array, offset, offsetDistance, numerator );
}

template void castLightAll<float, four_quadrants, sight_calc, sight_check,
                           update_light_quadrants, accumulate_transparency>(
                               cata::mdarray<four_quadrants, point_bub_ms> &output_cache,
                               const cata::mdarray<float, point_bub_ms> &input_array,
                               const point_bub_ms &offset, int offsetDistance, float numerator );

template void
castLightAll<fragment_cloud, fragment_cloud, shrapnel_calc, shrapnel_check,
             update_fragment_cloud, accumulate_fragment_cloud>
(
    cata::mdarray<fragment_cloud, point_bub_ms> &output_cache,
    const cata::mdarray<fragment_cloud, point_bub_ms> &input_array,
    const point_bub_ms &offset, int offsetDistance, fragment_cloud numerator );

/**
 * Calculates the Field Of View for the provided map from the given x, y
 * coordinates. Returns a lightmap for a result where the values represent a
 * percentage of fully lit.
 *
 * A value equal to or below 0 means that cell is not in the
 * field of view, whereas a value equal to or above 1 means that cell is
 * in the field of view.
 *
 * @param origin the starting location
 * @param target_z Z-level to draw light map on
 */
namespace
{

void cast_vision_to_seen_caches( map &map_self, array_of_grids_of<float> &seen_caches,
                                 const array_of_grids_of<const float> &transparency_caches,
                                 const array_of_grids_of<const bool> &floor_caches,
                                 const tripoint_bub_ms &origin, int penalty,
                                 vertical_direction directions_to_cast,
                                 const array_of_grids_of<float> *floor_blocked_caches,
                                 std::uint32_t &touched_out_z_mask,
                                 std::uint32_t &touched_blocked_z_mask )
{
    CATA_PROFILE_SCOPE_NAMED( "vision.total" );
    bool prepared = false;
    const int workers = options_manager::get_option<int>( ( map_self.world() != nullptr ?
                        map_self.world()->options() : DynamicDataLoader::get_instance().options() ),
                        "VISION_PREPARATION_WORKERS" );
    const ccb::sim::WorldRuntime *const wr = map_self.world();
    const ccb::sim::session::IMpSessionHooks *const mp_hooks =
        wr != nullptr ? wr->mp_hooks() : nullptr;
    if( workers > 0 && vision_preparation::should_prepare(
            MAX_VIEW_DISTANCE - penalty, map_self.cache_state().vision_horizontal_cost_ms_,
            static_cast<unsigned>( workers ),
            mp_hooks == nullptr || !mp_hooks->is_session_active( *wr ) ) ) {
        try {
            if( !map_self.cache_state().vision_preparation_ ) {
                map_self.cache_state().vision_preparation_ = std::make_unique<vision_preparation::frame>( workers );
            }
            vision_preparation::frame::lease request =
                map_self.cache_state().vision_preparation_->try_acquire( MAX_VIEW_DISTANCE - penalty );
            if( request ) {
                {
                    CATA_PROFILE_SCOPE_NAMED( "vision.capture" );
                    vision_preparation::snapshot &values =
                        map_self.cache_state().vision_preparation_->capture();
                    values.origin = origin;
                    values.offset_distance = penalty;
                    values.numerator = 1.0f;
                    values.direction = directions_to_cast;
                    values.trig_distance = trigdist;
                    const int radius = std::max( 0, MAX_VIEW_DISTANCE - penalty );
                    const int oz = origin.z() + OVERMAP_DEPTH;
                    const int z_lo = directions_to_cast == vertical_direction::UP ?
                                     std::max( 0, oz ) : std::max( 0, oz - radius );
                    const int z_hi = directions_to_cast == vertical_direction::DOWN ?
                                     std::min( OVERMAP_LAYERS - 1, oz ) :
                                     std::min( OVERMAP_LAYERS - 1, oz + radius );
                    for( int z = z_lo; z <= z_hi; ++z ) {
                        values.transparency[z] = *transparency_caches[z];
                        values.floors[z] = *floor_caches[z];
                    }
                }
                const bool capture_walls = floor_blocked_caches != nullptr;
                if( map_self.cache_state().vision_preparation_->prepare( capture_walls ) &&
                    map_self.cache_state().vision_preparation_->apply( seen_caches, request,
                            floor_blocked_caches, &touched_out_z_mask,
                            capture_walls ? &touched_blocked_z_mask : nullptr ) ) {
                    prepared = true;
                    map_self.cache_state().vision_horizontal_cost_ms_ =
                        map_self.cache_state().vision_preparation_->horizontal_cost_ms();
                }
            }
        } catch( const std::bad_alloc & ) {
            // No result has been applied; retain the normal serial path.
        }
    }
    if( prepared ) {
        // Vertical casting remains on the owner; its original exception
        // semantics are not hidden by the parallel allocation fallback.
        vision_preparation::cast_vertical( seen_caches, transparency_caches, floor_caches,
                                           origin, penalty, 1.0f, directions_to_cast, trigdist,
                                           floor_blocked_caches, &touched_out_z_mask,
                                           floor_blocked_caches != nullptr ? &touched_blocked_z_mask : nullptr );
    } else {
        cast_zlight<float, sight_calc, sight_check, accumulate_transparency>(
            seen_caches, transparency_caches, floor_caches, origin, penalty, 1.0,
            directions_to_cast, workers > 0 ? &map_self.cache_state().vision_horizontal_cost_ms_ : nullptr,
            floor_blocked_caches, &touched_out_z_mask,
            floor_blocked_caches != nullptr ? &touched_blocked_z_mask : nullptr );
    }
}

void apply_vehicle_mirrors_to_seen_cache( map &map_self, const tripoint_bub_ms &origin,
        int extension_range, int penalty, cata::mdarray<float, point_bub_ms> &out_cache,
        cata::mdarray<float, point_bub_ms> &camera_cache,
        const cata::mdarray<float, point_bub_ms> &transparency_cache )
{
    const optional_vpart_position vp = map_self.veh_at( origin );
    if( !vp ) {
        return;
    }
    vehicle *const veh = &vp->vehicle();

    // We're inside a vehicle. Do mirror calculations.
    std::vector<int> mirrors;
    int cam_control = -1;
    for( const vpart_reference &vpr : veh->get_all_parts_with_fakes() ) {
        if( vpr.part().removed || vpr.part().is_broken() ||
            !vpr.info().has_flag( VPFLAG_EXTENDS_VISION ) ) {
            continue;
        }
        const tripoint_bub_ms mirror_pos = vpr.pos_bub( map_self );
        if( rl_dist( origin, mirror_pos ) > extension_range ) {
            continue;
        }
        if( !vpr.info().has_flag( "CAMERA" ) &&
            out_cache[mirror_pos.x()][mirror_pos.y()] < LIGHT_TRANSPARENCY_SOLID + 0.1 ) {
            continue;
        } else if( !vpr.info().has_flag( "CAMERA_CONTROL" ) ) {
            mirrors.emplace_back( static_cast<int>( vpr.part_index() ) );
        } else {
            if( square_dist( origin, mirror_pos ) <= 1 && veh->camera_on ) {
                cam_control = static_cast<int>( vpr.part_index() );
            }
        }
    }

    for( const int mirror : mirrors ) {
        const vehicle_part &vp_mirror = veh->part( mirror );
        const vpart_info &vpi_mirror = vp_mirror.info();
        const bool is_camera = vpi_mirror.has_flag( "CAMERA" );
        if( is_camera && cam_control < 0 ) {
            continue; // Player not at camera control, so cameras don't work
        }

        const tripoint_bub_ms mirror_pos = veh->bub_part_pos( map_self, vp_mirror );
        int offsetDistance;
        cata::mdarray<float, point_bub_ms> *mocache = &out_cache;
        if( !is_camera ) {
            offsetDistance = penalty + rl_dist( origin, mirror_pos );
        } else {
            offsetDistance = MAX_VIEW_DISTANCE - vpi_mirror.bonus * vp_mirror.hp() / vpi_mirror.durability;
            mocache = &camera_cache;
            ( *mocache )[mirror_pos.x()][mirror_pos.y()] = LIGHT_TRANSPARENCY_OPEN_AIR;
        }

        castLightAll<float, float, sight_calc, sight_check, update_light, accumulate_transparency>(
            *mocache, transparency_cache, mirror_pos.xy(), offsetDistance );
    }
    map_self.cache_state().seen_cache_generation = next_cache_generation();
}

} // namespace

void ccb::domains::maps::build_seen_cache( map &map_self, const tripoint_bub_ms &origin,
        const int target_z, int extension_range, bool cumulative, bool camera, int penalty )
{
    // Notify consumers of both direct sight and camera coverage changes.
    map_self.invalidate_visibility_cache();
    level_cache &map_cache = map_self.get_cache( target_z );
    using mdarray = cata::mdarray<float, point_bub_ms>;
    mdarray &transparency_cache = map_cache.vision_transparency_cache;
    mdarray &seen_cache = map_cache.seen_cache;
    mdarray &camera_cache = map_cache.camera_cache;
    mdarray &out_cache = camera ? camera_cache : seen_cache;
    const bool capture_floor_blocked = !camera && map_self.supports_zlevels() && is_draw_tiles_mode();
    array_of_grids_of<float> floor_blocked_caches;

    constexpr float light_transparency_solid = LIGHT_TRANSPARENCY_SOLID;
    constexpr int map_dimensions = MAPSIZE_X * MAPSIZE_Y;

    // Cache the caches (pointers to them)
    array_of_grids_of<const float> transparency_caches;
    array_of_grids_of<float> seen_caches;
    array_of_grids_of<const bool> floor_caches;
    vertical_direction directions_to_cast = vertical_direction::BOTH;
    for( int z = map_self.min_z(); z <= map_self.max_z(); z++ ) {
        const int layer = map_self.layer_for_z( z );
        level_cache &cur_cache = map_self.get_cache( z );
        transparency_caches[layer] = &cur_cache.vision_transparency_cache;
        seen_caches[layer] = camera ? &cur_cache.camera_cache : &cur_cache.seen_cache;
        floor_caches[layer] = &cur_cache.floor_cache;
        if( capture_floor_blocked ) {
            floor_blocked_caches[layer] = &cur_cache.floor_blocked_seen_cache;
            if( !cumulative && !cur_cache.floor_blocked_seen_empty ) {
                std::uninitialized_fill_n(
                    &cur_cache.floor_blocked_seen_cache[0][0], map_dimensions,
                    light_transparency_solid );
                cur_cache.floor_blocked_seen_empty = true;
            }
        }
        if( !cumulative ) {
            bool &empty_flag = camera ? cur_cache.camera_cache_empty : cur_cache.seen_cache_empty;
            if( !empty_flag ) {
                std::uninitialized_fill_n(
                    &( *seen_caches[layer] )[0][0], map_dimensions, light_transparency_solid );
                empty_flag = true;
            }
            if( !camera && !cur_cache.camera_cache_empty ) {
                std::uninitialized_fill_n(
                    &cur_cache.camera_cache[0][0], map_dimensions, light_transparency_solid );
                cur_cache.camera_cache_empty = true;
            }
        }
        cur_cache.seen_cache_dirty = false;
        if( origin.z() == z && cur_cache.no_floor_gaps ) {
            directions_to_cast = vertical_direction::UP;
        }
    }
    if( origin.z() == target_z ) {
        ( *seen_caches[ map_self.layer_for_z( target_z ) ] )[origin.x()][origin.y()] = VISIBILITY_FULL;
        if( camera ) {
            map_cache.camera_cache_empty = false;
        } else {
            map_cache.seen_cache_empty = false;
        }
    }

    const tripoint_bub_ms window_origin( origin.xy(), origin.z() - map_self.z_origin() );
    std::uint32_t touched_out_z_mask = 0U;
    std::uint32_t touched_blocked_z_mask = 0U;
    if( origin.z() == target_z ) {
        touched_out_z_mask |= ( std::uint32_t{ 1 } << map_self.layer_for_z( target_z ) );
    }
    cast_vision_to_seen_caches( map_self, seen_caches, transparency_caches, floor_caches,
                                window_origin, penalty, directions_to_cast,
                                capture_floor_blocked ? &floor_blocked_caches : nullptr,
                                touched_out_z_mask, touched_blocked_z_mask );
    const int min_cast_z = directions_to_cast == vertical_direction::UP
                           ? std::max( origin.z(), map_self.min_z() )
                           : map_self.min_z();
    const int max_cast_z = directions_to_cast == vertical_direction::DOWN
                           ? std::min( origin.z(), map_self.max_z() )
                           : map_self.max_z();
    for( int z = min_cast_z; z <= max_cast_z; z++ ) {
        const std::uint32_t z_bit = std::uint32_t{ 1 } << ( map_self.layer_for_z( z ) );
        level_cache &zc = map_self.get_cache( z );
        if( ( touched_out_z_mask & z_bit ) != 0U ) {
            if( camera ) {
                zc.camera_cache_empty = false;
            } else {
                zc.seen_cache_empty = false;
            }
        }
        if( !camera && capture_floor_blocked && ( touched_blocked_z_mask & z_bit ) != 0U ) {
            zc.floor_blocked_seen_empty = false;
        }
    }
    if( cumulative || directions_to_cast != vertical_direction::UP ) {
        ccb::domains::maps::seen_cache_process_ledges( map_self, seen_caches, floor_caches,
                std::nullopt );
    }
    // set here too: the early return inside mirror pass skips the final set
    map_self.cache_state().seen_cache_generation = next_cache_generation();

    if( map_self.veh_at( origin ) ) {
        map_cache.seen_cache_empty = false;
        map_cache.camera_cache_empty = false;
    }
    apply_vehicle_mirrors_to_seen_cache( map_self, origin, extension_range, penalty,
                                         out_cache, camera_cache, transparency_cache );
}

void ccb::domains::maps::seen_cache_process_ledges( const map &map_self,
        array_of_grids_of<float> &seen_caches,
        const array_of_grids_of<const bool> &floor_caches,
        const std::optional<tripoint_bub_ms> &override_p )
{
    if( map_self.world() == nullptr ) {
        return;
    }
    Character &player_character = map_self.world()->player();
    // If override is not given, use player character for calculations
    const tripoint_bub_ms origin = override_p.value_or( ccb::domains::maps::observer_position( map_self,
                                   player_character ) );
    const int min_z = std::max( origin.z() - ccb::domains::maps::observer_z_range( map_self,
                                player_character ),
                                map_self.min_z() );
    // Skip entirely when no lower level received any visibility; otherwise scan only
    // within the observer's horizontal sight radius down to the lowest non-empty layer.
    int lowest_non_empty_z = origin.z();
    for( int sz = min_z; sz < origin.z(); ++sz ) {
        if( !map_self.get_cache_ref( sz ).seen_cache_empty ) {
            lowest_non_empty_z = sz;
            break;
        }
    }
    if( lowest_non_empty_z >= origin.z() ) {
        return;
    }
    const int x_lo = std::max( 0, origin.x() - MAX_VIEW_DISTANCE );
    const int x_hi = std::min( map_self.getmapsize() * SEEX - 1, origin.x() + MAX_VIEW_DISTANCE );
    const int y_lo = std::max( 0, origin.y() - MAX_VIEW_DISTANCE );
    const int y_hi = std::min( map_self.getmapsize() * SEEY - 1, origin.y() + MAX_VIEW_DISTANCE );
    for( int x = x_lo; x <= x_hi; ++x ) {
        for( int y = y_lo; y <= y_hi; ++y ) {
            // Iterate down z-levels starting from 1 level below origin
            for( int sz = origin.z() - 1; sz >= lowest_non_empty_z; --sz ) {
                const tripoint_bub_ms p( x, y, sz );
                const int cache_z = map_self.layer_for_z( sz );
                // Until invisible tile reached
                if( ( *seen_caches[cache_z] )[p.x()][p.y()] == 0.0f ) {
                    break;
                }
                // Or floor reached
                if( ( *floor_caches[cache_z] )[p.x()][p.y()] ) {
                    // In which case check if it should be obscured by a ledge
                    if( override_p ? ccb::domains::maps::ledge_coverage( map_self, origin,
                            p ) > 100 : ccb::domains::maps::ledge_coverage( map_self, player_character,
                                    p ) > 100 ) {
                        ( *seen_caches[cache_z] )[p.x()][p.y()] = 0.0f;
                    }
                    break;
                }
            }
        }
    }
}
