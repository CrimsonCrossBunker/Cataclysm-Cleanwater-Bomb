#include "dialogue_internal.h"

using namespace ccb::internal::dialogue_split;

talk_data talk_response::create_option_line( dialogue &d, const input_event &hotkey,
        const bool is_computer )
{
    if( !mission_dialogue::participants_live( d ) ) {
        return {};
    }
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    std::string ftext;
    const bool use_true_text = deferred_text_condition ? deferred_text_condition( d ) :
                               truefalse_condition( d );
    if( !mission_dialogue::participants_live( d ) ) {
        return {};
    }
    text = ( use_true_text ? truetext : falsetext ).translated();
    if( trial.type == TALK_TRIAL_NONE || trial.type == TALK_TRIAL_CONDITION ) {
        // regular dialogue
        ftext = text;
    } else if( trial.type == TALK_TRIAL_SKILL_CHECK ) {
        const Skill &req_skill = skill_id( trial.skill_required ).obj();
        ftext = string_format( pgettext( "talk option", "[%1$s %2$d/%3$d] %4$s" ),
                               req_skill.name(),
                               std::min( d.actor( false )->get_skill_level( req_skill.ident() ),
                                         trial.difficulty ),
                               trial.difficulty,
                               text );
    } else {
        // dialogue w/ a % chance to work
        //~ %1$s is translated trial type, %2$d is a number, and %3$s is the translated response text
        ftext = string_format( pgettext( "talk option", "[%1$s %2$d%%] %3$s" ),
                               trial.name(), trial.calc_chance( d ), text );
    }

    if( ignore_conditionals ) {
        ftext = colorize( ftext, c_dark_gray );
        if( !show_reason.empty() ) {
            ftext += colorize( " -- [" + show_reason + "]", c_light_red );
        }
    }

    parse_tags( ftext, *d.actor( false ), *d.actor( true ), d, success.next_topic.item_type );

    nc_color color;
    std::set < dialogue_consequence > consequences = get_consequences( d );
    if( consequences.count( dialogue_consequence::hostile ) > 0 ) {
        color = c_red;
    } else if( ( !text.empty() && text.front() == '*' ) ||
               consequences.count( dialogue_consequence::helpless ) > 0 ) {
        color = c_light_red;
    } else if( ( !text.empty() && text.front() == '&' ) ||
               consequences.count( dialogue_consequence::action ) > 0 ||
               is_computer ) {
        color = c_green;
    } else {
        color = c_white;
    }
    talk_data results;
    results.color = color;
    results.hotkey_desc = right_justify( hotkey.short_description(), 2 );
    results.text = ftext;
    return results;
}

std::set < dialogue_consequence > talk_response::get_consequences( dialogue &d ) const
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    int chance = trial.calc_chance( d );
    if( chance >= 100 ) {
        return { success.get_consequence( d ) };
    } else if( chance <= 0 ) {
        return { failure.get_consequence( d ) };
    }

    return {{ success.get_consequence( d ), failure.get_consequence( d ) }};
}

bool json_talk_response::show_anyways( dialogue &d ) const
{
    return actual_response.show_always || ( actual_response.show_condition &&
                                            actual_response.show_condition( d ) );
}

dialogue_consequence talk_effect_t::get_consequence( dialogue const &d ) const
{
    if( d.actor( true )->check_hostile_response( opinion.anger ) ) {
        return dialogue_consequence::hostile;
    }
    return guaranteed_consequence;
}

std::optional < talk_topic > dialogue::select_special_talk( const std::string &action,
        const std::uint64_t revision, const dialogue_window &d_win )
{
    if( response_step_in_progress_ || conversation_step_in_progress_ || !responses_pending_ || done ||
        revision != response_revision_ || d_win.is_computer || d_win.is_not_conversation ||
        !mission_dialogue::participants_live( *this ) ) {
        return std::nullopt;
    }
    if( d_win.is_remote && action != "YELL" && action != "CHECK_OPINION" ) {
        return std::nullopt;
    }
    const talk_topic st = special_talk( action );
    if( st.id == "TALK_NONE" ) {
        return std::nullopt;
    }
    responses_pending_ = false;
    return st;
}

std::optional < talk_topic > dialogue::select_response( const std::size_t index,
        const std::uint64_t revision, const bool debug_allow_unavailable )
{
    if( response_step_in_progress_ || conversation_step_in_progress_ || !responses_pending_ || done ||
        revision != response_revision_ || index >= responses.size() ) {
        return std::nullopt;
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        responses_pending_ = false;
        return talk_topic( "TALK_DONE" );
    }
    const talk_response chosen = responses[index];
    const restore_on_out_of_scope restore_step( response_step_in_progress_ );
    response_step_in_progress_ = true;
    // Claim this list before conditions, practice or effects can call back into dialogue.
    responses_pending_ = false;
    const on_out_of_scope clear_choices( [&]() {
        cata::lua_platform::clear_dialogue_response_callbacks( *this );
    } );
    if( !debug_allow_unavailable ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        if( chosen.ignore_conditionals ||
            ( index < response_condition_exists.size() && response_condition_exists[index] &&
              index < response_condition_eval.size() && !response_condition_eval[index] ) ||
            ( chosen.condition && !chosen.condition( *this ) ) ) {
            return std::nullopt;
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    if( chosen.mission_selected != nullptr || chosen.mission_selected_uid >= 0 ) {
        mission_dialogue::mission_selection_identity identity{
            chosen.mission_selected_uid,
            chosen.mission_selected_generation
        };
        if( !identity.is_set() && chosen.mission_selected != nullptr ) {
            identity = mission_dialogue::identify_mission( chosen.mission_selected );
        }
        mission *selected = mission_dialogue::resolve_live_mission( identity );
        if( !selected ) {
            return std::nullopt;
        }
        actor( true )->select_mission( selected );
        if( actor( true )->selected_mission() != selected ) {
            return std::nullopt;
        }
    }

    // We can't set both skill and style or training will bug out
    // TODO: Allow setting both skill and style
    actor( true )->store_chosen_training( chosen.skill, chosen.style, chosen.dialogue_spell,
                                          chosen.proficiency );
    const bool success = chosen.trial.roll( *this );
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    talk_effect_t const &effects = success ? chosen.success : chosen.failure;
    talk_topic ret_topic =  effects.apply( *this );
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    if( chosen.lua_response_id ) {
        ret_topic = cata::lua_platform::apply_lua_dialogue_response(
                        *this, *chosen.lua_response_id, ret_topic, success );
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    talk_effect_t::update_missions( *this );
    return ret_topic;
}

talk_topic dialogue::opt( dialogue_window &d_win, const talk_topic &topic )
{
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    d_win.add_history_separator();

    ui_adaptor ui;
    const auto resize_cb = [&]( ui_adaptor & ui ) {
        d_win.resize( ui );
    };
    ui.on_screen_resize( resize_cb );
    resize_cb( ui );

    if( !prepare_topic() ) {
        return talk_topic( "TALK_DONE" );
    }
    std::string challenge = prepared_challenge();

    // Put quotes around challenge (unless it's an action)
    if( challenge.empty() || ( challenge.front() != '*' && challenge.front() != '&' ) ) {
        challenge = string_format( _( "\"%s\"" ), challenge );
    }

    challenge = uppercase_first_letter( challenge );

    d_win.clear_history_highlights();
    if( !challenge.empty() && challenge.front() == '&' ) {
        // No name prepended!
        challenge = challenge.substr( 1 );
        d_win.add_to_history( challenge );
    } else if( !challenge.empty() && challenge.front() == '*' ) {
        // Prepend name
        challenge = string_format( pgettext( "npc does something", "%s %s" ),
                                   speaker_name( d_win ),
                                   challenge.substr( 1 ) );
        d_win.add_to_history( challenge );
    } else {
        npc *npc_actor = actor( true )->get_npc();
        d_win.add_to_history( challenge, speaker_name( d_win ),
                              npc_actor ? npc_actor->basic_symbol_color() : c_red );
    }
    if( debug_mode ) {
        std::vector < std::string > dynamic_line_debug = build_debug_info( d_win, topic );
        for( auto &line : dynamic_line_debug ) {
            d_win.add_to_history( line );
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }

    if( responses.empty() ) {
        debugmsg( "No dialogue responses" );
        return talk_topic( "TALK_NONE" );
    }

    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    d_win.set_up_scrolling( ctxt );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "DEBUG_DIALOGUE_DL_CONDITIONAL" );
    ctxt.register_action( "DEBUG_DIALOGUE_RESP_CONDITIONAL" );
    ctxt.register_action( "DEBUG_DIALOGUE_DL_EFFECT" );
    ctxt.register_action( "DEBUG_DIALOGUE_RESP_EFFECT" );
    ctxt.register_action( "DEBUG_DIALOGUE_SHOW_ALL_RESPONSE" );
    ctxt.register_action( "QUIT" );
    std::vector < talk_data > response_lines;
    std::vector < input_event > response_hotkeys;
    const auto generate_response_lines = [&]() {
#if defined(__ANDROID__)
        ctxt.get_registered_manual_keys().clear();
#endif
        const hotkey_queue &queue = hotkey_queue::alphabets();
        response_lines.clear();
        response_hotkeys.clear();
        input_event evt = ctxt.first_unassigned_hotkey( queue );
        for( talk_response &response : responses ) {
            const talk_data &td = response.create_option_line( *this, evt, d_win.is_computer );
            response_lines.emplace_back( td );
            response_hotkeys.emplace_back( evt );
#if defined(__ANDROID__)
            ctxt.register_manual_key( evt.get_first_input(), td.text );
#endif
            evt = ctxt.next_unassigned_hotkey( queue, evt );
        }
        d_win.set_responses( response_lines );
    };
    generate_response_lines();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        d_win.draw( speaker_name( d_win ) );
    } );

    size_t response_ind = response_hotkeys.size();
    bool okay;
    for( ;; ) {
        do {
            std::string action;
            do {
                if( debug_mode ) {
                    d_win.set_responses_debug( build_debug_info( d_win, topic, d_win.sel_response ) );
                    d_win.debug_topic_name = topic.id;
                }
                ui_manager::redraw();
                input_event evt;
                action = ctxt.handle_input();
                if( !mission_dialogue::participants_live( *this ) ) {
                    return talk_topic( "TALK_DONE" );
                }
                evt = ctxt.get_raw_input();
                if( evt.type == input_event_t::error || evt.type == input_event_t::timeout ) {
                    continue;
                }
                d_win.handle_scrolling( action, ctxt );
                talk_topic st = special_talk( action );
                if( st.id != "TALK_NONE" ) {
                    responses_pending_ = false;
                    return st;
                }
                if( action == "HELP_KEYBINDINGS" ) {
                    // Reallocate hotkeys as keybindings may have changed
                    generate_response_lines();
                } else if( action == "CONFIRM" ) {
                    response_ind = d_win.sel_response;
                    //response condition must be reverified since non-selectable responses can be displayed
                    if( response_ind >= responses.size() ||
                        ( response_ind < response_condition_exists.size() &&
                          response_ind < response_condition_eval.size() &&
                          response_condition_exists[response_ind] &&
                          !response_condition_eval[response_ind] && !debug_mode ) ) {
                        action = "NONE";
                    }
                } else if( action == "DEBUG_DIALOGUE_DL_CONDITIONAL" ) {
                    d_win.show_dynamic_line_conditionals = !d_win.show_dynamic_line_conditionals;
                } else if( action == "DEBUG_DIALOGUE_RESP_CONDITIONAL" ) {
                    d_win.show_response_conditionals = !d_win.show_response_conditionals;
                } else if( action == "DEBUG_DIALOGUE_DL_EFFECT" ) {
                    d_win.show_dynamic_line_effects = !d_win.show_dynamic_line_effects;
                } else if( action == "DEBUG_DIALOGUE_RESP_EFFECT" ) {
                    d_win.show_response_effects = !d_win.show_response_effects;
                } else if( action == "DEBUG_DIALOGUE_SHOW_ALL_RESPONSE" ) {
                    d_win.show_all_responses = !d_win.show_all_responses;
                    if( debug_mode ) {
                        this->debug_ignore_conditionals = !this->debug_ignore_conditionals;
                        gen_responses( topic );
                        generate_response_lines();
                    }
                } else if( action == "ANY_INPUT" ) {
                    // Check real hotkeys; equivalent functionally to CONFIRM
                    const auto hotkey_it = std::find( response_hotkeys.begin(),
                                                      response_hotkeys.end(), evt );
                    response_ind = std::distance( response_hotkeys.begin(), hotkey_it );
                    if( response_ind >= responses.size() ||
                        ( response_ind < response_condition_exists.size() &&
                          response_ind < response_condition_eval.size() &&
                          response_condition_exists[response_ind] &&
                          !response_condition_eval[response_ind] && !debug_mode ) ) {
                        action = "NONE";
                    }
                } else if( action == "QUIT" ) {
                    response_ind = get_best_quit_response();
                }
            } while( response_ind >= response_hotkeys.size() ||
                     ( action != "ANY_INPUT" && action != "QUIT" && action != "CONFIRM" ) );
            okay = true;
            std::set < dialogue_consequence > consequences = responses[response_ind].get_consequences( *this );
            if( consequences.count( dialogue_consequence::hostile ) > 0 ) {
                okay = confirm_yn_or_headless_dialogue(
                           "npctalk::dialogue_hostile", _( "You may be attacked!  Proceed?" ) );
            } else if( consequences.count( dialogue_consequence::helpless ) > 0 ) {
                okay = confirm_yn_or_headless_dialogue(
                           "npctalk::dialogue_helpless", _( "You'll be helpless!  Proceed?" ) );
            }
        } while( !okay );

        const std::optional < talk_topic > selected = select_response(
                response_ind, response_revision(), debug_mode );
        if( selected ) {
            d_win.add_history_separator();
            d_win.add_to_history( response_lines[response_ind].text, _( "You" ), c_light_blue );
            return *selected;
        }
        // Another actor may have taken the mission or changed a response condition while
        // the menu was open. Refresh choices without repeating the topic's effects.
        gen_responses( topic );
        if( responses.empty() ) {
            return talk_topic( "TALK_DONE" );
        }
        generate_response_lines();
        response_ind = response_hotkeys.size();
    }
}

/**
 * Finds the best response to use when the player is trying to quit.
 *
 * Returns the index into the response list.
 */
int dialogue::get_best_quit_response()
{
    if( responses.size() == 1 ) {
        // Only one response. Use it. Consequences will be prompted for by the caller.
        return 0;
    }

    // Find relevant responses
    for( size_t i = 0; i < responses.size(); ++i ) {
        const talk_response &response = responses[i];
        if( response.trial.calc_chance( *this ) < 100 ) {
            // Don't pick anything with a chance to fail.
            continue;
        }

        if( !response.success.effects.empty() ) {
            // Don't pick anything with side effects
            continue;
        }

        // Unfortunately, while we'd like to be able to go "back" from nested dialogue trees, the
        // topic stack doesn't always shrink. Returning to the previous topic is sometimes done
        // with TALK_NONE, or sometimes by referencing the topic id directly. No solution really
        // gives us something that feels right in all cases, so we only support completely leaving
        // the conversation via the quit key.

        if( response.success.next_topic.id == "TALK_DONE" ) {
            return i;
        }
    }

    return responses.size(); // Didn't find a good option
}

void get_raw_debug_fields( const JsonObject &jo, std::map < std::string, std::string > &debug_info )
{
    //check for object, add raw JSON text to map if exists
    auto add_to_debug = [&]( const JsonObject & jo, const char *key ) {
        std::string key_str( key );
        if( jo.has_string( key_str ) ) {
            debug_info.emplace( key_str, jo.get_string( key_str ) );
        } else if( jo.has_object( key_str ) ) {
            JsonObject json_cond = jo.get_object( key_str );
            json_cond.allow_omitted_members();
            debug_info.emplace( key_str, json_cond.str() );
        } else if( jo.has_array( key_str ) ) {
            JsonArray json_cond = jo.get_array( key_str );
            std::string concat;
            for( JsonValue elem : json_cond ) {
                if( elem.test_string() ) {
                    concat += elem.get_string();
                } else if( elem.test_object() ) {
                    JsonObject json_obj = elem.get_object();
                    json_obj.allow_omitted_members();
                    concat += json_obj.str();
                }
            }
            debug_info.emplace( key_str, concat );
        }
    };

    add_to_debug( jo, "condition" );
    add_to_debug( jo, "effect" );
    add_to_debug( jo, "trial" );
    add_to_debug( jo, "success" );
    add_to_debug( jo, "failure" );
}


std::vector < std::string > dialogue::build_debug_info( const dialogue_window &d_win,
        const talk_topic &topic, int do_response )
{
    std::vector < std::string > debug_output;
    json_talk_topic json_topic = talk_topics_map()[topic.id];
    if( do_response > -1 ) {
        std::string write_str;
        std::vector < json_talk_response > json_responses = json_topic.get_responses();
        if( json_responses.empty() ) {
            return debug_output;
        }

        talk_response &actual_response = responses[do_response];
        std::map < std::string, std::string > &debug_info = actual_response.debug_info;
        if( d_win.show_response_conditionals ) {
            if( actual_response.condition && debug_info.find( "condition" ) != debug_info.end() ) {
                debug_output.emplace_back( std::string( "Conditional: [" ) + ( actual_response.condition(
                            *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                    c_light_red ) ) + std::string( "] - " ) + debug_info["condition"] );
            } else {
                debug_output.emplace_back( "No conditionals" );
            }
        }
        if( debug_info.find( "trial" ) != debug_info.end() ) {
            if( d_win.show_response_conditionals ) {
                if( actual_response.trial.condition ) {
                    debug_output.emplace_back( std::string( "Trial: [" ) + ( actual_response.trial.condition(
                                *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                        c_light_red ) ) + std::string( "] - " ) + debug_info["trial"] );
                } else {
                    debug_output.emplace_back( "Trial: " + debug_info["trial"] );
                }
            }
            if( d_win.show_response_effects ) {
                debug_output.emplace_back( colorize( "Success: ", c_green ) + debug_info["success"] );
                debug_output.emplace_back( colorize( "Failure: ", c_red ) + debug_info["failure"] );
            }
        }
        if( d_win.show_response_effects ) {
            if( debug_info.find( "effect" ) != debug_info.end() ) {
                debug_output.emplace_back( "Effect: " + debug_info["effect"] );
            } else {
                debug_output.emplace_back( "No effects" );
            }
        }
    } else {
        std::vector < json_dynamic_line_effect > speaker_effects = json_topic.get_speaker_effects();
        int eff_count = 1;
        bool added_cond = false;
        bool added_eff = false;
        for( json_dynamic_line_effect eff : speaker_effects ) {
            std::map < std::string, std::string > &debug_info = eff.debug_info;
            std::string eff_count_str = std::to_string( eff_count );
            if( debug_info.find( "condition" ) != debug_info.end() && d_win.show_dynamic_line_conditionals ) {
                debug_output.emplace_back( colorize( "CND" + eff_count_str + std::string( ": [" ),
                                                     c_yellow ) + ( eff.test_condition(
                                                             *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                                                     c_light_red ) ) + std::string( "] - " ) + colorize( debug_info["condition"], c_yellow ) );
                added_cond = true;
            }
            if( debug_info.find( "effect" ) != debug_info.end() && d_win.show_dynamic_line_effects ) {
                debug_output.emplace_back( colorize( "EFF" + eff_count_str + ": " + debug_info["effect"],
                                                     c_yellow ) );
                added_eff = true;
            }
            eff_count++;
        }
        if( !added_cond && d_win.show_dynamic_line_conditionals ) {
            debug_output.emplace_back( colorize( "No conditionals", c_yellow ) );
        }
        if( !added_eff && d_win.show_dynamic_line_effects ) {
            debug_output.emplace_back( colorize( "No effects", c_yellow ) );
        }
    }

    return debug_output;
}
