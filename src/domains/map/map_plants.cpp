#include "map_internal.h"
#include "domains/map/lightmap.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/submap.h"
#include "domains/worldgen/plant_climate.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"

#include <map>

static constexpr time_duration indoor_crop_light_interval = 10_minutes;
static const itype_id itype_maple_sap( "maple_sap" );
static const material_id material_mushroom( "mushroom" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );
static const ter_str_id ter_t_trunk( "t_trunk" );


void ccb::domains::maps::grow_terrain_plant( map &map_self,  const tripoint_bub_ms &p )
{
    const ter_t &terrain = map_self.ter( p ).obj();
    const terrain_growth_state *const state = ccb::domains::maps::get_terrain_growth( map_self,  p );
    if( !terrain.terrain_growth || state == nullptr ) {
        return;
    }

    const float crop_growth_speed = options_manager::get_option<float>( ( map_self.world() != nullptr ?
                                    map_self.world()->options() : nullptr ),
                                    "CROP_GROWTH_SPEED" );
    const time_duration elapsed = calendar::now( map_self.world() ) - state->fertilized_at;
    const time_duration effective_elapsed = elapsed * terrain.terrain_growth->growth_multiplier *
                                            crop_growth_speed;
    if( effective_elapsed >= terrain.terrain_growth->growth_time ) {
        map_self.ter_set( p, terrain.terrain_growth->transform );
    }
}


void ccb::domains::maps::grow_plant( map &map_self,  const tripoint_bub_ms &p )
{
    Character *const u = map_self.world() != nullptr ? map_self.world()->primary_avatar() : nullptr;
    ccb::domains::maps::grow_plant( map_self, p, u );
}


namespace
{

void handle_missing_plant_seed( map &map_self, const tripoint_bub_ms &p,
                                const furn_t &initial_furn, const map_stack &items )
{
    const tripoint_abs_ms ms_pos( map_self.get_abs( p ) );
    const tripoint_abs_sm sm_pos = project_to<coords::sm>( ms_pos );
    overmapbuffer *const omb = map_self.world() != nullptr ? map_self.world()->overmaps() : nullptr;
    const oter_id ot = omb != nullptr ? omb->ter( project_to<coords::omt>( ms_pos ) ) : oter_id();
    dbg( D_ERROR ) << "plant furniture has no seed item.  "
                   << "furniture: " << initial_furn.id.str()
                   << ", submap absolute: " << sm_pos
                   << ", map square absolute: " << ms_pos
                   << ", class map map square relative: " << p
                   << ", overmap terrain: " << ot.id().str()
                   << ", other items: " << enumerate_as_string( items, []( const item & it ) {
                       return it.display_name();
                   } );
    map_self.i_clear( p );
    if( initial_furn.plant ) {
        map_self.furn_set( p, initial_furn.plant->base );
    } else {
        map_self.furn_set( p, furn_str_id::NULL_ID() );
    }
}

time_duration estimate_initial_effective_growth(
    map &map_self, const tripoint_bub_ms &p, const item &seed, const furn_t &initial_furn,
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages,
    float crop_growth_speed )
{
    time_duration effective_growth_time =
        ccb::domains::items::age( seed,
                                  calendar::now( map_self.world() ) ) * initial_furn.plant->growth_multiplier * crop_growth_speed;
    const int current_stage_idx = iexamine::get_plant_current_stage_idx( map_self, p, growth_stages );
    const time_duration min_effective_for_stage =
        iexamine::get_plant_stage_threshold( *seed.type->seed, current_stage_idx );
    if( effective_growth_time < min_effective_for_stage ) {
        effective_growth_time = min_effective_for_stage;
    }
    return effective_growth_time;
}

time_duration simulate_irrigated_plant_growth(
    map &map_self, const tripoint_bub_ms &p, item &seed, const furn_t &initial_furn,
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages,
    float crop_growth_speed, float crop_water_consumption,
    std::optional<time_duration> light_exposure, bool sheltered )
{
    const time_point now = calendar::now( map_self.world() );
    const time_point last_check = iexamine::get_plant_last_water_check( seed );
    if( !seed.has_var( "seed_effective_growth_turns" ) ||
        ( !light_exposure && last_check == time_point::from_turn( 0 ) ) ) {
        const time_duration effective_growth_time = estimate_initial_effective_growth(
                    map_self, p, seed, initial_furn, growth_stages, crop_growth_speed );
        iexamine::set_plant_water( seed, 0 );
        iexamine::set_plant_last_water_check( seed, now );
        iexamine::set_plant_effective_growth_turns( seed, to_turns<int>( effective_growth_time ) );
        return effective_growth_time;
    }

    time_duration elapsed = now - last_check;
    if( light_exposure ) {
        // Legacy irrigation runs in whole simulated days, which can span several lit periods.
        elapsed += time_duration::from_turns( seed.get_var( "crop_pending_lit_turns", 0.0 ) );
        seed.set_var( "crop_pending_lit_turns", to_turns<int>( elapsed % 1_days ) );
        iexamine::set_plant_last_water_check( seed, now );
    }
    const int elapsed_days = to_days<int>( elapsed );
    time_duration effective_growth_time = time_duration::from_turns(
            iexamine::get_plant_effective_growth_turns( seed ) );
    if( elapsed_days <= 0 ) {
        return effective_growth_time;
    }

    const int base_daily_consumption = iexamine::get_seed_water_consumption( seed );
    int current_water = iexamine::get_plant_water( seed );
    int current_stage_idx = iexamine::get_plant_current_stage_idx( map_self, p, growth_stages );
    const std::vector<time_duration> &stage_thresholds =
        seed.type->seed->get_cumulative_stage_thresholds();
    furn_id current_furn_id = map_self.furn( p );

    for( int day = 0; day < elapsed_days; ++day ) {
        const furn_t &current_furn = current_furn_id.obj();
        const int max_water = iexamine::get_plant_max_water( current_furn );
        const float base_mult = current_furn.plant ? current_furn.plant->growth_multiplier : 1.0f;
        const float consumption_mult = iexamine::get_plant_water_consumption_multiplier( current_furn );
        const int daily_consumption = std::max( 1, static_cast<int>( base_daily_consumption *
            consumption_mult * crop_water_consumption ) );

        if( !sheltered &&
            map_self.world() != nullptr && map_self.world()->weather() != nullptr ) {
            const weather_type_id w = current_weather( *map_self.world()->weather(),
                map_self.get_abs( p ), last_check + day * 1_days );
            const int rain_water = iexamine::rain_water_for_weather( w );
            if( rain_water > 0 ) {
                current_water = std::min( max_water, current_water + rain_water );
            }
        }

        const float water_ratio = std::min( 1.0f, static_cast<float>( current_water ) / daily_consumption );
        const float water_bonus = 1.0f + irrigation::MAX_IRRIGATION_GROWTH_BONUS * water_ratio;
        const int consumed = std::min( current_water, daily_consumption );
        current_water -= consumed;
        effective_growth_time += 1_days * base_mult * crop_growth_speed * water_bonus;

        while( current_stage_idx + 1 < static_cast<int>( growth_stages.size() ) &&
               effective_growth_time >= stage_thresholds[current_stage_idx] ) {
            const furn_t &cf = current_furn_id.obj();
            current_stage_idx++;
            if( cf.plant && !cf.plant->transform.is_null() ) {
                current_furn_id = furn_id( cf.plant->transform );
            }
        }
    }

    iexamine::set_plant_water( seed, current_water );
    if( !light_exposure ) {
        iexamine::set_plant_last_water_check( seed, last_check + elapsed_days * 1_days );
    }
    iexamine::set_plant_effective_growth_turns( seed, to_turns<int>( effective_growth_time ) );
    return effective_growth_time;
}

time_duration compute_plant_effective_growth(
    map &map_self, const tripoint_bub_ms &p, item &seed, const furn_t &initial_furn,
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages,
    float crop_growth_speed, float crop_water_consumption,
    bool finish_crop_interval, std::optional<time_duration> light_exposure, bool sheltered )
{
    if( seed.type->seed->climate && seed.type->seed->get_harvest_stage_idx() > 0 ) {
        return update_crop_climate( map_self, p, seed, initial_furn, crop_growth_speed,
                                    crop_water_consumption, finish_crop_interval );
    }
    if( iexamine::get_plant_max_water( initial_furn ) > 0 ) {
        return simulate_irrigated_plant_growth( map_self, p, seed, initial_furn, growth_stages,
                                                crop_growth_speed, crop_water_consumption,
                                                light_exposure, sheltered );
    }
    const time_point now = calendar::now( map_self.world() );
    const time_point last_check = iexamine::get_plant_last_water_check( seed );
    const time_duration elapsed = light_exposure.value_or(
                                      last_check == time_point::from_turn( 0 )
                                      ? ccb::domains::items::age( seed, now ) : now - last_check );
    time_duration effective_growth_time = 0_seconds;
    if( seed.has_var( "seed_effective_growth_turns" ) ) {
        effective_growth_time = time_duration::from_turns(
                                    iexamine::get_plant_effective_growth_turns( seed ) );
        effective_growth_time += elapsed * initial_furn.plant->growth_multiplier * crop_growth_speed;
    } else {
        effective_growth_time = estimate_initial_effective_growth(
                                    map_self, p, seed, initial_furn, growth_stages, crop_growth_speed );
    }
    iexamine::set_plant_last_water_check( seed, now );
    iexamine::set_plant_effective_growth_turns( seed, to_turns<int>( effective_growth_time ) );
    return effective_growth_time;
}

std::optional<time_duration> evaluate_indoor_crop_light(
    map &map_self, const tripoint_bub_ms &p, item &seed, const islot_seed &seed_data,
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages,
    std::optional<bool> indoor_light, bool sheltered, bool &should_return )
{
    should_return = false;
    const itype *fruit = sheltered && !seed_data.fruit_id.is_null() ?
                         item::find_type( seed_data.fruit_id ) : nullptr;
    if( !sheltered || ( fruit && fruit->materials.count( material_mushroom ) > 0 ) ) {
        seed.erase_var( "crop_last_lit_turn" );
        return std::nullopt;
    }
    if( !seed.has_var( "seed_effective_growth_turns" ) ) {
        const int stage = iexamine::get_plant_current_stage_idx( map_self, p, growth_stages );
        const time_duration visible_growth = iexamine::get_plant_stage_threshold( seed_data, stage );
        iexamine::set_plant_effective_growth_turns( seed, to_turns<int>( visible_growth ) );
    }
    const time_point now_tp = calendar::now( map_self.world() );
    iexamine::set_plant_last_water_check( seed, now_tp );
    if( !indoor_light ) {
        should_return = true;
        return std::nullopt;
    }
    if( !*indoor_light ) {
        seed.erase_var( "crop_last_lit_turn" );
        should_return = true;
        return std::nullopt;
    }
    const int now = to_turn<int>( now_tp );
    const int last_lit_turn = static_cast<int>( seed.get_var( "crop_last_lit_turn", now ) );
    const time_point last_lit = time_point::from_turn( last_lit_turn );
    const time_duration elapsed = now_tp - last_lit;
    seed.set_var( "crop_last_lit_turn", now );
    // Only credit time between consecutive lit samples. Reloading a map or turning
    // the light on cannot make up for an interval with no confirmed light.
    if( elapsed <= 0_seconds || elapsed > indoor_crop_light_interval ) {
        should_return = true;
        return std::nullopt;
    }
    iexamine::set_plant_last_water_check( seed, last_lit );
    return elapsed;
}

void scan_submap_sheltered_crops( const map &map_self, const submap &sm,
                                  const tripoint_rel_sm &sm_grid,
                                  const map_simulation_regions *regions,
                                  std::vector<tripoint_bub_ms> &out )
{
    const tripoint_bub_ms base( sm_grid.x() * SEEX, sm_grid.y() * SEEY, sm_grid.z() );
    if( regions != nullptr && !regions->owns( map_self, project_to<coords::sm>( map_self.get_abs( base ) ) ) ) {
        return;
    }
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            const point_sm_ms local( x, y );
            if( !sm.get_furn( local )->has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                continue;
            }
            const tripoint_bub_ms p( base.x() + x, base.y() + y, base.z() );
            if( ccb::domains::maps::crop_is_sheltered( map_self, p ) ) {
                out.push_back( p );
            }
        }
    }
}

void advance_plant_growth_stages(
    map &map_self, const tripoint_bub_ms &p, Character *grower, const item &seed,
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages,
    int start_stage_idx, int stages_to_advance, int max_allowed_stage_idx,
    int mature_stage_idx, int overgrown_stage_idx )
{
    std::optional<character_action_guard> lifetime;
    if( grower ) {
        lifetime.emplace( *grower );
    }
    const auto context = map_self.get_context_reference();
    const int64_t original_seed = seed.uid().get_value();
    const itype_id original_type = seed.typeId();
    const auto current_original_seed = [&]() -> item * {
        if( ( lifetime && !*lifetime ) || !context )
        {
            return nullptr;
        }
        item *current = iexamine::get_seed_at( map_self, p );
        return current && current->uid().get_value() == original_seed &&
               current->typeId() == original_type ? current : nullptr;
    };

    for( int i = 0; i < stages_to_advance; i++ ) {
        const int old_stage_idx = start_stage_idx + i;
        const int new_stage_idx = start_stage_idx + i + 1;
        if( new_stage_idx > max_allowed_stage_idx ) {
            break;
        }
        item *current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }
        map_stack items = map_self.i_at( p );
        map_stack::iterator fertilizer = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.has_flag( flag_FERTILIZER );
        } );
        if( fertilizer != items.end() ) {
            items.erase( fertilizer );
        }
        ccb::domains::maps::rotten_item_spawn( map_self, *current_seed, tripoint_bub_ms( p ) );
        current_seed = current_original_seed();
        if( !current_seed || !map_self.furn( p )->plant ) {
            break;
        }
        const furn_t &current_furn = map_self.furn( p ).obj();
        map_self.furn_set( p, furn_str_id( current_furn.plant->transform ) );

        current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }
        const std::string old_stage = growth_stages[old_stage_idx].first.str();
        const std::string new_stage = growth_stages[new_stage_idx].first.str();

        const furn_id advanced_furniture = map_self.furn( p );
        if( grower ) {
            iexamine::run_plant_lifecycle_event(
                "grow", *grower, map_self, p, *current_seed, old_stage, new_stage );
        }
        current_seed = current_original_seed();
        if( !current_seed || map_self.furn( p ) != advanced_furniture ) {
            break;
        }
        if( grower && mature_stage_idx >= 0 && old_stage_idx < mature_stage_idx &&
            new_stage_idx >= mature_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "mature", *grower, map_self, p, *current_seed, old_stage, new_stage );
            current_seed = current_original_seed();
            if( !current_seed || map_self.furn( p ) != advanced_furniture ) {
                break;
            }
        }
        if( grower && overgrown_stage_idx >= 0 && old_stage_idx < overgrown_stage_idx &&
            new_stage_idx >= overgrown_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "overgrow", *grower, map_self, p, *current_seed, old_stage, new_stage );
        }
    }
}

} // namespace

bool ccb::domains::maps::crop_is_sheltered( const map &map_self, const tripoint_bub_ms &p )
{
    return p.z() < 0 || ccb::domains::maps::is_roofed( map_self, p );
}

void ccb::domains::maps::process_indoor_crops( map &map_self,
        const map_simulation_regions *regions )
{
    if( !calendar::once_every( map_self.world(), indoor_crop_light_interval ) ) {
        return;
    }
    std::map<int, std::vector<tripoint_bub_ms>> crops_by_level;
    const auto &crop_locs = map_self.indices().crop_locs;
    if( !crop_locs.empty() ) {
        for( const tripoint_bub_ms &p : crop_locs ) {
            if( ( !regions || regions->owns( map_self, project_to<coords::sm>( map_self.get_abs( p ) ) ) ) &&
                ccb::domains::maps::crop_is_sheltered( map_self, p ) ) {
                crops_by_level[p.z()].push_back( p );
            }
        }
    } else {
        const int zmin = map_self.supports_zlevels() ? map_self.min_z() : map_self.get_abs_sub().z();
        const int zmax = map_self.supports_zlevels() ? map_self.max_z() : map_self.get_abs_sub().z();
        const int sm_size = map_self.getmapsize();
        for( int z = zmin; z <= zmax; ++z ) {
            for( int sx = 0; sx < sm_size; ++sx ) {
                for( int sy = 0; sy < sm_size; ++sy ) {
                    const tripoint_rel_sm grid( sx, sy, z );
                    const submap *const sm = map_self.get_submap_at_grid( grid );
                    if( sm != nullptr && !sm->is_uniform() ) {
                        scan_submap_sheltered_crops( map_self, *sm, grid, regions, crops_by_level[z] );
                    }
                }
            }
        }
    }
    const auto context = map_self.get_context_reference();
    for( const auto &[z, crops] : crops_by_level ) {
        // Each level needs its complete lightmap, including powered lamps and window light.
        ccb::domains::maps::set_lightmap_cache_dirty( map_self, z );
        ccb::domains::maps::build_map_cache( map_self, z );
        for( const tripoint_bub_ms &p : crops ) {
            ccb::domains::maps::grow_plant( map_self, p, nullptr, true,
                                            map_self.ambient_light_at( p ) >= LIGHT_AMBIENT_DIM );
            if( !context ) {
                return;
            }
        }
    }
}

void map::process_indoor_crops( const map_simulation_regions *regions )
{
    ccb::domains::maps::process_indoor_crops( *this, regions );
}

void ccb::domains::maps::grow_plant( map &map_self, const tripoint_bub_ms &p, Character *grower )
{
    ccb::domains::maps::grow_plant( map_self, p, grower, false, std::nullopt );
}

void ccb::domains::maps::grow_plant( map &map_self, const tripoint_bub_ms &p, Character *grower,
                                     bool finish_crop_interval, std::optional<bool> indoor_light )
{
    const furn_t &original_furn = map_self.furn( p ).obj();
    if( !original_furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        return;
    }
    map_stack items = map_self.i_at( p );
    map_stack::iterator seed = std::find_if( items.begin(), items.end(), is_primary_crop_seed );

    if( seed == items.end() ) {
        handle_missing_plant_seed( map_self, p, original_furn, items );
        return;
    }

    repair_regional_field_crop( map_self, p, *seed );
    const furn_t &initial_furn = map_self.furn( p ).obj();
    const islot_seed &seed_data = *seed->type->seed;
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages =
        seed_data.get_growth_stages();
    const bool sheltered = indoor_light.has_value() ||
                           ccb::domains::maps::crop_is_sheltered( map_self, p );
    bool should_return = false;
    const std::optional<time_duration> light_exposure = evaluate_indoor_crop_light(
                map_self, p, *seed, seed_data, growth_stages, indoor_light, sheltered, should_return );
    if( should_return ) {
        return;
    }
    const options_manager *const opts = map_self.world() != nullptr ? map_self.world()->options() : nullptr;
    const float crop_growth_speed = options_manager::get_option<float>( opts, "CROP_GROWTH_SPEED" );
    const float crop_water_consumption = options_manager::get_option<float>( opts,
        "CROP_WATER_CONSUMPTION" );
    const bool crop_overgrown_enabled = options_manager::get_option<bool>( opts, "CROP_OVERGROWN_ENABLED" );

    const time_duration effective_growth_time = compute_plant_effective_growth(
            map_self, p, *seed, initial_furn, growth_stages,
            crop_growth_speed, crop_water_consumption,
            finish_crop_interval, light_exposure, sheltered );

    flag_id current_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                     ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    flag_id target_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                    ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    time_duration time_to_grow_to_this_stage = 0_seconds;
    for( const auto &pair : growth_stages ) {
        if( map_self.has_flag_furn( pair.first.str(), p ) ) {
            current_stage = pair.first;
        }
        if( effective_growth_time >= time_to_grow_to_this_stage ) {
            target_stage = pair.first;
        }
        time_to_grow_to_this_stage += pair.second;
    }

    const auto check_flag = []( const std::string & to_check ) {
        return [&to_check]( const auto & pair_flag_and_dur ) {
            return pair_flag_and_dur.first.str() == to_check;
        };
    };
    const int start_stage_idx = static_cast<int>( std::distance(
                                    growth_stages.begin(),
                                    std::find_if( growth_stages.begin(), growth_stages.end(),
                                            check_flag( current_stage.str() ) ) ) );
    const int target_stage_idx = static_cast<int>( std::distance(
                                     growth_stages.begin(),
                                     std::find_if( growth_stages.begin(), growth_stages.end(),
                                             check_flag( target_stage.str() ) ) ) );

    const int mature_stage_idx = iexamine::get_plant_mature_stage_idx( *seed->type->seed );
    const int overgrown_stage_idx = iexamine::get_plant_overgrown_stage_idx( *seed->type->seed );
    const bool overgrown_enabled = crop_overgrown_enabled &&
                                   !initial_furn.has_flag( "NO_CROP_OVERGROWTH" );
    const int max_allowed_stage_idx = overgrown_enabled || overgrown_stage_idx < 0
                                      ? static_cast<int>( growth_stages.size() ) - 1
                                      : overgrown_stage_idx - 1;
    const int clamped_target_stage_idx = std::min( target_stage_idx, max_allowed_stage_idx );
    const int stages_to_advance = clamped_target_stage_idx - start_stage_idx;

    add_msg_debug( debugmode::DF_MAP,
                   "Checking growth on a %s, aged %s. Current stage: %s. Target stage: %s. Advancing %d stages.",
                   // Human readable time please. '7863287 s' from to_string_writable() is not a reasonable output.
                   //NOLINTNEXTLINE(cata-translations-in-debug-messages)
                   seed->tname(), to_string( map_self.world(), ccb::domains::items::age( *( seed ),
                           calendar::now( map_self.world() ) ) ), current_stage.c_str(), target_stage.c_str(),
                   stages_to_advance );

    if( stages_to_advance <= 0 ) {
        return;
    }
    advance_plant_growth_stages( map_self, p, grower, *seed, growth_stages, start_stage_idx,
                                 stages_to_advance, max_allowed_stage_idx,
                                 mature_stage_idx, overgrown_stage_idx );
}


void ccb::domains::maps::restock_fruits( map &map_self,  const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    const ter_t &ter = map_self.ter( p ).obj();
    if( !ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
        return; // Already harvestable. Do nothing.
    }
    if( ter.fruit_climate && has_local_fruit_climate( map_self.world(), map_self.get_abs( p ) ) ) {
        const auto ripe = local_fruit_ripe_day( map_self.world(), *ter.fruit_climate,
                                                map_self.get_abs( p ) );
        if( ripe &&
            local_fruit_is_ripe( map_self.world(), *ter.fruit_climate, map_self.get_abs( p ),
                                 calendar::now( map_self.world() ) ) ) {
            const time_duration year = calendar::year_length( map_self.world() );
            const double days = regional_climate::model_year_days;
            const time_duration opening = year * ( *ripe / days );
            const time_duration since_opening = ( time_past_new_year( map_self.world(), calendar::now(
                    map_self.world() ) ) - opening +
                                                  2 * year ) % year;
            if( time_since_last_actualize > since_opening ) {
                map_self.ter_set( p, ter.transforms_into );
            }
        }
        return;
    }
    // Make it harvestable again if the last actualization was during a different season or year.
    const time_point last_touched = calendar::now( map_self.world() ) - time_since_last_actualize;
    if( season_of_year( map_self.world(), calendar::now( map_self.world() ) ) !=
        season_of_year( map_self.world(), last_touched ) ||
        time_since_last_actualize >= calendar::season_length( map_self.world() ) ) {
        map_self.ter_set( p, ter.transforms_into );
    }
}


void ccb::domains::maps::produce_sap( map &map_self,  const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    if( time_since_last_actualize <= 0_turns ) {
        return;
    }

    if( !( map_self.ter( p ) == ter_t_tree_maple_tapped ) ) {
        return;
    }

    // Amount of maple sap liters produced per season per tap
    static const int maple_sap_per_season = 56;

    // How many turns to produce 1 charge (250 ml) of sap?
    const time_duration producing_length = 0.75 * calendar::season_length( map_self.world() );

    const time_duration turns_to_produce = producing_length / ( maple_sap_per_season * 4 );

    // How long of this time_since_last_actualize have we been in the producing period (late winter, early spring)?
    time_duration time_producing = 0_turns;

    if( time_since_last_actualize >= calendar::year_length( map_self.world() ) ) {
        time_producing = producing_length;
    } else {
        // We are only producing sap on the intersection with the sap producing season.
        const time_duration early_spring_end = 0.5f * calendar::season_length( map_self.world() );
        const time_duration late_winter_start = 3.75f * calendar::season_length( map_self.world() );

        const time_point last_actualize = calendar::now( map_self.world() ) - time_since_last_actualize;
        const time_duration last_actualize_tof = time_past_new_year( map_self.world(), last_actualize );
        bool last_producing = last_actualize_tof >= late_winter_start ||
                              last_actualize_tof < early_spring_end;
        const time_duration current_tof = time_past_new_year( map_self.world(),
                                          calendar::now( map_self.world() ) );
        bool current_producing = current_tof >= late_winter_start ||
                                 current_tof < early_spring_end;

        const time_duration non_producing_length = 3.25 * calendar::season_length( map_self.world() );

        if( last_producing && current_producing ) {
            if( time_since_last_actualize < non_producing_length ) {
                time_producing = time_since_last_actualize;
            } else {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( !last_producing && !current_producing ) {
            if( time_since_last_actualize > non_producing_length ) {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( last_producing && !current_producing ) {
            // We hit the end of early spring
            if( last_actualize_tof < early_spring_end ) {
                time_producing = early_spring_end - last_actualize_tof;
            } else {
                time_producing = calendar::year_length( map_self.world() ) - last_actualize_tof + early_spring_end;
            }
        } else if( !last_producing && current_producing ) {
            // We hit the start of late winter
            if( current_tof >= late_winter_start ) {
                time_producing = current_tof - late_winter_start;
            } else {
                time_producing = 0.25f * calendar::season_length( map_self.world() ) + current_tof;
            }
        }
    }

    int new_charges = roll_remainder( map_self.world(),  time_producing / turns_to_produce );
    // Not enough time to produce 1 charge of sap
    if( new_charges <= 0 ) {
        return;
    }

    item sap( itype_maple_sap, calendar::now( map_self.world() ) );

    if( map_self.world() != nullptr && map_self.world()->weather() != nullptr ) {
        ccb::domains::items::set_item_temperature( sap,
                map_self.world()->weather()->get_temperature( p ) );
    }
    sap.charges = new_charges;

    // Is there a proper container?
    map_stack items = map_self.i_at( p );
    for( item &it : items ) {
        if( ccb::domains::items::will_spill( it ) || ccb::domains::items::is_watertight_container( it ) ) {
            const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( it,  sap, true );
            if( capacity > 0 ) {
                sap.charges = std::min( sap.charges, capacity );

                // The environment might have poisoned the sap with animals passing by, insects, leaves or contaminants in the ground
                sap.poison = ccb::sim::random::chance( map_self.world(),  10 ) ? 1 : 0;

                it.put_in( sap, pocket_type::CONTAINER );
            }
            // Only fill up the first container.
            break;
        }
    }
}


void ccb::domains::maps::cut_down_tree( map &map_self,  tripoint_bub_ms p, point_rel_ms dir )
{
    if( !map_self.supports_zlevels() ) {
        debugmsg( "Call to cut_down_tree from a map that doesn't support zlevels." );
        return;
    }

    if( !map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        debugmsg( "Call to cut_down_tree on a tile that doesn't contain a tree." );
        return;
    }

    if( map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_STUMP ) ) {
        ccb::domains::maps::bash( map_self,  p, 999, false, false, true );
        // Bashable fields are handled before terrain and prevent the terrain
        // from being bashed.  Retry if the tree survived the first bash.
        if( map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
            ccb::domains::maps::bash( map_self,  p, 999, false, false, true );
        }
        return;
    }

    tripoint_bub_ms to = p + 3 * dir + point( ccb::sim::random::range( map_self.world(),  -1, 1 ),
                         ccb::sim::random::range( map_self.world(),  -1, 1 ) );

    // TODO: make line_to type aware.
    std::vector<tripoint_bub_ms> tree = line_to( p, to, ccb::sim::random::range( map_self.world(),  1,
                                        8 ) );
    bool shattered_tree = false;
    const int bash_strength = 79; // arbitrary bash strength, not enough to ever destroy concrete wall
    const int bash_attempts = 1;
    for( tripoint_bub_ms &elem : tree ) {
        const ter_id original_terrain_at = map_self.ter( elem.xy() );
        bool did_bash_this_loop = false;
        if( !shattered_tree ) {
            // if this terrain is open, it's fine if we don't bash it.
            const bool open_ground = map_self.has_flag( ter_furn_flag::TFLAG_FLAT, elem );
            did_bash_this_loop = true;
            ccb::domains::maps::batter( map_self,  elem, bash_strength, bash_attempts );
            const bool smashed_thru = map_self.ter( elem.xy() ) != original_terrain_at;
            if( ( open_ground || smashed_thru ) && map_self.passable( elem.xy() ) ) {
                map_self.ter_set( elem, ter_t_trunk ); // effectively continues, no further execution this loop.
                continue;                     // but just to be sure :)
            } else {
                shattered_tree = true;
            }
        }
        // completely new if block, instead of if-else. In case we set shattered_tree in this same pass through the for-loop.
        if( shattered_tree ) {
            // Then we do some shuffling to "simulate" the trunk being destroyed.
            // We bash the terrain normally once, and we pretend the trunk itself was bashed by spawning its bash results.
            // But we never set the trunk terrain, because a lower part of the trunk was destroyed.
            if( !did_bash_this_loop ) {
                ccb::domains::maps::batter( map_self,  elem, bash_strength, bash_attempts );
            }
            // safety: trunk might not have bash data! It does right now, but maybe we remove that in the future(??)
            if( ter_t_trunk->bash ) {
                map_self.spawn_items( elem, item_group::items_from( ter_t_trunk->bash->drop_group,
                                      calendar::now( map_self.world() ) ) );
            }
        }
    }
    map_self.ter_set( p, ter_t_stump );
}
