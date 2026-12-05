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
#include "climbing.h"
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
#include "sim/prompts/iexamine_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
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
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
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

static const efftype_id effect_incorporeal( "incorporeal" );
static const itype_id itype_disassembly( "disassembly" );
static const json_character_flag json_flag_GLIDE( "GLIDE" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const json_character_flag json_flag_WING_ARMS( "WING_ARMS" );
static const json_character_flag json_flag_WING_GLIDE( "WING_GLIDE" );
static const skill_id skill_survival( "survival" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

using ccb::internal::iexamine_split::submit_safe_interaction;

void iexamine::ledge( Character &you, const tripoint_bub_ms &examp )
{
    enum ledge_actions {
        ledge_peek_down = 1,
        ledge_jump_across,
        ledge_fall_down,
        ledge_examine_furniture_below,
        ledge_glide,
    };

    map &here = target_map( you );
    if( !( you.world() != nullptr && &you == &you.world()->player() ) ) {
        return;
    }
    if( you.world()->mp_hooks() != nullptr ) {
        const tripoint_abs_ms ledge_abs = here.get_abs( examp );
        if( you.world()->mp_hooks()->client_query_ledge_move(
                *you.world(),
                ccb::protocol::world_coord{ ledge_abs.x(), ledge_abs.y(), ledge_abs.z() } ) ) {
            return;
        }
    }
    const character_action_guard lifetime( you );
    const auto origin = you.pos_abs();
    const auto ledge_position = here.get_abs( examp );
    const tripoint_bub_ms pos = you.pos_bub( here );

    tripoint_bub_ms jump_target( pos.x() + 2 * sgn( examp.x() - pos.x() ),
                                 pos.y() + 2 * sgn( examp.y() - pos.y() ),
                                 pos.z() );
    bool jump_target_valid = !ccb::domains::maps::is_open_air( here,  jump_target );
    tripoint_bub_ms just_below = examp + tripoint::below;
    const std::string menu_title = _( "There is a ledge here.  What do you want to do?" );
    const bool has_examine_below = here.has_flag_furn( "EXAMINE_FROM_ABOVE", just_below );
    const bool has_glide_opt = you.has_flag( json_flag_GLIDE ) ||
                               you.has_flag( json_flag_WING_GLIDE ) ||
                               ccb::domains::character::has_bodypart_with_flag( you,  json_flag_WING_ARMS );
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( ledge_peek_down, "peek_down", _( "Peek down." ), true, 'p' );
    const vertical_move_prompt climb_prompt = make_climb_down_prompt( you, here, examp );
    for( const vertical_move_option &opt : climb_prompt.options ) {
        const int retval = 0x1000 + opt.selection.aid.id().to_i();
        const int aid_hotkey = opt.selection.aid->down.menu_hotkey;
        const int hotkey = aid_hotkey == 0 ? 'c' : aid_hotkey;
        options.emplace_back( retval, opt.selection.aid.str(), opt.label, opt.enabled, hotkey );
    }
    if( has_examine_below ) {
        options.emplace_back(
            ledge_examine_furniture_below, "examine_below",
            string_format( _( "Reach for the %s below." ), here.furn( just_below ).obj().name() ),
            true, 'e' );
    }
    options.emplace_back(
        ledge_jump_across, "jump_across",
        ( jump_target_valid ? _( "Jump across." ) : _( "Can't jump across (need a small gap)." ) ),
        jump_target_valid, 'j' );
    options.emplace_back( ledge_fall_down, "fall_down", _( "Fall down." ), true, 'f' );
    if( has_glide_opt ) {
        options.emplace_back(
            ledge_glide, "glide",
            ( ccb::domains::character::can_glide( you ) ? _( "Glide away." ) : _( "You can't glide in your current state" ) ),
            ccb::domains::character::can_glide( you ), 'g' );
    }
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = menu_title;
    const int ret = ccb::sim::prompts::choose_iexamine_menu(
                        "iexamine::ledge", menu_cfg, options );

    if( !lifetime || you.pos_abs() != origin || !here.inbounds( ledge_position ) ||
        here.get_abs( examp ) != ledge_position ) {
        return;
    }
    vertical_move_selection choice;
    choice.origin = origin;
    choice.target = ledge_position;
    choice.direction = -1;
    if( you.world() != nullptr &&
        ccb::domains::game::climb_down_menu_pick( *you.world(), examp, ret ) ) {
        // This branch means the player chose some option generated by the climb menu.
        return;
    }
    switch( ret ) {
        case ledge_jump_across:
            choice.action = "ledge_jump";
            choice.choices.landing = here.get_abs( jump_target );
            execute_vertical_move( you, here, choice );
            break;
        case ledge_peek_down: {
            const auto where = ledge_peek_position( you, here, ledge_position );
            if( !where ) {
                you.add_msg_if_player( _( "You can't peek down there." ) );
                return;
            }
            if( you.world() != nullptr ) {
                ccb::domains::game::peek( *you.world(), here.get_bub( *where ) );
            }
            if( lifetime ) {
                you.add_msg_if_player( _( "You peek over the ledge." ) );
            }
            break;
        }
        case ledge_examine_furniture_below: {
            // Examine the furniture below.
            here.furn( just_below ).obj().examine( you, just_below );
            break;
        }
        case ledge_glide:
            choice.action = "ledge_glide";
            execute_vertical_move( you, here, choice );
            break;
        case ledge_fall_down: {
            choice.action = "ledge_fall";
            const std::string fall_prompt = _( "Climbing might be safer.  Really fall from the ledge?" );
            choice.choices.allow_one_way = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                               you, "iexamine::ledge_fall", fall_prompt );
            if( lifetime ) {
                execute_vertical_move( you, here, choice );
            }
            break;
        }
        default: {
            const std::string msg = _( "You decided to step back from the ledge." );
            ccb::sim::prompts::notify_iexamine_popup( "iexamine::ledge_step_back", msg );
            break;
        }
    }
}

void iexamine::open_safe( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    submit_safe_interaction( you, here, { safe_action::open, you.pos_abs(),
                                          here.get_abs( examp ), here.furn( examp ).id()
                                        } );
}

void iexamine::workbench( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );

    if( options_manager::get_option<bool>(
            you.world() != nullptr ? you.world()->options() : nullptr,
            "WORKBENCH_ALL_OPTIONS" ) ) {
        workbench_internal( you, examp, std::nullopt );
    } else {
        if( !here.i_at( examp ).empty() && you.world() != nullptr ) {
            ccb::domains::game::pickup( *you.world(), examp );
        }
        if( item::type_is_defined( here.furn( examp ).obj().deployed_item ) ) {
            deployed_furniture( you, examp );
        }
    }
}

namespace
{

bool can_craft_at_workbench( Character &you )
{
    if( you.has_active_mutation( trait_SHELL2 ) || you.has_active_mutation( trait_SHELL3 ) ) {
        you.add_msg_if_player( m_info, _( "You can't craft while you're in your shell." ) );
        return false;
    }
    if( you.has_effect( effect_incorporeal ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You lack the substance to affect anything." ) );
        return false;
    }
    if( you.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You don't have proper hands to do that." ) );
        return false;
    }
    return true;
}

void workbench_work_on_craft( Character &you, std::vector<item_location> &crafts )
{
    std::vector<std::string> item_names;
    std::vector<std::string> item_ids;
    std::vector<item_location> valid_crafts;
    for( item_location &it : crafts ) {
        if( it ) {
            item_names.emplace_back( it.get_item()->tname() );
            item_ids.emplace_back( it.get_item()->typeId().str() );
            valid_crafts.push_back( it );
        }
    }
    const int amenu2_ret = ccb::sim::prompts::choose_iexamine_label(
                               "iexamine::workbench_craft",
                               _( "Which craft or disassembly to work on?" ),
                               item_names, item_ids );
    if( amenu2_ret < 0 || static_cast<size_t>( amenu2_ret ) >= valid_crafts.size() ) {
        return;
    }
    item *selected_craft = valid_crafts[amenu2_ret].get_item();
    if( !selected_craft ) {
        return;
    }
    if( selected_craft->typeId() == itype_disassembly ) {
        ccb::domains::character::disassemble( you, valid_crafts[amenu2_ret], true );
        return;
    }
    craft_resolve_overdue_passive( *selected_craft, calendar::now( you.world() ),
                                   valid_crafts[amenu2_ret] );
    if( !valid_crafts[amenu2_ret] || !valid_crafts[amenu2_ret].get_item() ) {
        return;
    }
    selected_craft = valid_crafts[amenu2_ret].get_item();
    if( ccb::domains::items::is_awaiting_collection( *( selected_craft ) ) ) {
        craft_collect_finalized( valid_crafts[amenu2_ret] );
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( *( selected_craft ) );
    std::optional<std::vector<attention_plan>> chosen;
    if( rec.has_remaining_attention_steps( ccb::domains::items::get_current_step( *( selected_craft ) ) )
        && you.world() != nullptr && &you == &you.world()->player() ) {
        chosen = show_craft_planning_modal( rec, you,
                                            ccb::domains::items::get_making_batch_size( *( selected_craft ) ),
                                            ccb::domains::items::get_current_step( *( selected_craft ) ),
                                            ccb::domains::items::get_step_plans( *( selected_craft ) ),
                                            selected_craft );
        if( !chosen ) {
            return;
        }
    }
    if( !ccb::domains::character::can_continue_craft( you, *selected_craft ) ) {
        return;
    }
    if( !you.has_recipe( &rec ) ) {
        you.add_msg_player_or_npc(
            _( "You don't know the recipe for the %s and can't continue crafting." ),
            _( "<npcname> doesn't know the recipe for the %s and can't continue crafting." ),
            rec.result_name() );
        return;
    }
    if( chosen ) {
        ccb::domains::items::set_step_plans( *( selected_craft ), std::move( *chosen ) );
        ccb::domains::items::set_crafter_id( *( selected_craft ), you.getID() );
        craft_apply_resume_replan( valid_crafts[amenu2_ret] );
    }
    you.add_msg_player_or_npc(
        pgettext( "in progress craft", "You start working on the %s." ),
        pgettext( "in progress craft", "<npcname> starts working on the %s." ),
        selected_craft->tname() );
    you.assign_activity( craft_activity_actor( valid_crafts[amenu2_ret], false ) );
}

} // namespace

void iexamine::workbench_internal( Character &you, const tripoint_bub_ms &examp,
                                   const std::optional<vpart_reference> &part )
{
    std::vector<item_location> crafts;
    std::string name;
    bool is_undeployable = false;
    bool items_at_loc = false;
    map &here = target_map( you );

    if( part ) {
        name = part->part().name();
        for( item &it : part->items() ) {
            if( it.is_craft() ) {
                crafts.emplace_back( vehicle_cursor( part->vehicle(), part->part_index() ), &it );
            }
        }
    } else {
        const furn_t &fo = here.furn( examp ).obj();
        name = fo.name();
        is_undeployable = item::type_is_defined( fo.deployed_item );
        map_stack items_at_furn = here.i_at( examp );
        items_at_loc = !items_at_furn.empty();
        for( item &it : items_at_furn ) {
            if( it.is_craft() ) {
                crafts.emplace_back( map_cursor( here, tripoint_bub_ms( examp ) ), &it );
            }
        }
    }

    enum option : int {
        start_craft = 0, repeat_craft, start_long_craft, work_on_craft, get_items, undeploy,
        cancel_menu = ccb::sim::prompts::PROMPT_CANCEL
    };

    const bool has_get_items = !part && here.has_items( examp );
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( start_craft, "start_craft", _( "Craft items" ), true, '1' );
    options.emplace_back( repeat_craft, "repeat_craft", _( "Recraft last recipe" ), true, '2' );
    options.emplace_back( start_long_craft, "start_long_craft", _( "Craft as long as possible" ), true,
                          '3' );
    options.emplace_back( work_on_craft, "work_on_craft", _( "Work on craft or disassembly" ),
                          !crafts.empty(), '4' );
    if( has_get_items ) {
        options.emplace_back( get_items, "get_items", _( "Get items" ), items_at_loc, 'g' );
    }
    if( is_undeployable ) {
        options.emplace_back( undeploy, "undeploy", string_format( _( "Take down the %s" ), name ), true,
                              't' );
    }
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = string_format( pgettext( "furniture", "What to do at the %s?" ), name );
    const int amenu_ret = ccb::sim::prompts::choose_iexamine_menu(
                              "iexamine::workbench", menu_cfg, options );
    if( amenu_ret < 0 ) {
        return;
    }

    switch( static_cast<option>( amenu_ret ) ) {
        case start_craft:
            if( can_craft_at_workbench( you ) ) {
                ccb::domains::character::craft( you, examp );
            }
            break;
        case repeat_craft:
            if( can_craft_at_workbench( you ) ) {
                ccb::domains::character::recraft( you, examp );
            }
            break;
        case start_long_craft:
            if( can_craft_at_workbench( you ) ) {
                ccb::domains::character::long_craft( you, examp );
            }
            break;
        case work_on_craft:
            workbench_work_on_craft( you, crafts );
            break;
        case get_items:
            if( you.world() != nullptr ) {
                ccb::domains::game::pickup( *you.world(), examp );
            }
            break;
        case undeploy:
            deployed_furniture( you, examp );
            break;
        case cancel_menu:
            break;
    }
}

void iexamine::workout( Character &you, const tripoint_bub_ms &examp )
{
    const std::string prompt_msg = string_format(
                                       _( "Use the %s to exercise?" ), target_map( you ).furnname( examp ) );
    if( !ccb::sim::prompts::confirm_iexamine_yn(
            "iexamine::workout", prompt_msg ) ) {
        none( you, examp );
        return;
    }
    you.assign_activity( workout_activity_actor( examp ) );
}

void iexamine::practice_survival_while_foraging( Character &who )
{
    ///\EFFECT_INT Intelligence caps survival skill gains from foraging
    const int max_forage_skill = who.get_int() / 3 + 1;
    ///\EFFECT_SURVIVAL decreases survival skill gain from foraging (NEGATIVE)
    const int max_exp = 2 * ( max_forage_skill - static_cast<int>( who.get_skill_level(
            skill_survival ) ) );
    // Award experience for foraging attempt regardless of success
    who.practice( skill_survival, ccb::sim::random::range( who.world(),  1, max_exp ),
                  max_forage_skill );
}
