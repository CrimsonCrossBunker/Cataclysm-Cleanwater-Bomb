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

#include "sim/prompts/iexamine_prompt_port.h"

#include "activity_actor_definitions.h"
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
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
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
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_enums.h"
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
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"

/**
 * Nothing player can interact with here.
 */
void iexamine::none( Character &p, const tripoint_bub_ms &examp )
{
    if( p.world() != nullptr && p.world()->active_map_context() != nullptr ) {
        map &here = p.world()->current_map();
        ccb::sim::messages::push( p.world(),  _( "That is a %s." ), here.name( examp ) );
    }
}

bool iexamine::always_false( const map &/*here*/, const tripoint_bub_ms &/*examp*/ )
{
    return false;
}

bool iexamine::always_false( const tripoint_bub_ms &/*examp*/ )
{
    return false;
}

bool iexamine::false_and_debugmsg( const map &here, const tripoint_bub_ms &examp )
{
    debugmsg( "Called false_and_debugmsg on %s - was a terrain with an actor configured incorrectly?",
              here.tername( examp ) );
    return false;
}

// WAVE2-CROSS-SHARD: pending src/mapdata.cpp:849,865,938 / src/action.cpp:701,707 (Shard D)
bool iexamine::false_and_debugmsg( const tripoint_bub_ms &examp )
{
    return false_and_debugmsg( g->runtime().current_map(), examp );
}

bool iexamine::always_true( const map &/*here*/, const tripoint_bub_ms &/*examp*/ )
{
    return true;
}

bool iexamine::always_true( const tripoint_bub_ms &/*examp*/ )
{
    return true;
}

namespace
{
bool harvestable_now_at( const map &here, const tripoint_bub_ms &examp )
{
    const harvest_id hid = ccb::domains::maps::get_harvest( here, examp );
    return !hid->is_null() && !hid->empty();
}
} // namespace

bool iexamine::harvestable_now( const map &here, const tripoint_bub_ms &examp )
{
    return harvestable_now_at( here, examp );
}

// WAVE2-CROSS-SHARD: pending src/mapdata.cpp:849,865,938 / src/action.cpp:701,707 (Shard D)
bool iexamine::harvestable_now( const tripoint_bub_ms &examp )
{
    return harvestable_now_at( g->runtime().current_map(), examp );
}

static void examine_vending_machine( Character &you, const tripoint_bub_ms &examp )
{
    ccb::sim::prompts::run_vending_ui(
        you, ccb::protocol::world_coord{ examp.x(), examp.y(), examp.z() } );
}

void iexamine::invalid( Character &you, const tripoint_bub_ms &examp )
{
    if( you.world() != nullptr && you.world()->active_map_context() != nullptr ) {
        const map &here = you.world()->current_map();
        debugmsg( "Called invalid iexamine function on %s!", here.tername( examp ) );
    } else {
        debugmsg( "Called invalid iexamine function!" );
    }
}

std::optional<iexamine_functions> find_iexamine_functions( const std::string &function_name )
{
    struct function_data {
        translation name;
        iexamine_examine_function function;
    };

    static const std::map<std::string, function_data> function_map = {{
            { "none", { no_translation( "none" ), &iexamine::none } },
            { "deployed_furniture", { to_translation( "Take down or deploy furniture" ), &iexamine::deployed_furniture } },
            { "cvdmachine", { to_translation( "Use CVD machine" ), &iexamine::cvdmachine } },
            { "iso_recycler", { to_translation( "Use recycler" ), &iexamine::iso_recycler } },
            { "change_appearance", { to_translation( "Change your appearance" ), &iexamine::change_appearance } },
            { "genemill", { to_translation( "Use genemill" ), &iexamine::genemill } },
            { "nanofab", { to_translation( "Use nanofab" ), &iexamine::nanofab } },
            { "nanoforge", { to_translation( "Use nanoforge" ), &iexamine::nanoforge } },
            { "gaspump", { to_translation( "Use gas pump" ), &iexamine::gaspump } },
            { "atm", { to_translation( "Use ATM" ), &iexamine::atm } },
            { "vending", { to_translation( "Use vending machine" ), &examine_vending_machine } },
            { "elevator", { to_translation( "Use elevator" ), &iexamine::elevator } },
            { "controls_gate", { to_translation( "Use control gate" ), &iexamine::controls_gate } },
            { "cardreader_robofac", { to_translation( "Use card reader" ), &iexamine::cardreader_robofac } },
            { "cardreader_fp", { to_translation( "Use card reader" ), &iexamine::cardreader_foodplace } },
            { "intercom", { to_translation( "Use intercom" ), &iexamine::intercom } },
            { "intercom_balthazar", { to_translation( "Use intercom" ), &iexamine::intercom_balthazar } },
            { "rubble", { to_translation( "Clear rubble" ), &iexamine::rubble } },
            { "chainfence", { to_translation( "Hop over" ), &iexamine::chainfence } },
            { "bars", { to_translation( "Try to slip through the bars" ), &iexamine::bars } },
            { "portable_structure", { to_translation( "Take down" ), &iexamine::portable_structure } },
            { "pit", { to_translation( "Cover the pit" ), &iexamine::pit } },
            { "pit_covered", { to_translation( "Uncover the pit" ), &iexamine::pit_covered } },
            { "thin_ice", { to_translation( "Check the thickness of ice" ), &iexamine::thin_ice } },
            { "safe", { to_translation( "Attempt to crack a safe" ), &iexamine::safe } },
            { "bulletin_board", { to_translation( "Arrange tasks of faction camp" ), &iexamine::bulletin_board } },
            { "pedestal_wyrm", { to_translation( "Interact with pedestal" ), &iexamine::pedestal_wyrm } },
            { "pedestal_temple", { to_translation( "Interact with pedestal" ), &iexamine::pedestal_temple } },
            { "door_peephole", { to_translation( "Use a peephole" ), &iexamine::door_peephole } },
            { "fswitch", { to_translation( "Flip the switch" ), &iexamine::fswitch } },
            { "flower_poppy", { to_translation( "Pick the poppy" ), &iexamine::flower_poppy } },
            { "flower_cactus", { to_translation( "Pick the cactus" ), &iexamine::flower_cactus } },
            { "fungus", { to_translation( "Touch the fungus" ), &iexamine::fungus } },
            { "flower_dahlia", { to_translation( "Check the dahlia" ), &iexamine::flower_dahlia } },
            { "flower_marloss", { to_translation( "Pick the marloss flower" ), &iexamine::flower_marloss } },
            { "dirtmound", { to_translation( "Plant seeds" ), &iexamine::dirtmound } },
            { "aggie_plant", { to_translation( "Harvest plants" ), &iexamine::aggie_plant } },
            { "fvat_empty", { to_translation( "Use fermenting vat (empty)" ), &iexamine::fvat_empty } },
            { "fvat_full", { to_translation( "Use fermenting vat (full)" ), &iexamine::fvat_full } },
            { "compost_empty", { to_translation( "Use composter (empty)" ), &iexamine::compost_empty } },
            { "compost_full", { to_translation( "Use composter (full)" ), &iexamine::compost_full } },
            { "keg", { to_translation( "Use keg" ), &iexamine::keg } },
            { "harvest_furn_nectar", { to_translation( "Harvest nectar" ), &iexamine::harvest_furn_nectar } },
            { "harvest_furn", { to_translation( "Harvest" ), &iexamine::harvest_furn } },
            { "harvest_ter_nectar", { to_translation( "Harvest nectar" ), &iexamine::harvest_ter_nectar } },
            { "harvest_ter", { to_translation( "Harvest" ), &iexamine::harvest_ter } },
            { "fertilize_terrain", { to_translation( "Fertilize" ), &iexamine::fertilize_terrain } },
            { "clear_overgrown", { to_translation( "Clear overgrown plants" ), &iexamine::clear_overgrown } },
            { "harvest_plant_ex", { to_translation( "Harvest" ), &iexamine::harvest_plant_ex } },
            { "harvested_plant", { to_translation( "Harvest" ), &iexamine::harvested_plant } },
            { "shrub_marloss", { to_translation( "Pick marloss bush" ), &iexamine::shrub_marloss } },
            { "translocator", { to_translation( "Use translocator" ), &iexamine::translocator } },
            { "tree_marloss", { to_translation( "Pick marloss tree" ), &iexamine::tree_marloss } },
            { "tree_hickory", { to_translation( "Pick hickory tree" ), &iexamine::tree_hickory } },
            { "tree_maple", { to_translation( "Tap the maple tree" ), &iexamine::tree_maple } },
            { "tree_maple_tapped", { to_translation( "Harvest maple sap" ), &iexamine::tree_maple_tapped } },
            { "shrub_wildveggies", { to_translation( "Harvest wild veggies" ), &iexamine::shrub_wildveggies } },
            { "water_source", { to_translation( "Use provided liquid" ), &iexamine::water_source } },
            { "finite_water_source", { to_translation( "Use provided liquid" ), &iexamine::finite_water_source } },
            { "reload_furniture", { to_translation( "Reload" ), &iexamine::reload_furniture } },
            { "curtains", { to_translation( "Use curtains" ), &iexamine::curtains } },
            { "sign", { to_translation( "Read sign" ), &iexamine::sign } },
            { "pay_gas", { to_translation( "Pay for fuel" ), &iexamine::pay_gas } },
            { "gunsafe_el", { to_translation( "Try to hack e-safe" ), &iexamine::gunsafe_el } },
            { "locked_object", { to_translation( "Try to open" ), &iexamine::locked_object } },
            { "locked_object_pickable", { to_translation( "Try to lockpick" ), &iexamine::locked_object_pickable } },
            { "kiln_empty", { to_translation( "Use kiln (empty)" ), &iexamine::kiln_empty } },
            { "kiln_full", { to_translation( "Use kiln (full)" ), &iexamine::kiln_full } },
            { "stook_empty", { to_translation( "Use stook" ), &iexamine::stook_empty } },
            { "stook_full", { to_translation( "Use stook" ), &iexamine::stook_full } },
            { "arcfurnace_empty", { to_translation( "Use arc furnace (empty)" ), &iexamine::arcfurnace_empty } },
            { "arcfurnace_full", { to_translation( "Use arc furnace (full)" ), &iexamine::arcfurnace_full } },
            { "autoclave_empty", { to_translation( "Use autoclave (empty)" ), &iexamine::autoclave_empty } },
            { "autoclave_full", { to_translation( "Use autoclave (full)" ), &iexamine::autoclave_full } },
            { "fireplace", { to_translation( "Set some fire" ), &iexamine::fireplace } },
            { "ledge", { to_translation( "Check the ledge" ), &iexamine::ledge } },
            { "autodoc", { to_translation( "Use autodoc" ), &iexamine::autodoc } },
            { "quern_examine", { to_translation( "Use quern" ), &iexamine::quern_examine } },
            { "smoker_options", { to_translation( "Use smoker" ), &iexamine::smoker_options } },
            { "open_safe", { to_translation( "Open the safe" ), &iexamine::open_safe } },
            { "workbench", { to_translation( "Craft something" ), &iexamine::workbench } },
            { "workout", { to_translation( "Workout" ), &iexamine::workout } },
            { "invalid", { no_translation( "invalid" ), &iexamine::invalid } },
        }
    };

    static const std::set<std::string> harvestable_functions = {
        "harvest_furn_nectar",
        "harvest_furn",
        "harvest_ter_nectar",
        "harvest_ter",
        "harvest_plant",
    };

    auto iter = function_map.find( function_name );
    if( iter != function_map.end() ) {
        function_data func = iter->second;
        if( function_name == "none" ) {
            return iexamine_functions{&iexamine::always_false, func.function, func.name, &iexamine::always_false};
        } else if( function_name == "invalid" ) {
            return iexamine_functions{&iexamine::false_and_debugmsg, func.function, func.name, &iexamine::false_and_debugmsg};
        } else if( harvestable_functions.find( function_name ) != harvestable_functions.end() ) {
            return iexamine_functions{&iexamine::harvestable_now, func.function, func.name, &iexamine::harvestable_now};
        } else {
            return iexamine_functions{&iexamine::always_true, func.function, func.name, &iexamine::always_true};
        }
    }

    return std::nullopt;
}

iexamine_functions iexamine_functions_from_string( const std::string &function_name )
{
    if( auto functions = find_iexamine_functions( function_name ) ) {
        return *functions;
    }
    debugmsg( "Could not find an iexamine function matching '%s'!", function_name );
    return iexamine_functions{&iexamine::always_false, &iexamine::none, no_translation( "invalid" ), &iexamine::always_false };
}
