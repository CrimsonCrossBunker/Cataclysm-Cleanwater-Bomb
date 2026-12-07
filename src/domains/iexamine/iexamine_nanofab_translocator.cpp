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
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/player_session_state.h"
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
#include "protocol/command.h"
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
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "sim/world/world_runtime.h"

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

static const itype_id itype_nanomaterial( "nanomaterial" );
static const requirement_id requirement_data_superalloy_forge( "superalloy_forge" );

/**
 * TEMPLATE FABRICATORS
 * Generate items from found blueprints.
 */
void iexamine::nanofab( Character &you, const tripoint_bub_ms &examp )
{
    bool table_exists = false;
    std::list<item_location> on_table;
    item_location nanofab_template;
    tripoint_bub_ms spawn_point;
    map &here = target_map( you );
    std::set<itype_id> allowed_template = here.ter( examp )->allowed_template_id;
    for( const tripoint_bub_ms &valid_location : here.points_in_radius( examp, 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_NANOFAB_TABLE, valid_location ) ) {
            spawn_point = valid_location;
            table_exists = true;
            on_table = here.items_with( valid_location, [&]( const item & it ) {
                return it.has_flag( flag_NANOFAB_REPAIR );
            } );
            break;
        }
    }
    if( !table_exists ) {
        return;
    }

    item new_item;
    requirement_data reqs;

    // If there is something on the table that can be repaired suggest to repair that instead of printing something new
    if( !on_table.empty() ) {
        new_item = item( on_table.front()->typeId(), calendar::now( you.world() ) );
        int damage = on_table.front()->damage_level();
        if( damage <= 0 ) {
            const std::string msg = string_format(
                                        _( "FABRICATOR COMPLIANT ITEM %s DETECTED, BUT NOT DAMAGED REMOVE WORKING ITEM FROM FABRICATOR" ),
                                        new_item.display_name() );
            ccb::sim::messages::push( you.world(), m_info, "%s", msg );
            sounds::sound( you.world(), spawn_point, 10, sounds::sound_t::speech,
                           _( "REMOVE WORKING ITEM FROM FABRICATOR." ), true );
            return;
        }

        if( !on_table.front()->empty() ) {
            const std::string msg = string_format(
                                        _( "ITEM %s DETECTED, CONTENTS OF ITEM WILL BE DESTROYED BY FABRICATOR PLEASE EMPTY ITEM AND RETURN" ),
                                        new_item.display_name() );
            ccb::sim::messages::push( you.world(), m_info, "%s", msg );
            sounds::sound( you.world(), spawn_point, 10, sounds::sound_t::speech,
                           _( "PLEASE EMPTY ITEM AND RETURN." ), true );
            return;
        }

        if( !ccb::internal::iexamine_split::has_choice_answer(
                you.world(), "iexamine::nanofab_repair" ) ) {
            sounds::sound( you.world(), spawn_point, 10, sounds::sound_t::speech,
                           _( "REPAIR INTEGRITY DAMAGE?" ), true );
        }
        const std::string repair_prompt = string_format(
                                              _( "FABRICATOR COMPLIANT ITEM %s DETECTED, REPAIR INTEGRITY DAMAGE?" ),
                                              new_item.display_name() );
        const std::optional<bool> repair_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::nanofab_repair", repair_prompt );
        if( !repair_ans || !*repair_ans ) {
            return;
        }

        // multiplier for the item being not completely destroyed
        float dam_mult = .05f * damage;

        int qty = std::max( 1, static_cast<int>( dam_mult * new_item.volume() / 250_ml ) );
        std::vector<std::vector<item_comp>> requirement_comp_vector;
        std::vector<std::vector<quality_requirement>> quality_comp_vector;
        std::vector<std::vector<tool_comp>> tool_comp_vector;
        std::vector<item_comp> nano_req = { item_comp( itype_nanomaterial, 5 * qty ) };
        requirement_comp_vector.push_back( nano_req );
        std::vector<item_comp> item_req = { item_comp( on_table.front()->typeId(), 1 ) };
        requirement_comp_vector.push_back( item_req );
        reqs = requirement_data( tool_comp_vector, quality_comp_vector, requirement_comp_vector );
    } else {
        //Create a list of the names of all acceptable templates.
        std::set<std::string> templatenames;
        for( const itype_id &id : allowed_template ) {
            templatenames.insert( id->nname( 1 ) );
        }
        std::string name_list = enumerate_as_string( templatenames );

        //Template selection
        nanofab_template = ccb::internal::iexamine_split::query_nearby_or_inv_item(
                               you, here, "iexamine::nanofab_template",
                               _( "Introduce a compatible template." ), pickup_range,
                               _( "You don't have any usable templates.\n\nCompatible templates are: " ) + name_list,
        [&]( const item_location & cand ) {
            return std::any_of( allowed_template.begin(), allowed_template.end(),
            [&cand]( const itype_id itid ) {
                return cand->typeId() == itid;
            } );
        } );

        if( !nanofab_template ) {
            return;
        }

        //TODO: Allow variables to be cata_variant ids
        new_item = item( itype_id( nanofab_template->get_var( "NANOFAB_ITEM_ID" ) ),
                         calendar::now( you.world() ) );
        int qty = std::max( 1, new_item.volume() / 250_ml );
        reqs = *nanofab_template->type->template_requirements * qty;
    }

    // either way the new item should have the nanofabricator flag
    if( !new_item.has_flag( flag_NANOFAB_REPAIR ) ) {
        new_item.set_flag( flag_NANOFAB_REPAIR );
    }

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        ccb::sim::messages::push( you.world(), m_info, "%s", missing );
        return;
    }

    // Consume materials
    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        ccb::domains::character::consume_tools( you,  e );
    }
    you.invalidate_crafting_inventory();

    if( new_item.is_armor() && new_item.has_flag( flag_VARSIZE ) ) {
        new_item.set_flag( flag_FIT );
    }

    here.add_item_or_charges( spawn_point, new_item );

    // if this template is single use
    // also check if the template exists at all
    if( nanofab_template && nanofab_template->has_flag( flag_NANOFAB_TEMPLATE_SINGLE_USE ) ) {
        nanofab_template.remove_item();
    }
}

/**
 * UI FOR LAB_FINALE SUPERALLOY FORGE.
 */
void iexamine::nanoforge( Character &you, const tripoint_bub_ms &examp )
{
    const std::string forge_prompt =
        _( "Use the superalloy forge?  Requires 4 any small steel sheets and 5 nanomaterial canisters." );
    const std::optional<bool> forge_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::nanoforge_use", forge_prompt );
    if( !forge_ans ) {
        return;
    }
    if( !*forge_ans ) {
        none( you, examp );
        return;
    }

    bool table_exists = false;
    tripoint_bub_ms spawn_point;
    map &here = target_map( you );
    for( const auto &valid_location : here.points_in_radius( examp, 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_NANOFORGE_TABLE, valid_location ) ) {
            spawn_point = valid_location;
            table_exists = true;
            break;
        }
    }
    if( !table_exists ) {
        return;
    }

    std::vector<std::string> recipe_ids;
    recipe_ids.emplace_back( "alloy_sheet" );

    if( recipe_ids.empty() ) {
        return;
    }

    std::string chosen_recipe = recipe_ids.front();

    if( chosen_recipe.empty() ) {
        return;
    }

    item new_item( itype_id( chosen_recipe ), calendar::now( you.world() ) );

    const int qty = 1;
    requirement_data reqs = *requirement_data_superalloy_forge * qty;

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        ccb::sim::messages::push( you.world(), m_info, "%s", missing );
        return;
    }

    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        ccb::domains::character::consume_tools( you,  e );
    }
    you.invalidate_crafting_inventory();

    here.add_item_or_charges( spawn_point, new_item );
}

/// @brief Use "gas pump."
/// @details Will pump any liquids on tile.
void iexamine::gaspump( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const std::string prompt_msg = string_format( _( "Use the %s?" ), here.tername( examp ) );
    const std::optional<bool> pump_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::gaspump_use", prompt_msg );
    if( !pump_ans ) {
        return;
    }
    if( !*pump_ans ) {
        none( you, examp );
        return;
    }

    map_stack items = here.i_at( examp );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            /// @note \EFFECT_DEX decreases chance of spilling gas from a pump
            if( ccb::sim::random::chance( you.world(),  10 + you.get_dex() ) ) {
                ccb::sim::messages::push( you.world(),  m_bad, _( "You accidentally spill the %s." ),
                                          item_it->type_name() );
                static const auto max_spill_volume = units::from_liter( 1 );
                const int max_spill_charges = std::max( 1, ccb::domains::items::charges_per_volume( *(item_it),  max_spill_volume ) );
                /// @note \EFFECT_DEX decreases amount of gas spilled, if gas is spilled from pump
                const int qty = ccb::sim::random::range( you.world(),  1, max_spill_charges * 8.0 / std::max( 1,
                                you.get_dex() ) );

                item spill = item_it->split( qty );
                if( spill.is_null() ) {
                    here.add_item_or_charges( you.pos_bub(), *item_it );
                    items.erase( item_it );
                } else {
                    here.add_item_or_charges( you.pos_bub(), spill );
                }

            } else {
                item_location loc( map_cursor( here, examp ), &*item_it );
                liquid_handler::handle_liquid( loc, nullptr, 1 );
            }
            return;
        }
    }
    ccb::sim::messages::push( you.world(),  m_info, _( "Out of order." ) );
}

void iexamine::translocator( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );

    const tripoint_abs_omt omt_loc( coords::project_to<coords::omt>( here.get_abs( examp ) ) );
    if( you.world() == nullptr ) {
        return;
    }
    Character &player_character = you.world()->u();
    teleporter_list &translocators = ccb::domains::character::translocators( player_character );
    const bool activated = translocators.knows_translocator( omt_loc );

    if( here.has_flag_furn( ter_furn_flag::TFLAG_TRANSLOCATOR_GREATER, examp ) ) {
        const std::string opt_teleport = _( "Translocate" );
        const std::string opt_adjust = _( "Adjust activation status" );
        std::vector<ccb::protocol::ChoiceOption> prompt_options = {
            { "teleport", opt_teleport, true },
            { "adjust_activation", opt_adjust, true },
        };
        const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                       you.world(), "iexamine::translocator", _( "Translocator" ),
                                       std::move( prompt_options ), true );
        if( chosen == "teleport" ) {
            if( &you != &you.world()->player() ) {
                return;
            }
            you.translocate( { you.pos_bub() } );
        } else if( chosen == "adjust_activation" ) {
            if( !activated ) {
                translocators.activate_teleporter( omt_loc, examp );
                ccb::sim::messages::push( you.world(),  m_info, _( "Translocator gate active." ) );
            } else {
                const std::string prompt_msg = _( "Do you want to deactivate this active Translocator?" );
                const std::optional<bool> deact_ans = ccb::internal::iexamine_split::query_confirm(
                        you.world(), "iexamine::translocator_deactivate", prompt_msg );
                if( deact_ans && *deact_ans ) {
                    translocators.deactivate_teleporter( omt_loc, examp );
                }
            }
        } else {
            return;
        }
    } else {
        if( !activated ) {
            translocators.activate_teleporter( omt_loc, examp );
            ccb::sim::messages::push( you.world(),  m_info, _( "Translocator gate active." ) );
        } else {
            const std::string prompt_msg = _( "Do you want to deactivate this active Translocator?" );
            const std::optional<bool> deact_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::translocator_deactivate", prompt_msg );
            if( deact_ans && *deact_ans ) {
                translocators.deactivate_teleporter( omt_loc, examp );
            }
        }
    }
}
