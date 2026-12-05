#include <cata_scope_helpers.h>
#include "sim/prompts/inventory_prompt_port.h"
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
#include "mtype.h"
#include "mutation.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "domains/systems/output_text.h"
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
#include "domains/character/char_crafting_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "character.h"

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

void iexamine::finite_water_source( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    finite_water::refresh_connected_water( here, here.get_abs( examp ) );
    item endless = ccb::domains::maps::liquid_from( here,  examp );
    if( !endless.is_null() ) {
        liquid_dest_opt liquid_target;
        liquid_handler::handle_liquid( you, endless, liquid_target, nullptr, 0, &examp );
        return;
    }

    item finite = finite_water::finite_liquid_from( here, here.get_abs( examp ) );
    if( !finite.is_null() ) {
        const int before = finite.charges;
        liquid_dest_opt liquid_target;
        liquid_handler::handle_liquid( you, finite, liquid_target, nullptr, 0, &examp );
        const int transferred = std::max( 0, before - finite.charges );
        if( transferred > 0 ) {
            finite_water::withdraw_finite_liquid( here, here.get_abs( examp ), transferred );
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
            item_location loc( map_cursor( here, examp ), &it );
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
    map &here = target_map( you );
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
        if( still_there() &&
            ( !( you.world() != nullptr && &you == &you.world()->player() &&
                 you.world()->mp_hooks() != nullptr ) ||
              !you.world()->mp_hooks()->client_furniture_reload( *you.world(), choice ) ) ) {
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
        std::vector<ccb::sim::prompts::PromptMenuOption> options;
        options.reserve( loaded.size() + 1 );
        options.emplace_back( 0, "reload", _( "Reload" ), true );
        for( size_t i = 0; i < loaded.size(); ++i ) {
            options.emplace_back(
                static_cast<int>( i ) + 1,
                loaded[i]->typeId().str(),
                string_format( _( "Unload %s" ), loaded[i]->tname() ),
                true );
        }
        ccb::sim::prompts::PromptMenuConfig menu_cfg;
        menu_cfg.text = name;
        const int ret = ccb::sim::prompts::choose_iexamine_menu(
                            "iexamine::reload_furniture", menu_cfg, options );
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
                choice.destination = query_liquid_destination( you, *source, source.get_item(),
                    source->uid().get_value(), false );
                if( choice.destination->kind == LD_NULL ) {
                    return;
                }
            }
            submit();
            return;
        }
    }
    const item_location pseudo( map_cursor( here, choice.target.position ), &tool );
    item::reload_option selected;
    ccb::sim::prompts::inv_select_ammo_into( you, pseudo, true, false, selected );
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
    const std::optional<int> got_qty =
        ccb::sim::prompts::prompt_iexamine_query_int(
            "iexamine::reload_furniture_qty", qty_prompt, choice.quantity, true );
    if( got_qty && *got_qty > 0 && *got_qty <= limit ) {
        choice.quantity = *got_qty;
        submit();
    }
}

void iexamine::curtains( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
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
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { 0, "peek", opt_peek, can_peek, 'p' },
        { 1, "tear_down", opt_tear, true, 't' },
    };
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = menu_title;
    const int choice = ccb::sim::prompts::choose_iexamine_menu(
                           "iexamine::curtains", menu_cfg, options );
    if( !lifetime || !context || you.pos_abs() != teardown.origin ) {
        return;
    }

    if( choice == 0 ) {
        // Peek
        if( you.world() != nullptr ) {
            ccb::domains::game::peek( *you.world(), examp );
        }
        you.add_msg_if_player( _( "You carefully peek through the curtains." ) );
    } else if( choice == 1 ) {
        submit_terrain_examine( you, here, teardown );
    } else {
        you.add_msg_if_player( _( "Never mind." ) );
    }
}

void iexamine::sign( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    std::string existing_signage = here.get_signage( examp );
    bool previous_signage_exists = !existing_signage.empty();

    // Display existing message, or lack thereof.
    if( here.furn( examp )->has_flag( ter_furn_flag::TFLAG_SIGN_ALWAYS ) || previous_signage_exists ) {
        if( you.has_trait( trait_ILLITERATE ) ) {
            const std::string msg = _( "You can't make sense of the message on the sign." );
            ccb::sim::prompts::notify_iexamine_popup( "iexamine::sign_illiterate", msg );
        } else if( previous_signage_exists ) {
            ccb::sim::prompts::notify_iexamine_popup( "iexamine::sign_read", existing_signage );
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
            if( ccb::sim::prompts::confirm_iexamine_yn(
                    "iexamine::sign_write_confirm", query_message ) ) {
                const std::string write_label = _( "Write what?" );
                const std::string signage =
                    ccb::sim::prompts::prompt_iexamine_text(
                        "iexamine::sign_write", 50, "", write_label, "signage" ).value_or( "" );
                if( signage.empty() ) {
                    you.add_msg_if_player( m_neutral, ignore_message );
                } else {
                    std::string spray_painted_message = previous_signage_exists ?
                                                        _( "You overwrite the previous message on the sign with your graffiti." ) :
                                                        _( "You graffiti a message onto the sign." );
                    here.set_signage( examp, signage );
                    you.add_msg_if_player( m_info, spray_painted_message );
                    you.mod_moves( - 20 * signage.length() );
                    ccb::domains::character::consume_tools( you,  tools, 1 );
                }
            } else {
                you.add_msg_if_player( m_neutral, ignore_message );
            }
        }
    }
}
