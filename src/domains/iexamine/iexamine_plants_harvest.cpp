#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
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
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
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
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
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
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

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

static const itype_id itype_nectar( "nectar" );
static const quality_id qual_DIG( "DIG" );
static const trait_id trait_BEAK_HUM( "BEAK_HUM" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );
static const trait_id trait_PROBOSCIS( "PROBOSCIS" );

using ccb::internal::iexamine_split::query_pick;
using ccb::internal::iexamine_split::submit_farming_choice;

/**
 * If it's winter: show msg and return true. Otherwise return false
 */
static bool dead_plant( bool flower, Character &you, const tripoint_bub_ms &examp )
{
    if( season_of_year( you.world(), calendar::now( you.world() ) ) == WINTER ) {
        if( flower ) {
            you.add_msg_if_player( m_info, _( "This flower is dead.  You can't get it." ) );
        } else {
            you.add_msg_if_player( m_info, _( "This plant is dead.  You can't get it." ) );
        }

        iexamine::none( you, examp );
        return true;
    }

    return false;
}

/**
 * Helper method to see if player has traits, hunger and mouthwear for drinking nectar.
 */
bool iexamine_helper::can_drink_nectar( const Character &you )
{
    return ( you.has_active_mutation( trait_PROBOSCIS )  ||
             you.has_active_mutation( trait_BEAK_HUM ) ) &&
           ( you.get_hunger() > 0 ) && ( !ccb::domains::character::wearing_something_on( you,  bodypart_id( "mouth" ) ) );
}

/**
 * Consume Nectar. -15 hunger.
 */
bool iexamine_helper::drink_nectar( Character &you )
{
    if( can_drink_nectar( you ) ) {
        you.add_msg_if_player( _( "You drink some nectar." ) );
        item nectar( itype_nectar, calendar::now( you.world() ), 1 );
        you.assign_activity( consume_activity_actor( nectar ) );
        return true;
    }

    return false;
}

/**
 * Spawn an item after harvesting the plant
 */
void iexamine_helper::handle_harvest( Character &you, const itype_id &itemid, bool force_drop )
{
    map &here = target_map( you );
    item value( itemid );
    if( ccb::domains::items::has_temperature( value ) && you.world() != nullptr &&
        you.world()->weather() != nullptr ) {
        ccb::domains::items::set_item_temperature( value,
                you.world()->weather()->get_temperature( you.pos_bub() ) );
    }
    item &stored = ccb::domains::maps::add_item_unprocessed( here,  you.pos_bub(), std::move( value ) );
    if( !stored.is_null() ) {
        handle_harvest( you, item_location( map_cursor( here, you.pos_abs() ), &stored ), force_drop );
    }
}

void iexamine_helper::handle_harvest( Character &you, item_location source, bool force_drop )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = you.pos_abs();
    const auto generation = you.mind().activity.identity_generation();
    if( !source || source.where() != item_location::type::map || source.has_parent() ||
        source.pos_abs() != origin ) {
        return;
    }
    const bool self_care = you.is_harvest_self_care_goal();
    if( self_care && source->is_food() &&
        ( you.get_hunger() > 0 || ccb::domains::character::has_calorie_deficit( you ) ) &&
        ccb::domains::character::will_eat( you,  *source ).success() ) {
        // Consume a detached native value after debiting the published item.
        // Reentrant eating cannot rediscover the same portion on the ground.
        item portion( *source );
        const time_duration cost = ccb::domains::character::get_consume_time( you,  portion );
        source.remove_item();
        const trinary result = ccb::domains::character::consume( you,  portion );
        source = item_location();
        if( context && result != trinary::ALL ) {
            item &rest = ccb::domains::maps::add_item_unprocessed( here,  here.get_bub( origin ), std::move( portion ) );
            if( !rest.is_null() ) {
                source = item_location( map_cursor( here, origin ), &rest );
            }
        }
        if( !lifetime || !context ) {
            return;
        }
        if( result != trinary::NONE ) {
            you.mod_moves( -to_moves<int>( cost ) );
        }
    }
    if( !lifetime || !context || !source || you.pos_abs() != origin ||
        you.mind().activity.identity_generation() != generation ) {
        return;
    }
    const std::string name = source->tname();
    const bool collect = !force_drop && you.can_pickVolume( *source, true ) &&
                         ccb::domains::character::can_pickWeight( you,  *source, self_care );
    if( collect ) {
        ccb::domains::character::transfer_item_to_inventory( you,  source, item( *source ) );
    }
    if( !lifetime || !context || you.pos_abs() != origin ||
        you.mind().activity.identity_generation() != generation ) {
        return;
    }
    if( source ) {
        ccb::domains::maps::settle_item_on_ground( here,  here.get_bub( origin ), source, &you );
        if( lifetime && context ) {
            you.add_msg_if_player( _( "You harvest and drop: %s." ), name );
            you.add_msg_if_npc( _( "<npcname> harvests and drops: %s." ), name );
        }
    } else {
        you.add_msg_if_player( _( "You harvest: %s." ), name );
        you.add_msg_if_npc( _( "<npcname> harvests: %s." ), name );
    }
}

namespace
{
void query_special_flower( Character &who, const tripoint_bub_ms &position )
{
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    farming_command choice = capture_farming_command( who, here, here.get_abs( position ),
                             farming_action::flower );
    const furn_t &flower = here.furn( position ).obj();
    const bool marloss = flower.has_examine( iexamine::flower_marloss );
    const bool dahlia = flower.has_examine( iexamine::flower_dahlia );
    if( !marloss && dead_plant( true, who, position ) ) {
        return;
    }
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    if( marloss && season_of_year( wr, calendar::now( wr ) ) == WINTER &&
        !ccb::internal::iexamine_split::has_choice_answer( who.world(), "iexamine::flower_drink" ) &&
        !ccb::internal::iexamine_split::has_choice_answer( who.world(), "iexamine::flower_pick" ) ) {
        who.add_msg_if_player( m_info, _( "This flower is still alive, despite the harsh conditions…" ) );
    }
    const std::string name = here.furnname( position );
    choice.drink = !flower.has_examine( iexamine::flower_cactus ) &&
                   iexamine_helper::can_drink_nectar( who );
    if( choice.drink && !dahlia &&
        who.world() != nullptr && &who == &who.world()->player() ) {
        const std::string drink_prompt = string_format(
                                             marloss ? _( "You feel out of place as you explore the %s. Drink?" ) :
                                             _( "You feel woozy as you explore the %s. Drink?" ), name );
        const std::optional<bool> drink_ans = ccb::internal::iexamine_split::query_confirm(
                who.world(), "iexamine::flower_drink", drink_prompt );
        if( !drink_ans || !*drink_ans ) {
            return;
        }
    }
    if( !lifetime || !context ) {
        return;
    }
    if( dahlia && choice.drink ) {
        choice.pick = false;
    } else if( who.world() != nullptr && &who == &who.world()->player() ) {
        const bool missing_roots = dahlia && !who.has_quality( qual_DIG ) &&
                                   !who.has_trait( trait_BURROW ) && !who.has_trait( trait_BURROWLARGE );
        const std::string pick_prompt = string_format(
                                            missing_roots ?
                                            _( "You don't have a digging tool to dig up roots.  Pick %s anyway?" ) :
                                            _( "Pick %s?" ), name );
        const std::optional<bool> pick_ans = ccb::internal::iexamine_split::query_confirm(
                who.world(), "iexamine::flower_pick", pick_prompt );
        if( !pick_ans ) {
            return;
        }
        choice.pick = *pick_ans;
    }
    if( !lifetime || !context ) {
        return;
    }
    if( choice.pick || choice.drink ) {
        submit_farming_choice( who, choice );
    } else {
        iexamine::none( who, position );
    }
}
} // namespace

void iexamine::flower_poppy( Character &you, const tripoint_bub_ms &examp )
{
    query_special_flower( you, examp );
}

void iexamine::flower_cactus( Character &you, const tripoint_bub_ms &examp )
{
    query_special_flower( you, examp );
}

void iexamine::flower_dahlia( Character &you, const tripoint_bub_ms &examp )
{
    query_special_flower( you, examp );
}

namespace
{
void query_gathering( Character &who, const tripoint_bub_ms &position, bool automatic )
{
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const farming_command choice = capture_farming_command( who, here,
        here.get_abs( position ), farming_action::gather );
    if( !automatic && !query_pick( who, position ) ) {
        return;
    }
    if( lifetime && context ) {
        submit_farming_choice( who, choice );
    }
}
} // namespace

void iexamine::harvest_furn_nectar( Character &you, const tripoint_bub_ms &examp )
{
    bool auto_forage = options_manager::get_option<bool>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FEATURES" ) &&
                       options_manager::get_option<std::string>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FORAGING" ) == "all";
    query_gathering( you, examp, auto_forage );
}

void iexamine::harvest_furn( Character &you, const tripoint_bub_ms &examp )
{
    bool auto_forage = options_manager::get_option<bool>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FEATURES" ) &&
                       options_manager::get_option<std::string>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FORAGING" ) == "all";
    query_gathering( you, examp, auto_forage );
}

void iexamine::harvest_ter_nectar( Character &you, const tripoint_bub_ms &examp )
{
    bool auto_forage = options_manager::get_option<bool>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FEATURES" ) &&
                       ( options_manager::get_option<std::string>(
                             you.world() != nullptr ? you.world()->options() : nullptr,
                             "AUTO_FORAGING" ) == "all" ||
                         options_manager::get_option<std::string>(
                             you.world() != nullptr ? you.world()->options() : nullptr,
                             "AUTO_FORAGING" ) == "bushes" ||
                         options_manager::get_option<std::string>(
                             you.world() != nullptr ? you.world()->options() : nullptr,
                             "AUTO_FORAGING" ) == "trees" );
    query_gathering( you, examp, auto_forage );
}

void iexamine::harvest_ter( Character &you, const tripoint_bub_ms &examp )
{
    bool auto_forage = options_manager::get_option<bool>(
                           you.world() != nullptr ? you.world()->options() : nullptr,
                           "AUTO_FEATURES" ) &&
                       ( options_manager::get_option<std::string>(
                             you.world() != nullptr ? you.world()->options() : nullptr,
                             "AUTO_FORAGING" ) == "all" ||
                         options_manager::get_option<std::string>(
                             you.world() != nullptr ? you.world()->options() : nullptr,
                             "AUTO_FORAGING" ) == "trees" );
    query_gathering( you, examp, auto_forage );
}

void iexamine::fertilize_terrain( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    if( !here.ter( examp )->terrain_growth ) {
        return;
    }
    if( you.world() == nullptr || you.world()->mp_hooks() == nullptr ||
        !you.world()->mp_hooks()->is_client_mode( *you.world() ) ) {
        const auto generation = you.mind().activity.identity_generation();
        const ret_val<void> eligible = multi_farm_activity_actor::can_fertilize( you, examp );
        if( !lifetime || !context || you.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( !eligible.success() ) {
            you.add_msg_if_player( m_info, eligible.str() );
            return;
        }
    }
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::fertilize );
    choice.material = choose_fertilizer( you, here.ter( examp )->name(), true );
    if( lifetime && context && !choice.material.is_empty() ) {
        submit_farming_choice( you, choice );
    }
}

void iexamine::harvested_plant( Character &you, const tripoint_bub_ms &examp )
{
    if( target_map( you ).ter( examp )->fruit_climate ) {
        you.add_msg_if_player( m_info, _( "There is no ripe fruit on this plant." ) );
    } else {
        you.add_msg_if_player( m_info, _( "Nothing can be harvested from this plant in current season." ) );
    }
    iexamine::none( you, examp );
}

void iexamine::flower_marloss( Character &you, const tripoint_bub_ms &examp )
{
    query_special_flower( you, examp );
}

/**
 * Remove furniture. Add spore effect.
 */
void iexamine::fungus( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    submit_farming_choice( you, capture_farming_command( you, here, here.get_abs( examp ),
            farming_action::fungus ) );
}
