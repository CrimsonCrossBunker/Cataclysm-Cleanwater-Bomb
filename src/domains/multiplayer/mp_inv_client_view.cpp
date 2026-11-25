#include "domains/multiplayer/mp_internal.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "character.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "json.h"
#include "map.h"
#include "messages.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "npc.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "avatar_action.h"
#include "uistate.h"
#include "core/ui_prompt_hook.h"
#include "clzones.h"
#include "zone_edit.h"
#include "construction.h"
#include "craft_command.h"
#include "crafting.h"
#include "deployed_furniture.h"
#include "disassembly.h"
#include "flag.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "item_disposition.h"
#include "item_source.h"
#include "magic.h"
#include "mp_item_source.h"
#include "mp_unload.h"
#include "output.h"
#include "recipe.h"
#include "remote_vehicle_activity.h"
#include "uilist.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "view_action.h"
#include "cata_scope_helpers.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

namespace ccb::internal::mp_split
{
using namespace cata_mp;

bool inventory_activity_needs_input( const inventory_activity_client_state &view )
{
    return view.cancel_requested || view.needs_placement || view.finished ||
           view.liquid_source_uid > 0 ||
           view.remote_security_prompt || view.tree_direction_prompt || !view.smash_prompt.empty() ||
           view.repair_prompt || view.disassembly_prompt || view.spell_prompt || view.dialogue_prompt ||
           view.remote_vehicle_target > 0 || !view.craft_decision.empty() ||
           !view.construction_decision.empty();
}

void flush_client_craft_notices( inventory_activity_client_state &view )
{
    std::vector<craft_notice> notices = std::move( view.notices );
    view.notices.clear();
    for( const craft_notice &notice : notices ) {
        const bool interrupt = notice.alarm || uistate.distraction_craft_step_complete;
        const distraction_type type = notice.alarm ? distraction_type::noise :
                                      distraction_type::craft_step_complete;
        if( !interrupt || !g->cancel_activity_or_ignore_query( type, notice.message ) ) {
            add_msg( m_info, notice.message );
        }
    }
    if( !notices.empty() ) {
        g->multiplayer_session().client_turn.client_msg_watermark = Messages::size();
    }
}

void handle_finished_client_inventory_activity( inventory_activity_client_state &view )
{
    if( view.finished ) {
        // A prompt result can arrive before the free AP grant in the following
        // player-state message. Keep it until its selected command can be sent.
        if( ( view.vertical_prompt || view.peek || view.pending_automove ) && !view.cancel_requested &&
            ( is_client_waiting_for_ack() || get_avatar().get_moves() <= 0 ) ) {
            return;
        }
        const auto peek = view.peek;
        const auto automove = view.pending_automove;
        const bool cancelled = view.cancel_requested;
        const bool mining_failed = view.automatic_mining && !view.automatic_mining_succeeded;
        const auto vertical_prompt = view.cancel_requested ? nullptr : view.vertical_prompt;
        const auto zone_editor = view.cancel_requested ? nullptr : view.zone_editor;
        const bool zone_action_menu = view.zone_action_menu;
        const bool spellbook = view.spellbook_ready && !view.cancel_requested;
        const bool recast = view.spellbook_recast;
        const auto *consume = dynamic_cast<const consume_activity_actor *>(
                                  get_avatar().activity.actor.get() );
        const auto *firstaid = dynamic_cast<const firstaid_activity_actor *>(
                                   get_avatar().activity.actor.get() );
        const bool reprompt = !view.cancel_requested &&
                              ( ( consume && consume->is_client_view() && consume->should_reprompt() ) ||
                                ( firstaid && firstaid->is_client_view() && firstaid->should_reprompt() ) );
        const auto *build = dynamic_cast<const build_construction_activity_actor *>(
                                get_avatar().activity.actor.get() );
        const bool blueprint = build && build->is_client_view() && !get_avatar().backlog.empty() &&
                               get_avatar().backlog.front().id() == ACT_MULTIPLE_CONSTRUCTION;
        const bool resume_blueprint = blueprint && !view.cancel_requested && !view.activity.empty();
        if( blueprint && !resume_blueprint ) {
            get_avatar().backlog.front().auto_resume = false;
        }
        if( inventory_activity_view( get_avatar().activity ) ) {
            get_avatar().activity.set_to_null();
        }
        const int64_t sequence = view.next_request;
        view = {};
        view.next_request = sequence;
        set_client_turn_activity( "" );
        if( automove ) {
            automove->finish( get_avatar(), get_map(), cancelled || mining_failed );
        }
        if( vertical_prompt ) {
            if( const auto choice = vertical_prompt->query( get_avatar() ) ) {
                if( choice->action == "peek" ) {
                    client_peek( choice->origin, choice->target, choice->direction );
                } else if( choice->action == "ledge_peek" ) {
                    client_peek_over_ledge( choice->origin, choice->target );
                } else if( choice->action == "ledge_reach" ) {
                    client_take_down_furniture( { choice->origin, choice->target, choice->furniture } );
                } else {
                    client_vertical_move( *choice );
                }
            } else if( get_avatar().is_auto_moving() ) {
                get_avatar().abort_automove();
            }
            return;
        }
        if( peek ) {
            const on_out_of_scope close_peek( [&]() {
                client_close_peek( peek->request );
            } );
            avatar &who = get_avatar();
            map &here = get_map();
            if( !cancelled && who.pos_abs() == peek->origin && here.inbounds( peek->viewpoint ) ) {
                view.peek = peek;
                const on_out_of_scope clear_peek( [&]() {
                    view.peek.reset();
                } );
                const look_around_result result = g->look_from(
                                                      here.get_bub( peek->viewpoint ), peek->standing, peek->z_range );
                if( view.peek && view.peek->request == peek->request && result.selection ) {
                    g->apply_view_action( *result.selection );
                }
                if( view.peek && view.peek->request == peek->request &&
                    who.pos_abs() == peek->origin && result.peek_action ) {
                    if( *result.peek_action == PA_BLIND_THROW ) {
                        item_location source;
                        avatar_action::plthrow( who, source, here.get_bub( peek->viewpoint ) );
                    } else if( *result.peek_action == PA_BLIND_THROW_WIELDED ) {
                        avatar_action::plthrow_wielded( who, here.get_bub( peek->viewpoint ) );
                    }
                }
            }
            return;
        }
        if( spellbook ) {
            const restore_on_out_of_scope restore_rng( rng_get_engine() );
            avatar &who = get_avatar();
            if( who.has_flag( json_flag_CANNOT_ATTACK ) ) {
                add_msg( m_bad, _( "You cannot cast spells at this moment." ) );
            } else if( !who.magic->knows_spell() ) {
                add_msg( m_bad, _( "You don't know any spells to cast." ) );
            } else if( recast && !who.magic->knows_spell( who.magic->last_spell ) ) {
                add_msg( m_info, _( "Cast a spell first" ) );
            } else if( recast || !ccb::core::has_active_ui_prompt_hook() ) {
                const spell_id selected = recast ? who.magic->last_spell : who.magic->select_spell( who ).id();
                if( selected.is_valid() && who.magic->knows_spell( selected ) ) {
                    who.magic->last_spell = selected;
                    client_cast_spell( selected );
                }
            }
        }
        if( zone_editor ) {
            if( ccb::core::has_active_ui_prompt_hook() ) {
                return;
            }
            if( zone_action_menu ) {
                zone_manager_ui::display_zone_actions( zone_editor );
            } else {
                zone_manager_ui::display_zone_manager( zone_editor );
            }
            return;
        }
        if( resume_blueprint ) {
            // Client view actors skip native activity completion. Resume their
            // local blueprint planner explicitly, without running world effects.
            get_avatar().resume_backlog_activity();
        }
        if( reprompt && !uistate.open_menu ) {
            // The result has already replaced the carried items. Keep the menu's
            // filter/cursor, but discard locations into the previous replica.
            uistate.consume_uistate.consume_menu_selected_items.clear();
            uistate.open_menu = []() {
                avatar_action::eat_or_use( get_avatar(),
                                           game_menus::inv::consume( uistate.consume_uistate.consume_menu_comestype ) );
            };
        }
    }
}

bool handle_client_pre_construction_prompts( inventory_activity_client_state &view )
{
    if( !view.smash_prompt.empty() && !is_client_waiting_for_ack() &&
        get_avatar().get_moves() > 0 ) {
        const std::string activity = view.activity;
        const std::string prompt = view.smash_prompt;
        const std::string prompt_text = prompt == "long_pulp" ?
                                        _( "Pulping one or more corpses in this pile would take too much time.  Continue?" ) :
                                        _( "Keep smashing until destroyed?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "mp_inventory_activity::smash_prompt", prompt_text );
        const bool accepted = ans ? *ans : query_yn( prompt_text );
        if( view.active && !view.cancel_requested && view.activity == activity &&
            view.smash_prompt == prompt ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "confirm", accepted );
            } );
        }
    } else if( view.tree_direction_prompt && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const std::optional<tripoint_rel_ms> direction = ccb::core::has_active_ui_prompt_hook() ?
            std::nullopt :
            choose_direction( _( "Select a direction for the tree to fall in." ) );
        if( direction ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "tree_direction", *direction );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        }
    } else if( view.spell_prompt && !is_client_waiting_for_ack() && get_avatar().get_moves() > 0 ) {
        const auto choice = view.spell_prompt->query( get_avatar() );
        if( choice ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "spell_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        }
    } else if( view.disassembly_prompt && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const auto choice = query_disassembly_preparation( get_avatar(), *view.disassembly_prompt );
        if( choice ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "disassembly_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        }
    } else if( view.repair_prompt && !is_client_waiting_for_ack() && get_avatar().get_moves() > 0 ) {
        const auto choice = view.repair_prompt->query_choice( get_avatar() );
        if( choice ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "repair_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        }
    } else if( view.remote_security_prompt && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        const std::string msg = _( "Try to hack this car's security system?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "mp_inventory_activity::remote_security", msg );
        const bool consent = ans ? *ans : get_avatar().query_yn( msg );
        send_inventory_activity( "choose", [&]( JsonOut & out ) {
            out.member( "remote_security", consent );
        } );
    } else if( view.remote_vehicle_target > 0 && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        avatar &who = get_avatar();
        map &here = get_map();
        vehicle *target = vehicle::find_vehicle_by_uid( here, view.remote_vehicle_target );
        const item_location source = view.remote_controller_preview ?
                                     item_location( who, view.remote_controller_preview.get() ) :
                                     resolve_item_source( who, here, view.remote_controller );
        std::optional<vehicle_control_selection> selection;
        if( target && source && !ccb::core::has_active_ui_prompt_hook() ) {
            const auto controls = target->get_avail_parts( "REMOTE_CONTROLS" );
            const auto electronics = target->get_avail_parts( "CTRL_ELECTRONIC" );
            if( !empty( controls ) || !empty( electronics ) ) {
                const tripoint_abs_ms position = empty( controls ) ?
                                                 electronics.begin()->pos_abs() :
                                                 controls.begin()->pos_abs();
                selection = query_owned_vehicle_menu( who, here, *target, position, &source );
            }
        }
        if( selection ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "vehicle_control", *selection );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        }
    } else if( view.liquid_source_uid > 0 && view.preview && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        const item water = *view.preview;
        const unload_liquid_choice choice = query_liquid_destination(
                                                water, nullptr, view.liquid_source_uid, true );
        if( choice.kind == LD_NULL ) {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
        } else if( choice.kind != LD_CONSUME || get_avatar().will_eat( water, true ).success() ) {
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "liquid", choice );
                out.member( "allow_consequences", true );
            } );
        }
    } else {
        return false;
    }
    return true;
}

void handle_client_post_construction_prompts( inventory_activity_client_state &view )
{
    if( !view.craft_decision.empty() && !is_client_waiting_for_ack() ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        if( view.craft_decision == "repeat" ) {
            if( get_avatar().get_moves() <= 0 ) {
                return;
            }
            if( view.craft_recipe.is_valid() &&
                get_avatar().making_would_work( view.craft_recipe, view.craft_batch ) ) {
                const auto target = view.craft_location ?
                                    std::make_optional( get_map().get_bub( *view.craft_location ) ) : std::nullopt;
                craft_command next( &view.craft_recipe.obj(), view.craft_batch, true, &get_avatar(), target );
                next.execute();
            }
            if( view.pending_request == 0 ) {
                view.cancel_requested = true;
                send_inventory_activity( "cancel" );
            }
        } else if( ( view.craft_decision == "repair" || view.craft_decision == "resume" ) &&
                   view.preview ) {
            std::optional<std::vector<attention_plan>> plans;
            if( view.craft_decision == "resume" ) {
                const item &craft = *view.preview;
                plans = craft.get_step_plans();
                if( craft.get_making().has_remaining_attention_steps( craft.get_current_step() ) ) {
                    plans = show_craft_planning_modal( craft.get_making(), get_avatar(), craft.get_making_batch_size(),
                                                       craft.get_current_step(), craft.get_step_plans(), &craft );
                    if( !plans ) {
                        view.cancel_requested = true;
                        send_inventory_activity( "cancel" );
                        return;
                    }
                }
            }
            const auto selection = craft_resume_selection::prepare( get_avatar(), *view.preview );
            if( !selection ) {
                view.cancel_requested = true;
                send_inventory_activity( "cancel" );
            } else {
                send_inventory_activity( "choose", [&]( JsonOut & out ) {
                    out.member( "decision", view.craft_decision );
                    out.member( "selection", *selection );
                    if( plans ) {
                        out.member( "plans" );
                        write_craft_plans( out, *plans );
                    }
                } );
            }
        } else if( view.craft_decision == "practice_continue" || view.craft_decision == "practice_stop" ) {
            const bool stopping = view.craft_decision == "practice_stop";
            const std::string msg = stopping ?
                                    _( "Your proficiency has increased.  Stop practicing?" ) :
                                    _( "Keep practicing until proficiency increases?" );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "mp_inventory_activity::practice_prompt", msg );
            const bool answer = ans ? *ans : get_avatar().query_yn( msg );
            send_inventory_activity( "choose", [&]( JsonOut & out ) {
                out.member( "decision", view.craft_decision );
                out.member( stopping ? "stop" : "repeat", answer );
            } );
        } else if( ( view.craft_decision == "results" || view.craft_decision == "components" ) &&
                   view.preview && get_avatar().get_moves() > 0 ) {
            std::vector<unload_liquid_choice> liquids;
            bool canceled = false;
            const auto select = [&]( const item & result, const item * excluded ) {
                if( result.made_of( phase_id::LIQUID ) ) {
                    unload_liquid_choice selected = query_owned_liquid_destination( result, excluded,
                        result.uid().get_value() );
                    if( selected.kind == LD_NULL ) {
                        canceled = true;
                        return;
                    }
                    liquids.push_back( selected );
                }
            };
            if( view.craft_decision == "components" ) {
                for( auto &group : view.preview->components ) {
                    for( item &component : group.second ) {
                        if( craft_command::safe_to_unload_comp( component ) ) {
                            for( const item *contained : component.all_items_top() ) {
                                if( !canceled ) {
                                    select( *contained, &component );
                                }
                            }
                        }
                    }
                }
            } else {
                for( const item &result : view.preview->get_craft_results().pending ) {
                    if( !canceled ) {
                        select( result, view.preview.get() );
                    }
                }
            }
            if( canceled ) {
                view.cancel_requested = true;
                send_inventory_activity( "cancel" );
                return;
            }
            send_inventory_activity( "results", [&]( JsonOut & out ) {
                out.member( "liquids", liquids );
            } );
        }
    } else if( view.needs_placement && view.preview && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const std::string prompt_text = string_format(
                                            _( "The %s will no longer fit in your inventory after reloading." ),
                                            view.preview->tname() );
        int chosen_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 1, "wield", _( "Wield it before reloading" ), view.can_wield },
                { 2, "drop", _( "Drop it before reloading" ), true }
            };
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "mp_inventory_activity::reload_placement", prompt_text, options, true ) ) {
                if( ( *chosen == 1 && view.can_wield ) || *chosen == 2 ) {
                    chosen_ret = *chosen;
                }
            }
        } else {
            uilist choice;
            choice.text = prompt_text;
            choice.addentry( 1, view.can_wield, 'w', _( "Wield it before reloading" ) );
            choice.addentry( 2, true, 'd', _( "Drop it before reloading" ) );
            choice.query();
            chosen_ret = choice.ret;
        }
        if( chosen_ret != 1 && chosen_ret != 2 ) {
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
            return;
        }
        std::optional<item_disposition> disposition;
        if( chosen_ret == 1 && get_avatar().has_wield_conflicts( *view.preview ) ) {
            disposition = query_item_disposition( get_avatar(), get_avatar().get_wielded_item() );
            if( !disposition ) {
                return;
            }
        }
        send_inventory_activity( "place", [&]( JsonOut & out ) {
            out.member( "placement", chosen_ret == 1 ? "wield" : "drop" );
            if( disposition ) {
                out.member( "disposition" );
                out.start_object();
                out.member( "action", disposition->action );
                out.member( "container", disposition->container );
                out.member( "pocket", disposition->pocket );
                out.end_object();
            }
        } );
    } else if( !view.activity.empty() && !inventory_activity_needs_input( view ) &&
               inventory_activity_view( get_avatar().activity ) ) {
        // A response can return unused AP in the current grant. Start
        // stepping before waiting for the host to advance the calendar.
        send_inventory_activity( "step" );
    }
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
