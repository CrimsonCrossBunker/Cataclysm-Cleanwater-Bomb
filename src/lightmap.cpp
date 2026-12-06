#include "lightmap.h"
#include "vision_preparation.h"
#include <system_error> // IWYU pragma: associated
#include "shadowcasting.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "colony.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "debug.h"
#include "field.h"
#include "fragment_cloud.h" // IWYU pragma: keep
#include "item.h"
#include "item_stack.h"
#include "level_cache.h"
#include "line.h"
#include "map.h"
#include "map_iterator.h"
#include "map_visibility.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "mtype.h"
#include "profiling.h"
#include "point.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "submap.h"
#include "tileray.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_types.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "init.h"
#include "options.h"
static const dimension_id dimension_world_default( "default" );

static const efftype_id effect_haslight( "haslight" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_quadruped_full( "quadruped_full" );

static constexpr int LIGHTMAP_CACHE_X = MAPSIZE_X;
static constexpr int LIGHTMAP_CACHE_Y = MAPSIZE_Y;

static constexpr point_bub_ms lightmap_boundary_min{};
static constexpr point_bub_ms lightmap_boundary_max( LIGHTMAP_CACHE_X, LIGHTMAP_CACHE_Y );

static const half_open_rectangle<point_bub_ms> lightmap_boundaries(
    lightmap_boundary_min, lightmap_boundary_max );

std::string four_quadrants::to_string() const
{
    return string_format( "(%.2f,%.2f,%.2f,%.2f)",
                          ( *this )[quadrant::NE], ( *this )[quadrant::SE],
                          ( *this )[quadrant::SW], ( *this )[quadrant::NW] );
}

struct LightColorCache {
    time_point twilight_turn = calendar::before_time_starts;
    light_color_rgb twilight_color{};
    time_point weather_turn = calendar::before_time_starts;
    light_color_rgb weather_color{};
};

static LightColorCache &get_light_color_cache( const ccb::sim::WorldRuntime &wr )
{
    std::shared_ptr<void> &slot = wr.lightmap_cache_slot();
    std::shared_ptr<LightColorCache> cache = std::static_pointer_cast<LightColorCache>( slot );
    if( !cache ) {
        cache = std::make_shared<LightColorCache>();
        slot = cache;
    }
    return *cache;
}

static light_color_rgb compute_twilight_color( const ccb::sim::WorldRuntime *const wr,
        const time_point &now )
{
    if( !is_twilight( wr, now ) ) {
        return {};
    }
    const units::angle alt = sun_azimuth_altitude( wr, now ).second;
    constexpr float lo = -6.0f;
    constexpr float hi = -1.0f;
    const float progress = std::clamp(
                               static_cast<float>( to_degrees( alt ) - lo ) / ( hi - lo ), 0.0f, 1.0f );
    const float hue = 25.0f + progress * 20.0f;
    const float ease = std::sin( progress * M_PI );
    const float tint_strength = ease * 0.35f;
    return light_color_rgb::from_hsv( hue, 0.8f, 1.0f ) * tint_strength;
}

// Dawn/dusk tint: cached per turn on WorldRuntime, returns the warm color for
// twilight or an empty color outside twilight. Direct non-cached compute if wr == nullptr.
static light_color_rgb cached_twilight_color( const ccb::sim::WorldRuntime *const wr,
        const time_point &now )
{
    if( wr == nullptr ) {
        return compute_twilight_color( nullptr, now );
    }
    LightColorCache &cache = get_light_color_cache( *wr );
    if( cache.twilight_turn == now ) {
        return cache.twilight_color;
    }
    cache.twilight_turn = now;
    cache.twilight_color = compute_twilight_color( wr, now );
    return cache.twilight_color;
}

static light_color_rgb cached_weather_color( const ccb::sim::WorldRuntime *const wr,
        const time_point &now )
{
    if( wr == nullptr || wr->weather() == nullptr ) {
        return {};
    }
    LightColorCache &cache = get_light_color_cache( *wr );
    if( cache.weather_turn == now ) {
        return cache.weather_color;
    }
    cache.weather_turn = now;

    const weather_type_id &wid = wr->weather()->weather_id;
    if( !wid->tint_color.is_colored() || wid->tint_strength <= 0.0f ) {
        cache.weather_color = {};
        return cache.weather_color;
    }

    cache.weather_color = wid->tint_color * wid->tint_strength;
    return cache.weather_color;
}

light_color_rgb dawn_dusk_color_for_lightmap( const ccb::sim::WorldRuntime *const world,
        dimension_id dimension, const time_point &now )
{
    if( dimension != dimension_world_default ) {
        return {};
    }
    return cached_twilight_color( world, now );
}

void ccb::domains::maps::add_item_light_recursive( map &map_self,  const tripoint_bub_ms &p, const item &it )
{
    float ilum = 0.0f; // brightness
    units::angle iwidth = 0_degrees; // 0-360 degrees. 0 is a circular light_source
    units::angle idir = 0_degrees;   // otherwise, it's a light_arc pointed in this direction
    if( ccb::domains::items::getlight( it, map_self, ilum, iwidth, idir ) ) {
        if( iwidth > 0_degrees ) {
            ccb::domains::maps::apply_light_arc( map_self,  p, idir, ilum, iwidth );
        } else {
            ccb::domains::maps::add_light_source( map_self,  p, ilum );
        }
    }

    for( const item_pocket *pkt : ccb::domains::items::get_container_pockets( it ) ) {
        if( pkt->transparent() ) {
            for( const item *cont : pkt->all_items_top() ) {
                ccb::domains::maps::add_item_light_recursive( map_self,  p, *cont );
            }
        }
    }
}

void ccb::domains::maps::add_light_from_items( map &map_self,  const tripoint_bub_ms &p, const item_stack &items )
{
    for( const item &it : items ) {
        ccb::domains::maps::add_item_light_recursive( map_self,  p, it );
    }
}

// TODO: Consider making this just clear the cache and dynamically fill it in as is_transparent() is called
bool ccb::domains::maps::build_transparency_cache( map &map_self,  const int zlev )
{
    CATA_PROFILE_SCOPE();
    level_cache &map_cache = map_self.get_cache( zlev );
    auto &transparent_cache_wo_fields = map_cache.transparent_cache_wo_fields;
    auto &transparency_cache = map_cache.transparency_cache;
    auto &outside_cache = map_cache.outside_cache;

    if( map_cache.transparency_cache_dirty.none() ) {
        return false;
    }

    // if true, all submaps are invalid (can use batch init)
    bool rebuild_all = map_cache.transparency_cache_dirty.all();

    if( rebuild_all ) {
        // Default to just barely not transparent.
        std::uninitialized_fill_n( &transparency_cache[0][0], MAPSIZE_X * MAPSIZE_Y,
                                   static_cast<float>( LIGHT_TRANSPARENCY_OPEN_AIR ) );
        for( auto &row : transparent_cache_wo_fields ) {
            row.set(); // true means transparent
        }
    }

    const float sight_penalty = ( map_self.world() != nullptr && map_self.world()->weather() != nullptr )
                                ? map_self.world()->weather()->weather_id->sight_penalty : 0.0f;

    // Traverse the submaps in order
    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{smx, smy, zlev} );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build transparency cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev );
                continue;
            }

            const point_bub_ms sm_offset = coords::project_to<coords::ms>( point_bub_sm( smx, smy ) );

            if( !rebuild_all && !map_cache.transparency_cache_dirty[smx * MAPSIZE + smy] ) {
                continue;
            }

            // calculates transparency of a single tile
            // x,y - coords in map local coords
            auto calc_transp = [&]( const point_bub_ms & p ) {
                const point_sm_ms sp = rebase_sm( p - sm_offset );
                float value = LIGHT_TRANSPARENCY_OPEN_AIR;

                if( !( cur_submap->get_ter( sp ).obj().transparent &&
                       cur_submap->get_furn( sp ).obj().transparent ) ) {
                    return std::make_pair( LIGHT_TRANSPARENCY_SOLID, LIGHT_TRANSPARENCY_SOLID );
                }
                if( outside_cache[p.x()][p.y()] ) {
                    // FIXME: Places inside vehicles haven't been marked as
                    // inside yet so this is incorrectly penalising for
                    // weather in vehicles.
                    value *= sight_penalty;
                }
                float value_wo_fields = value;
                for( const auto &fld : cur_submap->get_field( sp ) ) {
                    const field_intensity_level &i_level = fld.second.get_intensity_level();
                    if( i_level.transparent ) {
                        continue;
                    }
                    // Fields are either transparent or not, however we want some to be translucent
                    value = value * i_level.translucency;
                }
                // TODO: [lightmap] Have glass reduce light as well.
                // Note, binary transluceny is implemented in build_vision_transparency_cache below
                return std::make_pair( value, value_wo_fields );
            };

            if( cur_submap->is_uniform() ) {
                float value;
                float dummy;
                std::tie( value, dummy ) = calc_transp( sm_offset );
                // if rebuild_all==true all values were already set to LIGHT_TRANSPARENCY_OPEN_AIR
                if( !rebuild_all || value != LIGHT_TRANSPARENCY_OPEN_AIR ) {
                    bool opaque = value <= LIGHT_TRANSPARENCY_SOLID;
                    for( int sx = 0; sx < SEEX; ++sx ) {
                        // init all sy indices in one go
                        std::uninitialized_fill_n( &transparency_cache[sm_offset.x() + sx][sm_offset.y()], SEEY, value );
                        if( opaque ) {
                            auto &bs = transparent_cache_wo_fields[sm_offset.x() + sx];
                            for( int i = 0; i < SEEY; i++ ) {
                                bs[sm_offset.y() + i] = false;
                            }
                        }
                    }
                }
            } else {
                for( int sx = 0; sx < SEEX; ++sx ) {
                    const int x = sx + sm_offset.x();
                    for( int sy = 0; sy < SEEY; ++sy ) {
                        const int y = sy + sm_offset.y();
                        float transp_wo_fields;
                        std::tie( transparency_cache[x][y], transp_wo_fields ) = calc_transp( {x, y } );
                        transparent_cache_wo_fields[x][y] = transp_wo_fields > LIGHT_TRANSPARENCY_SOLID;
                    }
                }
            }
        }
    }
    //build_vision_transparency_cache copies the transparency_cache so don't reset transparency_cache_dirty until it's resolved
    return true;
}

bool ccb::domains::maps::build_vision_transparency_cache( map &map_self,  int zlev )
{
    CATA_PROFILE_SCOPE();
    if( map_self.world() == nullptr ) {
        return false;
    }
    level_cache &map_cache = map_self.get_cache( zlev );
    const Character &player_character = map_self.world()->player();
    const tripoint_bub_ms p = ccb::domains::maps::observer_position( map_self,  player_character );
    const bool is_player_z = p.z() == zlev;
    const bool low_profile = is_player_z && !ccb::domains::maps::observer_standing( map_self,  player_character ) &&
                             ( player_character.is_crouching() ||
                               player_character.is_prone() ||
                               ( player_character.has_effect( effect_quadruped_full ) &&
                                 player_character.is_running() ) );
    const std::optional<tripoint_bub_ms> override_origin = is_player_z ?
            std::make_optional( p ) : std::nullopt;
    const bool observer_changed = override_origin != map_cache.vision_transparency_override_origin ||
                                  low_profile != map_cache.vision_transparency_low_profile;
    if( map_cache.transparency_cache_dirty.none() && !observer_changed ) {
        return false;
    }

    const auto &transparency_cache = map_cache.transparency_cache;
    auto &vision_transparency_cache = map_cache.vision_transparency_cache;
    const bool rebuild_all = map_cache.transparency_cache_dirty.all();
    if( rebuild_all ) {
        memcpy( &vision_transparency_cache, &transparency_cache, sizeof( transparency_cache ) );
    }

    bool dirty = observer_changed;
    // Only refresh changed submaps. A whole-level copy would erase TRANSLUCENT
    // and observer adjustments on submaps that are not being rebuilt.
    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            if( !map_cache.transparency_cache_dirty[smx * MAPSIZE + smy] ) {
                continue;
            }
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{smx, smy, zlev} );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build transparency cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev );
                continue;
            }
            for( int smi = 0; smi < SEEX; ++smi ) {
                const int i = smi + smx * SEEX;
                const int j0 = smy * SEEY;
                if( !rebuild_all ) {
                    std::copy_n( &transparency_cache[i][j0], SEEY, &vision_transparency_cache[i][j0] );
                }
                for( int smj = 0; smj < SEEY; ++smj ) {
                    if( cur_submap->get_ter( point_sm_ms{smi, smj} ).obj().has_flag(
                            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
                        const int j = smj + j0;
                        dirty |= vision_transparency_cache[i][j] != LIGHT_TRANSPARENCY_SOLID;
                        vision_transparency_cache[i][j] = LIGHT_TRANSPARENCY_SOLID;
                    }
                }
            }
        }
    }

    // Posture can cover adjacent tiles across a submap boundary. Restore both
    // the previous and current observer regions before applying the new posture.
    if( !rebuild_all ) {
        auto restore_region = [&]( const tripoint_bub_ms & origin ) {
            for( const tripoint_bub_ms &loc : map_self.points_in_radius( origin, 1 ) ) {
                const float value = map_self.ter( loc )->has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) ?
                                    LIGHT_TRANSPARENCY_SOLID : transparency_cache[loc.x()][loc.y()];
                dirty |= vision_transparency_cache[loc.x()][loc.y()] != value;
                vision_transparency_cache[loc.x()][loc.y()] = value;
            }
        };
        if( map_cache.vision_transparency_override_origin ) {
            restore_region( *map_cache.vision_transparency_override_origin );
        }
        if( override_origin && override_origin != map_cache.vision_transparency_override_origin ) {
            restore_region( *override_origin );
        }
    }

    // Keep the existing observer-specific coverage rule. These adjustments
    // affect vision, while the base transparency cache remains suitable for light.
    if( low_profile ) {
        for( const tripoint_bub_ms &loc : map_self.points_in_radius( p, 1 ) ) {
            if( loc != p && ccb::domains::maps::coverage( map_self,  loc ) >= 30 ) {
                dirty |= vision_transparency_cache[loc.x()][loc.y()] != LIGHT_TRANSPARENCY_SOLID;
                vision_transparency_cache[loc.x()][loc.y()] = LIGHT_TRANSPARENCY_SOLID;
            }
        }
    }
    if( is_player_z && map_self.inbounds( p ) ) {
        vision_transparency_cache[p.x()][p.y()] = LIGHT_TRANSPARENCY_OPEN_AIR;
    }

    map_cache.vision_transparency_override_origin = override_origin;
    map_cache.vision_transparency_low_profile = low_profile;
    map_cache.transparency_cache_dirty.reset();
    return dirty;
}

void ccb::domains::maps::apply_character_light( map &map_self,  Character &p )
{
    if( p.has_effect( effect_onfire ) ) {
        ccb::domains::maps::apply_light_source( map_self,  p.pos_bub(), 8 );
    } else if( p.has_effect( effect_haslight ) ) {
        ccb::domains::maps::apply_light_source( map_self,  p.pos_bub(), 4 );
    }

    const float held_luminance = ccb::domains::character::active_light( p );
    if( held_luminance > LIGHT_AMBIENT_LOW ) {
        ccb::domains::maps::apply_light_source( map_self,  p.pos_bub(), held_luminance );
    }

    if( held_luminance >= 4 && held_luminance > map_self.ambient_light_at( p.pos_bub() ) - 0.5f ) {
        p.add_effect( effect_haslight, 1_turns );
    }
}

// This function raytraces starting at the upper limit of the simulated area descending
// toward the lower limit. Since it's sunlight, the rays are parallel.
// Each layer consults the next layer up to determine the intensity of the light that reaches it.
// Once this is complete, additional operations add more dynamic lighting.
void ccb::domains::maps::build_sunlight_cache( map &map_self,  int pzlev )
{
    const int zlev_min = -OVERMAP_DEPTH;
    // Start at the topmost populated zlevel to avoid unnecessary raycasting
    // Plus one zlevel to prevent clipping inside structures
    const int zlev_max = clamp( ccb::domains::maps::calc_max_populated_zlev( map_self ) + 1, std::min( pzlev + 1, OVERMAP_HEIGHT ),
                                OVERMAP_HEIGHT );

    // true if all previous z-levels are fully transparent to light (no floors, transparency >= air)
    bool fully_outside = true;

    // true if no light reaches this level, i.e. there were no lit tiles on the above level (light level <= inside_light_level)
    bool fully_inside = false;

    // fully_outside and fully_inside define following states:
    // initially: fully_outside=true, fully_inside=false  (fast fill)
    //    ↓
    // when first obstacles occur: fully_outside=false, fully_inside=false  (slow quadrant logic)
    //    ↓
    // when fully below ground: fully_outside=false, fully_inside=true  (fast fill)

    // Iterate top to bottom because sunlight cache needs to construct in that order.
    const Character *const u = map_self.world() != nullptr ? map_self.world()->primary_character() : nullptr;
    for( int zlev = zlev_max; zlev >= zlev_min; zlev-- ) {
        if( u != nullptr && pzlev != u->posz() && zlev == u->posz() ) {
            // Don't trash the lighting for the PC when this is called for someone else at a different
            // Z level, as only the specified Z level is being rebuilt with light sources by the caller.
            continue;
        }
        level_cache &map_cache = map_self.get_cache( zlev );
        map_cache.natural_light_level_cache = map_self.world() != nullptr ?
                                              ccb::domains::game::natural_light_level( *map_self.world(), zlev ) :
                                              LIGHT_AMBIENT_LIT;
        auto &lm = map_cache.lm;
        // Grab illumination at ground level.
        const float outside_light_level = map_self.world() != nullptr ?
                                          ccb::domains::game::natural_light_level( *map_self.world(), 0 ) :
                                          LIGHT_AMBIENT_LIT;
        // TODO: if zlev < 0 is open to sunlight, this won't calculate correct light, but neither does g->natural_light_level()
        const float inside_light_level = ( zlev >= 0 && outside_light_level > LIGHT_SOURCE_BRIGHT ) ?
                                         LIGHT_AMBIENT_DIM * 0.8 : LIGHT_AMBIENT_LOW;

        // all light was blocked before
        if( fully_inside ) {
            std::fill_n( &lm[0][0], MAPSIZE_X * MAPSIZE_Y, four_quadrants( inside_light_level ) );
            continue;
        }

        // If there were no obstacles before this level, just apply weather illumination since there's no opportunity
        // for light to be blocked.
        if( fully_outside ) {
            //fill with full light
            std::fill_n( &lm[0][0], MAPSIZE_X * MAPSIZE_Y, four_quadrants( outside_light_level ) );

            const auto &this_floor_cache = map_cache.floor_cache;
            const auto &this_transparency_cache = map_cache.transparency_cache;
            fully_inside = true; // recalculate

            for( int x = 0; x < MAPSIZE_X; ++x ) {
                for( int y = 0; y < MAPSIZE_Y; ++y ) {
                    // && semantics below is important, we want to skip the evaluation if possible, do not replace with &=

                    // fully_outside stays true if tile is transparent and there is no floor
                    fully_outside = fully_outside && this_transparency_cache[x][y] >= LIGHT_TRANSPARENCY_OPEN_AIR
                                    && !this_floor_cache[x][y];
                    // fully_inside stays true if tile is opaque OR there is floor
                    fully_inside = fully_inside && ( this_transparency_cache[x][y] <= LIGHT_TRANSPARENCY_SOLID ||
                                                     this_floor_cache[x][y] );
                }
            }
            continue;
        }

        // Replace this with a calculated shift based on time of day and date.
        // At first compress the angle such that it takes no more than one tile of shift per level.
        // To exceed that, we'll have to handle casting light from the side instead of the top.
        const level_cache &prev_map_cache = map_self.get_cache_ref( zlev + 1 );
        const auto &prev_lm = prev_map_cache.lm;
        const auto &prev_transparency_cache = prev_map_cache.transparency_cache;
        const auto &prev_floor_cache = prev_map_cache.floor_cache;
        const auto &outside_cache = map_cache.outside_cache;
        const float sight_penalty = ( map_self.world() != nullptr &&
                                      map_self.world()->weather() != nullptr ) ?
                                    map_self.world()->weather()->weather_id->sight_penalty : 0.0f;
        // TODO: Replace these with a lookup inside the four_quadrants class.
        constexpr std::array<point, 5> cardinals = {
            { point::zero, point::north, point::west, point::east, point::south }
        };
        constexpr std::array<std::array<quadrant, 2>, 5> dir_quadrants = {{
                {{quadrant::NE, quadrant::NW}},
                {{quadrant::NE, quadrant::NW}},
                {{quadrant::SW, quadrant::NW}},
                {{quadrant::SE, quadrant::NE}},
                {{quadrant::SE, quadrant::SW}},
            }
        };

        fully_inside = true; // recalculate

        // Fall back to minimal light level if we don't find anything.
        std::fill_n( &lm[0][0], MAPSIZE_X * MAPSIZE_Y, four_quadrants( inside_light_level ) );

        for( int x = 0; x < MAPSIZE_X; ++x ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                // Check center, then four adjacent cardinals.
                for( int i = 0; i < 5; ++i ) {
                    point prev( cardinals[i] + point( x, y ) );
                    bool inbounds = prev.x >= 0 && prev.x < MAPSIZE_X &&
                                    prev.y >= 0 && prev.y < MAPSIZE_Y;

                    if( !inbounds ) {
                        continue;
                    }

                    float prev_light_max;
                    float prev_transparency = prev_transparency_cache[prev.x][prev.y];
                    // This is pretty gross, this cancels out the per-tile transparency effect
                    // derived from weather.
                    if( outside_cache[x][y] ) {
                        prev_transparency /= sight_penalty;
                    }

                    if( prev_transparency > LIGHT_TRANSPARENCY_SOLID &&
                        !prev_floor_cache[prev.x][prev.y] &&
                        ( prev_light_max = prev_lm[prev.x][prev.y].max() ) > 0.0 ) {
                        const float light_level = clamp( prev_light_max * LIGHT_TRANSPARENCY_OPEN_AIR / prev_transparency,
                                                         inside_light_level, prev_light_max );

                        if( i == 0 ) {
                            lm[x][y].fill( light_level );
                            fully_inside &= light_level <= inside_light_level;
                            break;
                        } else {
                            fully_inside &= light_level <= inside_light_level;
                            lm[x][y][dir_quadrants[i][0]] = light_level;
                            lm[x][y][dir_quadrants[i][1]] = light_level;
                        }
                    }
                }
            }
        }
    }
}

namespace
{

void apply_sunlight_tint( level_cache &map_cache, int zlev, const light_color_rgb &ddc,
                         const float outside_light )
{
    if( !ddc.is_colored() ) {
        return;
    }
    const auto &lm = map_cache.lm;
    const float inside_light = ( zlev >= 0 && outside_light > LIGHT_SOURCE_BRIGHT )
                               ? LIGHT_AMBIENT_DIM * 0.8f : LIGHT_AMBIENT_LOW;
    auto &lcc = map_cache.light_color_cache;
    bool wrote_any = false;
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            const float sun = lm[x][y].max() - inside_light;
            if( sun > 0.5f ) {
                const light_color_rgb contrib = ddc * sun;
                auto &cc = lcc[x][y];
                cc.r = std::max( cc.r, contrib.r );
                cc.g = std::max( cc.g, contrib.g );
                cc.b = std::max( cc.b, contrib.b );
                wrote_any = true;
            }
        }
    }
    if( wrote_any ) {
        map_cache.has_colored_lights = true;
    }
}

void collect_submap_light_sources( map &map_self, level_cache &map_cache, int zlev,
                                   float natural_light, const light_color_rgb &ddc,
                                   std::vector<std::pair<tripoint_bub_ms, float>> &lm_override )
{
    auto &lm = map_cache.lm;
    auto &outside_cache = map_cache.outside_cache;
    auto &prev_floor_cache = map_self.get_cache( clamp( zlev + 1, -OVERMAP_DEPTH,
                             OVERMAP_DEPTH ) ).floor_cache;
    const bool top_floor = zlev == OVERMAP_DEPTH;
    constexpr std::array<int, 4> dir_x = { { 0, -1, 1, 0 } };
    constexpr std::array<int, 4> dir_y = { { -1, 0, 0, 1 } };
    constexpr std::array<int, 4> dir_d = { { 90, 0, 180, 270 } };
    constexpr std::array<std::array<quadrant, 2>, 4> dir_quadrants = { {
            {{ quadrant::NE, quadrant::NW }},
            {{ quadrant::SW, quadrant::NW }},
            {{ quadrant::SE, quadrant::NE }},
            {{ quadrant::SE, quadrant::SW }},
        }
    };

    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev } );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to generate lightmap at (%d,%d,%d) but the submap is not loaded", smx, smy, zlev );
                continue;
            }
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point_bub_ms p2( sx + smx * SEEX, sy + smy * SEEY );
                    const tripoint_bub_ms p( p2, zlev );
                    // Project light into any openings into buildings.
                    if( !outside_cache[p.x()][p.y()] || ( !top_floor && prev_floor_cache[p.x()][p.y()] ) ) {
                        for( int i = 0; i < 4; ++i ) {
                            point_bub_ms neighbour = p.xy() + point( dir_x[i], dir_y[i] );
                            if( lightmap_boundaries.contains( neighbour )
                                && outside_cache[neighbour.x()][neighbour.y()] &&
                                ( top_floor || !prev_floor_cache[neighbour.x()][neighbour.y()] ) ) {
                                const float source_light =
                                    std::min( natural_light, lm[neighbour.x()][neighbour.y()].max() );
                                if( ccb::domains::maps::light_transparency( map_self, p ) > LIGHT_TRANSPARENCY_SOLID ) {
                                    update_light_quadrants( lm[p.x()][p.y()], source_light, quadrant::default_ );
                                    ccb::domains::maps::apply_directional_light( map_self, p, dir_d[i], source_light, ddc );
                                } else {
                                    update_light_quadrants( lm[p.x()][p.y()], source_light, dir_quadrants[i][0] );
                                    update_light_quadrants( lm[p.x()][p.y()], source_light, dir_quadrants[i][1] );
                                    if( ddc.is_colored() ) {
                                        const light_color_rgb contrib = ddc * source_light;
                                        auto &cc = map_cache.light_color_cache[p.x()][p.y()];
                                        cc.r = std::max( cc.r, contrib.r );
                                        cc.g = std::max( cc.g, contrib.g );
                                        cc.b = std::max( cc.b, contrib.b );
                                    }
                                }
                            }
                        }
                    }

                    if( cur_submap->get_lum( { sx, sy } ) ) {
                        ccb::domains::maps::add_light_from_items( map_self, p, map_self.i_at( p ) );
                    }
                    const ter_id &terrain = cur_submap->get_ter( { sx, sy } );
                    if( terrain->light_emitted > 0 ) {
                        ccb::domains::maps::add_light_source( map_self, p, terrain->light_emitted, terrain->light_color );
                    }
                    const furn_id &furniture = cur_submap->get_furn( { sx, sy } );
                    if( furniture->light_emitted > 0 ) {
                        ccb::domains::maps::add_light_source( map_self, p, furniture->light_emitted,
                                                              furniture->light_color );
                    }
                    for( const auto &fld : cur_submap->get_field( { sx, sy } ) ) {
                        const field_entry *cur = &fld.second;
                        const field_intensity_level &fil = cur->get_intensity_level();
                        if( fil.light_emitted > 0 ) {
                            ccb::domains::maps::add_light_source( map_self, p, fil.light_emitted, fil.light_color );
                        }
                        if( fil.local_light_override >= 0.0f ) {
                            lm_override.emplace_back( p, fil.local_light_override );
                        }
                    }
                }
            }
        }
    }
}

void apply_monster_and_mp_lights( map &map_self )
{
    if( map_self.world() == nullptr || map_self.world()->creatures() == nullptr ) {
        return;
    }
    for( monster &critter : map_self.world()->creatures()->all_monsters() ) {
        if( critter.is_hallucination() ) {
            continue;
        }
        const tripoint_bub_ms mp = critter.pos_bub();
        if( map_self.inbounds( mp ) ) {
            if( critter.has_effect( effect_onfire ) ) {
                ccb::domains::maps::apply_light_source( map_self, mp, 8 );
            }
            float critter_luminance = critter.calculate_by_enchantment( critter.type->luminance,
                                      enchant_vals::mod::LUMINATION, true );
            if( critter_luminance > 0 ) {
                ccb::domains::maps::apply_light_source( map_self, mp, critter_luminance );
            }
        }
    }

    if( map_self.world() != nullptr ) {
        for( const cata_mp::player_light &light : cata_mp::player_lights( *map_self.world() ) ) {
            ccb::domains::maps::apply_light_source( map_self, light.position, light.luminance );
        }
    }
}

void apply_vehicle_light_sources( map &map_self )
{
    VehicleList vehs = map_self.get_vehicles();
    for( wrapped_vehicle &vv : vehs ) {
        vehicle *v = vv.v;
        auto lights = ccb::domains::vehicles::power_grid::lights( *( v ) );
        float veh_luminance = 0.0f;
        float iteration = 1.0f;

        for( const vehicle_part *pt : lights ) {
            const vpart_info &vp = pt->info();
            if( vp.has_flag( VPFLAG_CONE_LIGHT ) || vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
                veh_luminance += vp.bonus / iteration;
                iteration = iteration * 1.1f;
            }
        }

        for( const vehicle_part *pt : lights ) {
            const vpart_info &vp = pt->info();
            tripoint_bub_ms src = v->bub_part_pos( map_self, *pt );
            if( !map_self.inbounds( src ) ) {
                continue;
            }

            if( vp.has_flag( VPFLAG_CONE_LIGHT ) ) {
                if( veh_luminance > lit_level::LIT ) {
                    ccb::domains::maps::add_light_source( map_self, src, M_SQRT2, vp.light_color );
                    ccb::domains::maps::apply_light_arc( map_self, src, v->face.dir() + pt->direction, veh_luminance,
                                                         45_degrees, vp.light_color );
                }
            } else if( vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
                if( veh_luminance > lit_level::LIT ) {
                    ccb::domains::maps::add_light_source( map_self, src, M_SQRT2, vp.light_color );
                    ccb::domains::maps::apply_light_arc( map_self, src, v->face.dir() + pt->direction, veh_luminance,
                                                         90_degrees, vp.light_color );
                }
            } else if( vp.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
                if( vp.has_flag( VPFLAG_WALL_MOUNTED ) ) {
                    tileray tdir( v->face.dir() + pt->direction );
                    tdir.advance();
                    tripoint_bub_ms offset = src;
                    offset.x() = src.x() + tdir.dx();
                    offset.y() = src.y() + tdir.dy();
                    ccb::domains::maps::add_light_source( map_self, offset, M_SQRT2, vp.light_color );
                    ccb::domains::maps::apply_light_arc( map_self, offset, v->face.dir() + pt->direction, vp.bonus,
                                                         180_degrees, vp.light_color );
                } else {
                    ccb::domains::maps::add_light_source( map_self, src, M_SQRT2, vp.light_color );
                    ccb::domains::maps::apply_light_arc( map_self, src, v->face.dir() + pt->direction, vp.bonus,
                                                         180_degrees, vp.light_color );
                }
            } else if( vp.has_flag( VPFLAG_CIRCLE_LIGHT ) ) {
                const bool odd_turn = calendar::once_every( map_self.world(), 2_turns );
                if( ( odd_turn && vp.has_flag( VPFLAG_ODDTURN ) ) ||
                    ( !odd_turn && vp.has_flag( VPFLAG_EVENTURN ) ) ||
                    ( !( vp.has_flag( VPFLAG_EVENTURN ) || vp.has_flag( VPFLAG_ODDTURN ) ) ) ) {
                    ccb::domains::maps::add_light_source( map_self, src, vp.bonus, vp.light_color );
                }
            } else {
                ccb::domains::maps::add_light_source( map_self, src, vp.bonus, vp.light_color );
            }
        }

        for( const vpart_reference &vpr : v->get_any_parts( VPFLAG_CARGO ) ) {
            const tripoint_bub_ms pos = vpr.pos_bub( map_self );
            if( !map_self.inbounds( pos ) || vpr.info().has_flag( "COVERED" ) ) {
                continue;
            }
            ccb::domains::maps::add_light_from_items( map_self, pos, vpr.items() );
        }
    }
}

void blur_light_color_cache( level_cache &map_cache )
{
    if( !map_cache.has_colored_lights ) {
        return;
    }
    auto &light_color_cache = map_cache.light_color_cache;
    auto blur_buf =
        std::make_unique<cata::mdarray<light_color_rgb, point_bub_ms>>();
    blur_buf->fill( light_color_rgb{} );
    for( int x = 1; x < MAPSIZE_X - 1; ++x ) {
        for( int y = 1; y < MAPSIZE_Y - 1; ++y ) {
            if( !light_color_cache[x][y].is_colored() ) {
                continue;
            }
            light_color_rgb sum{};
            int count = 0;
            for( int dx = -1; dx <= 1; ++dx ) {
                for( int dy = -1; dy <= 1; ++dy ) {
                    sum += light_color_cache[x + dx][y + dy];
                    ++count;
                }
            }
            ( *blur_buf )[x][y] = sum * ( 1.0f / count );
        }
    }
    for( int x = 1; x < MAPSIZE_X - 1; ++x ) {
        for( int y = 1; y < MAPSIZE_Y - 1; ++y ) {
            if( ( *blur_buf )[x][y].is_colored() ) {
                light_color_cache[x][y] = ( *blur_buf )[x][y];
            }
        }
    }
}

} // namespace

void ccb::domains::maps::generate_lightmap( map &map_self, const int zlev )
{
    CATA_PROFILE_SCOPE();
    level_cache &map_cache = map_self.get_cache( zlev );
    if( !map_cache.lightmap_dirty ) {
        return;
    }
    map_cache.lightmap_dirty = false;
    // Apparent visibility depends on the rebuilt lighting, even if sight is unchanged.
    map_self.invalidate_visibility_cache();
    map_cache.lightmap_generation = next_cache_generation();

    auto &lm = map_cache.lm;
    auto &sm = map_cache.sm;
    lm.fill( four_quadrants{} );
    sm.fill( 0 );
    map_cache.light_color_cache.fill( light_color_rgb{} );
    map_cache.has_colored_lights = false;

    auto &light_source_buffer = map_cache.light_source_buffer;
    light_source_buffer.fill( level_cache::buffered_light_source{} );

    const float natural_light = map_self.world() != nullptr ?
                                ccb::domains::game::natural_light_level( *map_self.world(), zlev ) :
                                LIGHT_AMBIENT_LIT;
    const float outside_light = map_self.world() != nullptr ?
                                ccb::domains::game::natural_light_level( *map_self.world(), 0 ) :
                                LIGHT_AMBIENT_LIT;
    ccb::domains::maps::build_sunlight_cache( map_self, zlev );

    // Dawn/dusk & weather tint on sunlit tiles before artificial sources are applied.
    const time_point now = calendar::now( map_self.world() );
    const light_color_rgb twilight_tint =
        dawn_dusk_color_for_lightmap(
            map_self.world(),
            map_self.world() != nullptr ?
            ccb::domains::game::get_dimension_prefix( *map_self.world() ) : dimension_world_default,
            now );
    const light_color_rgb weather_tint = cached_weather_color( map_self.world(), now );
    const light_color_rgb ddc = {
        std::max( twilight_tint.r, weather_tint.r ),
        std::max( twilight_tint.g, weather_tint.g ),
        std::max( twilight_tint.b, weather_tint.b )
    };
    apply_sunlight_tint( map_cache, zlev, ddc, outside_light );

    if( map_self.world() != nullptr ) {
        ccb::domains::maps::apply_character_light( map_self, map_self.world()->player() );
        if( map_self.world()->creatures() != nullptr ) {
            for( npc &guy : map_self.world()->creatures()->all_npcs() ) {
                ccb::domains::maps::apply_character_light( map_self, guy );
            }
        }
    }

    std::vector<std::pair<tripoint_bub_ms, float>> lm_override;
    collect_submap_light_sources( map_self, map_cache, zlev, natural_light, ddc, lm_override );
    apply_monster_and_mp_lights( map_self );
    apply_vehicle_light_sources( map_self );

    const tripoint_bub_ms cache_start( 0, 0, zlev );
    const tripoint_bub_ms cache_end( LIGHTMAP_CACHE_X, LIGHTMAP_CACHE_Y, zlev );
    for( const tripoint_bub_ms &p : map_self.points_in_rectangle( cache_start, cache_end ) ) {
        if( light_source_buffer[p.x()][p.y()].luminance > 0.0 ) {
            ccb::domains::maps::apply_light_source( map_self, p, light_source_buffer[p.x()][p.y()].luminance );
        }
    }

    for( const std::pair<tripoint_bub_ms, float> &elem : lm_override ) {
        lm[elem.first.x()][elem.first.y()].fill( elem.second );
    }

    // 3x3 box blur on the color cache softens residual octant boundary seams.
    blur_light_color_cache( map_cache );
}

void ccb::domains::maps::add_light_source( map &map_self,  const tripoint_bub_ms &p, float luminance,
                            const light_color_rgb &color )
{
    auto &buf = map_self.get_cache( p.z() ).light_source_buffer[p.x()][p.y()];
    if( luminance > buf.luminance ) {
        buf.luminance = luminance;
    }
    // Color accumulates additively, weighted by luminance so brighter sources
    // dominate the hue. Luminance itself uses max() for the buffer dedup that
    // prevents redundant ray casting into neighbors (see apply_light_source).
    if( color.is_colored() ) {
        buf.color += color * luminance;
    }
}

light_color_rgb light_color_rgb::from_hsv( float h, float s, float v )
{
    const float c = v * s;
    const float x = c * ( 1.0f - std::abs( std::fmod( h / 60.0f, 2.0f ) - 1.0f ) );
    const float m = v - c;
    float r1 = 0.0f;
    float g1 = 0.0f;
    float b1 = 0.0f;
    if( h < 60.0f ) {
        r1 = c;
        g1 = x;
    } else if( h < 120.0f ) {
        r1 = x;
        g1 = c;
    } else if( h < 180.0f ) {
        g1 = c;
        b1 = x;
    } else if( h < 240.0f ) {
        g1 = x;
        b1 = c;
    } else if( h < 300.0f ) {
        r1 = x;
        b1 = c;
    } else {
        r1 = c;
        b1 = x;
    }
    return { r1 + m, g1 + m, b1 + m };
}

// Tile light/transparency: 3D

lit_level map::light_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return lit_level::DARK;    // Out of bounds
    }

    const level_cache &map_cache = get_cache_ref( p.z() );
    const auto &lm = map_cache.lm;
    const auto &sm = map_cache.sm;
    if( sm[p.x()][p.y()] >= LIGHT_SOURCE_BRIGHT ) {
        return lit_level::BRIGHT;
    }

    const float max_light = lm[p.x()][p.y()].max();
    if( max_light >= LIGHT_AMBIENT_LIT ) {
        return lit_level::LIT;
    }

    if( max_light >= LIGHT_AMBIENT_LOW ) {
        return lit_level::LOW;
    }

    return lit_level::DARK;
}

float map::ambient_light_at( const tripoint_bub_ms &p ) const
{
    if( !this->inbounds( p ) ) {
        return 0.0f;
    }

    return get_cache_ref( p.z() ).lm[p.x()][p.y()].max();
}

bool ccb::domains::maps::is_transparent( const map &map_self,  const tripoint_bub_ms &p )
{
    return ccb::domains::maps::light_transparency( map_self,  p ) > LIGHT_TRANSPARENCY_SOLID;
}

bool ccb::domains::maps::is_transparent_wo_fields( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.get_cache_ref( p.z() ).transparent_cache_wo_fields[p.x()][p.y()];
}

float ccb::domains::maps::light_transparency( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.get_cache_ref( p.z() ).transparency_cache[p.x()][p.y()];
}

// End of tile light/transparency

namespace
{
// This snapshot belongs to one synchronous grid calculation. It is never kept
// across observer movement, perception changes or a map-cache invalidation.
struct light_observer {
    const Character &character;
    const tripoint_bub_ms position;
    const int unimpaired_range;

    light_observer( const map &here, const Character &u ) :
        character( u ), position( ccb::domains::maps::observer_position( here,  u ) ), unimpaired_range( u.unimpaired_range() ) {}
};

ccb::domains::maps::apparent_light_info apparent_light_helper( const level_cache &map_cache,
        const tripoint_bub_ms &p, const light_observer &observer, const int dist )
{
    const Character &u = observer.character;
    const float abs_vis =
        std::max( map_cache.seen_cache[p.x()][p.y()], map_cache.camera_cache[p.x()][p.y()] );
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
        // Hoist loop-invariant player position and vision range out of the
        // 8-neighbour loop (player does not move within a single helper call).
        const point_bub_ms u_xy = observer.position.xy();
        const int u_range = observer.unimpaired_range;
        for( const offset_and_quadrants &oq : adjacent_offsets ) {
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
                             const int dist )
{
    if( map_cache.seen_cache[p.x()][p.y()] == 0.0f &&
        map_cache.camera_cache[p.x()][p.y()] == 0.0f ) {
        // With neither visibility path, both obstruction flags are true and
        // lighting cannot make this cell visible. Clairvoyance was handled by
        // the caller. Preserve the helper's lazy aiming-cache side effect.
        if( observer.character.body_state().recoil < MAX_RECOIL ) {
            static_cast<void>( observer.character.cant_see( p ) );
        }
        return lit_level::BLANK;
    }
    const ccb::domains::maps::apparent_light_info a = apparent_light_helper( map_cache, p, observer, dist );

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
        const level_cache &map_cache, const tripoint_bub_ms &p )
{
    const Character *const observer_char = here.world() != nullptr ? here.world()->primary_character() : nullptr;
    if( observer_char == nullptr ) { return { true, true, 0.0f }; }
    const light_observer observer( here, *observer_char );
    return ::apparent_light_helper( map_cache, p, observer, rl_dist( observer.position, p ) );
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
    const auto has_clairvoyant_field = [&]( const tripoint_bub_ms & p ) {
        const submap *const sm = field_submaps[p.x() / SEEX][p.y() / SEEY];
        // Preserve the point-query fallback for small maps and unloaded cells,
        // including its existing null-field and diagnostic behavior.
        const field &fields = sm != nullptr ?
                              sm->get_field( point_sm_ms( p.x() % SEEX, p.y() % SEEY ) ) :
                              here.field_at( p );
        return fields.find_field( *variables.clairvoyance_field ) != nullptr;
    };
    for( int x = 0; x < MAPSIZE_X; ++x ) {
        for( int y = 0; y < MAPSIZE_Y; ++y ) {
            const tripoint_bub_ms p( x, y, zlev );
            const int dist = rl_dist( observer.position, p );
            const bool clairvoyant = ( variables.u_clairvoyance > 0 &&
                                       dist <= variables.u_clairvoyance ) ||
                                     ( variables.clairvoyance_field && has_clairvoyant_field( p ) );
            const lit_level ll = clairvoyant ? lit_level::BRIGHT :
                                 ::apparent_light_at( map_cache, p, variables, observer, dist );
            map_cache.visibility_cache[x][y] = ll;
            sm_squares_seen[x / SEEX][y / SEEY] += ( ll == lit_level::BRIGHT || ll == lit_level::LIT );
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
    if( max_range >= 0 && square_dist( t, ccb::domains::maps::observer_position( *this,  player_character ) ) > max_range &&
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
           ( a.apparent_light >= ccb::domains::character::get_vision_threshold( player_character,  light_at_player ) ||
             map_cache.sm[t.x()][t.y()] > 0.0 );
}

// For a direction vector defined by x, y, return the quadrant that's the
// source of that direction.  Assumes x != 0 && y != 0
// NOLINTNEXTLINE(cata-xy)
static constexpr quadrant quadrant_from_x_y( int x, int y )
{
    return ( x > 0 ) ?
           ( ( y > 0 ) ? quadrant::NW : quadrant::SW ) :
           ( ( y > 0 ) ? quadrant::NE : quadrant::SE );
}

// Precomputed 2D Euclidean distances for castLight inner loop.
// Eliminates sqrt calls from the hottest code path.
static const auto &trig_dist_2d_lut()
{
    static const auto lut = []() {
        constexpr int N = MAX_VIEW_DISTANCE + 1;
        std::array<std::array<int, N>, N> t{};
        for( int x = 0; x < N; ++x ) {
            for( int y = 0; y < N; ++y ) {
                t[x][y] = static_cast<int>(
                              std::sqrt( static_cast<double>( x * x + y * y ) ) );
            }
        }
        return t;
    }
    ();
    return lut;
}

int trig_dist_2d( point delta )
{
    return trig_dist_2d_lut()[std::abs( delta.x )][std::abs( delta.y )];
}

template<int xx, int xy, int yx, int yy, typename T, typename Out,
         T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         void( *update_output )( Out &, const T &, quadrant ),
         T( *accumulate )( const T &, const T &, const int & ),
         bool with_color = false>
static void castLight( cata::mdarray<Out, point_bub_ms> &output_cache,
                       const cata::mdarray<T, point_bub_ms> &input_array,
                       const point_bub_ms &offset, int offsetDistance,
                       T numerator = VISIBILITY_FULL,
                       int row = 1, float start = 1.0f, float end = 0.0f,
                       T cumulative_transparency = T( LIGHT_TRANSPARENCY_OPEN_AIR ),
                       light_color_rgb source_color = {},
                       cata::mdarray<light_color_rgb, point_bub_ms> *color_cache = nullptr );

template<int xx, int xy, int yx, int yy, typename T, typename Out,
         T( *calc )( const T &, const T &, const int & ),
         bool( *check )( const T &, const T & ),
         void( *update_output )( Out &, const T &, quadrant ),
         T( *accumulate )( const T &, const T &, const int & ),
         bool with_color>
void castLight( cata::mdarray<Out, point_bub_ms> &output_cache,
                const cata::mdarray<T, point_bub_ms> &input_array,
                const point_bub_ms &offset, const int offsetDistance, const T numerator,
                const int row, float start, const float end, T cumulative_transparency,
                const light_color_rgb source_color,
                cata::mdarray<light_color_rgb, point_bub_ms> *color_cache )
{
    constexpr quadrant quad = quadrant_from_x_y( -xx - xy, -yx - yy );
    float newStart = 0.0f;
    float radius = static_cast<float>( MAX_VIEW_DISTANCE ) - offsetDistance;
    if( start < end ) {
        return;
    }
    T last_intensity( 0.0 );
    tripoint delta;
    for( int distance = row; distance <= radius; distance++ ) {
        delta.y = -distance;
        bool started_row = false;
        T current_transparency( 0.0 );
        float away = start - ( -distance + 0.5f ) / ( -distance -
                     0.5f ); //The distance between our first leadingEdge and start

        //We initialize delta.x to -distance adjusted so that the commented start < leadingEdge condition below is never false
        delta.x = -distance + std::max( static_cast<int>( std::ceil( away * ( -distance - 0.5f ) ) ), 0 );

        for( ; delta.x <= 0; delta.x++ ) {
            point current( offset.x() + delta.x * xx + delta.y * xy, offset.y() + delta.x * yx + delta.y * yy );
            float trailingEdge = ( delta.x - 0.5f ) / ( delta.y + 0.5f );
            float leadingEdge = ( delta.x + 0.5f ) / ( delta.y - 0.5f );

            if( !( current.x >= 0 && current.y >= 0 && current.x < MAPSIZE_X &&
                   current.y < MAPSIZE_Y ) /* || start < leadingEdge */ ) {
                continue;
            } else if( end > trailingEdge ) {
                break;
            }
            if( !started_row ) {
                started_row = true;
                current_transparency = input_array[ current.x ][ current.y ];
            }

            const int dist = ( trigdist
                               ? trig_dist_2d_lut()[std::abs( delta.x )][std::abs( delta.y )]
                               : std::max( std::abs( delta.x ), std::abs( delta.y ) ) ) + offsetDistance;
            last_intensity = calc( numerator, cumulative_transparency, dist );

            T new_transparency = input_array[ current.x ][ current.y ];

            if( check( new_transparency, last_intensity ) ) {
                update_output( output_cache[current.x][current.y], last_intensity,
                               quadrant::default_ );
            } else {
                update_output( output_cache[current.x][current.y], last_intensity, quad );
            }

            if constexpr( with_color ) {
                const light_color_rgb contrib = source_color * last_intensity;
                auto &cc = ( *color_cache )[current.x][current.y];
                cc.r = std::max( cc.r, contrib.r );
                cc.g = std::max( cc.g, contrib.g );
                cc.b = std::max( cc.b, contrib.b );
            }

            if( new_transparency == current_transparency ) {
                newStart = leadingEdge;
                continue;
            }
            // Only cast recursively if previous span was not opaque.
            if( check( current_transparency, last_intensity ) ) {
                castLight<xx, xy, yx, yy, T, Out, calc, check, update_output, accumulate, with_color>(
                    output_cache, input_array, offset, offsetDistance,
                    numerator, distance + 1, start, trailingEdge,
                    accumulate( cumulative_transparency, current_transparency, distance ),
                    source_color, color_cache );
            }
            // The new span starts at the leading edge of the previous square if it is opaque,
            // and at the trailing edge of the current square if it is transparent.
            if( !check( current_transparency, last_intensity ) ) {
                start = newStart;
            } else {
                // Note this is the same slope as the recursive call we just made.
                start = trailingEdge;
            }
            // Trailing edge ahead of leading edge means this span is fully processed.
            if( start < end ) {
                return;
            }
            current_transparency = new_transparency;
            newStart = leadingEdge;
        }
        if( !check( current_transparency, last_intensity ) ) {
            // If we reach the end of the span with terrain being opaque, we don't iterate further.
            break;
        }
        // Cumulative average of the transparency values encountered.
        cumulative_transparency = accumulate( cumulative_transparency, current_transparency, distance );
    }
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
                                 vertical_direction directions_to_cast )
{
    CATA_PROFILE_SCOPE_NAMED( "vision.total" );
    bool prepared = false;
    const int workers = options_manager::get_option<int>( ( map_self.world() != nullptr ?
        map_self.world()->options() : DynamicDataLoader::get_instance().options() ),
        "VISION_PREPARATION_WORKERS" );
    const cata_mp::world_session *mp_session =
        map_self.world() != nullptr ? map_self.world()->multiplayer_session() : nullptr;
    if( workers > 0 && vision_preparation::should_prepare(
            MAX_VIEW_DISTANCE - penalty, map_self.cache_state().vision_horizontal_cost_ms_,
            static_cast<unsigned>( workers ),
            mp_session == nullptr || !cata_mp::is_session_active( *mp_session ) ) ) {
        try {
            if( !map_self.cache_state().vision_preparation_ ) {
                map_self.cache_state().vision_preparation_ = std::make_unique<vision_preparation::frame>( workers );
            }
            auto request = map_self.cache_state().vision_preparation_->try_acquire( MAX_VIEW_DISTANCE - penalty );
            if( request ) {
                {
                    CATA_PROFILE_SCOPE_NAMED( "vision.capture" );
                    auto &values = map_self.cache_state().vision_preparation_->capture();
                    values.origin = origin;
                    values.offset_distance = penalty;
                    values.numerator = 1.0f;
                    values.direction = directions_to_cast;
                    values.trig_distance = trigdist;
                    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                        values.transparency[z] = *transparency_caches[z];
                        values.floors[z] = *floor_caches[z];
                    }
                }
                if( map_self.cache_state().vision_preparation_->prepare() &&
                    map_self.cache_state().vision_preparation_->apply( seen_caches, request ) ) {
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
                                           origin, penalty, 1.0f, directions_to_cast, trigdist );
    } else {
        cast_zlight<float, sight_calc, sight_check, accumulate_transparency>(
            seen_caches, transparency_caches, floor_caches, origin, penalty, 1.0,
            directions_to_cast, workers > 0 ? &map_self.cache_state().vision_horizontal_cost_ms_ : nullptr );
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

    constexpr float light_transparency_solid = LIGHT_TRANSPARENCY_SOLID;
    constexpr int map_dimensions = MAPSIZE_X * MAPSIZE_Y;
    if( !cumulative ) {
        std::uninitialized_fill_n(
            &camera_cache[0][0], map_dimensions, light_transparency_solid );
    }

    // Cache the caches (pointers to them)
    array_of_grids_of<const float> transparency_caches;
    array_of_grids_of<float> seen_caches;
    array_of_grids_of<const bool> floor_caches;
    vertical_direction directions_to_cast = vertical_direction::BOTH;
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        level_cache &cur_cache = map_self.get_cache( z );
        transparency_caches[z + OVERMAP_DEPTH] = &cur_cache.vision_transparency_cache;
        seen_caches[z + OVERMAP_DEPTH] = camera ? &cur_cache.camera_cache : &cur_cache.seen_cache;
        floor_caches[z + OVERMAP_DEPTH] = &cur_cache.floor_cache;
        if( !cumulative ) {
            std::uninitialized_fill_n(
                &( *seen_caches[z + OVERMAP_DEPTH] )[0][0], map_dimensions, light_transparency_solid );
        }
        cur_cache.seen_cache_dirty = false;
        if( origin.z() == z && cur_cache.no_floor_gaps ) {
            directions_to_cast = vertical_direction::UP;
        }
    }
    if( origin.z() == target_z ) {
        ( *seen_caches[ target_z + OVERMAP_DEPTH ] )[origin.x()][origin.y()] = VISIBILITY_FULL;
    }

    cast_vision_to_seen_caches( map_self, seen_caches, transparency_caches, floor_caches,
                                origin, penalty, directions_to_cast );
    ccb::domains::maps::seen_cache_process_ledges( map_self, seen_caches, floor_caches, std::nullopt );
    // set here too: the early return inside mirror pass skips the final set
    map_self.cache_state().seen_cache_generation = next_cache_generation();

    apply_vehicle_mirrors_to_seen_cache( map_self, origin, extension_range, penalty,
                                         out_cache, camera_cache, transparency_cache );
}

void ccb::domains::maps::seen_cache_process_ledges( const map &map_self,  array_of_grids_of<float> &seen_caches,
                                     const array_of_grids_of<const bool> &floor_caches,
                                     const std::optional<tripoint_bub_ms> &override_p )
{
    if( map_self.world() == nullptr ) {
        return;
    }
    Character &player_character = map_self.world()->player();
    // If override is not given, use player character for calculations
    const tripoint_bub_ms origin = override_p.value_or( ccb::domains::maps::observer_position( map_self,  player_character ) );
    const int min_z = std::max( origin.z() - ccb::domains::maps::observer_z_range( map_self,  player_character ), -OVERMAP_DEPTH );
    // For each tile
    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    // Iterate down z-levels starting from 1 level below origin
                    for( int sz = origin.z() - 1; sz >= min_z; --sz ) {
                        const tripoint_bub_ms p( sx + smx * SEEX, sy + smy * SEEY, sz );
                        const int cache_z = sz + OVERMAP_DEPTH;
                        // Until invisible tile reached
                        if( ( *seen_caches[cache_z] )[p.x()][p.y()] == 0.0f ) {
                            break;
                        }
                        // Or floor reached
                        if( ( *floor_caches[cache_z] ) [p.x()][p.y()] ) {
                            // In which case check if it should be obscured by a ledge
                            if( override_p ? ccb::domains::maps::ledge_coverage( map_self,  origin, p ) > 100 : ccb::domains::maps::ledge_coverage( map_self,  player_character,
                                    p ) > 100 ) {
                                ( *seen_caches[cache_z] )[p.x()][p.y()] = 0.0f;
                            }
                            break;
                        }
                    }
                }
            }
        }
    }
}

//Schraudolph's algorithm with John's constants
static float fastexp( float x )
{
    union {
        float f;
        int i;
    } u, v;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wimplicit-int-float-conversion"
    u.i = static_cast<long long>( 6051102 * x + 1056478197 );
    v.i = static_cast<long long>( 1056478197 - 6051102 * x );
#pragma GCC diagnostic pop
    return u.f / v.f;
}

static float light_calc( const float &numerator, const float &transparency,
                         const int &distance )
{
    // Light needs inverse square falloff in addition to attenuation.
    return numerator  / ( fastexp( transparency * distance ) * distance );
}

static bool light_check( const float &transparency, const float &intensity )
{
    return transparency > LIGHT_TRANSPARENCY_SOLID && intensity > LIGHT_AMBIENT_LOW;
}

void ccb::domains::maps::apply_light_source( map &map_self,  const tripoint_bub_ms &p, float luminance )
{
    level_cache &cache = map_self.get_cache( p.z() );
    auto &lm = cache.lm;
    auto &sm = cache.sm;
    auto &transparency_cache = cache.transparency_cache;
    auto &light_source_buffer = cache.light_source_buffer;
    auto &light_color_cache = cache.light_color_cache;

    const point_bub_ms p2( p.xy() );

    if( map_self.inbounds( p ) ) {
        const float min_light = std::max( static_cast<float>( lit_level::LOW ), luminance );
        lm[p2.x()][p2.y()] = elementwise_max( lm[p2.x()][p2.y()], min_light );
        sm[p2.x()][p2.y()] = std::max( sm[p2.x()][p2.y()], luminance );
    }
    if( luminance <= lit_level::LOW ) {
        return;
    } else if( luminance <= lit_level::BRIGHT_ONLY ) {
        luminance = 1.49f;
    }

    // Color propagation: the buffer stores accumulated (color * luminance).
    // Dividing by luminance recovers the average color, which castLight then
    // re-scales by the per-tile attenuated intensity -- same falloff as scalar.
    const auto &buf = light_source_buffer[p2.x()][p2.y()];
    const bool has_color = buf.color.is_colored();
    light_color_rgb source_color;
    if( has_color ) {
        source_color = buf.color * ( 1.0f / buf.luminance );
        // Set source tile color directly
        light_color_cache[p2.x()][p2.y()] += source_color * luminance;
        cache.has_colored_lights = true;
    }

    /* If we're a 5 luminance fire , we skip casting rays into ey && sx if we have
         neighboring fires to the north and west that were applied via light_source_buffer
       If there's a 1 luminance candle east in buffer, we still cast rays into ex since it's smaller
       If there's a 100 luminance magnesium flare south added via apply_light_source instead of
         add_light_source, it's unbuffered so we'll still cast rays into sy.

          ey
        nnnNnnn
        w     e
        w  5 +e
     sx W 5*1+E ex
        w ++++e
        w+++++e
        sssSsss
           sy
    */
    const int peer_inbounds = LIGHTMAP_CACHE_X - 1;
    bool north = p2.y() != 0 && light_source_buffer[p2.x()][p2.y() - 1].luminance < luminance;
    bool south = p2.y() != peer_inbounds &&
                 light_source_buffer[p2.x()][p2.y() + 1].luminance < luminance;
    bool east = p2.x() != peer_inbounds &&
                light_source_buffer[p2.x() + 1][p2.y()].luminance < luminance;
    bool west = p2.x() != 0 && light_source_buffer[p2.x() - 1][p2.y()].luminance < luminance;

    // Helper macro: cast scalar light through one octant, fusing the color
    // write into the same traversal when the source has color.
#define CAST_LIGHT_OCTANT( _xx, _xy, _yx, _yy ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, 1.0f, 0.0f, \
                LIGHT_TRANSPARENCY_OPEN_AIR, source_color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance ); \
    }

    if( north ) {
        CAST_LIGHT_OCTANT( 1, 0, 0, -1 )
        CAST_LIGHT_OCTANT( -1, 0, 0, -1 )
    }

    if( east ) {
        CAST_LIGHT_OCTANT( 0, -1, 1, 0 )
        CAST_LIGHT_OCTANT( 0, -1, -1, 0 )
    }

    if( south ) {
        CAST_LIGHT_OCTANT( 1, 0, 0, 1 )
        CAST_LIGHT_OCTANT( -1, 0, 0, 1 )
    }

    if( west ) {
        CAST_LIGHT_OCTANT( 0, 1, 1, 0 )
        CAST_LIGHT_OCTANT( 0, 1, -1, 0 )
    }
#undef CAST_LIGHT_OCTANT
}

void ccb::domains::maps::apply_directional_light( map &map_self,  const tripoint_bub_ms &p, int direction,
                                   float luminance, const light_color_rgb &color )
{
    const point_bub_ms p2( p.xy() );

    level_cache &cache = map_self.get_cache( p.z() );
    cata::mdarray<four_quadrants, point_bub_ms> &lm = cache.lm;
    cata::mdarray<float, point_bub_ms> &transparency_cache =
        cache.transparency_cache;
    cata::mdarray<light_color_rgb, point_bub_ms> &light_color_cache =
        cache.light_color_cache;

    const bool has_color = color.is_colored();
    if( has_color ) {
        const light_color_rgb contrib = color * luminance;
        auto &cc = light_color_cache[p2.x()][p2.y()];
        cc.r = std::max( cc.r, contrib.r );
        cc.g = std::max( cc.g, contrib.g );
        cc.b = std::max( cc.b, contrib.b );
        cache.has_colored_lights = true;
    }

#define CAST_DIR_OCTANT( _xx, _xy, _yx, _yy ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, 1.0f, 0.0f, \
                LIGHT_TRANSPARENCY_OPEN_AIR, color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance ); \
    }

    if( direction == 90 ) {
        CAST_DIR_OCTANT( 1, 0, 0, -1 )
        CAST_DIR_OCTANT( -1, 0, 0, -1 )
    } else if( direction == 0 ) {
        CAST_DIR_OCTANT( 0, -1, 1, 0 )
        CAST_DIR_OCTANT( 0, -1, -1, 0 )
    } else if( direction == 270 ) {
        CAST_DIR_OCTANT( 1, 0, 0, 1 )
        CAST_DIR_OCTANT( -1, 0, 0, 1 )
    } else if( direction == 180 ) {
        CAST_DIR_OCTANT( 0, 1, 1, 0 )
        CAST_DIR_OCTANT( 0, 1, -1, 0 )
    }
#undef CAST_DIR_OCTANT
}

void ccb::domains::maps::apply_light_arc( map &map_self,  const tripoint_bub_ms &p, const units::angle &angle, float luminance,
                           const units::angle &wideangle, const light_color_rgb &color )
{
    CATA_PROFILE_SCOPE();
    if( luminance <= LIGHT_SOURCE_LOCAL ) {
        return;
    }

    ccb::domains::maps::apply_light_source( map_self,  p, LIGHT_SOURCE_LOCAL );

    const point_bub_ms p2( p.xy() );

    level_cache &cache = map_self.get_cache( p.z() );
    cata::mdarray<four_quadrants, point_bub_ms> &lm = cache.lm;
    cata::mdarray<float, point_bub_ms> &transparency_cache =
        cache.transparency_cache;
    cata::mdarray<light_color_rgb, point_bub_ms> &light_color_cache =
        cache.light_color_cache;

    const bool has_color = color.is_colored();
    if( has_color ) {
        // Source tile gets only the local halo intensity, matching scalar path
        light_color_cache[p2.x()][p2.y()] += color * LIGHT_SOURCE_LOCAL;
        cache.has_colored_lights = true;
    }

    const units::angle wangle = wideangle / 2.0;
    // Normalize so oangle is between 0 and 360 degrees
    const units::angle oangle = fmod( fmod( angle - wangle, 360_degrees ) + 360_degrees, 360_degrees );
    const units::angle cangle = oangle + wideangle;

    // Sweep over every octant
    int i = 0;
    while( true ) {
        int start = i;
        int end = i + 1;
        units::angle start_angle;
        units::angle end_angle;
        // This octant doesn't overlap with illuminated area
        if( 45_degrees * end < oangle ) {
            ++i;
            continue;
        }
        // Finish processing
        if( 45_degrees * start > cangle ) {
            break;
        }
        // Unified way to cast light in one octant
        start_angle = std::max( 45_degrees * start, oangle );
        end_angle = std::min( 45_degrees * end, cangle );

        // Helper macro: cast scalar light through one octant, fusing the
        // color write into the same traversal when the source has color.
#define CAST_ARC_OCTANT( _xx, _xy, _yx, _yy, s1, s2 ) \
    if( has_color ) { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency, true>( \
                lm, transparency_cache, p2, 0, luminance, 1, s1, s2, \
                LIGHT_TRANSPARENCY_OPEN_AIR, color, &light_color_cache ); \
    } else { \
        castLight<_xx, _xy, _yx, _yy, float, four_quadrants, light_calc, light_check, \
        update_light_quadrants, accumulate_transparency>( \
                lm, transparency_cache, p2, 0, luminance, 1, s1, s2 ); \
    }

        // i is positive
        switch( i % 8 ) {
            case 0:
                CAST_ARC_OCTANT( 0, -1, -1, 0, tan( end_angle ), tan( start_angle ) );
                break;
            case 1:
                CAST_ARC_OCTANT( -1, 0, 0, -1, cot( start_angle ), cot( end_angle ) );
                break;
            case 2:
                CAST_ARC_OCTANT( 1, 0, 0, -1, -cot( end_angle ), -cot( start_angle ) );
                break;
            case 3:
                CAST_ARC_OCTANT( 0, 1, -1, 0, -tan( start_angle ), -tan( end_angle ) );
                break;
            case 4:
                CAST_ARC_OCTANT( 0, 1, 1, 0, tan( end_angle ), tan( start_angle ) );
                break;
            case 5:
                CAST_ARC_OCTANT( 1, 0, 0, 1, cot( start_angle ), cot( end_angle ) );
                break;
            case 6:
                CAST_ARC_OCTANT( -1, 0, 0, 1, -cot( end_angle ), -cot( start_angle ) );
                break;
            case 7:
                CAST_ARC_OCTANT( 0, -1, 1, 0, -tan( start_angle ), -tan( end_angle ) );
                break;
        }
#undef CAST_ARC_OCTANT
        i++;
    }
}

void ccb::domains::maps::apply_light_ray( map &map_self, 
    cata::mdarray<bool, point_bub_ms, LIGHTMAP_CACHE_X, LIGHTMAP_CACHE_Y> &lit,
    const tripoint_bub_ms &s, const tripoint_bub_ms &e, float luminance )
{
    point a( std::abs( e.x() - s.x() ) * 2, std::abs( e.y() - s.y() ) * 2 );
    point d( ( s.x() < e.x() ) ? 1 : -1, ( s.y() < e.y() ) ? 1 : -1 );
    point_bub_ms p( s.xy() );

    quadrant quad = quadrant_from_x_y( d.x, d.y );

    // TODO: Invert that z comparison when it's sane
    if( s.z() != e.z() || ( s.x() == e.x() && s.y() == e.y() ) ) {
        return;
    }

    auto &lm = map_self.get_cache( s.z() ).lm;
    auto &transparency_cache = map_self.get_cache( s.z() ).transparency_cache;

    float distance = 1.0f;
    float transparency = LIGHT_TRANSPARENCY_OPEN_AIR;
    const float scaling_factor = static_cast<float>( rl_dist( s, e ) ) /
                                 static_cast<float>( square_dist( s, e ) );
    // TODO: [lightmap] Pull out the common code here rather than duplication
    if( a.x > a.y ) {
        int t = a.y - ( a.x / 2 );
        do {
            if( t >= 0 ) {
                p.y() += d.y;
                t -= a.x;
            }

            p.x() += d.x;
            t += a.y;

            // TODO: clamp coordinates to map bounds before this method is called.
            if( lightmap_boundaries.contains( p ) ) {
                float current_transparency = transparency_cache[p.x()][p.y()];
                bool is_opaque = current_transparency == LIGHT_TRANSPARENCY_SOLID;
                if( !lit[p.x()][p.y()] ) {
                    // Multiple rays will pass through the same squares so we need to record that
                    lit[p.x()][p.y()] = true;
                    float lm_val = luminance / ( fastexp( transparency * distance ) * distance );
                    quadrant q = is_opaque ? quad : quadrant::default_;
                    lm[p.x()][p.y()][q] = std::max( lm[p.x()][p.y()][q], lm_val );
                }
                if( is_opaque ) {
                    break;
                }
                // Cumulative average of the transparency values encountered.
                transparency = ( ( distance - 1.0 ) * transparency + current_transparency ) / distance;
            } else {
                break;
            }

            distance += scaling_factor;
        } while( !( p.x() == e.x() && p.y() == e.y() ) );
    } else {
        int t = a.x - ( a.y / 2 );
        do {
            if( t >= 0 ) {
                p.x() += d.x;
                t -= a.y;
            }

            p.y() += d.y;
            t += a.x;

            if( lightmap_boundaries.contains( p ) ) {
                float current_transparency = transparency_cache[p.x()][p.y()];
                bool is_opaque = current_transparency == LIGHT_TRANSPARENCY_SOLID;
                if( !lit[p.x()][p.y()] ) {
                    // Multiple rays will pass through the same squares so we need to record that
                    lit[p.x()][p.y()] = true;
                    float lm_val = luminance / ( fastexp( transparency * distance ) * distance );
                    quadrant q = is_opaque ? quad : quadrant::default_;
                    lm[p.x()][p.y()][q] = std::max( lm[p.x()][p.y()][q], lm_val );
                }
                if( is_opaque ) {
                    break;
                }
                // Cumulative average of the transparency values encountered.
                transparency = ( ( distance - 1.0 ) * transparency + current_transparency ) / distance;
            } else {
                break;
            }

            distance += scaling_factor;
        } while( !( p.x() == e.x() && p.y() == e.y() ) );
    }
}
