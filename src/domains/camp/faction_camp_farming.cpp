#include "domains/camp/camp_internal.h"
#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include <cmath>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "domains/npc/faction.h"
#include "domains/map/map_pathfinding_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map.h"
#include "domains/map/tinymap.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npctalk.h"
#include "domains/items/item_crafting_ops.h"

static const furn_str_id furn_f_plant_seed( "f_plant_seed" );
static const itype_id itype_fungal_seeds( "fungal_seeds" );
static const itype_id itype_marloss_seed( "marloss_seed" );
static const skill_id skill_survival( "survival" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );

using namespace ccb::internal::camp_split;

namespace
{

bool farm_valid_seed( const item &itm )
{
    return itm.is_seed() && itm.typeId() != itype_marloss_seed && itm.typeId() != itype_fungal_seeds;
}

bool init_farm_json_map(
    std::unique_ptr<small_fake_map> &farm_json,
    const tripoint_abs_omt &omt_tgt,
    const point_rel_omt &dir,
    const expansion_data &exp_data,
    ccb::sim::WorldRuntime *const world )
{
    farm_json = std::make_unique<small_fake_map>();
    if( world != nullptr ) {
        farm_json->bind_world( world );
    }
    mapgendata dat( omt_tgt, *farm_json->cast_to_map(), 0,
                    calendar::now( farm_json->cast_to_map()->world() ), nullptr );
    std::string omt_id = dat.terrain_type()->get_mapgen_id();
    if( !run_mapgen_func( omt_id, dat ) ) {
        debugmsg( "Failed to run mapgen for farm map" );
        return false;
    }
    // Add mapgen from expansion upgrades to fake_map
    for( auto const &provide : exp_data.provides ) {
        if( !recipe_id( provide.first ).is_valid() ) {
            continue;
        }
        const recipe &making = *recipe_id( provide.first );
        const update_mapgen_id update_id = making.get_blueprint();
        if( !has_update_mapgen_for( update_id ) ) {
            continue;
        }
        bool mirror_horizontal;
        bool mirror_vertical;
        int rotation;
        if( !extract_and_check_orientation_flags( making.ident(),
                dir,
                mirror_horizontal,
                mirror_vertical,
                rotation,
                "%s failed to apply orientation flags to the %s upgrade",
                "farm_action" ) ) {
            continue;
        }
        farm_json->rotate( 4 - rotation );
        farm_json->mirror( mirror_horizontal, mirror_vertical );
        const ret_val<void> has_vehicle_collision = run_mapgen_update_func( update_id, dat, false );
        if( !has_vehicle_collision.success() ) {
            debugmsg( "farm_action failed to apply the %1$s map update to %2$s, collision with %3$s vehicle/appliance.",
                      provide.first, omt_id, has_vehicle_collision.str() );
        }
        farm_json->rotate( rotation );
        farm_json->mirror( mirror_horizontal, mirror_vertical );
    }
    return true;
}

void farm_plant_plot(
    const tripoint_omt_ms &pos, smallmap &farm_map, const npc_ptr &comp,
    std::vector<item *> &seed_inv, bool &done_planting )
{
    if( seed_inv.empty() ) {
        done_planting = true;
        return;
    }
    item *tmp_seed = seed_inv.back();
    seed_inv.pop_back();
    std::list<item> used_seed;
    used_seed.push_back( *tmp_seed );
    if( tmp_seed->count_by_charges() ) {
        tmp_seed->charges -= 1;
        if( tmp_seed->charges > 0 ) {
            seed_inv.push_back( tmp_seed );
        }
    }
    ccb::domains::items::set_age( used_seed.front(), 0_turns, calendar::now( comp->world() ) );
    farm_map.add_item_or_charges( pos, used_seed.front() );
    farm_map.set( pos, north_america::planted_soil( farm_map.ter( pos ) ), furn_f_plant_seed );
    if( !tmp_seed->count_by_charges() ) {
        comp->companion_mission_inv.remove_item( tmp_seed );
    }
}

void farm_harvest_plot(
    const tripoint_omt_ms &pos, smallmap &farm_map, const npc_ptr &comp,
    map &here, Character &player_character, size_t &plots_cnt,
    std::set<std::string> &plant_names )
{
    farm_map.grow_plant( pos );
    map *farm_map_ptr = farm_map.cast_to_map();
    if( !iexamine::is_plant_harvestable( *farm_map_ptr,
                                         ccb::domains::maps::get_bub( *farm_map_ptr, farm_map.get_abs( pos ) ) ) ) {
        return;
    }
    // Can't use item_stack::only_item() since there might be fertilizer
    map_stack items = farm_map.i_at( pos );
    const map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
        return it.is_seed();
    } );
    if( seed == items.end() || !farm_valid_seed( *seed ) ) {
        return;
    }
    plots_cnt += 1;
    if( !comp ) {
        plant_names.insert( item::nname( itype_id( seed->type->seed->fruit_id ) ) );
        return;
    }
    int skillLevel = round( comp->get_skill_level( skill_survival ) );
    ///\EFFECT_SURVIVAL increases number of plants harvested from a seed
    int plant_count = ccb::sim::random::range( player_character.world(),  skillLevel / 2, skillLevel );
    plant_count *= farm_map.furn( pos )->plant->harvest_multiplier *
                   options_manager::get_option<float>(
                       player_character.world() != nullptr ? player_character.world()->options() : nullptr,
                       "CROP_HARVEST_MULTIPLIER" );
    plant_count = std::max( plant_count, 1 );
    int seed_cnt = std::max( 1, ccb::sim::random::range( player_character.world(),  plant_count / 4,
                             plant_count / 2 ) );

    // Secure the seed type before EOCs or i_clear destroy the item.
    const itype &seed_type = *seed->type;
    const tripoint_bub_ms bub_pos = ccb::domains::maps::get_bub( *farm_map_ptr, farm_map.get_abs( pos ) );

    // Send global event before per-seed/per-furniture hooks.
    const furn_str_id furn_id = farm_map.furn( pos ).id();
    ccb::sim::WorldRuntime *const rt =
        farm_map.world() != nullptr ? farm_map.world() : player_character.world();
    if( rt != nullptr && rt->events() != nullptr ) {
        rt->events()->send<event_type::character_harvests_plant>(
            comp->getID(), farm_map.get_abs( pos ).raw(), seed_type.get_id(), furn_id,
            plant_count, seed_cnt );
    }

    const int stage_idx = iexamine::get_plant_current_stage_idx_from_effective(
                              *farm_map_ptr, bub_pos );
    const std::string stage = stage_idx >= 0 ?
                              seed_type.seed->get_growth_stages()[stage_idx].first.str() : "";
    const std::map<std::string, double> num_ctx = {
        { "plant_count", static_cast<double>( plant_count ) },
        { "seed_count", static_cast<double>( seed_cnt ) },
        { "actor_is_npc", 1.0 }
    };
    Character &actor = *comp;
    iexamine::run_plant_lifecycle_event(
        "harvest", actor, *farm_map_ptr, bub_pos, *seed,
        stage, stage, {}, num_ctx );

    for( item &i : iexamine::get_harvest_items( seed_type, plant_count, seed_cnt, true,
            calendar::now( actor.world() != nullptr ? actor.world() : farm_map.world() ) ) ) {
        ccb::domains::maps::add_item_or_charges( here, player_character.pos_bub(), i );
    }
    farm_map.i_clear( pos );
    farm_map.furn_set( pos, furn_str_id::NULL_ID() );
    farm_map.ter_set( pos, north_america::planted_soil( farm_map.ter( pos ) ) );
}

} // namespace

std::pair<size_t, std::string> basecamp::farm_action( const point_rel_omt &dir, farm_ops op,
        const npc_ptr &comp )
{
    size_t plots_cnt = 0;
    std::string crops;

    const auto e_data = expansions.find( dir );
    const tripoint_abs_omt omt_tgt = e_data->second.pos;

    const auto is_dirtmound = []( const tripoint_omt_ms & pos, tinymap & bay1, tinymap & bay2 ) {
        return north_america::canonical_soil( bay1.ter( pos ) ) == ter_t_dirtmound &&
               !bay2.has_furn( pos );
    };
    const auto is_unplowed = []( const tripoint_omt_ms & pos, tinymap & farm_map ) {
        const ter_id &farm_ter = farm_map.ter( pos );
        return farm_ter->has_flag( ter_furn_flag::TFLAG_PLOWABLE );
    };

    std::set<std::string> plant_names;
    std::vector<item *> seed_inv;
    if( comp ) {
        seed_inv = comp->companion_mission_inv.items_with( farm_valid_seed );
    }

    // farm_map is what the area actually looks like
    cata_assert( world() != nullptr );
    smallmap farm_map( world() );
    farm_map.load( omt_tgt, false );
    // farm_json is what the area should look like according to jsons (loaded on demand)
    std::unique_ptr<small_fake_map> farm_json;
    tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() };
    bool done_planting = false;
    Character &player_character = world()->player();
    map &here = world()->current_map();
    for( const tripoint_omt_ms &pos : farm_map.points_in_rectangle( mapmin, mapmax ) ) {
        if( done_planting ) {
            break;
        }
        switch( op ) {
            case farm_ops::plow:
                if( !farm_json && !init_farm_json_map( farm_json, omt_tgt, dir, e_data->second, world() ) ) {
                    break;
                }
                // Needs to be plowed to match json
                if( is_dirtmound( pos, *farm_json, farm_map ) && is_unplowed( pos, farm_map ) ) {
                    plots_cnt += 1;
                    if( comp ) {
                        farm_map.ter_set( pos, north_america::tilled_soil( farm_map.ter( pos ) ) );
                    }
                }
                break;
            case farm_ops::plant:
                if( is_dirtmound( pos, farm_map, farm_map ) ) {
                    plots_cnt += 1;
                    if( comp ) {
                        farm_plant_plot( pos, farm_map, comp, seed_inv, done_planting );
                    }
                }
                break;
            case farm_ops::harvest:
                farm_harvest_plot( pos, farm_map, comp, here, player_character, plots_cnt, plant_names );
                break;
            default:
                // let the callers handle no op argument
                break;
        }
    }
    if( comp ) {
        farm_map.save();
    }

    int total_c = 0;
    for( const std::string &i : plant_names ) {
        if( total_c < 5 ) {
            crops += "    " + i + "\n";
            total_c++;
        } else if( total_c == 5 ) {
            crops += _( "+ more\n" );
            break;
        }
    }

    return std::make_pair( plots_cnt, crops );
}

void basecamp::start_farm_op( const point_rel_omt &dir, const mission_id &miss_id,
                              float exertion_level )
{
    cata_assert( world() != nullptr );
    map &here = world()->current_map();

    farm_ops op = farm_ops::plow;
    if( miss_id.id == Camp_Plow ) {
        op = farm_ops::plow;
    } else if( miss_id.id == Camp_Plant ) {
        op = farm_ops::plant;
    } else if( miss_id.id == Camp_Harvest ) {
        op = farm_ops::harvest;
    } else {
        debugmsg( "Farm operations called with no matching operation" );
        return;
    }

    std::pair<size_t, std::string> farm_data = farm_action( dir, op );
    size_t plots_cnt = farm_data.first;
    if( !plots_cnt ) {
        return;
    }

    time_duration work = 0_minutes;
    switch( op ) {
        case farm_ops::harvest:
            work += 3_minutes * plots_cnt;
            start_mission( miss_id, work, true,
                           _( "begins to harvest the field…" ), false, {}, skill_survival, 1, exertion_level );
            break;
        case farm_ops::plant: {
            std::vector<item_location> candidates;
            std::unordered_set<const item *> seen;
            const auto seed_filter = []( const item_location & loc ) {
                return loc->is_seed() && loc->typeId() != itype_marloss_seed &&
                       loc->typeId() != itype_fungal_seeds;
            };
            for( const tripoint_abs_ms &tile : get_storage_tiles() ) {
                const tripoint_bub_ms pos = here.get_bub( tile );
                if( here.inbounds( pos ) && ccb::domains::maps::accessible_items( here, pos ) ) {
                    for( item &it : here.i_at( pos ) ) {
                        collect_item_tree_choice( item_location( map_cursor( here, pos ), &it ),
                                                  seed_filter, seen, candidates );
                    }
                }
            }
            if( candidates.empty() ) {
                ccb::sim::messages::push(
                    world(), m_info, "%s",
                    _( "You have no additional seeds to give your companions…" ) );
                return;
            }
            std::vector<ccb::protocol::ChoiceOption> seed_opts;
            seed_opts.reserve( candidates.size() );
            for( size_t idx = 0; idx < candidates.size(); ++idx ) {
                seed_opts.push_back( { std::to_string( idx ), candidates[idx]->tname(), true } );
            }
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        world(),
                        ccb::protocol::ChoiceSpec::select_many(
                            "basecamp::start_farm_op::seeds",
                            _( "Which seeds do you wish to have planted?" ),
                            std::move( seed_opts ) ) );
            if( ans == nullptr || ans->cancelled ) {
                return;
            }
            std::vector<bool> picked( candidates.size(), false );
            drop_locations seed_selection;
            for( const int idx : ans->selected_indices ) {
                if( idx >= 0 && static_cast<size_t>( idx ) < candidates.size() &&
                    !picked[static_cast<size_t>( idx )] ) {
                    picked[static_cast<size_t>( idx )] = true;
                    const item_location &loc = candidates[static_cast<size_t>( idx )];
                    seed_selection.emplace_back( loc, loc->count() );
                }
            }
            if( seed_selection.empty() ) {
                return;
            }
            size_t seed_cnt = 0;
            for( const std::pair<item_location, int> &seeds : seed_selection ) {
                seed_cnt += seeds.second;
            }
            if( !seed_cnt ) {
                return;
            }
            work += 1_minutes * seed_cnt;
            if( fac()->food_supply().kcal() < time_to_food( work, exertion_level ) ) {
                ccb::sim::messages::push(
                    world(), m_info, "%s",
                    _( "You don't have enough food stored to feed your companion." ) );
                return;
            }
            const npc_ptr comp = ccb::internal::mission_split::companion_choose_choice(
                                     world(), { { skill_survival, 1 } }, false );
            if( comp == nullptr ) {
                return;
            }
            std::vector<item *> to_plant;
            for( std::pair<item_location, int> &seeds : seed_selection ) {
                size_t num_seeds = seeds.second;
                item_location seed = seeds.first;
                seed.overflow( here );
                if( seed->count_by_charges() ) {
                    seed->charges = num_seeds;
                }
                to_plant.push_back( &*seed );
            }
            start_mission( miss_id, work, true,
                           _( "begins planting the field…" ), false, to_plant,
                           { { skill_survival, 1 } }, exertion_level, 0_hours, comp );
            break;
        }
        case farm_ops::plow:
            work += 5_minutes * plots_cnt;
            start_mission( miss_id, work, true, _( "begins plowing the field…" ), false, {}, {},
                           exertion_level );
            break;
        default:
            debugmsg( "Farm operations called with no operation" );
    }
}
// camp faction companion mission recovery functions

bool basecamp::farm_return( const mission_id &miss_id, const point_rel_omt &dir )
{
    farm_ops op;
    if( miss_id.id == Camp_Plow ) {
        op = farm_ops::plow;
    } else if( miss_id.id == Camp_Plant ) {
        op = farm_ops::plant;
    } else if( miss_id.id == Camp_Harvest ) {
        op = farm_ops::harvest;
    } else {
        debugmsg( "Farm operations called with no matching operation" );
        return false;
    }

    const std::string msg = _( "returns from working your fields…" );
    npc_ptr comp = ccb::internal::mission_split::companion_choose_return(
        world(), omt_pos, base_camps::id, miss_id,
        calendar::before_time_starts );
    if( comp == nullptr ) {
        return false;
    }

    farm_action( dir, op, comp );

    cata_assert( world() != nullptr );
    Character &player_character = world()->player();
    //Give any seeds the NPC didn't use back to you.
    for( size_t i = 0; i < comp->companion_mission_inv.size(); i++ ) {
        for( const item &it : comp->companion_mission_inv.const_stack( i ) ) {
            if( it.charges > 0 ) {
                player_character.i_add( it );
            }
        }
    }
    finish_return( *comp, true, msg, skill_survival.str(), 2 );
    return true;
}


std::vector<std::string> basecamp::farm_description( const point_rel_omt &dir, size_t &plots_count,
        farm_ops operation )
{
    std::pair<size_t, std::string> farm_data = farm_action( dir, operation );
    plots_count = farm_data.first;
    switch( operation ) {
        case farm_ops::harvest:
            return { _( "Harvestable: " ) + std::to_string( plots_count ), farm_data.second };
        case farm_ops::plant:
            return { _( "Ready for Planting: " ) + std::to_string( plots_count ) };
        case farm_ops::plow:
            return { _( "Needs Plowing: " ) + std::to_string( plots_count ) };
        default:
            debugmsg( "Farm operations called with no operation" );
            return {};
    }
}

// food supply
