#include "mapgen.h"
#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
#include "debug.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "input_enums.h"
#include "localized_comparator.h"
#include "lua_platform_mapgen_dispatch.h"
#include "map.h"
#include "map_extras.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgen_functions.h"
#include "mapgen_post_process.h"
#include "mapgendata.h"
#include "mongroup.h"
#include "north_america.h"
#include "north_america_ecology.h"
#include "north_america_soil.h"
#include "north_america_transport.h"
#include "omdata.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "options.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "string_formatter.h"
#include "submap.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "weather.h"
#include "weather_gen.h"
#include "domains/map/map_world_ops.h"

static const pp_generator_id pp_generator_aftershock_ruin( "aftershock_ruin" );
static const pp_generator_id pp_generator_riot_damage( "riot_damage" );
static const pp_generator_id pp_generator_riot_damage_road( "riot_damage_road" );
static const ter_str_id ter_t_pseudo_phase( "t_pseudo_phase" );

#define dbg(x) DebugLog((x),D_MAP_GEN) << __FILE__ << ":" << __LINE__ << ": "

static constexpr int MON_RADIUS = 3;

// Post-process generators (riot damage, aftershock ruin) moved to mapgen_post_process.cpp

// Assumptions:
// - The map supplied is empty, i.e. no grid entries are in use
// - The map supports Z levels.
void map::generate( const tripoint_abs_omt &p, const time_point &when, bool save_results,
                    bool run_post_process )
{
    const north_america::scoped_regional_loot loot( project_to<coords::ms>( p.xy() ) +
            point( SEEX, SEEY ) );
    dbg( D_INFO ) << "map::generate( g[" << g.get() << "], p[" << p << "], "
                     "when[" << to_string( when ) << "] )";
    // Restore the caller's mode on success and failure, including nested use.
    // A unique_ptr with a null pointer never invokes its deleter on scope exit.
    restore_on_out_of_scope generation_mode( cache_state_.mapgen_in_progress );
    cache_state_.mapgen_in_progress = true;

    const tripoint_abs_sm p_sm_base = project_to<coords::sm>( p );
    std::vector<bool> generated;
    generated.resize( grid_view_.mapsize() * grid_view_.mapsize() * OVERMAP_LAYERS );

    // Prepare the canvas...
    for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
        for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                const tripoint_rel_sm pos( gridx, gridy, gridz );
                const size_t grid_pos = get_nonant( pos );
                // For some reason 'emplace' doesn't work. emplacing data later overwrote data...
                generated[grid_pos] = MAPBUFFER.submap_exists( p_sm_base.xy() + pos );

                if( !generated.at( grid_pos ) || !save_results ) {
                    setsubmap( grid_pos, new submap() );

                    // Generate uniform submaps immediately and cheaply.
                    // This causes them to be available for "proper" overlays even if on a lower Z level.
                    const std::optional<ter_str_id> ter = overmap_buffer.ter( { p.xy(), gridz } )->get_uniform_terrain();
                    if( ter ) {
                        getsubmap( grid_pos )->set_all_ter( *ter, true );
                        getsubmap( grid_pos )->last_touched = calendar::turn;
                    }
                } else {
                    setsubmap( grid_pos, MAPBUFFER.lookup_submap( p_sm_base.xy() + pos ) );
                }
            }
        }
    }

    std::vector<submap *> saved_overlay;
    saved_overlay.reserve( 4 );
    for( size_t index = 0; index <= 3; index++ ) {
        saved_overlay.emplace_back( nullptr );
    }

    // We're generating all Z levels in one go to be able to account for dependencies
    // between levels. We iterate from the top down based on the assumption it is
    // more common to add overlays on other Z levels upwards than downwards, so
    // going downwards we can immediately apply overlays onto the already generated
    // map, while overlays further down will have to be reapplied when the basic
    // map exists.

    for( int gridz = OVERMAP_HEIGHT; gridz >= -OVERMAP_DEPTH; gridz-- ) {
        const tripoint_abs_sm p_sm = { p_sm_base.xy(), gridz };
        set_abs_sub( p_sm );

        const bool any_missing = !generated.at( get_nonant( tripoint_rel_sm{ point_rel_sm::zero, p_sm.z() } ) )
                                 ||
                                 !generated.at( get_nonant( tripoint_rel_sm{ point_rel_sm::east, p_sm.z() } ) ) ||
                                 !generated.at( get_nonant( tripoint_rel_sm{ point_rel_sm::south_east, p_sm.z() } ) ) ||
                                 !generated.at( get_nonant( tripoint_rel_sm{ point_rel_sm::south, p_sm.z() } ) );

        if( save_results && !any_missing ) {
            continue;
        }

        const oter_id &terrain_type = overmap_buffer.ter( tripoint_abs_omt( p.xy(), gridz ) );

        for( int gridx = 0; gridx <= 1; gridx++ ) {
            for( int gridy = 0; gridy <= 1; gridy++ ) {
                const tripoint_rel_sm pos( gridx, gridy, gridz );
                const size_t grid_pos = get_nonant( pos );

                if( ( !generated.at( grid_pos ) || !save_results ) &&
                    !getsubmap( grid_pos )->is_uniform() &&
                    !terrain_type->has_uniform_terrain() ) {
                    saved_overlay[gridx + gridy * 2] = getsubmap( grid_pos );
                    setsubmap( grid_pos, new submap() );
                }
            }
        }

        // This attempts to scale density of zombies inversely with distance from the nearest city.
        // In other words, make city centers dense and perimeters sparse.
        float density = 0.0f;
        for( int i = -MON_RADIUS; i <= MON_RADIUS; i++ ) {
            for( int j = -MON_RADIUS; j <= MON_RADIUS; j++ ) {
                density += overmap_buffer.ter( { p.x() + i, p.y() + j, gridz } )->get_mondensity();
            }
        }
        density = density / 100;

        mapgendata dat( { p.xy(), gridz}, *this, density, when, nullptr );
        if( any_missing || !save_results ) {
            if( !terrain_type->has_uniform_terrain() ) {
                ccb::domains::maps::draw_map( *this,  dat );
            } else if( gridz == 0 || gridz == -1 ) {
                north_america::place_native_soil( dat );
            }
        }

        // Merge the overlays generated earlier into the current Z level now we have the base map on it.
        for( int gridx = 0; gridx <= 1; gridx++ ) {
            for( int gridy = 0; gridy <= 1; gridy++ ) {
                const tripoint_rel_sm pos( gridx, gridy, gridz );
                const size_t index = gridx + gridy * 2;
                if( saved_overlay.at( index ) != nullptr ) {
                    const size_t grid_pos = get_nonant( pos );
                    getsubmap( grid_pos )->merge_submaps( saved_overlay.at( index ), true );
                    delete saved_overlay.at( index );
                    saved_overlay[index] = nullptr;
                }
            }
        }

        if( any_missing || !save_results ) {
            const region_settings_map_extras &settings_mx =
                overmap_buffer.get_settings( p ).get_settings_map_extras();
            auto mx_iter = settings_mx.extras.find( map_extra_collection_id( terrain_type->get_extras() ) );
            if( mx_iter != settings_mx.extras.end() ) {
                const map_extra_collection &this_ex = **mx_iter;
                map_extra_collection ex = this_ex.filtered_by( dat );
                if( this_ex.chance > 0 && ex.values.empty() && !this_ex.values.empty() ) {
                    DebugLog( D_WARNING, D_MAP_GEN ) << "Overmap terrain " << terrain_type->get_type_id().str() <<
                                                        " (extra type \"" << terrain_type->get_extras() <<
                                                        "\") zlevel = " << p.z() <<
                                                        " is out of range of all assigned map extras.  Skipping map extra generation.";
                } else if( ex.chance > 0 && one_in( ex.chance ) ) {
                    map_extra_id *extra = ex.values.pick();
                    if( extra == nullptr ) {
                        debugmsg( "failed to pick extra for type %s (ter = %s)", terrain_type->get_extras(),
                                  terrain_type->get_type_id().str() );
                    } else {
                        MapExtras::apply_function( *ex.values.pick(), *this, tripoint_abs_sm( abs_sub ) );
                    }
                }
            }

            const overmap_static_spawns &spawns = terrain_type->get_static_spawns();

            float spawn_density = 1.0f;
            if( MonsterGroupManager::is_animal( spawns.group ) ) {
                spawn_density = get_option<float>( "SPAWN_ANIMAL_DENSITY" );
            } else {
                spawn_density = get_option<float>( "SPAWN_DENSITY" );
            }

            float odds_after_density = spawns.chance * spawn_density;
            const float max_odds = 100 - ( 100 - spawns.chance ) / 2.0f;
            float density_multiplier = 1.0f;
            if( odds_after_density > max_odds ) {
                density_multiplier = 1.0f * odds_after_density / max_odds;
                odds_after_density = max_odds;
            }
            const int spawn_count = roll_remainder( density_multiplier );

            if( spawns.group && x_in_y( odds_after_density, 100 ) ) {
                int pop = spawn_count * rng( spawns.population.min, spawns.population.max );
                for( ; pop > 0; pop-- ) {
                    std::vector<MonsterGroupResult> spawn_details =
                        MonsterGroupManager::GetResultFromGroup( spawns.group, &pop );
                    for( const MonsterGroupResult &mgr : spawn_details ) {
                        if( !mgr.id ) {
                            continue;
                        }
                        if( const std::optional<tripoint_bub_ms> pt =
                        random_point_on_level( *this, gridz, [this]( const tripoint_bub_ms & n ) {
                        return passable_through( n );
                        } ) ) {
                            const tripoint_bub_ms pnt = pt.value();
                            add_spawn( mgr, pnt );
                        }
                    }
                }
            }
        }

        // Apply post-process generators
        if( run_post_process ) {
            if( any_missing || !save_results ) {
                const tripoint_abs_omt omt_point = { p.x(), p.y(), gridz };
                oter_id omt = overmap_buffer.ter( omt_point );
                std::vector<pp_resolved_generator> *stored_decisions =
                    overmap_buffer.pp_decisions( omt_point );
                if( omt->has_flag( oter_flags::road ) && overmap_buffer.is_in_city( omt_point ) ) {
                    pp_generator_riot_damage_road.obj().execute( *this, omt_point, nullptr );
                } else if( !omt->get_post_process_generators().empty() ) {
                    for( const pp_generator_id &gen_id : omt->get_post_process_generators() ) {
                        std::vector<pp_sub_decision> *gen_decisions = nullptr;
                        if( stored_decisions ) {
                            for( pp_resolved_generator &rg : *stored_decisions ) {
                                if( rg.generator == gen_id ) {
                                    gen_decisions = &rg.sub_decisions;
                                    break;
                                }
                            }
                        }
                        gen_id.obj().execute( *this, omt_point, gen_decisions );
                    }
                } else {
                    if( omt->has_flag( oter_flags::pp_generate_riot_damage ) ) {
                        pp_generator_riot_damage.obj().execute( *this, omt_point, nullptr );
                    }
                    if( omt->has_flag( oter_flags::pp_generate_ruined ) ) {
                        pp_generator_aftershock_ruin.obj().execute( *this, omt_point, nullptr );
                    }
                }
            }
            if( any_missing || !save_results ) {
                cata::lua_platform::dispatch_mapgen_postprocess( dat );
                set_queued_points();
            }
        }
    }

    const weather_generator &wgen = get_weather().get_cur_weather_gen();
    if( abs_sub.z() >= 0 ) {
        for( int i = 0; i < grid_view_.mapsize(); i++ ) {
            for( int j = 0; j < grid_view_.mapsize(); j++ ) {
                const tripoint_bub_ms pt( i, j, abs_sub.z() );
                ccb::domains::maps::temp_based_phase_change_at( *this,  pt, wgen );
            }
        }
    }

    if( save_results ) {
        for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
            for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
                for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                    const tripoint_rel_sm pos( gridx, gridy, gridz );
                    const size_t grid_pos = get_nonant( pos );
                    if( !generated.at( grid_pos ) ) {
                        if( gridx <= 1 && gridy <= 1 ) {
                            saven( { gridx, gridy, gridz } );
                        } else {
                            delete getsubmap( grid_pos );
                        }
                    }
                }
            }
        }
    }

    set_abs_sub( p_sm_base );
}

namespace
{
class spawn_data_ammo_reader : public generic_typed_reader<spawn_data_ammo_reader>
{
    public:
        std::pair<itype_id, jmapgen_int> get_next( const JsonValue &jv ) const {
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject jo = jv.get_object();
            return std::pair<itype_id, jmapgen_int> { jo.get_string( "ammo_id" ), jmapgen_int( jo, "qty" ) };
        }
};

class spawn_data_patrol_reader : public generic_typed_reader<spawn_data_patrol_reader>
{
    public:
        point_rel_ms get_next( const JsonValue &jv ) const {
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject jo = jv.get_object();
            jmapgen_int ptx( jo, "x" );
            jmapgen_int pty( jo, "y" );
            return point_rel_ms( ptx.get(), pty.get() );
        }
};
} // namespace

void spawn_data::deserialize( const JsonObject &jo )
{
    optional( jo, false, "ammo", ammo, spawn_data_ammo_reader{} );
    optional( jo, false, "patrol", patrol_points_rel_ms, spawn_data_patrol_reader{} );
}

void map::delete_unmerged_submaps()
{
    tripoint_abs_sm sm_base = get_abs_sub();

    for( size_t index = 0; index < grid_view_.raw_grid().size(); index++ ) {
        tripoint offset;
        const int ix = static_cast<int>( index );

        if( grid_view_.zlevels() ) {
            offset = { ( ix / OVERMAP_LAYERS ) % grid_view_.mapsize(), ix / OVERMAP_LAYERS / grid_view_.mapsize(), ix % OVERMAP_LAYERS - OVERMAP_DEPTH };
        } else {
            offset = { ix % grid_view_.mapsize(), ix / grid_view_.mapsize(), sm_base.z()};
        }

        if( grid_view_.raw_grid()[index] != nullptr && MAPBUFFER.lookup_submap( sm_base.xy() + offset ) != grid_view_.raw_grid()[index] ) {
            delete grid_view_.raw_grid()[index];
            grid_view_.raw_grid()[index] = nullptr;
        }
    }
}

void mapgen_function_builtin::generate( mapgendata &mgd )
{
    ( *fptr )( mgd );
}

void ccb::domains::maps::temp_based_phase_change_at( map &map_self,  const tripoint_bub_ms &p, const weather_generator &wgen )
{
    const bool has_original = ccb::domains::maps::has_original_terrain_at( map_self,  p );
    if( has_original ) {
        const ter_id orig_id = ccb::domains::maps::get_original_terrain_at( map_self,  p );
        map_self.ter_set( p, orig_id );
    }
    const ter_id current = map_self.ter( p );
    const ter_t &cur_ter = current.obj();
    if( cur_ter.phase_method.empty() && !has_original ) {
        return;
    }
    const ter_str_id cur_id = current.id();
    units::temperature standard = 0_K;
    if( cur_ter.phase_method == "water_freeze" ) {
        const tripoint_abs_ms abs_p = map_self.get_abs( p );
        const auto climate = wgen.climate_at( abs_p );
        unsigned seed = static_cast<unsigned>( g->get_seed() ) ^
                        static_cast<unsigned>( abs_p.x() * 1103515245u + abs_p.y() );
        units::temperature sum = 0_K;
        for( int d = 0; d < 10; d++ ) {
            time_point base_date = calendar::turn - ( d + 1 ) * 1_days;
            const time_duration time_of_day = ( base_date - calendar::turn_zero ) % 1_days;
            const time_point t = base_date - time_of_day + 8_hours;
            sum += wgen.get_weather_temperature( abs_p, t, seed, &climate );
        }
        standard = sum / 10.0;
    } else {
        return;
    }

    auto apply_phase_thresholds = [&]( const ter_t & tt, const ter_str_id & base_id ) -> ter_str_id {
        if( tt.phase_targets.empty() )
    {
        return ter_t_pseudo_phase;
    }
    const size_t targ_n = tt.phase_targets.size();
    const size_t temp_n = tt.phase_temps.size();
    if( temp_n + 1 != targ_n )
    {
        debugmsg( "ter %s: phase_targets and phase_temps length mismatch (expected temps == targets-1)",
                  base_id.str() );
            return ter_t_pseudo_phase;
        }
        std::vector<ter_str_id> targets;
        targets.reserve( targ_n );
        for( size_t i = 0; i < targ_n; ++i )
    {
        ter_str_id target = tt.phase_targets[i];
            if( target == ter_t_pseudo_phase ) {
                target = base_id;
            }
            targets.push_back( target );
        }

        if( standard < tt.phase_temps[0] )
    {
        return targets[0];
        }

        for( size_t i = 0; i + 1 < temp_n; ++i )
    {
        if( standard >= tt.phase_temps[i] && standard <= tt.phase_temps[i + 1] ) {
                return targets[i + 1];
            }
        }

        if( standard > tt.phase_temps.back() )
    {
        return targets.back();
        }

        return ter_t_pseudo_phase;
    };

    const ter_str_id chosen = apply_phase_thresholds( cur_ter, cur_id );
    if( chosen != ter_t_pseudo_phase && chosen != cur_id ) {
        map_self.ter_set( p, chosen );
        ccb::domains::maps::set_original_terrain_at( map_self,  p, cur_id.id() );
    }
}

void ccb::domains::maps::draw_map( map &map_self,  mapgendata &dat )
{
    const oter_id &terrain_type = dat.terrain_type();
    const std::string function_key = terrain_type->get_mapgen_id();

    if( !north_america::draw_mapped_road( dat ) &&
        !run_mapgen_func( function_key, dat ) &&
        !cata::lua_platform::dispatch_mapgen_generate( dat ) ) {
        debugmsg( "Error: tried to generate map for omtype %s, \"%s\" (id_mapgen %s)",
                  terrain_type.id().c_str(), terrain_type->get_name( om_vision_level::full ), function_key.c_str() );
        const oter_id &default_oter = dat.region.default_oter[OVERMAP_DEPTH + dat.zlevel()].id();
        if( terrain_type == default_oter || !run_mapgen_func( default_oter->get_mapgen_id(), dat ) ) {
            fill_background( (&map_self), ccb::internal::mapgen_split::ter_t_grass );
        }
    }

    resolve_regional_terrain_and_furniture( dat );
    north_america::place_native_vegetation( dat );
    north_america::place_native_soil( dat );
}

void debug_palettes::debug_view_all_palettes()
{
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.title = _( "Viewing all palettes" );
    std::vector<palette_id> all_palettes = ccb::internal::mapgen_split::get_all_palette_ids();
    std::sort( all_palettes.begin(), all_palettes.end(), [](
    const palette_id & lhs, const palette_id & rhs ) {
        return localized_compare( lhs.str(), rhs.str() );
    } );
    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> palette_opts;
    palette_opts.reserve( all_palettes.size() );
    for( const palette_id &some_palette : all_palettes ) {
        palette_opts.push_back( {
            static_cast<int>( palette_opts.size() ), some_palette.str(), some_palette.str(), true, -1
        } );
    }
    const int index_num = ccb::legacy_frontends::menus::choose_gameplay_menu(
                              "mapgen::debug_view_all_palettes", cfg, palette_opts );
    if( index_num < 0 || static_cast<size_t>( index_num ) >= all_palettes.size() ) {
        return;
    }

    const mapgen_palette &actual_palette = mapgen_palette::get( all_palettes[index_num] );
    std::vector<map_key> symbols_list;
    for( const auto &placing : actual_palette.format_placings ) {
        symbols_list.push_back( placing.first );
    }

    std::sort( symbols_list.begin(), symbols_list.end(), [](
    const map_key & lhs, const map_key & rhs ) {
        return localized_compare( lhs.str, rhs.str );
    } );

    ccb::legacy_frontends::menus::gameplay_menu_config sym_cfg;
    sym_cfg.title = string_format( "Viewing palette '%s'  ",
                                   all_palettes[index_num].c_str() );
    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> sym_opts;
    sym_opts.reserve( symbols_list.size() );
    for( const map_key &something : symbols_list ) {
        ccb::legacy_frontends::menus::gameplay_menu_option opt;
        opt.retval = 0;
        opt.id = something.str;
        opt.label = something.str;
        opt.use_empty_input_event = true;
        sym_opts.push_back( std::move( opt ) );
    }

    ccb::legacy_frontends::menus::choose_gameplay_menu(
        "mapgen::debug_view_palette_symbols", sym_cfg, sym_opts );

    debug_palettes::debug_view_all_palettes();
}
