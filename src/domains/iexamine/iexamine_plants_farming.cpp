#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "protocol/command.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_control.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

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

int iexamine::query_seed( ccb::sim::WorldRuntime *rt, const std::vector<seed_tuple> &seed_entries )
{
    const std::string title = _( "Use which seed?" );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( seed_entries.size() );
    for( const auto &entry : seed_entries ) {
        const std::string &seed_name = std::get<1>( entry );
        const int seed_count = std::get<2>( entry );
        options.push_back( {
            std::get<0>( entry ).str(),
            seed_count > 0 ? string_format( "%s (%d)", seed_name, seed_count ) : seed_name,
            true
        } );
    }
    const int chosen = ccb::internal::iexamine_split::query_menu_index(
                           rt, "iexamine::query_seed", title, std::move( options ), true );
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
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with( you,
                                          "is_seed", &item::is_seed );
    seed_inv.erase( std::remove_if( seed_inv.begin(), seed_inv.end(),
    [&you]( const item_location & value ) {
        return !value || !craft_reservation::usable_by_automation( you.world(), *value );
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

    int seed_index = query_seed( you.world(), seed_entries );
    if( !lifetime || !context ) {
        return;
    }

    // Did we cancel?
    if( seed_index < 0 || seed_index >= static_cast<int>( seed_entries.size() ) ) {
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( you.world() );
        if( session == nullptr || !session->has_pending_choice() ) {
            ccb::sim::messages::push( you.world(), _( "You saved your seeds for later." ) );
        }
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
        const int seed_count, const bool byproducts, const time_point &now,
        const itype_id &fruit )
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

    add( fruit.is_null() ? seed_data.fruit_id : fruit, plant_count );

    if( byproducts ) {
        for( const itype_id &b : seed_data.byproducts ) {
            add( b, 1 );
        }
    }

    return result;
}

namespace
{
const furn_str_id furn_plant_seed( "f_plant_seed" );

bool clear_crop_and_release_relay( map &here, const tripoint_bub_ms &p, const furn_str_id &base )
{
    item *relay = relay_crop_at( here, p );
    if( !relay ) {
        here.i_clear( p );
        here.furn_set( p, base );
        return false;
    }
    const item *previous = iexamine::get_seed_at( here, p );
    const double moisture = previous ? previous->get_var( "crop_soil_moisture_mm", 0.0 ) : 0.0;
    map_stack items = here.i_at( p );
    for( auto iter = items.begin(); iter != items.end(); ) {
        if( &*iter == relay ) {
            ++iter;
        } else {
            iter = here.i_rem( p, iter );
        }
    }
    here.furn_set( p, furn_plant_seed );
    release_relay_crop( here, p, *relay, moisture );
    return true;
}

void harvest_fungal_crop( Character &you, map &here, const tripoint_bub_ms &examp,
                          const tripoint_abs_ms &plot, const itype_id &seed_type,
                          const furn_str_id &furniture, const character_action_guard &lifetime,
                          const safe_reference<map> &context )
{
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
    fungal_effects().create_spores( here, examp, &you );
    if( !marloss || !lifetime || !context || iexamine::get_seed_at( here, examp ) ||
        here.has_furn( examp ) ) {
        return;
    }
    if( you.has_trait( trait_M_DEPENDENT ) && ( you.get_kcal_percent() < 0.8f ||
            you.get_thirst() > 300 ) ) {
        here.ter_set( examp, ter_t_marloss );
        you.add_msg_if_player( m_info,
                               _( "We have altered this unit's configuration to extract and provide local nutriment.  The Mycus provides." ) );
    } else if( you.has_trait( trait_M_DEFENDER ) || ( ( you.has_trait( trait_M_SPORES ) ||
               you.has_trait( trait_M_FERTILE ) ) && ccb::sim::random::chance( you.world(), 2 ) ) ) {
        if( you.world() != nullptr ) {
            ccb::domains::game::place_critter_at( *you.world(), mon_fungal_blossom, examp );
        }
        if( lifetime && context ) {
            you.add_msg_if_player( m_info,
                                   _( "The seed blooms forth!  We have brought true beauty to this world." ) );
        }
    } else if( you.has_trait( trait_THRESH_MYCUS ) || ccb::sim::random::chance( you.world(), 4 ) ) {
        here.furn_set( examp, furn_f_flower_marloss );
        you.add_msg_if_player( m_info, _( "The seed blossoms rather rapidly…" ) );
    } else {
        here.furn_set( examp, furn_f_flower_fungal );
        you.add_msg_if_player( m_info, _( "The seed blossoms into a flower-looking fungus." ) );
    }
}
} // namespace

namespace ccb::internal::iexamine_split
{
bool reachable_crop( const Character &who, map &here, const tripoint_bub_ms &position )
{
    const bool client_mode = who.world() != nullptr && who.world()->mp_hooks() != nullptr &&
                             who.world()->mp_hooks()->is_client_mode( *who.world() );
    return !client_mode &&
           !who.is_dead_state() && here.inbounds( position ) &&
           position.z() == who.pos_bub().z() && rl_dist( who.pos_bub(), position ) <= 1;
}
} // namespace ccb::internal::iexamine_split

// Cleaning up plants that have decayed and overgrown.
void iexamine::clear_overgrown( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->mp_hooks() != nullptr &&
        you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
        you.world()->mp_hooks()->client_farming_command(
            *you.world(), capture_farming_command( you, here,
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
    const bool relayed = clear_crop_and_release_relay( here, examp, base );
    player_activity act( ACT_HARVEST, to_moves<int>( 60_seconds ) );
    act.set_execution( activity_execution::authoritative );
    you.assign_activity( act );
    if( lifetime && context ) {
        you.add_msg_if_player( m_neutral, relayed ?
                               _( "You clear the dead wheat and leave the corn growing." ) :
                               _( "You pull up what's left of the planted crop and trample the rest." ) );
    }
}

// Only harvest, used for autoforaging.
void iexamine::harvest_plant_ex( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( you.world() != nullptr && &you == &you.world()->player() &&
        you.world()->mp_hooks() != nullptr &&
        you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
        you.world()->mp_hooks()->client_farming_command(
            *you.world(), capture_farming_command( you, here,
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

void iexamine::harvest_plant( Character &you, const tripoint_bub_ms &examp, bool from_activity,
                              bool edamame )
{
    map &here = target_map( you );
    if( !reachable_crop( you, here, examp ) || !here.furn( examp )->plant ||
        ( edamame && !can_harvest_edamame( here, examp ) ) ) {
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
        harvest_fungal_crop( you, here, examp, plot, seed_type, furniture, lifetime, context );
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
    plant_count = crop_harvest_count( you.world(), seed_snapshot, plant_count );
    const int seed_count = std::max( 1, ccb::sim::random::range( you.world(),  plant_count / 4,
                                     plant_count / 2 ) );
    const int stage_idx = get_plant_current_stage_idx_from_effective( here, examp );
    const std::string stage = stage_idx >= 0 ?
                              seed_type->seed->get_growth_stages()[stage_idx].first.str() : "";
    const furn_str_id base = fp->base;
    const bool relayed = clear_crop_and_release_relay( here, examp, base );

    // Materialize the entire native yield before any callback. A callback that
    // removes the farmer or changes their activity cannot lose the remaining yield.
    std::vector<item_location> products;
    const time_point harvest_now = calendar::now( you.world() != nullptr ? you.world() : here.world() );
    const itype_id fruit = edamame ? itype_id( "raw_edamame" ) : itype_id::NULL_ID();
    for( item &value : get_harvest_items( seed_type.obj(), plant_count, seed_count, true,
                                          harvest_now, fruit ) ) {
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
    if( relayed ) {
        you.add_msg_if_player( _( "The relay-planted corn can now grow in full sun." ) );
    }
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
        { "actor_is_npc", !( you.world() != nullptr &&you.world()->controls() != nullptr ? you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ? 1.0 : 0.0 }
    }, furniture );
    for( const item_location &product : products ) {
        if( !lifetime || !context || you.pos_abs() != origin ||
            you.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( product ) {
            item_location placed;
            ccb::domains::maps::transfer_item_or_charges( here,  here.get_bub( origin ), product,
                    item( *product ),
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

    std::vector<item_location> f_inv = ccb::domains::character::cache_get_items_with( you,
                                       flag_FERTILIZER );
    if( !fertilizer_selected ) {
        return itype_id();
    }

    if( ask_player ) {
        const std::string prompt_msg = string_format( _( "Fertilize the %s?" ), pname );
        const std::optional<bool> fert_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::choose_fertilizer", prompt_msg );
        if( !fert_ans || !*fert_ans ) {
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
    if( you.world() == nullptr || you.world()->mp_hooks() == nullptr ||
        !you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
        ccb::domains::maps::grow_plant( here,  examp, &you );
    }
    if( !lifetime || !context || you.mind().activity.identity_generation() != generation ) {
        return;
    }
    item *seed = get_seed_at( here, examp );
    if( !seed || !here.furn( examp )->plant ) {
        return;
    }
    const std::string pname = ccb::domains::items::get_plant_name( *( seed ) );
    const bool can_harvest = is_plant_harvestable( here, examp );
    const bool can_pick_green = can_harvest_edamame( here, examp );
    const bool can_fertilize = !is_plant_mature( here, examp ) &&
                               !is_plant_harvestable( here, examp ) &&
                               !is_plant_overgrown( here, examp ) && !is_plant_fertilized( *seed );
    const bool can_water = get_plant_max_water( here.furn( examp ).obj() ) > 0;
    const bool can_relay = can_relay_plant_corn( here, examp );
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
                             farming_action::harvest );
    const std::string menu_title = string_format( _( "What to do with the %s?" ), pname );
    std::vector<ccb::protocol::ChoiceOption> options;
    if( can_harvest ) {
        options.push_back( { "harvest", _( "Harvest" ), true } );
    }
    if( can_pick_green ) {
        options.push_back( { "edamame", _( "Harvest green edamame (ends this crop)" ), true } );
    }
    if( can_fertilize ) {
        options.push_back( { "fertilize", _( "Fertilize" ), true } );
    }
    if( can_water ) {
        options.push_back( { "water", _( "Pour water" ), true } );
    }
    if( can_relay ) {
        options.push_back( { "relay", _( "Relay-plant corn between the wheat" ), true } );
    }
    options.push_back( { "cancel", _( "Cancel" ), true } );
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   you.world(), "iexamine::aggie_plant", menu_title, std::move( options ), true );
    if( !lifetime || !context ) {
        return;
    }
    if( chosen == "harvest" && can_harvest ) {
        choice.action = farming_action::harvest;
    } else if( chosen == "edamame" && can_pick_green ) {
        choice.action = farming_action::harvest;
        choice.material = itype_id( "raw_edamame" );
    } else if( chosen == "fertilize" && can_fertilize ) {
        choice.action = farming_action::fertilize;
        choice.material = choose_fertilizer( you, pname, true );
        if( !lifetime || !context || choice.material.is_empty() ) {
            return;
        }
    } else if( chosen == "water" && can_water ) {
        choice.action = farming_action::water;
    } else if( chosen == "relay" && can_relay ) {
        choice.action = farming_action::relay_plant_corn;
    } else {
        return;
    }
    submit_farming_choice( you, choice );
}
