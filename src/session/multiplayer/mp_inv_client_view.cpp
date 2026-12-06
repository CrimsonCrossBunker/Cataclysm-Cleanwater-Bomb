#include "session/multiplayer/mp_internal.h"
#include "sim/world/choice_session.h"
#include "session/multiplayer/mp_inventory_activity.h"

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

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/avatar_action.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_edit.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/map/deployed_furniture.h"
#include "domains/crafting/disassembly.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_source.h"
#include "domains/systems/magic.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/systems/output_text.h"
#include "domains/crafting/recipe.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/view_action.h"
#include "domains/systems/cata_scope_helpers.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_sim_ops.h"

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

void flush_client_craft_notices( ccb::sim::WorldRuntime &rt,
                                 inventory_activity_client_state &view )
{
    std::vector<craft_notice> notices = std::move( view.notices );
    view.notices.clear();
    auto *sim = rt.sim_ops();
    for( const craft_notice &notice : notices ) {
        const bool interrupt = notice.alarm || rt.distractions().distraction_craft_step_complete;
        const distraction_type type = notice.alarm ? distraction_type::noise :
                                      distraction_type::craft_step_complete;
        if( !interrupt || sim == nullptr ||
            !sim->cancel_activity_or_ignore_query( static_cast<int>( type ), notice.message ) ) {
            ccb::sim::messages::push( &rt, m_info, notice.message );
        }
    }
}

namespace
{
void handle_finished_client_spellbook( ccb::sim::WorldRuntime &rt, Character &who, const bool recast )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    if( who.has_flag( json_flag_CANNOT_ATTACK ) ) {
        ccb::sim::messages::push( &rt, m_bad, _( "You cannot cast spells at this moment." ) );
        return;
    }
    if( !who.progression().magic->knows_spell() ) {
        ccb::sim::messages::push( &rt, m_bad, _( "You don't know any spells to cast." ) );
        return;
    }
    if( recast && !who.progression().magic->knows_spell( who.progression().magic->last_spell ) ) {
        ccb::sim::messages::push( &rt, m_info, _( "Cast a spell first" ) );
        return;
    }
    spell_id selected = spell_id::NULL_ID();
    if( recast ) {
        selected = who.progression().magic->last_spell;
    } else {
        const std::vector<spell_id> known = who.progression().magic->spells();
        std::vector<ccb::protocol::ChoiceOption> spell_opts;
        spell_opts.reserve( known.size() );
        for( const spell_id &sid : known ) {
            spell &sp = who.progression().magic->get_spell( sid );
            spell_opts.push_back( { sid.str(), sp.name(), sp.can_cast( who ) } );
        }
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "mp::select_spell", _( "Cast which spell?" ), std::move( spell_opts ) ) );
        if( ans != nullptr && !ans->cancelled && ans->selected_index &&
            *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < known.size() ) {
            selected = known[*ans->selected_index];
        }
    }
    if( selected.is_valid() && who.progression().magic->knows_spell( selected ) ) {
        who.progression().magic->last_spell = selected;
        client_cast_spell( rt, selected );
    }
}
} // namespace

void handle_finished_client_inventory_activity( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view )
{
    world_session &session = *rt.multiplayer_session();
    if( view.finished ) {
        Character &who = rt.u();
        // A prompt result can arrive before the free AP grant in the following
        // player-state message. Keep it until its selected command can be sent.
        if( ( view.vertical_prompt || view.peek || view.pending_automove ) && !view.cancel_requested &&
            ( is_client_waiting_for_ack( session ) || who.get_moves() <= 0 ) ) {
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
        const activity_actor *actor = who.mind().activity ? who.mind().activity.actor.get() : nullptr;
        const bool reprompt = !view.cancel_requested && actor && actor->should_reprompt_client_view();
        const bool blueprint = actor && actor->supports_blueprint_resume() &&
                               !who.mind().backlog.empty() &&
                               who.mind().backlog.front().id() == ACT_MULTIPLE_CONSTRUCTION;
        const bool resume_blueprint = blueprint && !view.cancel_requested && !view.activity.empty();
        if( blueprint && !resume_blueprint ) {
            who.mind().backlog.front().auto_resume = false;
        }
        if( inventory_activity_view( who.mind().activity ) ) {
            who.mind().activity.set_to_null();
        }
        const int64_t sequence = view.next_request;
        view = {};
        view.next_request = sequence;
        set_client_turn_activity( session, "" );
        if( automove ) {
            map &here = rt.current_map();
            automove->finish( who, here, cancelled || mining_failed );
        }
        if( vertical_prompt ) {
            if( const auto choice = vertical_prompt->query( who ) ) {
                if( choice->action == "peek" ) {
                    client_peek( rt, choice->origin, choice->target, choice->direction );
                } else if( choice->action == "ledge_peek" ) {
                    client_peek_over_ledge( rt, choice->origin, choice->target );
                } else if( choice->action == "ledge_reach" ) {
                    client_take_down_furniture( rt, { choice->origin, choice->target, choice->furniture } );
                } else {
                    client_vertical_move( rt, *choice );
                }
            } else if( who.is_auto_moving() ) {
                if( const auto *ops = rt.session_domain_ops() ) {
                    ops->abort_automove( who );
                }
            }
            return;
        }
        if( peek ) {
            const on_out_of_scope close_peek( [&]() {
                client_close_peek( rt, peek->request );
            } );
            map &here = rt.current_map();
            if( !cancelled && who.pos_abs() == peek->origin && here.inbounds( peek->viewpoint ) ) {
                view.peek = peek;
                const on_out_of_scope clear_peek( [&]() {
                    view.peek.reset();
                } );
                if( const auto *ops = rt.session_domain_ops() ) {
                    const tripoint_bub_ms vp_bub = here.get_bub( peek->viewpoint );
                    int peek_action = 0;
                    ops->look_from_and_apply_peek(
                        rt, ccb::protocol::world_coord{ vp_bub.x(), vp_bub.y(), vp_bub.z() },
                        peek->standing, peek->z_range,
                        [&]() {
                            return view.peek && view.peek->request == peek->request;
                        },
                        peek_action );
                    if( view.peek && view.peek->request == peek->request &&
                        who.pos_abs() == peek->origin ) {
                        if( peek_action == 1 ) {
                            item_location source;
                            avatar_action::plthrow( who, source, vp_bub );
                        } else if( peek_action == 2 ) {
                            avatar_action::plthrow_wielded( who, vp_bub );
                        }
                    }
                }
            }
            return;
        }
        if( spellbook ) {
            handle_finished_client_spellbook( rt, who, recast );
        }
        if( zone_editor ) {
            const std::vector<ccb::protocol::ChoiceOption> opts = {
                { zone_action_menu ? "zone_actions" : "zone_manager",
                  zone_action_menu ? _( "Zone actions" ) : _( "Zone manager" ), true }
            };
            ( void )ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "mp::zone_editor", _( "Zone editor" ), opts ) );
            return;
        }
        if( resume_blueprint ) {
            // Client view actors skip native activity completion. Resume their
            // local blueprint planner explicitly, without running world effects.
            who.resume_backlog_activity();
        }
        if( reprompt ) {
            // The result has already replaced the carried items. Keep the menu's
            // filter/cursor, but discard locations into the previous replica.
            if( const auto *ops = rt.session_domain_ops() ) {
                ops->request_client_consume_menu_reprompt( rt );
            }
        }
    }
}

bool handle_client_pre_construction_prompts( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view )
{
    world_session &session = *rt.multiplayer_session();
    Character &who = rt.u();
    if( !view.smash_prompt.empty() && !is_client_waiting_for_ack( session ) &&
        who.get_moves() > 0 ) {
        const std::string activity = view.activity;
        const std::string prompt = view.smash_prompt;
        const std::string prompt_text = prompt == "long_pulp" ?
                                        _( "Pulping one or more corpses in this pile would take too much time.  Continue?" ) :
                                        _( "Keep smashing until destroyed?" );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::smash_prompt", prompt_text ) );
        const bool accepted = ans != nullptr && ans->confirmed && !ans->cancelled;
        if( view.active && !view.cancel_requested && view.activity == activity &&
            view.smash_prompt == prompt ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "confirm", accepted );
            } );
        }
    } else if( view.tree_direction_prompt && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
            "mp::tree_direction", _( "Select a direction for the tree to fall in." ) );
        spec.prompt_key = "relative_dir";
        const ccb::protocol::ChoiceAnswer *ans =
            ccb::sim::ChoiceSession::query_active( &rt, std::move( spec ) );
        if( ans != nullptr && !ans->cancelled && ans->target_coord ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "tree_direction", tripoint_rel_ms(
                                ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        }
    } else if( view.spell_prompt && !is_client_waiting_for_ack( session ) && who.get_moves() > 0 ) {
        const auto choice = view.spell_prompt->query( who );
        if( choice ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "spell_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        }
    } else if( view.disassembly_prompt && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        const auto choice = query_disassembly_preparation( who, *view.disassembly_prompt );
        if( choice ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "disassembly_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        }
    } else if( view.repair_prompt && !is_client_waiting_for_ack( session ) && who.get_moves() > 0 ) {
        const auto choice = view.repair_prompt->query_choice( who );
        if( choice ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "repair_choice", *choice );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        }
    } else if( view.remote_security_prompt && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        const std::string msg = _( "Try to hack this car's security system?" );
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::remote_security", msg ) );
        const bool consent = ans != nullptr && ans->confirmed && !ans->cancelled;
        send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
            out.member( "remote_security", consent );
        } );
    } else if( view.remote_vehicle_target > 0 && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        map &here = rt.current_map();
        vehicle *target = vehicle::find_vehicle_by_uid( here, view.remote_vehicle_target );
        const item_location source = view.remote_controller_preview ?
                                     item_location( who, view.remote_controller_preview.get() ) :
                                     resolve_item_source( who, here, view.remote_controller );
        std::optional<vehicle_control_selection> selection;
        if( target && source ) {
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
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "vehicle_control", *selection );
            } );
        } else {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        }
    } else if( view.liquid_source_uid > 0 && view.preview && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        const item water = *view.preview;
        const unload_liquid_choice choice = query_liquid_destination(
                                                who, water, nullptr, view.liquid_source_uid, true );
        const auto *ops = rt.session_domain_ops();
        if( choice.kind == LD_NULL ) {
            view.cancel_requested = true;
            send_inventory_activity( rt, "cancel" );
        } else if( choice.kind != LD_CONSUME ||
                   ( ops != nullptr && ops->will_eat_succeeds( who, water, true ) ) ) {
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "liquid", choice );
                out.member( "allow_consequences", true );
            } );
        }
    } else {
        return false;
    }
    return true;
}

static void handle_client_reload_placement( ccb::sim::WorldRuntime &rt, Character &who,
        inventory_activity_client_state &view )
{
    const std::string prompt_text = string_format(
                                        _( "The %s will no longer fit in your inventory after reloading." ),
                                        view.preview->tname() );
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "wield", _( "Wield it before reloading" ), view.can_wield },
        { "drop", _( "Drop it before reloading" ), true }
    };
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
        ccb::protocol::ChoiceSpec::select_one(
            "mp::reload_placement", prompt_text, options ) );
    const int chosen_ret = ( ans != nullptr && !ans->cancelled && ans->selected_id == "wield" )
                           ? 1
                           : ( ans != nullptr && !ans->cancelled && ans->selected_id == "drop"
                               ? 2 : -1 );
    if( chosen_ret != 1 && chosen_ret != 2 ) {
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }
    std::optional<item_disposition> disposition;
    if( chosen_ret == 1 && who.has_wield_conflicts( *view.preview ) ) {
        disposition = query_item_disposition( who, who.get_wielded_item() );
        if( !disposition ) {
            return;
        }
    }
    send_inventory_activity( rt, "place", [&]( JsonOut & out ) {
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
}

void handle_client_post_construction_prompts( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view )
{
    world_session &session = *rt.multiplayer_session();
    Character &who = rt.u();
    const auto *ops = rt.session_domain_ops();
    if( !view.craft_decision.empty() && !is_client_waiting_for_ack( session ) ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        if( view.craft_decision == "repeat" ) {
            if( who.get_moves() <= 0 ) {
                return;
            }
            if( view.craft_recipe.is_valid() && ops != nullptr &&
                ops->making_would_work( who, view.craft_recipe.str(), view.craft_batch ) ) {
                const map *here = view.craft_location ? &rt.current_map() : nullptr;
                const auto target = here != nullptr ?
                                    std::make_optional( here->get_bub( *view.craft_location ) ) : std::nullopt;
                craft_command next( &view.craft_recipe.obj(), view.craft_batch, true, &who, target );
                next.execute();
            }
            if( view.pending_request == 0 ) {
                view.cancel_requested = true;
                send_inventory_activity( rt, "cancel" );
            }
        } else if( ( view.craft_decision == "repair" || view.craft_decision == "resume" ) &&
                   view.preview ) {
            std::string serialized_plans;
            if( view.craft_decision == "resume" ) {
                if( ops == nullptr ) {
                    view.cancel_requested = true;
                    send_inventory_activity( rt, "cancel" );
                    return;
                }
                std::ostringstream plans_oss;
                JsonOut plans_out( plans_oss );
                if( !ops->prompt_and_serialize_craft_plans( who, *view.preview, plans_out ) ) {
                    view.cancel_requested = true;
                    send_inventory_activity( rt, "cancel" );
                    return;
                }
                serialized_plans = plans_oss.str();
            }
            const auto selection = craft_resume_selection::prepare( who, *view.preview );
            if( !selection ) {
                view.cancel_requested = true;
                send_inventory_activity( rt, "cancel" );
            } else {
                send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                    out.member( "decision", view.craft_decision );
                    out.member( "selection", *selection );
                    if( !serialized_plans.empty() ) {
                        if( out.get_need_separator() ) {
                            out.write_separator();
                        }
                        *out.get_stream() << serialized_plans;
                        out.set_need_separator();
                    }
                } );
            }
        } else if( view.craft_decision == "practice_continue" || view.craft_decision == "practice_stop" ) {
            const bool stopping = view.craft_decision == "practice_stop";
            const std::string msg = stopping ?
                                    _( "Your proficiency has increased.  Stop practicing?" ) :
                                    _( "Keep practicing until proficiency increases?" );
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm( "mp::practice_prompt", msg ) );
            const bool answer = ans != nullptr && ans->confirmed && !ans->cancelled;
            send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
                out.member( "decision", view.craft_decision );
                out.member( stopping ? "stop" : "repeat", answer );
            } );
        } else if( ( view.craft_decision == "results" || view.craft_decision == "components" ) &&
                   view.preview && who.get_moves() > 0 ) {
            std::vector<unload_liquid_choice> liquids;
            bool canceled = false;
            const auto select = [&]( const item & result, const item * excluded ) {
                if( result.made_of( phase_id::LIQUID ) ) {
                    unload_liquid_choice selected = query_liquid_destination( who, result, excluded,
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
            } else if( ops != nullptr ) {
                for( const item &result : ops->craft_pending_results( *view.preview ) ) {
                    if( !canceled ) {
                        select( result, view.preview.get() );
                    }
                }
            }
            if( canceled ) {
                view.cancel_requested = true;
                send_inventory_activity( rt, "cancel" );
                return;
            }
            send_inventory_activity( rt, "results", [&]( JsonOut & out ) {
                out.member( "liquids", liquids );
            } );
        }
    } else if( view.needs_placement && view.preview && !is_client_waiting_for_ack( session ) &&
               who.get_moves() > 0 ) {
        handle_client_reload_placement( rt, who, view );
    } else if( !view.activity.empty() && !inventory_activity_needs_input( view ) &&
               inventory_activity_view( who.mind().activity ) ) {
        // A response can return unused AP in the current grant. Start
        // stepping before waiting for the host to advance the calendar.
        send_inventory_activity( rt, "step" );
    }
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
