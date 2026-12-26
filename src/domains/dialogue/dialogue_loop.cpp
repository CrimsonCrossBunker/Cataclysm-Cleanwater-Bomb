#include "dialogue_internal.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/rng.h"

namespace ccb::domains::dialogue_choice
{
namespace
{
constexpr std::string_view special_choice_prefix = "special::";
} // namespace

bool is_special_talk_action( const std::string_view action ) noexcept
{
    return action == "LOOK_AT" || action == "SIZE_UP_STATS" ||
           action == "ASSESS_PERSONALITY" || action == "YELL" ||
           action == "CHECK_OPINION";
}

std::string encode_ui_flags( const ui_flags &flags )
{
    std::string out;
    if( flags.is_computer ) {
        out.push_back( 'c' );
    }
    if( flags.is_not_conversation ) {
        out.push_back( 'n' );
    }
    if( flags.is_remote ) {
        out.push_back( 'r' );
    }
    return out;
}

ui_flags decode_ui_flags( const std::string_view encoded ) noexcept
{
    ui_flags flags;
    for( const char ch : encoded ) {
        if( ch == 'c' ) {
            flags.is_computer = true;
        } else if( ch == 'n' ) {
            flags.is_not_conversation = true;
        } else if( ch == 'r' ) {
            flags.is_remote = true;
        }
    }
    return flags;
}

std::string make_special_choice_id( const std::string_view action )
{
    std::string out;
    out.reserve( special_choice_prefix.size() + action.size() );
    out.append( special_choice_prefix );
    out.append( action );
    return out;
}

std::optional<std::string> parse_special_choice_id( const std::string_view selected_id )
{
    if( selected_id.size() <= special_choice_prefix.size() ||
        selected_id.compare( 0, special_choice_prefix.size(), special_choice_prefix ) != 0 ) {
        return std::nullopt;
    }
    const std::string_view action = selected_id.substr( special_choice_prefix.size() );
    if( !is_special_talk_action( action ) ) {
        return std::nullopt;
    }
    return std::string( action );
}
} // namespace ccb::domains::dialogue_choice

using namespace ccb::internal::dialogue_split;

dialogue_option_line talk_response::create_option_line( dialogue &d,
        const std::string &hotkey_short_desc, const bool is_computer )
{
    if( !mission_dialogue::participants_live( d ) ) {
        return {};
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( d.world() ) );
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
    dialogue_option_line results;
    results.color = color;
    results.hotkey_desc = right_justify( hotkey_short_desc, 2 );
    results.text = ftext;
    return results;
}

std::set < dialogue_consequence > talk_response::get_consequences( dialogue &d ) const
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( d.world() ) );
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
        const std::uint64_t revision, const bool is_computer, const bool is_not_conversation,
        const bool is_remote )
{
    if( response_step_in_progress_ || conversation_step_in_progress_ || !responses_pending_ || done ||
        revision != response_revision_ || is_computer || is_not_conversation ||
        !mission_dialogue::participants_live( *this ) ) {
        return std::nullopt;
    }
    if( is_remote && action != "YELL" && action != "CHECK_OPINION" ) {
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
        ccb::sim::scripting::domain_script_port( world() ).clear_dialogue_response_callbacks( *this );
    } );
    if( !debug_allow_unavailable ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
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
        mission *selected = ccb::internal::dialogue_split::resolve_live_mission( world(), identity );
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
        ccb::sim::scripting::domain_script_port( world() ).apply_lua_dialogue_response(
            *this, *chosen.lua_response_id, ret_topic, success, ret_topic );
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return talk_topic( "TALK_DONE" );
    }
    talk_effect_t::update_missions( *this );
    return ret_topic;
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


std::vector < std::string > dialogue::build_debug_info( const dialogue_debug_flags &flags,
        const talk_topic &topic, int do_response )
{
    std::vector < std::string > debug_output;
    const auto topic_it = talk_topics_map().find( topic.id );
    if( topic_it == talk_topics_map().end() ) {
        return debug_output;
    }
    json_talk_topic json_topic = topic_it->second;
    if( do_response > -1 ) {
        std::string write_str;
        std::vector < json_talk_response > json_responses = json_topic.get_responses();
        if( json_responses.empty() ) {
            return debug_output;
        }

        talk_response &actual_response = responses[do_response];
        std::map < std::string, std::string > &debug_info = actual_response.debug_info;
        if( flags.show_response_conditionals ) {
            if( actual_response.condition && debug_info.find( "condition" ) != debug_info.end() ) {
                debug_output.emplace_back( std::string( "Conditional: [" ) + ( actual_response.condition(
                                               *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                                       c_light_red ) ) + std::string( "] - " ) + debug_info["condition"] );
            } else {
                debug_output.emplace_back( "No conditionals" );
            }
        }
        if( debug_info.find( "trial" ) != debug_info.end() ) {
            if( flags.show_response_conditionals ) {
                if( actual_response.trial.condition ) {
                    debug_output.emplace_back( std::string( "Trial: [" ) + ( actual_response.trial.condition(
                                                   *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                                           c_light_red ) ) + std::string( "] - " ) + debug_info["trial"] );
                } else {
                    debug_output.emplace_back( "Trial: " + debug_info["trial"] );
                }
            }
            if( flags.show_response_effects ) {
                debug_output.emplace_back( colorize( "Success: ", c_green ) + debug_info["success"] );
                debug_output.emplace_back( colorize( "Failure: ", c_red ) + debug_info["failure"] );
            }
        }
        if( flags.show_response_effects ) {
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
            if( debug_info.find( "condition" ) != debug_info.end() && flags.show_dynamic_line_conditionals ) {
                debug_output.emplace_back( colorize( "CND" + eff_count_str + std::string( ": [" ),
                                                     c_yellow ) + ( eff.test_condition(
                                                             *this ) ? colorize( "true", c_light_green ) : colorize( "false",
                                                                     c_light_red ) ) + std::string( "] - " ) + colorize( debug_info["condition"], c_yellow ) );
                added_cond = true;
            }
            if( debug_info.find( "effect" ) != debug_info.end() && flags.show_dynamic_line_effects ) {
                debug_output.emplace_back( colorize( "EFF" + eff_count_str + ": " + debug_info["effect"],
                                                     c_yellow ) );
                added_eff = true;
            }
            eff_count++;
        }
        if( !added_cond && flags.show_dynamic_line_conditionals ) {
            debug_output.emplace_back( colorize( "No conditionals", c_yellow ) );
        }
        if( !added_eff && flags.show_dynamic_line_effects ) {
            debug_output.emplace_back( colorize( "No effects", c_yellow ) );
        }
    }

    return debug_output;
}
