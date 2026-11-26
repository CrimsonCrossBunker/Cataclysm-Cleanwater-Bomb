#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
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
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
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
#include "effect_on_condition.h"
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
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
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
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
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
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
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
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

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
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( seed_entries.size() );
        for( size_t i = 0; i < seed_entries.size(); ++i ) {
            const std::string &seed_name = std::get<1>( seed_entries[i] );
            const int seed_count = std::get<2>( seed_entries[i] );
            const std::string label = seed_count > 0 ?
                                      string_format( "%s (%d)", seed_name, seed_count ) : seed_name;
            options.push_back( {
                static_cast<int>( i ),
                std::get<0>( seed_entries[i] ).str(),
                label,
                true
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::query_seed", title, options, true ) ) {
            if( *chosen >= 0 && static_cast<size_t>( *chosen ) < seed_entries.size() ) {
                return *chosen;
            }
        }
        return -1;
    }

    uilist smenu;

    smenu.text = title;
    int count = 0;
    for( const auto &entry : seed_entries ) {
        const std::string &seed_name = std::get<1>( entry );
        int seed_count = std::get<2>( entry );

        std::string format = seed_count > 0 ? "%s (%d)" : "%s";

        smenu.addentry( count++, true, MENU_AUTOASSIGN, format.c_str(),
                        seed_name, seed_count );
    }

    smenu.query();

    if( smenu.ret >= 0 ) {
        return smenu.ret;
    } else {
        return seed_entries.size();
    }
}

/**
 *  Actual planting of selected seed
 */
void iexamine::plant_seed( Character &you, const tripoint_bub_ms &examp, const itype_id &seed_id )
{
    plant_seed_activity_actor actor( get_map().get_abs( examp ), seed_id, 30_seconds );
    you.assign_activity( actor );
}

/**
 * If it's warm enough, pick one of the player's seeds and plant it.
 */
void iexamine::dirtmound( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::plant );
    std::vector<item_location> seed_inv = you.cache_get_items_with( "is_seed", &item::is_seed );
    seed_inv.erase( std::remove_if( seed_inv.begin(), seed_inv.end(),
    []( const item_location & value ) {
        return !value || !craft_reservation::usable_by_automation( *value );
    } ), seed_inv.end() );
    if( seed_inv.empty() ) {
        add_msg( m_info, _( "You have no seeds to plant." ) );
        return;
    }
    if( !here.i_at( examp ).empty() ) {
        add_msg( _( "Something's lying there…" ) );
        return;
    }

    auto seed_entries = get_seed_entries( seed_inv );

    int seed_index = query_seed( seed_entries );
    if( !lifetime || !context ) {
        return;
    }

    // Did we cancel?
    if( seed_index < 0 || seed_index >= static_cast<int>( seed_entries.size() ) ) {
        add_msg( _( "You saved your seeds for later." ) );
        return;
    }
    const itype_id &seed_id = std::get<0>( seed_entries[seed_index] );

    ret_val<void>can_plant = warm_enough_to_plant( examp, seed_id );
    if( !can_plant.success() ) {
        you.add_msg_if_player( m_info, can_plant.c_str() );
        return;
    }

    if( !here.has_flag_ter_or_furn( seed_id->seed->required_terrain_flag, examp ) ) {
        add_msg( _( "This type of seed can not be planted in this location." ) );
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
        const int seed_count, const bool byproducts )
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
        item new_item( id, calendar::turn );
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
    return !cata_mp::is_client_mode() && !who.is_dead_state() && here.inbounds( position ) &&
           position.z() == who.pos_bub().z() && rl_dist( who.pos_bub(), position ) <= 1;
}
} // namespace ccb::internal::iexamine_split

// Cleaning up plants that have decayed and overgrown.
void iexamine::clear_overgrown( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    if( you.is_avatar() && cata_mp::is_client_mode() ) {
        cata_mp::client_farming_command( capture_farming_command( you, here,
                here.get_abs( examp ), farming_action::clear ) );
        return;
    }
    if( !reachable_crop( you, here, examp ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.activity.identity_generation();
    here.grow_plant( examp, &you );
    if( !lifetime || !context || you.activity.identity_generation() != generation ||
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
    map &here = get_map();
    if( you.is_avatar() && cata_mp::is_client_mode() ) {
        cata_mp::client_farming_command( capture_farming_command( you, here,
                here.get_abs( examp ), farming_action::harvest ) );
        return;
    }
    if( !reachable_crop( you, here, examp ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.activity.identity_generation();
    here.grow_plant( examp, &you );
    if( lifetime && context && you.activity.identity_generation() == generation &&
        is_plant_harvestable( here, examp ) ) {
        harvest_plant( you, examp, false );
    }
}

void iexamine::harvest_plant( Character &you, const tripoint_bub_ms &examp, bool from_activity )
{
    map &here = get_map();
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
        get_event_bus().send<event_type::character_harvests_plant>(
            you.getID(), plot.raw(), seed_type, furniture, 0, 0 );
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
                you.has_trait( trait_M_FERTILE ) ) && one_in( 2 ) ) ) {
            g->place_critter_at( mon_fungal_blossom, examp );
            if( lifetime && context ) {
                you.add_msg_if_player( m_info,
                                       _( "The seed blooms forth!  We have brought true beauty to this world." ) );
            }
        } else if( you.has_trait( trait_THRESH_MYCUS ) || one_in( 4 ) ) {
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
    int plant_count = rng( skill_level / 2, skill_level );
    const auto &fp = here.furn( examp )->plant;
    plant_count *= fp->harvest_multiplier * ::get_option<float>( "CROP_HARVEST_MULTIPLIER" );
    plant_count = std::max( plant_count, 1 );
    const int seed_count = std::max( 1, rng( plant_count / 4, plant_count / 2 ) );
    const int stage_idx = get_plant_current_stage_idx_from_effective( here, examp );
    const std::string stage = stage_idx >= 0 ?
                              seed_type->seed->get_growth_stages()[stage_idx].first.str() : "";
    const furn_str_id base = fp->base;
    here.i_clear( examp );
    here.furn_set( examp, base );

    // Materialize the entire native yield before any callback. A callback that
    // removes the farmer or changes their activity cannot lose the remaining yield.
    std::vector<item_location> products;
    for( item &value : get_harvest_items( seed_type.obj(), plant_count, seed_count, true ) ) {
        if( from_activity ) {
            activity_helpers::mark_activity_item( value, you );
        }
        item &stored = here.add_item_unprocessed( here.get_bub( origin ), std::move( value ) );
        if( !stored.is_null() ) {
            products.emplace_back( map_cursor( origin ), &stored );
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
    const auto generation = you.activity.identity_generation();
    you.add_msg_if_player( m_neutral, _( "You harvest the plant." ) );
    get_event_bus().send<event_type::character_harvests_plant>(
        you.getID(), plot.raw(), seed_type, furniture, plant_count, seed_count );
    if( !lifetime || !context ) {
        return;
    }
    run_plant_lifecycle_event( "harvest", you, here, here.get_bub( plot ), seed_snapshot,
    stage, stage, {}, {
        { "plant_count", static_cast<double>( plant_count ) },
        { "seed_count", static_cast<double>( seed_count ) },
        { "actor_is_npc", you.is_npc() ? 1.0 : 0.0 }
    }, furniture );
    for( const item_location &product : products ) {
        if( !lifetime || !context || you.pos_abs() != origin ||
            you.activity.identity_generation() != generation ) {
            return;
        }
        if( product ) {
            item_location placed;
            here.transfer_item_or_charges( here.get_bub( origin ), product, item( *product ),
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
    const auto context = get_map().get_context_reference();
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
    const auto context = get_map().get_context_reference();
    const auto generation = you.activity.identity_generation();
    ret_val<void> can_fert = can_fertilize( you, tile, fertilizer );
    if( !lifetime || !context || you.activity.identity_generation() != generation ) {
        return;
    }
    if( !can_fert.success() ) {
        you.add_msg_if_player( m_info, can_fert.str() );
        return;
    }

    you.assign_activity( fertilize_plant_activity_actor( 10_seconds, tile, fertilizer ) );
}

itype_id iexamine::choose_fertilizer( Character &you, const std::string &pname,
                                      bool ask_player )
{
    std::optional<itype_id> fertilizer_selected = multi_farm_activity_actor::query_fertilizer( you );

    std::vector<item_location> f_inv = you.cache_get_items_with( flag_FERTILIZER );
    if( !fertilizer_selected ) {
        return itype_id();
    }

    if( ask_player ) {
        const std::string prompt_msg = string_format( _( "Fertilize the %s?" ), pname );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iexamine::choose_fertilizer", prompt_msg );
        if( ans ? !*ans : !query_yn( prompt_msg ) ) {
            return itype_id();
        }
    }

    return *fertilizer_selected;

}
void iexamine::aggie_plant( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.activity.identity_generation();
    if( !cata_mp::is_client_mode() ) {
        here.grow_plant( examp, &you );
    }
    if( !lifetime || !context || you.activity.identity_generation() != generation ) {
        return;
    }
    item *seed = get_seed_at( here, examp );
    if( !seed || !here.furn( examp )->plant ) {
        return;
    }
    const std::string pname = seed->get_plant_name();
    const bool can_harvest = is_plant_harvestable( here, examp );
    const bool can_fertilize = !is_plant_mature( here, examp ) &&
                               !is_plant_harvestable( here, examp ) &&
                               !is_plant_overgrown( here, examp ) && !is_plant_fertilized( *seed );
    const bool can_water = get_plant_max_water( here.furn( examp ).obj() ) > 0;
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::harvest );
    const std::string menu_title = string_format( _( "What to do with the %s?" ), pname );
    int ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        if( can_harvest ) {
            options.push_back( { 0, "harvest", _( "Harvest" ), true } );
        }
        if( can_fertilize ) {
            options.push_back( { 1, "fertilize", _( "Fertilize" ), true } );
        }
        if( can_water ) {
            options.push_back( { 2, "water", _( "Pour water" ), true } );
        }
        options.push_back( { 3, "cancel", _( "Cancel" ), true } );
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::aggie_plant", menu_title, options, true ) ) {
            for( const ccb::core::ui_prompt_option &opt : options ) {
                if( opt.enabled && opt.retval == *chosen ) {
                    ret = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist menu;
        menu.text = menu_title;
        if( can_harvest ) {
            menu.addentry( 0, true, 'h', _( "Harvest" ) );
        }
        if( can_fertilize ) {
            menu.addentry( 1, true, 'f', _( "Fertilize" ) );
        }
        if( can_water ) {
            menu.addentry( 2, true, 'w', _( "Pour water" ) );
        }
        menu.addentry( 3, true, 'q', _( "Cancel" ) );
        menu.query();
        ret = menu.ret;
    }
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
