#include "legacy_frontends/menus/choice_spec_ui_internal.h"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_components.h"
#include "domains/character/martial_style_selection.h"
#include "domains/combat/ranged.h"
#include "domains/combat/ranged_target_modes.h"
#include "domains/crafting/recipe.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/game_types.h"
#include "domains/game/sim_world.h"
#include "domains/items/game_inventory.h"
#include "domains/items/game_inventory_ammo.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_types.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/worldgen/overmap_ui.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/input/input_context_types.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/crafting_gui.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ranged_target_ui.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "protocol/command.h"
#include "protocol/handles.h"
#include "sim/world/world_runtime.h"

namespace ccb::legacy_frontends::menus::choice_ui_detail
{
namespace
{

using ccb::domains::combat::ActiveTargetUiContext;
using ccb::internal::combat_split::target_ui;

int parse_option_int_hint( const protocol::ChoiceSpec &spec, const char *const key,
                           const int fallback )
{
    for( const protocol::ChoiceOption &opt : spec.options ) {
        if( opt.id == key ) {
            try {
                return std::stoi( opt.label );
            } catch( ... ) {
                return fallback;
            }
        }
    }
    return fallback;
}

aim_activity_actor *resolve_aim_actor( const ActiveTargetUiContext *const ctx, avatar &you )
{
    if( ctx != nullptr && ctx->aim_activity != nullptr ) {
        return ctx->aim_activity;
    }
    if( you.mind().activity && you.mind().activity.actor ) {
        return dynamic_cast<aim_activity_actor *>( you.mind().activity.actor.get() );
    }
    return nullptr;
}

void configure_fire_target_ui( target_ui &ui, avatar &you, aim_activity_actor *const aim,
                               const ActiveTargetUiContext *const ctx )
{
    if( aim == nullptr ) {
        return;
    }
    item *weap = ( ctx != nullptr && ctx->relevant != nullptr ) ? ctx->relevant : nullptr;
    item_location weap_loc;
    if( weap == nullptr ) {
        weap_loc = aim->get_weapon( you );
        if( weap_loc ) {
            weap = &*weap_loc;
        }
    }
    if( weap == nullptr ) {
        return;
    }
    gun_mode gmode = ccb::domains::items::gun_current_mode( *weap );
    ui.mode = target_ui::TargetMode::Fire;
    ui.activity = aim;
    ui.abort_if_no_targets = aim->abort_if_no_targets;
    ui.sweeping = aim->sweeping;
    ui.relevant = weap;
    if( gmode ) {
        ui.range = ccb::domains::items::gun_range( *( gmode.target ), &you );
        ui.ammo = ccb::domains::items::ammo_data( *gmode );
    }
}

void configure_target_ui_for_mode( target_ui &ui, const protocol::ChoiceSpec &spec, avatar &you,
                                   const ActiveTargetUiContext *const ctx,
                                   aim_activity_actor *&out_aim )
{
    const std::string &id = spec.choice_id;
    ui.you = ( ctx != nullptr && ctx->you != nullptr ) ? ctx->you : &you;
    ui.origin = ctx != nullptr ? ctx->origin : std::nullopt;
    const int parsed_range = parse_option_int_hint( spec, "range", MAX_VIEW_DISTANCE );
    ui.range = ( parsed_range <= 0 && id != "ranged::mode_spell" )
               ? MAX_VIEW_DISTANCE : std::max( 0, parsed_range );
    ui.mode = target_ui::TargetMode::SelectOnly;

    if( id == "ranged::mode_fire" ) {
        out_aim = resolve_aim_actor( ctx, you );
        configure_fire_target_ui( ui, you, out_aim, ctx );
    } else if( id == "ranged::mode_throw" && ctx != nullptr && ctx->relevant != nullptr ) {
        ui.mode = ctx->blind_throw ? target_ui::TargetMode::ThrowBlind
                  : target_ui::TargetMode::Throw;
        ui.relevant = ctx->relevant;
    } else if( id == "ranged::mode_throw_blind" && ctx != nullptr && ctx->relevant != nullptr ) {
        ui.mode = target_ui::TargetMode::ThrowBlind;
        ui.relevant = ctx->relevant;
    } else if( id == "ranged::mode_sling" && ctx != nullptr && ctx->relevant != nullptr ) {
        ui.mode = target_ui::TargetMode::Throw;
        ui.relevant = ctx->relevant;
        ui.sling_moves = ctx->sling_moves;
    } else if( id == "ranged::mode_reach" || id == "ranged::mode_unarmed_reach" ) {
        ui.mode = target_ui::TargetMode::Reach;
        ui.relevant = ctx != nullptr ? ctx->relevant : nullptr;
    } else if( id == "ranged::mode_turret_manual" && ctx != nullptr && ctx->turret != nullptr ) {
        ui.mode = target_ui::TargetMode::TurretManual;
        ui.turret = ctx->turret;
        ui.relevant = ctx->relevant;
        ui.sweeping = ctx->sweep_out != nullptr;
        ui.defer_target_effects = ctx->reaiming;
        const itype_id cur_ammo = ctx->turret->ammo_current();
        ui.ammo = cur_ammo.is_null() ? nullptr : item::find_type( cur_ammo );
    } else if( id == "ranged::mode_turrets" && ctx != nullptr &&
               ctx->veh != nullptr && ctx->vturrets != nullptr ) {
        ui.mode = target_ui::TargetMode::Turrets;
        ui.veh = ctx->veh;
        ui.vturrets = ctx->vturrets;
    } else if( id == "ranged::mode_spell" && ctx != nullptr && ctx->casting != nullptr ) {
        ui.mode = target_ui::TargetMode::Spell;
        ui.casting = ctx->casting;
        ui.no_fail = ctx->no_fail;
        ui.no_mana = ctx->no_mana;
    }
}

bool choice_id_is_step_zero( const std::string_view choice_id ) noexcept
{
    constexpr std::string_view suffix = "::0";
    return choice_id.size() >= suffix.size() &&
           choice_id.compare( choice_id.size() - suffix.size(), suffix.size(), suffix ) == 0;
}

std::pair<std::string, std::string> split_dialogue_prompt( const std::string &prompt )
{
    const std::size_t sep = prompt.find( ": " );
    if( sep == std::string::npos || sep == 0 ) {
        return { std::string(), prompt };
    }
    return { prompt.substr( 0, sep ), prompt.substr( sep + 2 ) };
}

void append_dialogue_challenge( dialogue_window &d_win, const std::string &speaker,
                                const std::string &raw_challenge )
{
    std::string challenge = raw_challenge;
    if( challenge.empty() || ( challenge.front() != '*' && challenge.front() != '&' ) ) {
        challenge = string_format( _( "\"%s\"" ), challenge );
    }
    challenge = uppercase_first_letter( challenge );
    d_win.add_history_separator();
    d_win.clear_history_highlights();
    if( !challenge.empty() && challenge.front() == '&' ) {
        d_win.add_to_history( challenge.substr( 1 ) );
    } else if( !challenge.empty() && challenge.front() == '*' && !speaker.empty() ) {
        d_win.add_to_history( string_format(
                                  pgettext( "npc does something", "%s %s" ),
                                  speaker, challenge.substr( 1 ) ) );
    } else if( !speaker.empty() ) {
        d_win.add_to_history( challenge, speaker, c_white );
    } else {
        d_win.add_to_history( challenge );
    }
}

void populate_dialogue_responses( dialogue_window &d_win, input_context &ctxt,
                                  const std::vector<protocol::ChoiceOption> &options,
                                  std::vector<talk_data> &response_lines,
                                  std::vector<input_event> &response_hotkeys )
{
#if defined(__ANDROID__)
    ctxt.get_registered_manual_keys().clear();
#endif
    const hotkey_queue &queue = hotkey_queue::alphabets();
    response_lines.clear();
    response_hotkeys.clear();
    input_event evt = ctxt.first_unassigned_hotkey( queue );
    for( const protocol::ChoiceOption &opt : options ) {
        talk_data td;
        td.color = opt.enabled ? c_white : c_dark_gray;
        td.hotkey_desc = evt.short_description();
        td.text = opt.label;
        response_lines.push_back( td );
        response_hotkeys.push_back( evt );
#if defined(__ANDROID__)
        ctxt.register_manual_key( evt.get_first_input(), td.text );
#endif
        evt = ctxt.next_unassigned_hotkey( queue, evt );
    }
    d_win.set_responses( response_lines );
}

struct dialogue_select_result {
    std::optional<std::size_t> selected_index;
    std::string special_action;
};

bool is_allowed_special_talk_action( const dialogue_window &d_win, const std::string &action )
{
    if( d_win.is_computer || d_win.is_not_conversation ) {
        return false;
    }
    const bool is_special = action == "LOOK_AT" || action == "SIZE_UP_STATS" ||
                            action == "ASSESS_PERSONALITY" || action == "YELL" ||
                            action == "CHECK_OPINION";
    if( !is_special ) {
        return false;
    }
    return !d_win.is_remote || action == "YELL" || action == "CHECK_OPINION";
}

dialogue_select_result run_dialogue_window_select(
    dialogue_window &d_win, const std::string &speaker,
    const std::vector<protocol::ChoiceOption> &options,
    std::vector<talk_data> &response_lines )
{
    dialogue_select_result result;
    ui_adaptor ui;
    const auto resize_cb = [&]( ui_adaptor & adaptor ) {
        d_win.resize( adaptor );
    };
    ui.on_screen_resize( resize_cb );
    resize_cb( ui );

    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    d_win.set_up_scrolling( ctxt );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "QUIT" );

    std::vector<input_event> response_hotkeys;
    populate_dialogue_responses( d_win, ctxt, options, response_lines, response_hotkeys );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        d_win.draw( speaker );
    } );

    for( ;; ) {
        ui_manager::redraw();
        std::string action = ctxt.handle_input();
        if( g != nullptr && g->sim_world().u.is_dead_state() ) {
            return result;
        }
        const input_event evt = ctxt.get_raw_input();
        if( evt.type == input_event_t::error || evt.type == input_event_t::timeout ) {
            continue;
        }
        d_win.handle_scrolling( action, ctxt );
        if( is_allowed_special_talk_action( d_win, action ) ) {
            result.special_action = action;
            return result;
        }
        if( action == "HELP_KEYBINDINGS" ) {
            populate_dialogue_responses( d_win, ctxt, options, response_lines, response_hotkeys );
        } else if( action == "CONFIRM" ) {
            const std::size_t idx = static_cast<std::size_t>( std::max( 0, d_win.sel_response ) );
            if( idx < options.size() && options[idx].enabled ) {
                result.selected_index = idx;
                return result;
            }
        } else if( action == "ANY_INPUT" ) {
            const auto it = std::find( response_hotkeys.begin(), response_hotkeys.end(), evt );
            const std::size_t idx = static_cast<std::size_t>(
                                        std::distance( response_hotkeys.begin(), it ) );
            if( idx < options.size() && options[idx].enabled ) {
                result.selected_index = idx;
                return result;
            }
        } else if( action == "QUIT" ) {
            return result;
        }
    }
}

protocol::ChoiceAnswer present_dialogue_topic_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( g == nullptr || spec.options.empty() ) {
        ans.cancelled = true;
        return ans;
    }
    sim::WorldRuntime &rt = g->runtime();
    std::shared_ptr<dialogue_window> win_ptr;
    if( !choice_id_is_step_zero( spec.choice_id ) ) {
        win_ptr = std::static_pointer_cast<dialogue_window>(
                      rt.domain_slot( sim::WorldDomainSlot::dialogue_ui_window ) );
    }
    if( !win_ptr ) {
        win_ptr = std::make_shared<dialogue_window>();
        rt.set_domain_slot( sim::WorldDomainSlot::dialogue_ui_window, win_ptr );
    }
    const auto [speaker, challenge] = split_dialogue_prompt( prompt );
    const ccb::domains::dialogue_choice::ui_flags flags =
        ccb::domains::dialogue_choice::decode_ui_flags( spec.default_text );
    win_ptr->is_computer = flags.is_computer;
    win_ptr->is_not_conversation = flags.is_not_conversation || speaker.empty();
    win_ptr->is_remote = flags.is_remote;
    win_ptr->remote_name = flags.is_remote ? speaker : std::string();
    append_dialogue_challenge( *win_ptr, speaker, challenge );

    std::vector<talk_data> response_lines;
    const dialogue_select_result picked =
        run_dialogue_window_select( *win_ptr, speaker, spec.options, response_lines );
    if( !picked.special_action.empty() ) {
        ans.confirmed = true;
        ans.selected_id = ccb::domains::dialogue_choice::make_special_choice_id(
                              picked.special_action );
        return ans;
    }
    if( !picked.selected_index || *picked.selected_index >= spec.options.size() ) {
        rt.set_domain_slot( sim::WorldDomainSlot::dialogue_ui_window, nullptr );
        ans.cancelled = true;
        return ans;
    }
    const std::size_t idx = *picked.selected_index;
    win_ptr->add_history_separator();
    win_ptr->add_to_history( response_lines[idx].text, _( "You" ), c_light_blue );
    ans.confirmed = true;
    ans.selected_index = static_cast<int>( idx );
    ans.selected_id = spec.options[idx].id;
    return ans;
}

std::optional<protocol::ChoiceAnswer> present_mp_dialogue_choice_spec(
    const protocol::ChoiceSpec &spec, const std::string &prompt )
{
    std::shared_ptr<dialogue_window> win_ptr = menus::active_mp_dialogue_window();
    if( !win_ptr || spec.options.empty() ) {
        return std::nullopt;
    }
    if( !spec.default_text.empty() ) {
        const ccb::domains::dialogue_choice::ui_flags flags =
            ccb::domains::dialogue_choice::decode_ui_flags( spec.default_text );
        win_ptr->is_computer = flags.is_computer;
        win_ptr->is_not_conversation = flags.is_not_conversation;
        win_ptr->is_remote = flags.is_remote;
    }
    std::vector<talk_data> response_lines;
    const dialogue_select_result picked =
        run_dialogue_window_select( *win_ptr, prompt, spec.options, response_lines );
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( !picked.special_action.empty() ) {
        ans.confirmed = true;
        ans.selected_id = ccb::domains::dialogue_choice::make_special_choice_id(
                              picked.special_action );
        return ans;
    }
    if( !picked.selected_index || *picked.selected_index >= spec.options.size() ) {
        ans.cancelled = true;
        return ans;
    }
    const std::size_t idx = *picked.selected_index;
    ans.confirmed = true;
    ans.selected_index = static_cast<int>( idx );
    ans.selected_id = spec.options[idx].id;
    return ans;
}

protocol::ChoiceAnswer present_craft_recipe_spec( const protocol::ChoiceSpec &spec )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    int batch_size = 1;
    const recipe_id goto_recipe = spec.default_text.empty()
                                  ? recipe_id::NULL_ID() : recipe_id( spec.default_text );
    const auto [crafter, rec] = select_crafter_and_crafting_recipe(
                                    batch_size, goto_recipe, &g->sim_world().u,
                                    spec.prompt_key );
    ( void )crafter;
    if( rec == nullptr || rec->is_null() ) {
        ans.cancelled = true;
        return ans;
    }
    ans.confirmed = true;
    ans.selected_id = rec->ident().str();
    ans.int_value = std::max( 1, batch_size );
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        if( spec.options[i].id == ans.selected_id ) {
            ans.selected_index = static_cast<int>( i );
            break;
        }
    }
    return ans;
}

protocol::ChoiceAnswer present_martial_style_spec( const protocol::ChoiceSpec &spec )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    const std::optional<martial_style_choice> picked =
        ::query_martial_style_choice( g->sim_world().u, std::nullopt );
    if( !picked ) {
        ans.cancelled = true;
        return ans;
    }
    ans.confirmed = true;
    if( picked->action == martial_style_action::toggle_hands_free ) {
        ans.selected_id = "keep_hands_free";
        ans.selected_index = 0;
        return ans;
    }
    if( picked->action == martial_style_action::toggle_auto ) {
        ans.selected_id = "auto_style";
        ans.selected_index = 1;
        return ans;
    }
    ans.selected_id = picked->style.str();
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        if( spec.options[i].id == ans.selected_id ) {
            ans.selected_index = static_cast<int>( i );
            break;
        }
    }
    return ans;
}

std::optional<protocol::ChoiceAnswer> try_present_select_ammo_spec(
    const protocol::ChoiceSpec &spec )
{
    auto *const ctx = static_cast<ccb::domains::character::ActiveSelectAmmoContext *>(
                          g->runtime().active_choice_context() );
    if( ctx != nullptr && ctx->you != nullptr && ctx->loc != nullptr ) {
        ctx->result = game_menus::inv::select_ammo(
                          *ctx->you, *ctx->loc, ctx->prompt, ctx->empty );
        ctx->has_result = true;
        protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        ans.confirmed = static_cast<bool>( ctx->result );
        ans.cancelled = !ctx->result;
        return ans;
    }
    avatar &you = g->sim_world().u;
    const item_location wielded = you.get_wielded_item();
    if( !wielded || spec.prompt_fallback.find( wielded->display_name() ) == std::string::npos ) {
        return std::nullopt;
    }
    const item::reload_option opt = game_menus::inv::select_ammo( you, wielded, true, true );
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( !opt || !opt.ammo ) {
        ans.cancelled = true;
        return ans;
    }
    const std::string chosen_name = opt.ammo->display_name();
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        if( spec.options[i].label == chosen_name ) {
            ans.confirmed = true;
            ans.selected_index = static_cast<int>( i );
            ans.selected_id = spec.options[i].id;
            return ans;
        }
    }
    return std::nullopt;
}

std::optional<protocol::ChoiceAnswer> try_present_liquid_container_spec(
    const protocol::ChoiceSpec &spec )
{
    auto *const ctx = static_cast<liquid_handler::ActiveLiquidContainerContext *>(
                          g->runtime().active_choice_context() );
    if( ctx == nullptr || ctx->who == nullptr || ctx->liquid == nullptr ) {
        return std::nullopt;
    }
    ctx->result = game_menus::inv::container_for(
                      *ctx->who, *ctx->liquid, ctx->radius, ctx->avoid );
    ctx->has_result = true;
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    ans.confirmed = static_cast<bool>( ctx->result );
    ans.cancelled = !ctx->result;
    return ans;
}

} // namespace

bool use_full_interactive_l3_ui( const sim::WorldRuntime *const rt ) noexcept
{
    return rt != nullptr && !test_mode && !ccb::core::has_active_ui_prompt_hook() &&
           rt->can_invoke_interactive_choice();
}

bool is_free_tile_look_around_choice( const std::string &choice_id ) noexcept
{
    return choice_id == "npctalk::move_to_pos" ||
           choice_id == "npctalk::query_tile_anywhere" ||
           choice_id == "iuse::camera_aim" ||
           choice_id == "iuse_actor::paint_vehicle_corner1" ||
           choice_id == "iuse_actor::paint_vehicle_corner2" ||
           choice_id == "npctalk_funcs::choose_vehicle_part_direction";
}

protocol::ChoiceAnswer present_ranged_target_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( g == nullptr ) {
        ans.cancelled = true;
        return ans;
    }
    map &here = get_map();
    avatar &you = g->sim_world().u;
    std::optional<static_popup> pop;
    if( spec.choice_id == "ranged::dialogue_los" && !prompt.empty() ) {
        pop.emplace();
        pop->on_top( true );
        pop->message( "%s", prompt );
    }
    auto *const ctx = static_cast<ActiveTargetUiContext *>(
                          g->runtime().active_choice_context() );
    target_ui ui;
    aim_activity_actor *aim = nullptr;
    configure_target_ui_for_mode( ui, spec, you, ctx, aim );
    const target_handler::trajectory traj = ui.run();
    if( traj.empty() ) {
        if( spec.choice_id == "ranged::mode_fire" && aim != nullptr && !aim->aborted ) {
            ans.cancelled = false;
            ans.confirmed = false;
            ans.target_coord = std::nullopt;
            return ans;
        }
        ans.cancelled = true;
        return ans;
    }
    if( ctx != nullptr ) {
        ctx->trajectory = traj;
        ctx->has_trajectory = true;
        if( spec.choice_id == "ranged::mode_turret_manual" &&
            ctx->sweep_out != nullptr && ui.selected_sweep ) {
            *ctx->sweep_out = ui.selected_sweep;
        }
    }
    const tripoint_abs_ms abs_p = here.get_abs( traj.back() );
    ans.confirmed = true;
    ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
    return ans;
}

protocol::ChoiceAnswer present_overmap_coord_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( g == nullptr ) {
        ans.cancelled = true;
        return ans;
    }
    tripoint_abs_omt center = g->sim_world().u.pos_abs_omt();
    if( spec.suggested_target ) {
        center = tripoint_abs_omt( spec.suggested_target->x, spec.suggested_target->y,
                                   spec.suggested_target->z );
    }
    const int distance = parse_option_int_hint( spec, "distance", INT_MAX );
    const bool has_dist = distance > 0 && distance != INT_MAX;
    if( has_dist ) {
        ui::omap::range_mark( center, distance );
    }
    const tripoint_abs_omt pick = ui::omap::choose_point( prompt, center, false,
                                  has_dist ? distance : INT_MAX );
    if( has_dist ) {
        ui::omap::range_mark( center, distance, false );
    }
    if( pick == tripoint_abs_omt::invalid ) {
        ans.cancelled = true;
        return ans;
    }
    ans.confirmed = true;
    ans.target_coord = protocol::world_coord{ pick.x(), pick.y(), pick.z() };
    return ans;
}

protocol::ChoiceAnswer present_look_around_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( g == nullptr ) {
        ans.cancelled = true;
        return ans;
    }
    map &here = get_map();
    std::optional<static_popup> pop;
    if( !prompt.empty() ) {
        pop.emplace();
        pop->on_top( true );
        pop->message( "%s", prompt );
    }
    std::optional<tripoint_bub_ms> picked;
    if( spec.choice_id == "iuse_actor::paint_vehicle_corner2" && spec.suggested_target ) {
        const tripoint_abs_ms abs_c( spec.suggested_target->x, spec.suggested_target->y,
                                     spec.suggested_target->z );
        tripoint_bub_ms center = here.inbounds( abs_c )
                                 ? here.get_bub( abs_c ) : g->sim_world().u.pos_bub( here );
        picked = g->look_around( false, center, center, true, true, false ).position;
    } else if( spec.suggested_target ) {
        const tripoint_abs_ms abs_c( spec.suggested_target->x, spec.suggested_target->y,
                                     spec.suggested_target->z );
        tripoint_bub_ms center = here.inbounds( abs_c )
                                 ? here.get_bub( abs_c ) : g->sim_world().u.pos_bub( here );
        tripoint_bub_ms mutable_center = center;
        const look_around_params params = { true, mutable_center, center, false, true, true, true };
        picked = g->look_around( params ).position;
    } else {
        picked = g->look_around();
    }
    if( !picked ) {
        ans.cancelled = true;
        return ans;
    }
    const tripoint_abs_ms abs_p = here.get_abs( *picked );
    ans.confirmed = true;
    ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
    return ans;
}

std::optional<protocol::ChoiceAnswer> try_present_rich_select_one(
    const protocol::ChoiceSpec &spec, const std::string &prompt )
{
    if( g == nullptr || !use_full_interactive_l3_ui( &g->runtime() ) ) {
        return std::nullopt;
    }
    if( spec.choice_id == "crafting::select_recipe" ) {
        return present_craft_recipe_spec( spec );
    }
    if( spec.choice_id.rfind( "dialogue::topic::", 0 ) == 0 ) {
        return present_dialogue_topic_spec( spec, prompt );
    }
    if( spec.choice_id == "mp::dialogue_choice" ) {
        return present_mp_dialogue_choice_spec( spec, prompt );
    }
    if( spec.choice_id == "martial_style::pick" ) {
        return present_martial_style_spec( spec );
    }
    if( spec.choice_id == "character::select_ammo" ) {
        return try_present_select_ammo_spec( spec );
    }
    if( spec.choice_id == "handle_liquid::select_container" ||
        spec.choice_id == "handle_liquid::select_target_container" ) {
        return try_present_liquid_container_spec( spec );
    }
    return std::nullopt;
}

} // namespace ccb::legacy_frontends::menus::choice_ui_detail
