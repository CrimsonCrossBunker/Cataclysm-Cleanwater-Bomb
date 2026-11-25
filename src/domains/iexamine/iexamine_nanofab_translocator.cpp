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
#include "activity_handlers.h"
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
    map &here = get_map();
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
        new_item = item( on_table.front()->typeId(), calendar::turn );
        int damage = on_table.front()->damage_level();
        if( damage <= 0 ) {
            const std::string msg = string_format(
                                        _( "FABRICATOR COMPLIANT ITEM %s DETECTED, BUT NOT DAMAGED REMOVE WORKING ITEM FROM FABRICATOR" ),
                                        new_item.display_name() );
            if( !ccb::core::try_headless_notify_popup( "iexamine::nanofab_not_damaged", msg ) ) {
                popup( "%s", msg );
            } else {
                add_msg( m_info, "%s", msg );
            }
            sounds::sound( spawn_point, 10, sounds::sound_t::speech,
                           _( "REMOVE WORKING ITEM FROM FABRICATOR." ), true );
            return;
        }

        if( !on_table.front()->empty() ) {
            const std::string msg = string_format(
                                        _( "ITEM %s DETECTED, CONTENTS OF ITEM WILL BE DESTROYED BY FABRICATOR PLEASE EMPTY ITEM AND RETURN" ),
                                        new_item.display_name() );
            if( !ccb::core::try_headless_notify_popup( "iexamine::nanofab_not_empty", msg ) ) {
                popup( "%s", msg );
            } else {
                add_msg( m_info, "%s", msg );
            }
            sounds::sound( spawn_point, 10, sounds::sound_t::speech,
                           _( "PLEASE EMPTY ITEM AND RETURN." ), true );
            return;
        }

        sounds::sound( spawn_point, 10, sounds::sound_t::speech,
                       _( "REPAIR INTEGRITY DAMAGE?" ), true );
        const std::string repair_prompt = string_format(
                                              _( "FABRICATOR COMPLIANT ITEM %s DETECTED, REPAIR INTEGRITY DAMAGE?" ),
                                              new_item.display_name() );
        const std::optional<bool> repair_ans = ccb::core::try_headless_confirm_yn(
                "iexamine::nanofab_repair", repair_prompt );
        if( repair_ans ? !*repair_ans : !query_yn( repair_prompt ) ) {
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
        nanofab_template = g->inv_map_splice( [&]( const item & e ) {
            return  std::any_of( allowed_template.begin(), allowed_template.end(),
            [&e]( const itype_id itid ) {
                return e.typeId() == itid;
            } );
        }, _( "Introduce a compatible template." ), pickup_range,
        _( "You don't have any usable templates.\n\nCompatible templates are: " ) + name_list );

        if( !nanofab_template ) {
            return;
        }

        //TODO: Allow variables to be cata_variant ids
        new_item = item( itype_id( nanofab_template->get_var( "NANOFAB_ITEM_ID" ) ), calendar::turn );
        int qty = std::max( 1, new_item.volume() / 250_ml );
        reqs = *nanofab_template->type->template_requirements * qty;
    }

    // either way the new item should have the nanofabricator flag
    if( !new_item.has_flag( flag_NANOFAB_REPAIR ) ) {
        new_item.set_flag( flag_NANOFAB_REPAIR );
    }

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        if( !ccb::core::try_headless_notify_popup( "iexamine::nanofab_missing", missing ) ) {
            popup( "%s", missing );
        } else {
            add_msg( m_info, "%s", missing );
        }
        return;
    }

    // Consume materials
    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        you.consume_tools( e );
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
    const std::optional<bool> forge_ans = ccb::core::try_headless_confirm_yn(
            "iexamine::nanoforge_use", forge_prompt );
    if( forge_ans ? !*forge_ans : !query_yn( forge_prompt ) ) {
        none( you, examp );
        return;
    }

    bool table_exists = false;
    tripoint_bub_ms spawn_point;
    map &here = get_map();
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

    item new_item( itype_id( chosen_recipe ), calendar::turn );

    const int qty = 1;
    requirement_data reqs = *requirement_data_superalloy_forge * qty;

    if( !reqs.can_make_with_inventory( &you, you.crafting_inventory(), is_crafting_component ) ) {
        const std::string missing = reqs.list_missing();
        if( !ccb::core::try_headless_notify_popup( "iexamine::nanoforge_missing", missing ) ) {
            popup( "%s", missing );
        } else {
            add_msg( m_info, "%s", missing );
        }
        return;
    }

    for( const auto &e : reqs.get_components() ) {
        you.consume_items( e, 1, is_crafting_component );
    }
    for( const auto &e : reqs.get_tools() ) {
        you.consume_tools( e );
    }
    you.invalidate_crafting_inventory();

    here.add_item_or_charges( spawn_point, new_item );
}

/// @brief Use "gas pump."
/// @details Will pump any liquids on tile.
void iexamine::gaspump( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const std::string prompt_msg = string_format( _( "Use the %s?" ), here.tername( examp ) );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::gaspump_use", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
        none( you, examp );
        return;
    }

    map_stack items = here.i_at( examp );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            /// @note \EFFECT_DEX decreases chance of spilling gas from a pump
            if( one_in( 10 + you.get_dex() ) ) {
                add_msg( m_bad, _( "You accidentally spill the %s." ), item_it->type_name() );
                static const auto max_spill_volume = units::from_liter( 1 );
                const int max_spill_charges = std::max( 1, item_it->charges_per_volume( max_spill_volume ) );
                /// @note \EFFECT_DEX decreases amount of gas spilled, if gas is spilled from pump
                const int qty = rng( 1, max_spill_charges * 8.0 / std::max( 1, you.get_dex() ) );

                item spill = item_it->split( qty );
                if( spill.is_null() ) {
                    here.add_item_or_charges( you.pos_bub(), *item_it );
                    items.erase( item_it );
                } else {
                    here.add_item_or_charges( you.pos_bub(), spill );
                }

            } else {
                item_location loc( map_cursor( examp ), &*item_it );
                liquid_handler::handle_liquid( loc, nullptr, 1 );
            }
            return;
        }
    }
    add_msg( m_info, _( "Out of order." ) );
}

void iexamine::translocator( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();

    const tripoint_abs_omt omt_loc( coords::project_to<coords::omt>( here.get_abs( examp ) ) );
    avatar &player_character = get_avatar();
    const bool activated = player_character.translocators.knows_translocator( omt_loc );

    if( here.has_flag_furn( ter_furn_flag::TFLAG_TRANSLOCATOR_GREATER, examp ) ) {

        enum options {
            ADJUST_ACTIVATION,
            TELEPORT,
        };

        const std::string opt_teleport = _( "Translocate" );
        const std::string opt_adjust = _( "Adjust activation status" );
        int ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> prompt_options = {
                { TELEPORT, "teleport", opt_teleport, true },
                { ADJUST_ACTIVATION, "adjust_activation", opt_adjust, true },
            };
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iexamine::translocator", _( "Translocator" ), prompt_options, true ) ) {
                if( *chosen == TELEPORT || *chosen == ADJUST_ACTIVATION ) {
                    ret = *chosen;
                }
            }
        } else {
            uilist menu;
            menu.addentry( TELEPORT, true, 't', opt_teleport );
            menu.addentry( ADJUST_ACTIVATION, true, 'a', opt_adjust );
            menu.query();
            ret = menu.ret;
        }

        switch( ret ) {
            case TELEPORT: {
                avatar *av = you.as_avatar();
                if( av == nullptr ) {
                    return;
                }
                av->translocators.translocate( { you.pos_bub() } );
                break;
            }
            case ADJUST_ACTIVATION: {
                if( !activated ) {
                    player_character.translocators.activate_teleporter( omt_loc, examp );
                    add_msg( m_info, _( "Translocator gate active." ) );
                } else {
                    const std::string prompt_msg = _( "Do you want to deactivate this active Translocator?" );
                    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                        "iexamine::translocator_deactivate", prompt_msg );
                    if( ans ? *ans : query_yn( prompt_msg ) ) {
                        player_character.translocators.deactivate_teleporter( omt_loc, examp );
                    }
                }
                break;
            }
            default: {
                return;
            }
        }

    } else {
        if( !activated ) {
            player_character.translocators.activate_teleporter( omt_loc, examp );
            add_msg( m_info, _( "Translocator gate active." ) );
        } else {
            const std::string prompt_msg = _( "Do you want to deactivate this active Translocator?" );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "iexamine::translocator_deactivate", prompt_msg );
            if( ans ? *ans : query_yn( prompt_msg ) ) {
                player_character.translocators.deactivate_teleporter( omt_loc, examp );
            }
        }
    }
}
