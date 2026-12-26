#include "domains/map/lightmap.h"
#include <system_error> // IWYU pragma: associated
#include "domains/map/shadowcasting.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: keep
#include "domains/items/item_stack.h"
#include "domains/map/level_cache.h"
#include "domains/map/map_visibility.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/profiling.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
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
#include "domains/map/lightmap_internal.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const dimension_id dimension_world_default( "default" );
static const efftype_id effect_onfire( "onfire" );
static const half_open_rectangle<point_bub_ms> lightmap_boundaries(
    lightmap_boundary_min, lightmap_boundary_max );


struct LightColorCache {
    time_point twilight_turn = calendar::before_time_starts;
    light_color_rgb twilight_color{};
    time_point weather_turn = calendar::before_time_starts;
    light_color_rgb weather_color{};
};

static LightColorCache &get_light_color_cache( const ccb::sim::WorldRuntime &wr )
{
    std::shared_ptr<LightColorCache> cache =
        std::static_pointer_cast<LightColorCache>(
            wr.get_or_init_cache_slot( ccb::sim::WorldDomainSlot::lightmap_cache,
    []() -> std::shared_ptr<void> {
        return std::make_shared<LightColorCache>();
    } ) );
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
    const level_cache &prev_map_cache = map_self.get_cache( clamp( zlev + 1, map_self.min_z(),
                                        map_self.max_z() ) );
    const auto &prev_floor_cache = prev_map_cache.floor_cache;
    const auto &prev_vehicle_roof_cache = prev_map_cache.vehicle_roof_cache;
    const bool top_floor = zlev == map_self.max_z();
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
            const bool is_uniform_sub = cur_submap->is_uniform();
            const bool has_fields = cur_submap->field_count > 0;
            const bool skip_tile_emitters = is_uniform_sub && !has_fields &&
                                            cur_submap->get_ter( point_sm_ms::zero )->light_emitted <= 0.0f;
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point_bub_ms p2( sx + smx * SEEX, sy + smy * SEEY );
                    const tripoint_bub_ms p( p2, zlev );
                    // Project light into any openings into buildings.
                    if( !outside_cache[p.x()][p.y()] ||
                        ( !top_floor && ( prev_floor_cache[p.x()][p.y()] ||
                                          prev_vehicle_roof_cache[p.x()][p.y()] ) ) ) {
                        for( int i = 0; i < 4; ++i ) {
                            point_bub_ms neighbour = p.xy() + point( dir_x[i], dir_y[i] );
                            if( lightmap_boundaries.contains( neighbour )
                                && outside_cache[neighbour.x()][neighbour.y()] &&
                                ( top_floor || ( !prev_floor_cache[neighbour.x()][neighbour.y()] &&
                                                 !prev_vehicle_roof_cache[neighbour.x()][neighbour.y()] ) ) ) {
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

                    if( skip_tile_emitters ) {
                        continue;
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
                    if( has_fields ) {
                        for( const auto &fld : std::as_const( *cur_submap ).get_field( { sx, sy } ) ) {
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
}

void apply_monster_and_mp_lights( map &map_self, const int zlev )
{
    if( map_self.world() == nullptr || map_self.world()->creatures() == nullptr ) {
        return;
    }
    for( monster &critter : map_self.world()->creatures()->all_monsters() ) {
        if( critter.is_hallucination() ) {
            continue;
        }
        const tripoint_bub_ms mp = critter.pos_bub();
        if( mp.z() != zlev || !map_self.inbounds( mp ) ) {
            continue;
        }
        if( critter.has_effect( effect_onfire ) ) {
            ccb::domains::maps::apply_light_source( map_self, mp, 8 );
        }
        float critter_luminance = 0.0f;
        if( critter.type->luminance > 0.0f || !critter.get_effects().empty() ) {
            critter_luminance = critter.calculate_by_enchantment( critter.type->luminance,
                                enchant_vals::mod::LUMINATION, true );
        }
        if( critter_luminance > 0 ) {
            ccb::domains::maps::apply_light_source( map_self, mp, critter_luminance );
        }
    }

    if( map_self.world() != nullptr && map_self.world()->mp_hooks() != nullptr ) {
        for( const ccb::sim::session::PlayerLight &light :
             map_self.world()->mp_hooks()->player_lights( *map_self.world() ) ) {
            if( light.position.z == zlev ) {
                ccb::domains::maps::apply_light_source(
                    map_self, tripoint_bub_ms{ light.position.x, light.position.y, light.position.z },
                    light.luminance );
            }
        }
    }
}

void emit_vehicle_part_lights( map &map_self, vehicle &v, const int zlev )
{
    auto lights = ccb::domains::vehicles::power_grid::lights( v );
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
        const tripoint_bub_ms src = v.bub_part_pos( map_self, *pt );
        if( src.z() != zlev || !map_self.inbounds( src ) ) {
            continue;
        }
        if( vp.has_flag( VPFLAG_CONE_LIGHT ) ) {
            if( veh_luminance > lit_level::LIT ) {
                ccb::domains::maps::add_light_source( map_self, src, M_SQRT2, vp.light_color );
                ccb::domains::maps::apply_light_arc( map_self, src, v.face.dir() + pt->direction,
                                                     veh_luminance, 45_degrees, vp.light_color );
            }
        } else if( vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
            if( veh_luminance > lit_level::LIT ) {
                ccb::domains::maps::add_light_source( map_self, src, M_SQRT2, vp.light_color );
                ccb::domains::maps::apply_light_arc( map_self, src, v.face.dir() + pt->direction,
                                                     veh_luminance, 90_degrees, vp.light_color );
            }
        } else if( vp.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
            tripoint_bub_ms origin = src;
            if( vp.has_flag( VPFLAG_WALL_MOUNTED ) ) {
                tileray tdir( v.face.dir() + pt->direction );
                tdir.advance();
                origin.x() += tdir.dx();
                origin.y() += tdir.dy();
            }
            ccb::domains::maps::add_light_source( map_self, origin, M_SQRT2, vp.light_color );
            ccb::domains::maps::apply_light_arc( map_self, origin, v.face.dir() + pt->direction,
                                                 vp.bonus, 180_degrees, vp.light_color );
        } else if( vp.has_flag( VPFLAG_CIRCLE_LIGHT ) ) {
            const bool odd_turn = calendar::once_every( map_self.world(), 2_turns );
            const bool timed = vp.has_flag( VPFLAG_EVENTURN ) || vp.has_flag( VPFLAG_ODDTURN );
            if( !timed || ( odd_turn && vp.has_flag( VPFLAG_ODDTURN ) ) ||
                ( !odd_turn && vp.has_flag( VPFLAG_EVENTURN ) ) ) {
                ccb::domains::maps::add_light_source( map_self, src, vp.bonus, vp.light_color );
            }
        } else {
            ccb::domains::maps::add_light_source( map_self, src, vp.bonus, vp.light_color );
        }
    }
}

void apply_vehicle_light_sources_for_vehicle( map &map_self, vehicle *const v, const int zlev )
{
    if( v == nullptr ) {
        return;
    }
    if( !v->light_parts.empty() ) {
        emit_vehicle_part_lights( map_self, *v, zlev );
    }

    if( v->uncovered_cargo_parts.empty() ) {
        v->cargo_light_cache_dirty = false;
        v->has_luminous_cargo = false;
        return;
    }
    if( !v->cargo_light_cache_dirty && !v->has_luminous_cargo && v->active_items.empty() ) {
        return;
    }
    bool any_emitted = false;
    bool skipped_other_z_or_oob = false;
    for( const int part_idx : v->uncovered_cargo_parts ) {
        if( part_idx < 0 || static_cast<std::size_t>( part_idx ) >= v->parts.size() ) {
            continue;
        }
        const vehicle_part &vp = v->parts[part_idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || vp.items.empty() ) {
            continue;
        }
        const tripoint_bub_ms pos = v->bub_part_pos( map_self, vp );
        if( pos.z() != zlev || !map_self.inbounds( pos ) ) {
            skipped_other_z_or_oob = true;
            continue;
        }
        ccb::domains::maps::add_light_from_items( map_self, pos, v->get_items( vp ), &any_emitted );
    }
    if( !skipped_other_z_or_oob ) {
        v->has_luminous_cargo = any_emitted;
        v->cargo_light_cache_dirty = false;
    }
}

void apply_vehicle_light_sources( map &map_self, const int zlev )
{
    for( vehicle *const v : map_self.access_cache( zlev ).vehicle_list ) {
        apply_vehicle_light_sources_for_vehicle( map_self, v, zlev );
    }
    if( !map_self.supports_zlevels() ) {
        return;
    }
    const int lo_z = std::max( map_self.min_z(), zlev - 2 );
    const int hi_z = std::min( map_self.max_z(), zlev + 2 );
    for( int vz = lo_z; vz <= hi_z; ++vz ) {
        if( vz == zlev ) {
            continue;
        }
        const level_cache *const ch = map_self.get_cache_lazy( vz );
        if( ch == nullptr ) {
            continue;
        }
        for( vehicle *const v : ch->vehicle_list ) {
            if( v != nullptr && v->has_multi_z_parts ) {
                apply_vehicle_light_sources_for_vehicle( map_self, v, zlev );
            }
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

double lightmap_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct LightmapDetailProbe {
    bool enabled = lightmap_slow_threshold_ms() > 0.0;
    std::chrono::steady_clock::time_point started =
        enabled ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    std::chrono::steady_clock::time_point stage = started;
    double clear_ms = 0.0;
    double sunlight_ms = 0.0;
    double tint_ms = 0.0;
    double submap_ms = 0.0;
    double actors_veh_ms = 0.0;
    double buf_ms = 0.0;
    double blur_ms = 0.0;

    void mark( double &dst ) {
        if( !enabled ) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        dst += std::chrono::duration<double, std::milli>( now - stage ).count();
        stage = now;
    }

    void report( const int zlev ) const {
        if( !enabled ) {
            return;
        }
        const double total_ms =
            std::chrono::duration<double, std::milli>( stage - started ).count();
        if( total_ms < 5.0 ) {
            return;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow lightmap_detail: z=" << zlev
                << " total_ms=" << total_ms
                << " clear_ms=" << clear_ms
                << " sunlight_ms=" << sunlight_ms
                << " tint_ms=" << tint_ms
                << " submap_ms=" << submap_ms
                << " actors_veh_ms=" << actors_veh_ms
                << " buf_ms=" << buf_ms
                << " blur_ms=" << blur_ms;
    }
};

} // namespace

void ccb::domains::maps::generate_lightmap( map &map_self, const int zlev )
{
    CATA_PROFILE_SCOPE();
    level_cache &map_cache = map_self.get_cache( zlev );
    if( !map_cache.lightmap_dirty ) {
        return;
    }
    LightmapDetailProbe probe;
    map_cache.lightmap_dirty = false;
    // Apparent visibility depends on the rebuilt lighting, even if sight is unchanged.
    map_self.invalidate_visibility_cache();
    map_cache.lightmap_generation = next_cache_generation();
    ++map_self.cache_state().lightmap_revision_;

    auto &lm = map_cache.lm;
    auto &sm = map_cache.sm;
    lm.fill( four_quadrants{} );
    sm.fill( 0 );
    map_cache.light_color_cache.fill( light_color_rgb{} );
    map_cache.has_colored_lights = false;

    auto &light_source_buffer = map_cache.light_source_buffer;
    light_source_buffer.fill( level_cache::buffered_light_source{} );
    probe.mark( probe.clear_ms );

    const float natural_light = map_self.world() != nullptr ?
                                ccb::domains::game::natural_light_level( *map_self.world(), zlev ) :
                                LIGHT_AMBIENT_LIT;
    const float outside_light = map_self.world() != nullptr ?
                                ccb::domains::game::natural_light_level( *map_self.world(), 0 ) :
                                LIGHT_AMBIENT_LIT;
    ccb::domains::maps::build_sunlight_cache( map_self, zlev );
    probe.mark( probe.sunlight_ms );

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
    probe.mark( probe.tint_ms );

    if( map_self.world() != nullptr ) {
        Character &pl = map_self.world()->player();
        if( pl.posz() == zlev ) {
            ccb::domains::maps::apply_character_light( map_self, pl );
        }
        if( map_self.world()->creatures() != nullptr ) {
            for( npc &guy : map_self.world()->creatures()->all_npcs() ) {
                if( guy.posz() == zlev ) {
                    ccb::domains::maps::apply_character_light( map_self, guy );
                }
            }
        }
    }
    probe.mark( probe.actors_veh_ms );

    std::vector<std::pair<tripoint_bub_ms, float>> lm_override;
    collect_submap_light_sources( map_self, map_cache, zlev, natural_light, ddc, lm_override );
    probe.mark( probe.submap_ms );
    apply_monster_and_mp_lights( map_self, zlev );
    apply_vehicle_light_sources( map_self, zlev );
    probe.mark( probe.actors_veh_ms );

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
    probe.mark( probe.buf_ms );

    // 3x3 box blur on the color cache softens residual octant boundary seams.
    blur_light_color_cache( map_cache );
    probe.mark( probe.blur_ms );
    probe.report( zlev );
}

void ccb::domains::maps::add_light_source( map &map_self,  const tripoint_bub_ms &p,
        float luminance,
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
