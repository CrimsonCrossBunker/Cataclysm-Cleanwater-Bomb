#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/missions/mission.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

static const activity_id ACT_GENERIC_GAME( "ACT_GENERIC_GAME" );
static const activity_id ACT_TARGET_PRACTICE( "ACT_TARGET_PRACTICE" );
static const efftype_id effect_sleep( "sleep" );

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_npc_change_faction( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var faction_name = get_str_or_var( jo.get_member( member ), member, true );
    return [faction_name]( dialogue const & d ) {
        d.actor( true )->set_fac( faction_id( faction_name.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_npc_change_class( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var class_name = get_str_or_var( jo.get_member( member ), member, true );
    return [class_name]( dialogue const & d ) {
        d.actor( true )->set_class( npc_class_id( class_name.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_change_faction_rep( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    dbl_or_var rep_change = get_dbl_or_var( jo, member );
    return [rep_change]( dialogue & d ) {
        d.actor( true )->add_faction_rep( rep_change.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_add_debt( const JsonObject &jo, std::string_view member,
                                    std::string_view )
{
    std::vector < trial_mod > debt_modifiers;
    for( JsonArray jmod : jo.get_array( member ) ) {
        trial_mod this_modifier;
        this_modifier.first = jmod.next_string();
        this_modifier.second = jmod.next_int();
        debt_modifiers.push_back( this_modifier );
    }
    return [debt_modifiers]( dialogue const & d ) {
        int debt = 0;
        for( const trial_mod &this_mod : debt_modifiers ) {
            if( this_mod.first == "TOTAL" ) {
                debt *= this_mod.second;
            } else {
                debt += parse_mod( d, this_mod.first, this_mod.second );
            }
        }
        d.actor( true )->add_debt( debt );
    };
}

talk_effect_fun_t::func f_npc_rules_menu()
{
    return []( dialogue const & d ) {
        npc *const guy = d.actor( true )->get_npc();
        if( guy == nullptr ) {
            return;
        }
        std::vector<std::string> rule_keys;
        std::vector<ccb::protocol::ChoiceOption> options;
        for( const auto &entry : ally_rule_strs ) {
            const bool active = guy->rules.has_flag( entry.second.rule );
            rule_keys.push_back( entry.first );
            options.push_back( {
                entry.first,
                string_format( "[%s] %s", active ? "X" : " ", entry.first ),
                true
            } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    guy->world() != nullptr ? guy->world() : d.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "dialogue::follower_rules", _( "Toggle follower rule:" ), std::move( options ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < rule_keys.size() ) {
            d.actor( true )->toggle_ai_rule( "ally_rule", rule_keys[*ans->selected_index] );
        }
    };
}

talk_effect_fun_t::func f_toggle_npc_rule( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule]( dialogue const & d ) {
        d.actor( true )->toggle_ai_rule( "ally_rule", rule.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_set_npc_rule( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return ::dialogue_action::set_ally_rule( std::move( rule ), true );
}

talk_effect_fun_t::func f_clear_npc_rule( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return ::dialogue_action::set_ally_rule( std::move( rule ), false );
}

talk_effect_fun_t::func f_npc_engagement_rule( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule]( dialogue const & d ) {
        d.actor( true )->set_ai_rule( "engagement_rule", rule.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_npc_aim_rule( const JsonObject &jo, std::string_view member,
                                        std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule]( dialogue const & d ) {
        d.actor( true )->set_ai_rule( "aim_rule", rule.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_npc_cbm_reserve_rule( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule]( dialogue const & d ) {
        d.actor( true )->set_ai_rule( "cbm_reserve_rule", rule.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_npc_cbm_recharge_rule( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    str_or_var rule = get_str_or_var( jo.get_member( member ), member, true );
    return [rule]( dialogue const & d ) {
        d.actor( true )->set_ai_rule( "cbm_recharge_rule", rule.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_npc_goal( const JsonObject &jo, std::string_view member,
                                    std::string_view src, bool is_npc )
{
    mission_target_params dest_params = mission_util::parse_mission_om_target( jo.get_object(
            member ) );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [dest_params, true_eocs, false_eocs, is_npc]( dialogue & d ) {
        npc *guy = d.actor( is_npc )->get_npc();
        if( guy ) {
            tripoint_abs_omt destination = mission_util::get_om_terrain_pos( dest_params, d );
            guy->goal = destination;
            ccb::sim::WorldRuntime *const rt =
                guy->world() != nullptr ? guy->world() : d.world();
            overmapbuffer *const omb = rt != nullptr ? rt->overmaps() : nullptr;
            if( omb != nullptr ) {
                guy->mind().omt_path = omb->get_travel_path(
                                           guy->pos_abs_omt(), guy->goal,
                                           overmap_path_params::for_npc() ).points;
            } else {
                guy->mind().omt_path.clear();
            }
            if( destination == tripoint_abs_omt() || destination.is_invalid() ||
                guy->mind().omt_path.empty() ) {
                guy->goal = npc::no_goal_point;
                guy->mind().omt_path.clear();
                run_eoc_vector( false_eocs, d );
                return;
            }
            guy->set_mission( NPC_MISSION_TRAVELLING );
            guy->guard_pos = std::nullopt;
            guy->set_attitude( NPCATT_NULL );
            run_eoc_vector( true_eocs, d );
            return;
        }
        run_eoc_vector( false_eocs, d );
    };
}

talk_effect_fun_t::func f_guard_pos( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    var_info target_var = read_var_info( jo.get_object( member ) );
    bool unique_id = jo.get_bool( "unique_id", false );
    return [target_var, unique_id, is_npc]( dialogue const & d ) {
        npc *guy = d.actor( is_npc )->get_npc();
        if( guy ) {
            var_info cur_var = target_var;
            if( unique_id ) {
                cur_var.name.insert( 0, guy->get_unique_id() );
            }
            tripoint_abs_ms target_location = read_var_value( cur_var, d ).tripoint();
            guy->set_guard_pos( target_location );
        }
    };
}

talk_effect_fun_t::func f_turn_cost( const JsonObject &jo, std::string_view member,
                                     std::string_view )
{
    duration_or_var cost = get_duration_or_var( jo, member, true );
    return [cost]( dialogue & d ) {
        Character *target = d.actor( false )->get_character();
        if( target ) {
            target->mod_moves( -to_moves < int > ( cost.evaluate( d ) ) );
        }
    };
}

talk_effect_fun_t::func f_npc_first_topic( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var chat_topic = get_str_or_var( jo.get_member( member ), member, true );
    return ::dialogue_action::set_first_topic( std::move( chat_topic ) );
}

static bool is_dialogue_message_recipient( const Character *target )
{
    return target != nullptr &&
           ( target->script_actor_kind() == "avatar" ||
             target->has_native_player_control() ||
             ( target->world() != nullptr && target->world()->controls() != nullptr &&
               target->world()->controls()->controlled( *target ) ) );
}

talk_effect_fun_t::func f_message( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc )
{
    const bool snippet = jo.get_bool( "snippet", false );
    str_or_var snip_id;
    translation_or_var message;
    if( snippet ) {
        mandatory( jo, false, member, snip_id );
    } else {
        mandatory( jo, false, member, message );
    }
    const bool same_snippet = jo.get_bool( "same_snippet", false );
    const bool outdoor_only = jo.get_bool( "outdoor_only", false );
    const bool store_in_lore = jo.get_bool( "store_in_lore", false );
    const bool sound = jo.get_bool( "sound", false );
    const bool popup_msg = jo.get_bool( "popup", false );
    const bool popup_w_interrupt_query_msg = jo.get_bool( "popup_w_interrupt_query", false );
    const PopupFlags popup_flag = jo.has_member( "popup_flag" ) ?
                                  popup_flag_from_string( jo.get_string( "popup_flag" ) ) : PF_NONE;
    str_or_var interrupt_type( "default" );
    optional( jo, false, "interrupt_type", interrupt_type );

    const bool global = member == "message";
    str_or_var type_string;
    optional( jo, false, "type", type_string, "neutral" );

    return [snip_id, message, outdoor_only, sound, snippet, same_snippet, type_string, popup_msg,
            popup_w_interrupt_query_msg, popup_flag, interrupt_type, global, store_in_lore, is_npc]
    ( dialogue const & d ) {
        Character *target;
        if( global ) {
            const Creature *actor_creature = d.has_actor( is_npc ) ? d.actor( is_npc )->get_creature() :
                                             ( d.has_actor( false ) ? d.actor( false )->get_creature() : nullptr );
            ccb::sim::WorldRuntime *const rt =
                ( actor_creature != nullptr && actor_creature->world() != nullptr )
                ? actor_creature->world()
                : d.world();
            target = ( rt != nullptr && rt->primary_avatar() != nullptr ) ? &rt->player() : nullptr;
        } else {
            target = d.actor( is_npc )->get_character();
        }
        if( !is_dialogue_message_recipient( target ) ) {
            return;
        }
        game_message_type type = m_neutral;
        if( type_string.evaluate( d ) == "good" ) {
            type = m_good;
        } else if( type_string.evaluate( d ) == "neutral" ) {
            type = m_neutral;
        } else if( type_string.evaluate( d ) == "bad" ) {
            type = m_bad;
        } else if( type_string.evaluate( d ) == "mixed" ) {
            type = m_mixed;
        } else if( type_string.evaluate( d ) == "warning" ) {
            type = m_warning;
        } else if( type_string.evaluate( d ) == "info" ) {
            type = m_info;
        } else if( type_string.evaluate( d ) == "debug" ) {
            type = m_debug;
        } else if( type_string.evaluate( d ) == "headshot" ) {
            type = m_headshot;
        } else if( type_string.evaluate( d ) == "critical" ) {
            type = m_critical;
        } else if( type_string.evaluate( d ) == "grazing" ) {
            type = m_grazing;
        } else {
            debugmsg( "Invalid message type." );
        }
        std::string translated_message;
        std::string sid;
        if( snippet ) {
            if( same_snippet ) {
                talker *target_talker = d.actor( !is_npc );
                sid = target_talker->get_value( snip_id.evaluate( d ) + "_snippet_id" ).to_string();
                if( sid.empty() ) {
                    sid = SNIPPET.random_id_from_category( snip_id.evaluate( d ), d.world() ).c_str();
                    target_talker->set_value( snip_id.evaluate( d ) + "_snippet_id", sid );
                    if( store_in_lore ) {
                        target->record_seen_snippet( snippet_id( sid ) );
                    }
                }
                translated_message = SNIPPET.expand( SNIPPET.get_snippet_by_id( snippet_id( sid ) ).value_or(
                        translation() ).translated(), d.world() );
            } else {
                if( store_in_lore ) {
                    sid = SNIPPET.random_id_from_category( snip_id.evaluate( d ), d.world() ).c_str();
                    target->record_seen_snippet( snippet_id( sid ) );
                    translated_message = SNIPPET.expand( SNIPPET.get_snippet_by_id( snippet_id( sid ) ).value_or(
                            translation() ).translated(), d.world() );
                } else {
                    translated_message = SNIPPET.expand( SNIPPET.random_from_category( snip_id.evaluate( d ),
                                                         d.world() ).value_or(
                                                                 translation() ).translated(), d.world() );
                }
            }
        } else {
            translated_message = message.evaluate( d ).translated();
        }
        expand_dialogue_variable_tags( translated_message, d );
        if( sound ) {
            bool display = false;
            talker *sound_actor = d.has_actor( !is_npc ) ? d.actor( !is_npc ) : nullptr;
            const Creature *actor_creature = sound_actor ? sound_actor->get_creature() : nullptr;
            ccb::sim::WorldRuntime *const sound_rt =
                ( actor_creature != nullptr && actor_creature->world() != nullptr )
                ? actor_creature->world()
                : d.world();
            cata_assert( sound_rt != nullptr && sound_rt->active_map_context() != nullptr );
            map &here = sound_rt->current_map();
            if( !target->has_effect( effect_sleep ) && !target->is_deaf() ) {
                if( !outdoor_only || here.get_abs_sub().z() >= 0 ||
                    ccb::sim::random::chance( d.world(),  std::max( roll_remainder( d.world(),
                                              2.0f * here.get_abs_sub().z() / target->hearing_ability() ),
                                              1 ) ) ) {
                    display = true;
                }
            }
            if( !display ) {
                return;
            }
        }
        ccb::sim::WorldRuntime *const target_rt =
            target->world() != nullptr ? target->world() : d.world();
        const bool is_player = target_rt != nullptr && target_rt->primary_avatar() != nullptr &&
                               target == &target_rt->player();
        if( popup_msg && is_player ) {
            popup_dialogue_message( target_rt, translated_message, popup_flag );
        }
        if( popup_w_interrupt_query_msg && is_player ) {
            if( interrupt_type.evaluate( d ) == "portal_storm_popup" ) {
                ccb::domains::game::portal_storm_query( *target_rt, distraction_type::portal_storm_popup,
                                                         translated_message );
            } else if( interrupt_type.evaluate( d ) == "default" ) {
                debugmsg( "Interrupt query called in json without proper interrupt type." );
            }
            // Would probably need an else-if for every possible distraction type, like this:
            //else if (interrupt_type == "hostile_spotted_near"){
            //    ccb::domains::game::cancel_activity_or_ignore_query(*rt, distraction_type::hostile_spotted_near, "sample message");
            //}
            // I leave this to contributors who might actually wish to implement such interrupts,
            // so as to not overcomplicate the code.
        } else {
            target->add_msg_if_player( type, translated_message );
        }

    };
}

talk_effect_fun_t::func f_assign_activity( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    duration_or_var dov = get_duration_or_var( jo, "duration", false );
    str_or_var act = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, dov, act]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            const activity_id a = activity_id( act.evaluate( d ) );
            if( a == ACT_GENERIC_GAME ) {
                std::vector<character_id> players = { target->getID() };
                if( d.has_actor( !is_npc ) ) {
                    if( const Character *partner = d.actor( !is_npc )->get_character() ) {
                        players.push_back( partner->getID() );
                    }
                }
                target->assign_activity( tabletop_game_activity_actor(
                                             dov.evaluate( d ), item_location(), players ) );
            } else if( a == ACT_TARGET_PRACTICE ) {
                target->assign_activity( target_practice_activity_actor() );
            } else {
                target->assign_activity( a, to_moves < int > ( dov.evaluate( d ) ) );
            }
        }
    };
}

talk_effect_fun_t::func f_add_wet( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [is_npc, dov]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            wet_character( *target, dov.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_open_dialogue( const JsonObject &jo, std::string_view member,
        std::string_view src )
{
    std::vector < effect_on_condition_id > true_eocs;
    std::vector < effect_on_condition_id > false_eocs;
    str_or_var topic( "" );
    if( jo.has_object( member ) ) {
        JsonObject innerJo = jo.get_object( member );
        true_eocs = load_eoc_vector( innerJo, "true_eocs", src );
        false_eocs = load_eoc_vector( innerJo, "false_eocs", src );
        topic = get_str_or_var( innerJo.get_member( "topic" ), "topic" );
    }
    return [open = ::dialogue_action::open_conversation( std::move( topic ) ),
    true_eocs, false_eocs]( dialogue const & d ) {
        run_eoc_vector( open( d ) ? true_eocs : false_eocs, d );
    };
}

talk_effect_fun_t::func f_take_control( const JsonObject &jo, std::string_view,
                                        std::string_view src )
{
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [true_eocs, false_eocs]( dialogue const & d ) {
        Character *alpha = d.actor( false )->get_character();
        ccb::sim::WorldRuntime *const alpha_rt =
            ( alpha != nullptr && alpha->world() != nullptr ) ? alpha->world() : d.world();
        if( alpha == nullptr || alpha_rt == nullptr || alpha_rt->primary_avatar() == nullptr ||
            alpha != &alpha_rt->player() ) { //only take control if the player character is alpha
            run_eoc_vector( false_eocs, d );
            return;
        } else if( d.actor( true )->get_npc() != nullptr ) {
            npc *target_npc = d.actor( true )->get_npc();
            ccb::sim::WorldRuntime *const npc_rt =
                target_npc->world() != nullptr ? target_npc->world() : alpha_rt;
            cata_assert( npc_rt != nullptr && npc_rt->primary_avatar() != nullptr );
            ccb::domains::character::control_npc( npc_rt->u(), *target_npc );
        }
        run_eoc_vector( true_eocs, d );
    };
}

talk_effect_fun_t::func f_take_control_menu()
{
    return []( dialogue const & d ) {
        ccb::sim::WorldRuntime *const rt = d.world();
        if( rt != nullptr && rt->primary_avatar() != nullptr ) {
            ccb::domains::character::control_npc_menu( rt->u() );
        }
    };
}

talk_effect_fun_t::func f_make_radio_representative( const bool is_beta )
{
    return [is_beta]( dialogue const & d ) {
        talker *representative = d.actor( is_beta );
        npc *guy = representative ? representative->get_npc() : nullptr;
        if( guy == nullptr ) {
            debugmsg( "Trying to make radio representative, but %s talker is nullptr.  %s",
                      is_beta ? "beta" : "alpha", d.get_callstack() );
            return;
        }
        guy->faction_representative = true;
        talker *other = d.actor( !is_beta );
        Character *contact_owner = other ? other->get_character() : nullptr;
        if( contact_owner != nullptr && contact_owner != guy && guy->getID().is_valid() ) {
            contact_owner->identity().faction_representatives.insert( guy->getID() );
        }
    };
}

talk_effect_fun_t::func f_give_achievment( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var achieve = get_str_or_var( jo.get_member( member ), member, true );
    return [achieve]( dialogue const & d ) {
        const achievement_id achievement_to_give( achieve.evaluate( d ) );
        // make sure the achievement is being tracked and that it is currently pending
        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr && rt->achievements() != nullptr );
        achievements_tracker &achievements = *rt->achievements();
        std::vector < const achievement * > all_achievements = achievements.valid_achievements();
        if( std::find_if( all_achievements.begin(),
        all_achievements.end(), [&achievement_to_give]( const achievement * ach ) {
        return ach->id == achievement_to_give;
    } ) != all_achievements.end() ) {
            if( achievements.is_completed( achievement_to_give ) == achievement_completion::pending ) {
                achievements.report_achievement( &achievement_to_give.obj(),
                                                       achievement_completion::completed );
            }
        }
    };
}

talk_effect_fun_t::func f_cancel_activity( bool is_npc )
{
    return [is_npc]( dialogue const & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->cancel_activity();
        }
    };
}

talk_effect_fun_t::func f_prevent_death( bool is_npc )
{
    return [is_npc]( dialogue const & d ) {
        Character *ch = d.actor( is_npc )->get_character();
        if( ch ) {
            ch->prevent_death();
        }
    };
}

talk_effect_fun_t::func f_assign_mission( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var mission_name = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var deadline = get_dbl_or_var( jo, "deadline", false );
    return ::dialogue_action::assign_mission( std::move( mission_name ), std::move( deadline ) );
}

talk_effect_fun_t::func f_finish_mission( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var mission_name = get_str_or_var( jo.get_member( member ), member, true );
    bool success = false;
    std::optional < int > step;
    if( jo.has_int( "step" ) ) {
        step = jo.get_int( "step" );
    } else {
        success = jo.get_bool( "success" );
    }
    return ::dialogue_action::finish_mission( std::move( mission_name ), success, step );
}

talk_effect_fun_t::func f_remove_active_mission( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    str_or_var mission_name = get_str_or_var( jo.get_member( member ), member, true );
    return [mission_name]( dialogue & d ) {
        mission_dialogue::remove_active_mission_by_type_for_dialogue(
            d, mission_type_id( mission_name.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_offer_mission( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    std::vector < std::string > mission_names;

    if( jo.has_array( member ) ) {
        for( const std::string mission_name : jo.get_array( member ) ) {
            mission_names.push_back( mission_name );
        }
    } else if( jo.has_string( member ) ) {
        mission_names.push_back( jo.get_string( std::string( member ) ) );
    } else {
        jo.throw_error( "Invalid input for set_offer_mission" );
    }

    return [mission_names]( dialogue const & d ) {
        // assume that the alpha is the npc if there isn't a beta
        npc *p = d.actor( d.has_beta )->get_npc();

        if( p ) {
            ccb::sim::WorldRuntime *const rt = p->world() != nullptr ? p->world() : d.world();
            cata_assert( rt != nullptr && rt->missions() != nullptr );
            for( const std::string &mission_name : mission_names ) {
                p->add_new_mission( rt->missions()->reserve_new(
                                        mission_type_id( mission_name ), p->getID() ) );
            }
        }
    };
}

talk_effect_fun_t::func f_set_browsed( const JsonObject &jo, std::string_view member,
                                       std::string_view )
{
    bool desired_browse_state = jo.get_bool( member );

    return [desired_browse_state]( dialogue const & d ) {
        item_location *it = d.actor( true )->get_item();

        if( it && it->get_item() ) {
            ccb::domains::items::set_browsed( *(( *it )),  desired_browse_state );
        } else {
            debugmsg( "beta talker must be Item." );
        }
    };
}

talk_effect_fun_t::func f_set_talker( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    var_info var = read_var_info( jo.get_object( member ) );
    var_type type = var.type;
    std::string var_name = var.name;
    return [is_npc, var, type, var_name]( dialogue & d ) {
        int id = d.actor( is_npc )->getID().get_value();
        // stringify for `run_eocs` - see get_talker() above
        write_var_value( type, var_name, &d, std::to_string( id ) );
    };
}

talk_effect_fun_t::func f_set_fac_relation( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var new_relation = get_str_or_var( jo.get_member( member ), member, true );
    const bool should_set_value = jo.get_bool( "set_value_to", true );
    return [is_npc, new_relation, should_set_value]( dialogue & d ) {
        std::string relationship_rule = new_relation.evaluate( d );
        auto rel_map_iter = npc_factions::relation_strs.find( relationship_rule );
        if( rel_map_iter == npc_factions::relation_strs.end() ) {
            debugmsg( "Invalid relationship string: %s", relationship_rule );
            return;
        } else {
            d.actor( is_npc )->set_fac_relation( d.actor( !is_npc )->get_character(),
                                                 rel_map_iter->second, should_set_value );
        }
    };
}

talk_effect_fun_t::func f_add_faction_trust( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return ::dialogue_action::adjust_faction_trust( std::move( dov ) );
}

talk_effect_fun_t::func f_wants_to_talk( bool is_npc )
{
    return [is_npc]( dialogue const & d ) {
        npc *p = d.actor( is_npc )->get_npc();
        if( p ) {
            ccb::sim::WorldRuntime *const rt = p->world() != nullptr ? p->world() : d.world();
            cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                         rt->primary_avatar() != nullptr );
            const map &here = rt->current_map();
            if( p->get_attitude() == NPCATT_TALK ) {
                return;
            }
            if( p->sees( here, rt->player() ) ) {
                ccb::sim::messages::push( rt, _( "%s wants to talk to you." ),
                                          p->get_name() );
            }
            p->set_attitude( NPCATT_TALK );
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
