#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "magic_teleporter_list.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "character.h"
#include "player_control.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const activity_id ACT_HARVEST( "ACT_HARVEST" );
static const furn_str_id furn_f_flower_fungal( "f_flower_fungal" );
static const furn_str_id furn_f_flower_marloss( "f_flower_marloss" );
static const itype_id itype_fungal_seeds( "fungal_seeds" );
static const itype_id itype_marloss_seed( "marloss_seed" );
static const mtype_id mon_fungal_blossom( "mon_fungal_blossom" );
static const quality_id qual_GRASS_CUT( "GRASS_CUT" );
static const skill_id skill_survival( "survival" );
static const ter_str_id ter_t_marloss( "t_marloss" );
static const trait_id trait_M_DEFENDER( "M_DEFENDER" );
static const trait_id trait_M_DEPENDENT( "M_DEPENDENT" );
static const trait_id trait_M_FERTILE( "M_FERTILE" );
static const trait_id trait_M_SPORES( "M_SPORES" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );

using ccb::internal::iexamine_split::reachable_crop;
using ccb::internal::iexamine_split::submit_farming_choice;

/**
 *  Make lists of unique seed types and names for the menu(no multiple hemp seeds etc)
 */
std::vector<seed_tuple> iexamine::get_seed_entries( const std::vector<item_location> &seed_inv )
{
    std::map<itype_id, int> seed_map;
    for( const item_location &seed : seed_inv ) {
        seed_map[seed->typeId()] += ( seed->charges > 0 ? seed->charges : 1 );
    }

    std::vector<seed_tuple> seed_entries;
    seed_entries.reserve( seed_map.size() );
    for( const auto &pr : seed_map ) {
        seed_entries.emplace_back(
            pr.first, item::nname( pr.first, pr.second ), pr.second );
    }

    // Sort by name
    std::sort( seed_entries.begin(), seed_entries.end(),
    []( const seed_tuple & l, const seed_tuple & r ) {
        return std::get<1>( l ).compare( std::get<1>( r ) ) < 0;
    } );

    return seed_entries;
}

/**
 *  Choose seed for planting
 */
int iexamine::query_seed( const std::vector<seed_tuple> &seed_entries )
{
    const std::string title = _( "Use which seed?" );
    std::vector<std::string> labels;
    std::vector<std::string> ids;
    labels.reserve( seed_entries.size() );
    ids.reserve( seed_entries.size() );
    for( const auto &entry : seed_entries ) {
        const std::string &seed_name = std::get<1>( entry );
        const int seed_count = std::get<2>( entry );
        labels.push_back( seed_count > 0 ?
                          string_format( "%s (%d)", seed_name, seed_count ) : seed_name );
        ids.push_back( std::get<0>( entry ).str() );
    }
    const int chosen = ccb::sim::prompts::choose_iexamine_label(
                           "iexamine::query_seed", title, labels, ids );
    return chosen >= 0 ? chosen : static_cast<int>( seed_entries.size() );
}

/**
 *  Actual planting of selected seed
 */
void iexamine::plant_seed( Character &you, const tripoint_bub_ms &examp, const itype_id &seed_id )
{
    plant_seed_activity_actor actor( target_map( you ).get_abs( examp ), seed_id, 30_seconds );
    you.assign_activity( actor );
}

/**
 * If it's warm enough, pick one of the player's seeds and plant it.
 */
void iexamine::dirtmound( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::plant );
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with( you,  "is_seed", &item::is_seed );
    seed_inv.erase( std::remove_if( seed_inv.begin(), seed_inv.end(),
    []( const item_location & value ) {
        return !value || !craft_reservation::usable_by_automation( *value );
    } ), seed_inv.end() );
    if( seed_inv.empty() ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You have no seeds to plant." ) );
        return;
    }
    if( !here.i_at( examp ).empty() ) {
        ccb::sim::messages::push( you.world(),  _( "Something's lying there…" ) );
        return;
    }

    auto seed_entries = get_seed_entries( seed_inv );

    int seed_index = query_seed( seed_entries );
    if( !lifetime || !context ) {
        return;
    }

    // Did we cancel?
    if( seed_index < 0 || seed_index >= static_cast<int>( seed_entries.size() ) ) {
        ccb::sim::messages::push( you.world(),  _( "You saved your seeds for later." ) );
        return;
    }
    const itype_id &seed_id = std::get<0>( seed_entries[seed_index] );

    ret_val<void> can_plant = ret_val<void>::make_success();
    if( here.world() != nullptr && here.world()->weather() != nullptr ) {
        can_plant = warm_enough_to_plant( *here.world()->weather(), examp, seed_id );
    }
    if( !can_plant.success() ) {
        you.add_msg_if_player( m_info, can_plant.c_str() );
        return;
    }

    if( !here.has_flag_ter_or_furn( seed_id->seed->required_terrain_flag, examp ) ) {
        ccb::sim::messages::push( you.world(),
                                  _( "This type of seed can not be planted in this location." ) );
        return;
    }

    choice.material = seed_id;
    submit_farming_choice( you, choice );
}

/**
 * Items that appear when a generic plant is harvested. Seed @ref islot_seed.
 * @param type The seed type, must have a @ref itype::seed slot.
 * @param plant_count Number of fruits to generate. For charge-based items, this
 *     specifies multiples of the default charge.
 * @param seed_count Number of seeds to generate.
 * @param byproducts If true, byproducts (like straw, withered plants, see
 * @ref islot_seed::byproducts) are included.
 */
std::list<item> iexamine::get_harvest_items( const itype &type, const int plant_count,
        const int seed_count, const bool byproducts, const time_point &now )
{
    std::list<item> result;
    if( !type.seed ) {
        return result;
    }
    const islot_seed &seed_data = *type.seed;
    // This is a temporary measure, itype should instead provide appropriate accessors
    // to expose data about the seed item to allow harvesting to function.
    const itype_id &seed_type = type.get_id();

    const auto add = [&]( const itype_id & id, const int count ) {
        item new_item( id, now );
        if( count > 0 ) {
            result.insert( result.begin(), count, new_item );
        }
    };

    if( seed_data.spawn_seeds ) {
        add( seed_type, seed_count );
    }

    add( seed_data.fruit_id, plant_count );

    if( byproducts ) {
        for( const itype_id &b : seed_data.byproducts ) {
            add( b, 1 );
        }
    }

    return result;
}

namespace ccb::internal::iexamine_split
{
bool reachable_crop( const Character &who, map &here, const tripoint_bub_ms &position )
{
    const cata_mp::world_session *mp_session =
        who.world() != nullptr ? who.world()->multiplayer_session() : nullptr;
    return ( mp_session == nullptr || !cata_mp::is_client_mode( *mp_session ) ) &&
           !who.is_dead_state() && here.inbounds( position ) &&
           position.z() == who.pos_bub().z() && rl_dist( who.pos_bub(), position ) <= 1;
}
} // namespace ccb::internal::iexamine_split

// Cleaning up plants that have decayed and overgrown.
void iexamine::clear_overgrown( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->multiplayer_session() != nullptr &&
        cata_mp::is_client_mode( *you.world()->multiplayer_session() ) ) {
        cata_mp::client_farming_command( *you.world(), capture_farming_command( you, here,
                here.get_abs( examp ), farming_action::clear ) );
        return;
    }
    if( !reachable_crop( you, here, examp ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    ccb::domains::maps::grow_plant( here,  examp, &you );
    if( !lifetime || !context || you.mind().activity.identity_generation() != generation ||
        !is_plant_overgrown( here, examp ) || !here.furn( examp )->plant ) {
        return;
    }
    const furn_str_id base = here.furn( examp )->plant->base;
    here.i_clear( examp );
    here.furn_set( examp, base );
    player_activity act( ACT_HARVEST, to_moves<int>( 60_seconds ) );
    act.set_execution( activity_execution::authoritative );
    you.assign_activity( act );
    if( lifetime && context ) {
        you.add_msg_if_player( m_neutral,
                               _( "You pull up what's left of the planted crop and trample the rest." ) );
    }
}

// Only harvest, used for autoforaging.
void iexamine::harvest_plant_ex( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->multiplayer_session() != nullptr &&
        cata_mp::is_client_mode( *you.world()->multiplayer_session() ) ) {
        cata_mp::client_farming_command( *you.world(), capture_farming_command( you, here,
                here.get_abs( examp ), farming_action::harvest ) );
        return;
    }
    if( !reachable_crop( you, here, examp ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    ccb::domains::maps::grow_plant( here,  examp, &you );
    if( lifetime && context && you.mind().activity.identity_generation() == generation &&
        is_plant_harvestable( here, examp ) ) {
        harvest_plant( you, examp, false );
    }
}

void iexamine::harvest_plant( Character &you, const tripoint_bub_ms &examp, bool from_activity )
{
    map &here = target_map( you );
    if( !reachable_crop( you, here, examp ) || !here.furn( examp )->plant ) {
        return;
    }
    item *seed = get_seed_at( here, examp );
    if( !seed ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms plot = here.get_abs( examp );
    const tripoint_abs_ms origin = you.pos_abs();
    const item seed_snapshot = *seed;
    const itype_id seed_type = seed_snapshot.typeId();
    const furn_str_id furniture = here.furn( examp ).id();
    if( seed_type == itype_fungal_seeds || seed_type == itype_marloss_seed ) {
        const bool marloss = seed_type == itype_marloss_seed;
        const std::string name = here.furnname( examp );
        // Claim the crop before either global events or spore effects run scripts.
        here.i_clear( examp );
        here.furn_set( examp, furn_str_id::NULL_ID() );
        you.mod_moves( -to_moves<int>( 1_seconds ) * 0.5 );
        you.add_msg_if_player( _( "The %s crumbles into spores!" ), name );
        if( you.world() != nullptr && you.world()->events() != nullptr ) {
            you.world()->events()->send<event_type::character_harvests_plant>(
                you.getID(), plot.raw(), seed_type, furniture, 0, 0 );
        }
        if( !lifetime || !context ) {
            return;
        }
        fungal_effects().create_spores( examp, &you );
        if( !marloss || !lifetime || !context || get_seed_at( here, examp ) ||
            here.has_furn( examp ) ) {
            return;
        }
        if( you.has_trait( trait_M_DEPENDENT ) && ( you.get_kcal_percent() < 0.8f ||
                you.get_thirst() > 300 ) ) {
            here.ter_set( examp, ter_t_marloss );
            you.add_msg_if_player( m_info,
                                   _( "We have altered this unit's configuration to extract and provide local nutriment.  The Mycus provides." ) );
        } else if( you.has_trait( trait_M_DEFENDER ) || ( ( you.has_trait( trait_M_SPORES ) ||
                   you.has_trait( trait_M_FERTILE ) ) && ccb::sim::random::chance( you.world(),  2 ) ) ) {
            if( you.world() != nullptr ) {
                ccb::domains::game::place_critter_at( *you.world(), mon_fungal_blossom, examp );
            }
            if( lifetime && context ) {
                you.add_msg_if_player( m_info,
                                       _( "The seed blooms forth!  We have brought true beauty to this world." ) );
            }
        } else if( you.has_trait( trait_THRESH_MYCUS ) || ccb::sim::random::chance( you.world(),  4 ) ) {
            here.furn_set( examp, furn_f_flower_marloss );
            you.add_msg_if_player( m_info, _( "The seed blossoms rather rapidly…" ) );
        } else {
            here.furn_set( examp, furn_f_flower_fungal );
            you.add_msg_if_player( m_info, _( "The seed blossoms into a flower-looking fungus." ) );
        }
        return;
    }

    const temp_crafting_inventory &crafting_inv = you.crafting_inventory();
    if( seed_snapshot.has_flag( flag_CUT_HARVEST ) && !crafting_inv.has_quality( qual_GRASS_CUT ) ) {
        you.add_msg_if_player( m_info, _( "You will need a grass-cutting tool to harvest this plant." ) );
        return;
    }
    const int skill_level = round( you.get_skill_level( skill_survival ) );
    ///\EFFECT_SURVIVAL increases number of plants harvested from a seed
    int plant_count = ccb::sim::random::range( you.world(),  skill_level / 2, skill_level );
    const auto &fp = here.furn( examp )->plant;
    plant_count *= fp->harvest_multiplier * ::options_manager::get_option<float>(
                       you.world() != nullptr ? you.world()->options() : nullptr,
                       "CROP_HARVEST_MULTIPLIER" );
    plant_count = std::max( plant_count, 1 );
    const int seed_count = std::max( 1, ccb::sim::random::range( you.world(),  plant_count / 4,
                                     plant_count / 2 ) );
    const int stage_idx = get_plant_current_stage_idx_from_effective( here, examp );
    const std::string stage = stage_idx >= 0 ?
                              seed_type->seed->get_growth_stages()[stage_idx].first.str() : "";
    const furn_str_id base = fp->base;
    here.i_clear( examp );
    here.furn_set( examp, base );

    // Materialize the entire native yield before any callback. A callback that
    // removes the farmer or changes their activity cannot lose the remaining yield.
    std::vector<item_location> products;
    const time_point harvest_now = calendar::now( you.world() != nullptr ? you.world() : here.world() );
    for( item &value : get_harvest_items( seed_type.obj(), plant_count, seed_count, true,
                                          harvest_now ) ) {
        if( from_activity ) {
            activity_helpers::mark_activity_item( value, you );
        }
        item &stored = ccb::domains::maps::add_item_unprocessed( here,  here.get_bub( origin ),
                       std::move( value ) );
        if( !stored.is_null() ) {
            products.emplace_back( map_cursor( here, origin ), &stored );
            if( from_activity ) {
                activity_helpers::reserve_activity_item( you, products.back() );
            }
        }
    }
    player_activity work( ACT_HARVEST, to_moves<int>( 60_seconds ) );
    work.set_execution( activity_execution::authoritative );
    you.assign_activity( work );
    if( !lifetime || !context ) {
        return;
    }
    const auto generation = you.mind().activity.identity_generation();
    you.add_msg_if_player( m_neutral, _( "You harvest the plant." ) );
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::character_harvests_plant>(
            you.getID(), plot.raw(), seed_type, furniture, plant_count, seed_count );
    }
    if( !lifetime || !context ) {
        return;
    }
    run_plant_lifecycle_event( "harvest", you, here, here.get_bub( plot ), seed_snapshot,
    stage, stage, {}, {
        { "plant_count", static_cast<double>( plant_count ) },
        { "seed_count", static_cast<double>( seed_count ) },
        { "actor_is_npc", !( you.world() != nullptr && you.world()->controls() != nullptr ? you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ? 1.0 : 0.0 }
    }, furniture );
    for( const item_location &product : products ) {
        if( !lifetime || !context || you.pos_abs() != origin ||
            you.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( product ) {
            item_location placed;
            ccb::domains::maps::transfer_item_or_charges( here,  here.get_bub( origin ), product, item( *product ),
                                           you, 1, true, &placed );
            if( from_activity && lifetime && context && placed ) {
                activity_helpers::reserve_activity_item( you, placed );
            }
        }
    }
}

ret_val<void> iexamine::can_fertilize( Character &you, const tripoint_bub_ms &tile,
                                       const itype_id &fertilizer )
{
    const character_action_guard lifetime( you );
    const auto context = target_map( you ).get_context_reference();
    if( !fertilizer.is_valid() || !fertilizer->has_flag( flag_FERTILIZER ) ) {
        return ret_val<void>::make_failure( _( "That item is not fertilizer." ) );
    }
    ret_val<void> fertilize_check = multi_farm_activity_actor::can_fertilize( you, tile );
    if( !lifetime || !context ) {
        return ret_val<void>::make_failure( _( "The plant is no longer available." ) );
    }
    if( !fertilize_check.success() ) {
        return fertilize_check;
    }
    const bool has_fertilizer = fertilizer->count_by_charges() ?
                                you.has_charges( fertilizer, 1 ) :
                                you.has_amount( fertilizer, 1 );
    if( !has_fertilizer ) {
        return ret_val<void>::make_failure(
                   _( "Tried to fertilize with %s, but player doesn't have any." ),
                   fertilizer.c_str() );
    }

    return ret_val<void>::make_success();
}

void iexamine::fertilize_plant( Character &you, const tripoint_bub_ms &tile,
                                const itype_id &fertilizer )
{
    const character_action_guard lifetime( you );
    map &here = target_map( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    ret_val<void> can_fert = can_fertilize( you, tile, fertilizer );
    if( !lifetime || !context || you.mind().activity.identity_generation() != generation ) {
        return;
    }
    if( !can_fert.success() ) {
        you.add_msg_if_player( m_info, can_fert.str() );
        return;
    }

    you.assign_activity( fertilize_plant_activity_actor( 10_seconds, here, tile, fertilizer ) );
}

itype_id iexamine::choose_fertilizer( Character &you, const std::string &pname,
                                      bool ask_player )
{
    std::optional<itype_id> fertilizer_selected = multi_farm_activity_actor::query_fertilizer( you );

    std::vector<item_location> f_inv = ccb::domains::character::cache_get_items_with( you,  flag_FERTILIZER );
    if( !fertilizer_selected ) {
        return itype_id();
    }

    if( ask_player ) {
        const std::string prompt_msg = string_format( _( "Fertilize the %s?" ), pname );
        if( !ccb::sim::prompts::confirm_iexamine_yn(
                "iexamine::choose_fertilizer", prompt_msg ) ) {
            return itype_id();
        }
    }

    return *fertilizer_selected;

}
void iexamine::aggie_plant( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    const cata_mp::world_session *mp_session =
        you.world() != nullptr ? you.world()->multiplayer_session() : nullptr;
    if( mp_session == nullptr || !cata_mp::is_client_mode( *mp_session ) ) {
        ccb::domains::maps::grow_plant( here,  examp, &you );
    }
    if( !lifetime || !context || you.mind().activity.identity_generation() != generation ) {
        return;
    }
    item *seed = get_seed_at( here, examp );
    if( !seed || !here.furn( examp )->plant ) {
        return;
    }
    const std::string pname = ccb::domains::items::get_plant_name( *(seed) );
    const bool can_harvest = is_plant_harvestable( here, examp );
    const bool can_fertilize = !is_plant_mature( here, examp ) &&
                               !is_plant_harvestable( here, examp ) &&
                               !is_plant_overgrown( here, examp ) && !is_plant_fertilized( *seed );
    const bool can_water = get_plant_max_water( here.furn( examp ).obj() ) > 0;
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::harvest );
    const std::string menu_title = string_format( _( "What to do with the %s?" ), pname );
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    if( can_harvest ) {
        options.emplace_back( 0, "harvest", _( "Harvest" ), true, 'h' );
    }
    if( can_fertilize ) {
        options.emplace_back( 1, "fertilize", _( "Fertilize" ), true, 'f' );
    }
    if( can_water ) {
        options.emplace_back( 2, "water", _( "Pour water" ), true, 'w' );
    }
    options.emplace_back( 3, "cancel", _( "Cancel" ), true, 'q' );
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = menu_title;
    const int ret = ccb::sim::prompts::choose_iexamine_menu(
                        "iexamine::aggie_plant", menu_cfg, options );
    if( !lifetime || !context ) {
        return;
    }
    if( ret == 0 && can_harvest ) {
        choice.action = farming_action::harvest;
    } else if( ret == 1 && can_fertilize ) {
        choice.action = farming_action::fertilize;
        choice.material = choose_fertilizer( you, pname, true );
        if( !lifetime || !context || choice.material.is_empty() ) {
            return;
        }
    } else if( ret == 2 && can_water ) {
        choice.action = farming_action::water;
    } else {
        return;
    }
    submit_farming_choice( you, choice );
}
