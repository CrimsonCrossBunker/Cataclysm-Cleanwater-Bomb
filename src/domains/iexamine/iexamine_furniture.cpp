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
#include "sim/world/choice_session.h"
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
#include "domains/game/world_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_session_hooks.h"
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
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( loaded.size() + 1 );
        options.push_back( { "reload", _( "Reload" ), true } );
        for( size_t i = 0; i < loaded.size(); ++i ) {
            options.push_back( {
                "unload_" + std::to_string( i ),
                string_format( _( "Unload %s" ), loaded[i]->tname() ),
                true
            } );
        }
        const int ret = ccb::internal::iexamine_split::query_menu_index(
                            you.world(), "iexamine::reload_furniture", name, std::move( options ), true );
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
    const item::reload_option selected = ccb::internal::iexamine_split::query_select_ammo(
            you, pseudo, "iexamine::reload_furniture_ammo" );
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
    const ccb::protocol::ChoiceAnswer *const got_qty = ccb::sim::ChoiceSession::query_active(
            you.world(), ccb::protocol::ChoiceSpec::integer_input(
                "iexamine::reload_furniture_qty", qty_prompt, true, choice.quantity ) );
    if( got_qty != nullptr && !got_qty->cancelled && got_qty->int_value &&
        *got_qty->int_value > 0 && *got_qty->int_value <= limit ) {
        choice.quantity = *got_qty->int_value;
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
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "peek", opt_peek, can_peek },
        { "tear_down", opt_tear, true },
    };
    const int choice = ccb::internal::iexamine_split::query_menu_index(
                           you.world(), "iexamine::curtains", menu_title, options, true );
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
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( you.world() );
        if( session == nullptr || !session->has_pending_choice() ) {
            you.add_msg_if_player( _( "Never mind." ) );
        }
    }
}

void iexamine::sign( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    std::string existing_signage = here.get_signage( examp );
    bool previous_signage_exists = !existing_signage.empty();

    // Display existing message, or lack thereof.
    if( here.furn( examp )->has_flag( ter_furn_flag::TFLAG_SIGN_ALWAYS ) || previous_signage_exists ) {
        // Allow chance to modify message.
        std::vector<tool_comp> tools;
        std::vector<const item *> filter = you.crafting_inventory().items_with( []( const item & it ) {
            return it.has_flag( flag_WRITE_MESSAGE ) && it.charges > 0;
        } );
        tools.reserve( filter.size() );
        for( const item *writing_item : filter ) {
            tools.emplace_back( writing_item->typeId(), 1 );
        }

        if( tools.empty() || !ccb::internal::iexamine_split::has_choice_answer(
                you.world(), "iexamine::sign_write_confirm" ) ) {
            if( you.has_trait( trait_ILLITERATE ) ) {
                const std::string msg = _( "You can't make sense of the message on the sign." );
                ccb::sim::messages::push( you.world(), m_info, "%s", msg );
            } else if( previous_signage_exists ) {
                ccb::sim::messages::push( you.world(), m_info, "%s", existing_signage );
            } else {
                you.add_msg_if_player( m_neutral, _( "Nothing legible on the sign." ) );
            }
        }

        if( !tools.empty() ) {
            // Different messages if the sign already has writing associated with it.
            std::string query_message = previous_signage_exists ?
                                        _( "Overwrite the existing message on the sign?" ) :
                                        _( "Add a message to the sign?" );
            std::string ignore_message = _( "You leave the sign alone." );
            const std::optional<bool> write_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::sign_write_confirm", query_message );
            if( !write_ans ) {
                return;
            }
            if( *write_ans ) {
                const std::string write_label = _( "Write what?" );
                const ccb::protocol::ChoiceAnswer *const text_ans = ccb::sim::ChoiceSession::query_active(
                        you.world(), ccb::protocol::ChoiceSpec::text_input(
                            "iexamine::sign_write", write_label, true, "" ) );
                if( text_ans == nullptr ) {
                    return;
                }
                std::string signage = text_ans->cancelled ? std::string() : text_ans->text_value;
                if( signage.size() > 50 ) {
                    signage.resize( 50 );
                }
                if( signage.empty() ) {
                    you.add_msg_if_player( m_neutral, "%s", ignore_message );
                } else {
                    std::string spray_painted_message = previous_signage_exists ?
                                                        _( "You overwrite the previous message on the sign with your graffiti." ) :
                                                        _( "You graffiti a message onto the sign." );
                    here.set_signage( examp, signage );
                    you.add_msg_if_player( m_info, "%s", spray_painted_message );
                    you.mod_moves( - 20 * signage.length() );
                    ccb::domains::character::consume_tools( you,  tools, 1 );
                }
            } else {
                you.add_msg_if_player( m_neutral, "%s", ignore_message );
            }
        }
    }
}
