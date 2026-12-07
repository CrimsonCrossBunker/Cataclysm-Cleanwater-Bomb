#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <cstddef>
#include <list>
#include <map>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map.h"
#include "domains/map/tinymap.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const furn_str_id furn_f_plant_seed( "f_plant_seed" );

static const itype_id itype_FMCNote( "FMCNote" );
static const itype_id itype_fungal_seeds( "fungal_seeds" );
static const itype_id itype_marloss_seed( "marloss_seed" );

static const ter_str_id ter_t_dirtmound( "t_dirtmound" );

static const trait_id trait_NPC_CONSTRUCTION_LEV_2( "NPC_CONSTRUCTION_LEV_2" );

static const std::string var_PURCHASED_FIELD_1_FENCE =
    "dialogue_tacoma_ranch_purchased_field_1_fence";

void talk_function::field_plant( npc &p, const std::string &place )
{
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->weather() != nullptr &&
                 rt->overmaps() != nullptr );
    Character &player_character = rt->player();
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with( player_character,  "is_seed",
        &item::is_seed,
    []( const item_location & itm ) {
        return itm->typeId() != itype_marloss_seed && itm->typeId() != itype_fungal_seeds;
    } );
    if( seed_inv.empty() ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You have no seeds to plant." ) );
        return;
    }

    int empty_plots = 0;
    int free_seeds = 0;

    std::vector<itype_id> seed_types;
    std::vector<std::string> seed_names;
    for( item_location &seed : seed_inv ) {
        if( std::find( seed_types.begin(), seed_types.end(), seed->typeId() ) == seed_types.end() ) {
            seed_types.push_back( seed->typeId() );
            seed_names.push_back( seed->tname() );
        }
    }
    // Choose seed if applicable
    std::vector<ccb::protocol::ChoiceOption> seed_opts;
    seed_opts.reserve( seed_types.size() );
    for( size_t idx = 0; idx < seed_types.size(); ++idx ) {
        seed_opts.push_back( { seed_types[idx].str(), seed_names[idx], true } );
    }
    const ccb::protocol::ChoiceAnswer *const seed_ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "talk_function::field_plant::seed",
                    _( "Which seeds do you wish to have planted?" ), std::move( seed_opts ) ) );
    if( seed_ans == nullptr ) {
        return;
    }
    int seed_index = -1;
    if( !seed_ans->cancelled ) {
        if( seed_ans->selected_index && *seed_ans->selected_index >= 0 &&
            static_cast<size_t>( *seed_ans->selected_index ) < seed_types.size() ) {
            seed_index = *seed_ans->selected_index;
        } else if( !seed_ans->selected_id.empty() ) {
            for( size_t idx = 0; idx < seed_types.size(); ++idx ) {
                if( seed_types[idx].str() == seed_ans->selected_id ) {
                    seed_index = static_cast<int>( idx );
                    break;
                }
            }
        }
    }
    // Did we cancel?
    if( seed_index < 0 || static_cast<size_t>( seed_index ) >= seed_types.size() ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You saved your seeds for later." ) );
        return;
    }

    const itype_id &seed_id = seed_types[seed_index];
    ret_val<void>can_plant = warm_enough_to_plant( *rt->weather(),
        player_character.pos_bub(), seed_id );
    if( !can_plant.success() ) {
        ccb::sim::messages::push( rt, m_info, "%s", can_plant.str() );
        return;
    }
    if( item::count_by_charges( seed_id ) ) {
        free_seeds = player_character.charges_of( seed_id );
    } else {
        free_seeds = player_character.amount_of( seed_id );
    }

    //Now we need to find how many free plots we have to plant in...
    overmapbuffer &omb = *rt->overmaps();
    const tripoint_abs_omt site = omb.find_closest(
                                      player_character.pos_abs_omt(), place, 20, false );
    tinymap bay( rt );
    bay.load( site, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.

    swap_map swap( *bay.cast_to_map() );
    for( const tripoint_omt_ms &plot : bay.points_on_zlevel() ) {
        if( north_america::canonical_soil( bay.ter( plot ) ) == ter_t_dirtmound ) {
            empty_plots++;
        }
    }

    if( empty_plots == 0 ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You have no room to plant seeds…" ) );
        return;
    }

    int limiting_number = free_seeds;
    if( free_seeds > empty_plots ) {
        limiting_number = empty_plots;
    }

    int player_merch = player_character.amount_of( itype_FMCNote );
    if( player_merch == 0 ) {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  _( "I'm sorry, you don't have any money to plant those seeds…" ) );
        return;
    }

    if( player_merch < limiting_number ) {
        limiting_number = player_merch;
        const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "talk_function::field_plant::confirm_partial",
                        string_format(
                            _( "You only have enough money to plant %d plants.  Do you wish to have %d %s planted here for %d merch?" ),
                            limiting_number, limiting_number,
                            seed_names[seed_index], limiting_number ) ) );
        if( confirm_ans == nullptr || confirm_ans->cancelled || !confirm_ans->confirmed ) {
            return;
        }
    } else {
        const ccb::protocol::ChoiceAnswer *const confirm_ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "talk_function::field_plant::confirm",
                        string_format( _( "Do you wish to have %d %s planted here for %d merch?" ),
                                       limiting_number, seed_names[seed_index], limiting_number ) ) );
        if( confirm_ans == nullptr || confirm_ans->cancelled || !confirm_ans->confirmed ) {
            return;
        }
    }

    player_character.use_amount( itype_FMCNote, limiting_number );

    //Plant the actual seeds
    for( const tripoint_omt_ms &plot : bay.points_on_zlevel() ) {
        if( limiting_number > 0 && north_america::canonical_soil( bay.ter( plot ) ) == ter_t_dirtmound ) {
            std::list<item> used_seed;
            if( item::count_by_charges( seed_id ) ) {
                used_seed = player_character.use_charges( seed_id, 1 );
            } else {
                used_seed = player_character.use_amount( seed_id, 1 );
            }
            ccb::domains::items::set_age( used_seed.front(),  0_turns,
                                          calendar::now( player_character.world() ) );
            bay.add_item_or_charges( plot, used_seed.front() );
            bay.set( plot, north_america::planted_soil( bay.ter( plot ) ), furn_f_plant_seed );
            limiting_number--;
        }
    }

    bay.save();
    ccb::sim::messages::push( rt, m_info, "%s",
                              string_format(
                                  _( "After counting your money and collecting your seeds, %s calls forth a labor party "
                                     "to plant your field." ), p.get_name() ) );
}

namespace
{

void collect_harvestable_plants( tinymap &bay, std::vector<itype_id> &plant_types,
                                 std::vector<std::string> &plant_names,
                                 std::vector<itype_id> &seed_types )
{
    for( const tripoint_omt_ms &plot : bay.points_on_zlevel() ) {
        bay.grow_plant( plot );
        map *bay_map = bay.cast_to_map();
        map_stack items = bay.i_at( plot );
        if( iexamine::is_plant_harvestable( *bay_map, ccb::domains::maps::get_bub( *bay_map, bay.get_abs( plot ) ) ) &&
            !items.empty() ) {
            // Can't use item_stack::only_item() since there might be fertilizer
            map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.is_seed();
            } );

            if( seed != items.end() ) {
                const islot_seed &seed_data = *seed->type->seed;
                item tmp( seed_data.fruit_id, calendar::now( bay.world() ) );
                bool check = false;
                for( const std::string &elem : plant_names ) {
                    if( elem == tmp.type_name( 3 ) ) {
                        check = true;
                    }
                }
                if( !check ) {
                    plant_types.push_back( tmp.typeId() );
                    plant_names.push_back( tmp.type_name( 3 ) );
                    seed_types.push_back( seed->typeId() );
                }
            }
        }
    }
}

void estimate_harvest_crop_plots( npc &p, tinymap &bay, const itype_id &selected_plant,
                                  int skill_level, int &number_plots, int &est_plants )
{
    for( const tripoint_omt_ms &plot : bay.points_on_zlevel() ) {
        map *bay_map = bay.cast_to_map();
        if( iexamine::is_plant_harvestable( *bay_map, ccb::domains::maps::get_bub( *bay_map,
                                             bay.get_abs( plot ) ) ) ) {
            map_stack items = bay.i_at( plot );
            map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.is_seed();
            } );
            if( seed != items.end() ) {
                const islot_seed &seed_data = *seed->type->seed;
                item tmp( seed_data.fruit_id, calendar::now( p.world() ) );
                if( tmp.typeId() == selected_plant ) {
                    number_plots++;
                    const ccb::sim::WorldRuntime *const rt = p.world();
                    int plant_count = ( skill_level / 2 + skill_level ) / 2;
                    plant_count *= bay.furn( plot )->plant->harvest_multiplier *
                                   options_manager::get_option<float>(
                                       rt != nullptr ? rt->options() : nullptr,
                                       "CROP_HARVEST_MULTIPLIER" );
                    plant_count = std::max( plant_count, 1 );
                    est_plants += plant_count * tmp.charges;
                }
            }
        }
    }
}

void harvest_selected_crop_plots( npc &p, tinymap &bay, const itype_id &selected_plant,
                                  int skill_level, int &number_plots, int &number_plants,
                                  int &number_seeds )
{
    number_plots = 0;
    for( const tripoint_omt_ms &plot : bay.points_on_zlevel() ) {
        bay.grow_plant( plot );
        map *bay_map = bay.cast_to_map();
        if( iexamine::is_plant_harvestable( *bay_map, ccb::domains::maps::get_bub( *bay_map, bay.get_abs( plot ) ) ) ) {
            // Can't use item_stack::only_item() since there might be fertilizer
            map_stack items = bay.i_at( plot );
            map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.is_seed();
            } );
            if( seed != items.end() ) {
                const islot_seed &seed_data = *seed->type->seed;
                const item item_seed = item( seed->type, calendar::now( p.world() ) );
                item tmp( seed_data.fruit_id, calendar::now( p.world() ) );
                if( tmp.typeId() == selected_plant ) {
                    number_plots++;

                    int plant_count = ccb::sim::random::range( p.world(),  skill_level / 2, skill_level );
                    const ccb::sim::WorldRuntime *const rt = p.world();
                    plant_count *= bay.furn( plot )->plant->harvest_multiplier *
                                   options_manager::get_option<float>( rt != nullptr ? rt->options() : nullptr,
                                       "CROP_HARVEST_MULTIPLIER" );
                    plant_count = std::max( plant_count, 1 );
                    const int seed_cnt = std::max( 1, ccb::sim::random::range( p.world(),  plant_count / 4,
                                                   plant_count / 2 ) );

                    const tripoint_bub_ms bub_plot = ccb::domains::maps::get_bub( *bay_map, bay.get_abs( plot ) );

                    // Send global event before per-seed/per-furniture hooks.
                    const furn_str_id furn_id = bay.furn( plot ).id();
                    if( rt != nullptr && rt->events() != nullptr ) {
                        rt->events()->send<event_type::character_harvests_plant>(
                            p.getID(), bay.get_abs( plot ).raw(), seed->typeId(), furn_id,
                            plant_count, seed_cnt );
                    }

                    const int stage_idx = iexamine::get_plant_current_stage_idx_from_effective( *bay_map,
                                          bub_plot );
                    const std::string stage = stage_idx >= 0 ?
                                              seed_data.get_growth_stages()[stage_idx].first.str() : "";
                    const std::map<std::string, double> num_ctx = {
                        { "plant_count", static_cast<double>( plant_count ) },
                        { "seed_count", static_cast<double>( seed_cnt ) },
                        { "actor_is_npc", 1.0 }
                    };
                    iexamine::run_plant_lifecycle_event(
                        "harvest", p, *bay_map, bub_plot, *seed,
                        stage, stage, {}, num_ctx );

                    // Multiply by the plant's and seed's base charges to mimic creating
                    // items similar to iexamine::harvest_plant
                    number_plants += plant_count * tmp.charges;
                    number_seeds += seed_cnt * item_seed.charges;

                    bay.i_clear( plot );
                    bay.furn_set( plot, furn_str_id::NULL_ID() );
                    bay.ter_set( plot, north_america::tilled_soil( bay.ter( plot ) ) );
                }
            }
        }
    }
}

} // namespace

void talk_function::field_harvest( npc &p, const std::string &place )
{
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    Character &player_character = rt->player();
    //First we need a list of plants that can be harvested...
    overmapbuffer &omb = *rt->overmaps();
    const tripoint_abs_omt site = omb.find_closest(
                                      player_character.pos_abs_omt(), place, 20, false );
    tinymap bay( rt );
    std::vector<itype_id> seed_types;
    std::vector<itype_id> plant_types;
    std::vector<std::string> plant_names;
    bay.load( site, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *bay.cast_to_map() );

    collect_harvestable_plants( bay, plant_types, plant_names, seed_types );
    if( plant_names.empty() ) {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  _( "There aren't any plants that are ready to harvest…" ) );
        return;
    }
    // Choose the crop to harvest
    std::vector<ccb::protocol::ChoiceOption> plant_opts;
    plant_opts.reserve( plant_types.size() );
    for( size_t idx = 0; idx < plant_types.size(); ++idx ) {
        plant_opts.push_back( { plant_types[idx].str(), plant_names[idx], true } );
    }
    const ccb::protocol::ChoiceAnswer *const plant_ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "talk_function::field_harvest::plant",
                    _( "Which plants do you want to have harvested?" ), std::move( plant_opts ) ) );
    if( plant_ans == nullptr ) {
        return;
    }
    int plant_index = -1;
    if( !plant_ans->cancelled ) {
        if( plant_ans->selected_index && *plant_ans->selected_index >= 0 &&
            static_cast<size_t>( *plant_ans->selected_index ) < plant_types.size() ) {
            plant_index = *plant_ans->selected_index;
        } else if( !plant_ans->selected_id.empty() ) {
            for( size_t idx = 0; idx < plant_types.size(); ++idx ) {
                if( plant_types[idx].str() == plant_ans->selected_id ) {
                    plant_index = static_cast<int>( idx );
                    break;
                }
            }
        }
    }
    // Did we cancel?
    if( plant_index < 0 || static_cast<size_t>( plant_index ) >= plant_types.size() ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You decided to hold off for now…" ) );
        return;
    }

    int number_plots = 0;
    int number_plants = 0;
    int number_seeds = 0;
    int skillLevel = 2;
    if( p.has_trait( trait_NPC_CONSTRUCTION_LEV_2 ) ||
        p.get_value( var_PURCHASED_FIELD_1_FENCE ).str() == "yes" ) {
        skillLevel += 2;
    }

    item tmp( plant_types[plant_index], calendar::now( p.world() ) );
    int est_plots = 0;
    int est_plants = 0;
    estimate_harvest_crop_plots( p, bay, plant_types[plant_index], skillLevel, est_plots,
                                 est_plants );
    const int est_merch = std::max( 0, ( est_plants * ccb::domains::items::price( tmp,
                                         true ) / 250 ) - est_plots );

    bool liquidate = false;
    if( player_character.has_amount( itype_FMCNote, est_plots ) ) {
        const ccb::protocol::ChoiceAnswer *const sell_ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "talk_function::field_harvest::liquidate",
                        string_format(
                            _( "Do you wish to sell the crop of %1$d %2$s for a profit of %3$d merch?" ),
                            est_plants, plant_names[plant_index], est_merch ),
                        false ) );
        if( sell_ans == nullptr || sell_ans->cancelled ) {
            return;
        }
        liquidate = sell_ans->confirmed;
    }

    harvest_selected_crop_plots( p, bay, plant_types[plant_index], skillLevel,
                                 number_plots, number_plants, number_seeds );
    bay.save();
    const int merch_amount = std::max( 0, ( number_plants * ccb::domains::items::price( tmp,
                                            true ) / 250 ) - number_plots );

    if( !player_character.has_amount( itype_FMCNote, number_plots ) ) {
        liquidate = true;
        ccb::sim::messages::push( rt, m_info, "%s",
                                  _( "You don't have enough to pay the workers to harvest the crop, so you are forced "
                                     "to sell…" ) );
    }

    //Add fruit
    if( liquidate ) {
        ccb::sim::messages::push( player_character.world(),  _( "The %s are sold for %d merch…" ),
                                  plant_names[plant_index], merch_amount );
        item merch = item( itype_FMCNote );
        player_character.i_add_or_drop( merch, merch_amount );
    } else {
        if( tmp.count_by_charges() ) {
            tmp.charges = 1;
        }
        player_character.i_add_or_drop( tmp, number_plants );
        ccb::sim::messages::push( player_character.world(),  _( "You receive %d %s…" ), number_plants,
                                  plant_names[plant_index] );
    }
    tmp = item( seed_types[plant_index], calendar::now( p.world() ) );
    const islot_seed &seed_data = *tmp.type->seed;
    if( seed_data.spawn_seeds ) {
        if( tmp.count_by_charges() ) {
            tmp.charges = 1;
        }
        player_character.i_add_or_drop( tmp, number_seeds );
        ccb::sim::messages::push( player_character.world(),  _( "You receive %d %s…" ), number_seeds,
                                  tmp.type_name( 3 ) );
    }
}
