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

static const trait_id trait_ILLITERATE( "ILLITERATE" );

using ccb::internal::iexamine_split::submit_terrain_examine;

void iexamine::part_con( Character &you, tripoint_bub_ms const &examp )
{
    prompt_partial_construction( you, examp );
}

void iexamine::water_source( Character &you, const tripoint_bub_ms &examp )
{
    finite_water_source( you, examp );
}

void iexamine::finite_water_source( Character &, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    finite_water::refresh_connected_water( here.get_abs( examp ) );
    item endless = here.liquid_from( examp );
    if( !endless.is_null() ) {
        liquid_dest_opt liquid_target;
        liquid_handler::handle_liquid( endless, liquid_target, nullptr, 0, &examp );
        return;
    }

    item finite = finite_water::finite_liquid_from( here.get_abs( examp ) );
    if( !finite.is_null() ) {
        const int before = finite.charges;
        liquid_dest_opt liquid_target;
        liquid_handler::handle_liquid( finite, liquid_target, nullptr, 0, &examp );
        const int transferred = std::max( 0, before - finite.charges );
        if( transferred > 0 ) {
            finite_water::withdraw_finite_liquid( here.get_abs( examp ), transferred );
        }
        return;
    }

    // Puddles, toilets, tide pools and water dispensers keep their liquid as
    // an ordinary map item rather than shared finite-water state.
    itype_id source_id = here.ter( examp )->liquid_source_item_id;
    if( source_id.is_null() ) {
        source_id = here.furn( examp )->liquid_source_item_id;
    }
    map_stack items = here.i_at( examp );
    for( item &it : items ) {
        if( it.made_of( phase_id::LIQUID ) && ( source_id.is_null() || it.typeId() == source_id ) ) {
            item_location loc( map_cursor( examp ), &it );
            liquid_handler::handle_liquid( loc );
            break;
        }
    }
}

const itype *furn_t::crafting_pseudo_item_type() const
{
    if( crafting_pseudo_item.is_empty() ) {
        return nullptr;
    }
    return item::find_type( crafting_pseudo_item );
}

std::vector<const itype *> furn_t::crafting_ammo_item_types() const
{
    const itype *pseudo = crafting_pseudo_item_type();
    std::vector<const itype *> output;
    if( pseudo && pseudo->tool && !pseudo->tool->ammo_id.empty() ) {
        for( const ammotype &atype : pseudo->tool->ammo_id ) {
            const itype *itype = item::find_type( atype->default_ammotype() );
            if( itype != nullptr ) {
                output.push_back( itype );
            }
        }
    }
    return output;
}

void iexamine::reload_furniture( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    furniture_reload::command choice;
    choice.origin = you.pos_abs();
    choice.target = tool_activity_target::capture( here, here.get_abs( examp ) );
    const std::string name = here.furnname( examp );
    const auto still_there = [&]() {
        return lifetime && context && you.pos_abs() == choice.origin && choice.target.matches( here );
    };
    const auto submit = [&]() {
        if( still_there() && ( !you.is_avatar() || !cata_mp::client_furniture_reload( choice ) ) ) {
            furniture_reload::execute( you, here, choice );
        }
    };
    item tool = furniture_reload::reload_tool( here, examp );
    if( tool.is_null() ) {
        you.add_msg_if_player( m_info, _( "This %s can not be reloaded!" ), name );
        return;
    }
    const auto loaded = furniture_reload::loaded_ammo( here, examp );
    if( !loaded.empty() ) {
        int ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( loaded.size() + 1 );
            options.push_back( { 0, "reload", _( "Reload" ), true } );
            for( size_t i = 0; i < loaded.size(); ++i ) {
                options.push_back( {
                    static_cast<int>( i ) + 1,
                    loaded[i]->typeId().str(),
                    string_format( _( "Unload %s" ), loaded[i]->tname() ),
                    true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iexamine::reload_furniture", name, options, true ) ) {
                if( *chosen >= 0 && static_cast<size_t>( *chosen ) <= loaded.size() ) {
                    ret = *chosen;
                }
            }
        } else {
            uilist menu;
            menu.text = name;
            menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Reload" ) );
            for( size_t i = 0; i < loaded.size(); ++i ) {
                menu.addentry( static_cast<int>( i ) + 1, true, MENU_AUTOASSIGN, _( "Unload %s" ),
                               loaded[i]->tname() );
            }
            menu.query();
            ret = menu.ret;
        }
        if( ret < 0 || static_cast<size_t>( ret ) > loaded.size() || !still_there() ) {
            return;
        }
        if( ret > 0 ) {
            const item_location &source = loaded[ret - 1];
            if( !source ) {
                return;
            }
            choice.action = furniture_reload::operation::unload;
            choice.type = source->typeId();
            choice.source = capture_item_source( you, source );
            if( source->made_of( phase_id::LIQUID ) ) {
                choice.destination = query_liquid_destination( *source, source.get_item(),
                    source->uid().get_value(), false );
                if( choice.destination->kind == LD_NULL ) {
                    return;
                }
            }
            submit();
            return;
        }
    }
    const item_location pseudo( map_cursor( choice.target.position ), &tool );
    const item::reload_option selected = game_menus::inv::select_ammo( you, pseudo );
    if( !selected || !still_there() ) {
        return;
    }
    const int limit = std::min( selected.qty(), furniture_reload::remaining_capacity( here, examp,
        *selected.ammo ) );
    if( limit <= 0 ) {
        you.add_msg_if_player( m_info, _( "The %s has no room for this ammunition." ), name );
        return;
    }
    choice.source = capture_item_source( you, selected.ammo );
    choice.type = selected.ammo->typeId();
    choice.quantity = limit;
    const std::string qty_prompt = string_format( _( "Put how many of the %s into the %s?" ),
        item::nname( choice.type, limit ), name );
    bool got_qty = false;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::optional<double> val = ccb::core::try_headless_number_input(
                                              "iexamine::reload_furniture_qty", qty_prompt,
                                              static_cast<double>( choice.quantity ) );
        if( val && std::isfinite( *val ) && *val >= 0.0 &&
            *val <= static_cast<double>( INT_MAX ) ) {
            choice.quantity = static_cast<int>( *val );
            got_qty = true;
        }
    } else {
        got_qty = query_int( choice.quantity, true, "%s", qty_prompt );
    }
    if( got_qty && choice.quantity > 0 && choice.quantity <= limit ) {
        submit();
    }
}

void iexamine::curtains( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const bool closed_window_with_curtains = here.has_flag(
            ter_furn_flag::TFLAG_BARRICADABLE_WINDOW_CURTAINS,
            examp );
    if( !can_access_curtains( you, here, examp ) ) {
        locked_object( you, examp );
        return;
    }

    const ter_id ter = here.ter( examp );
    const terrain_examine_selection teardown{ terrain_examine_action::remove_curtains, you.pos_abs(),
            here.get_abs( examp ), ter.id(), std::nullopt };
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();

    // Peek through the curtains, or tear them down.
    const std::string menu_title = _( "Do what with the curtains?" );
    const bool can_peek = !ter.obj().close && closed_window_with_curtains;
    const std::string opt_peek = _( "Peek through the closed curtains." );
    const std::string opt_tear = _( "Tear down the curtains." );
    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "peek", opt_peek, can_peek },
            { 1, "tear_down", opt_tear, true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::curtains", menu_title, options, true ) ) {
            if( ( *chosen == 0 && can_peek ) || *chosen == 1 ) {
                choice = *chosen;
            }
        }
    } else {
        uilist window_menu;
        window_menu.text = menu_title;
        window_menu.addentry( 0, can_peek, 'p', opt_peek );
        window_menu.addentry( 1, true, 't', opt_tear );
        window_menu.query();
        choice = window_menu.ret;
    }
    if( !lifetime || !context || you.pos_abs() != teardown.origin ) {
        return;
    }

    if( choice == 0 ) {
        // Peek
        g->peek( examp );
        you.add_msg_if_player( _( "You carefully peek through the curtains." ) );
    } else if( choice == 1 ) {
        submit_terrain_examine( you, here, teardown );
    } else {
        you.add_msg_if_player( _( "Never mind." ) );
    }
}

void iexamine::sign( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    std::string existing_signage = here.get_signage( examp );
    bool previous_signage_exists = !existing_signage.empty();

    // Display existing message, or lack thereof.
    if( here.furn( examp )->has_flag( ter_furn_flag::TFLAG_SIGN_ALWAYS ) || previous_signage_exists ) {
        if( you.has_trait( trait_ILLITERATE ) ) {
            const std::string msg = _( "You can't make sense of the message on the sign." );
            if( !ccb::core::try_headless_notify_popup( "iexamine::sign_illiterate", msg ) ) {
                popup( msg );
            } else {
                add_msg( m_info, msg );
            }
        } else if( previous_signage_exists ) {
            if( !ccb::core::try_headless_notify_popup( "iexamine::sign_read", existing_signage ) ) {
                popup( "%s", existing_signage );
            } else {
                add_msg( m_info, "%s", existing_signage );
            }
        } else {
            you.add_msg_if_player( m_neutral, _( "Nothing legible on the sign." ) );
        }

        // Allow chance to modify message.
        std::vector<tool_comp> tools;
        std::vector<const item *> filter = you.crafting_inventory().items_with( []( const item & it ) {
            return it.has_flag( flag_WRITE_MESSAGE ) && it.charges > 0;
        } );
        tools.reserve( filter.size() );
        for( const item *writing_item : filter ) {
            tools.emplace_back( writing_item->typeId(), 1 );
        }
        if( !tools.empty() ) {
            // Different messages if the sign already has writing associated with it.
            std::string query_message = previous_signage_exists ?
                                        _( "Overwrite the existing message on the sign?" ) :
                                        _( "Add a message to the sign?" );
            std::string ignore_message = _( "You leave the sign alone." );
            const std::optional<bool> write_ans = ccb::core::try_headless_confirm_yn(
                    "iexamine::sign_write_confirm", query_message );
            if( write_ans ? *write_ans : query_yn( query_message ) ) {
                std::string signage;
                const std::string write_label = _( "Write what?" );
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                            "iexamine::sign_write", write_label, "" ) ) {
                        signage = *input;
                    }
                } else {
                    string_input_popup_imgui write_popup( 50 );
                    write_popup.set_label( write_label );
                    write_popup.set_identifier( "signage" );
                    signage = write_popup.query();
                }
                if( signage.empty() ) {
                    you.add_msg_if_player( m_neutral, ignore_message );
                } else {
                    std::string spray_painted_message = previous_signage_exists ?
                                                        _( "You overwrite the previous message on the sign with your graffiti." ) :
                                                        _( "You graffiti a message onto the sign." );
                    here.set_signage( examp, signage );
                    you.add_msg_if_player( m_info, spray_painted_message );
                    you.mod_moves( - 20 * signage.length() );
                    you.consume_tools( tools, 1 );
                }
            } else {
                you.add_msg_if_player( m_neutral, ignore_message );
            }
        }
    }
}
