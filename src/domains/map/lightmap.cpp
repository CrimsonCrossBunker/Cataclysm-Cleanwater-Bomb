#include "domains/map/lightmap.h"
#include "domains/systems/vision_preparation.h"
#include <system_error> // IWYU pragma: associated
#include "domains/map/shadowcasting.h" // IWYU pragma: associated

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

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/lightmap_split_internal.h"
#include "domains/systems/colony.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: keep
#include "domains/items/item_stack.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_visibility.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/profiling.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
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

static const efftype_id effect_haslight( "haslight" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_quadruped_full( "quadruped_full" );

std::string four_quadrants::to_string() const
{
    return string_format( "(%.2f,%.2f,%.2f,%.2f)",
                          ( *this )[quadrant::NE], ( *this )[quadrant::SE],
                          ( *this )[quadrant::SW], ( *this )[quadrant::NW] );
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

