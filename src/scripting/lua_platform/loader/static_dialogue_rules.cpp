#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/calendar.h"
#include "domains/dialogue/condition.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/math_parser_type.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"

namespace cata::lua_platform::loader_detail
{

sol::table static_gendered_dialogue_line( sol::this_state state, const std::string &text,
        const sol::table &participants )
{
    sol::state_view lua( state );
    sol::table line = lua.create_table();
    line["gendered"] = text;
    line["participants"] = participants;
    return line;
}

namespace
{
bool dialogue_participant_is_interlocutor( std::string_view role )
{
    if( role == "interlocutor" ) {
        return true;
    }
    if( role == "speaker" ) {
        return false;
    }
    throw std::invalid_argument( "dialogue participant must be speaker or interlocutor" );
}

var_info read_dialogue_variable( const sol::table &variable )
{
    static const std::map<std::string_view, var_type> scopes = {
        { "speaker", var_type::u }, { "interlocutor", var_type::npc },
        { "global", var_type::global }, { "conversation", var_type::context },
        { "indirect", var_type::var },
    };
    const std::string scope = variable.get<std::string>( "scope" );
    const auto type = scopes.find( scope );
    if( type == scopes.end() ) {
        throw std::invalid_argument( "unsupported dialogue variable scope: " + scope );
    }
    return var_info( type->second, variable.get<std::string>( "key" ) );
}

str_or_var read_dialogue_string_value( const sol::object &value )
{
    if( value.get_type() == sol::type::string ) {
        return str_or_var( value.as<std::string>() );
    }
    const sol::table variable = value.as<sol::table>();
    str_or_var result;
    result.val = read_dialogue_variable( variable );
    if( const auto fallback = variable.get<sol::optional<std::string>>( "fallback" ) ) {
        result.default_val = *fallback;
    }
    return result;
}

translation_or_var read_dialogue_translation_value( const sol::object &value )
{
    if( value.get_type() != sol::type::table ) {
        const detail::authored_text text = detail::read_singular_text( value, {}, "dialogue action" );
        return translation_or_var( text.translated ? text.native() : to_translation( text.raw ) );
    }
    const sol::table variable = value.as<sol::table>();
    translation_or_var result;
    result.val = read_dialogue_variable( variable );
    if( const auto fallback = variable.get<sol::optional<sol::object>>( "fallback" ) ) {
        const detail::authored_text text = detail::read_singular_text( *fallback, {}, "dialogue fallback" );
        result.default_val = text.translated ? text.native() : to_translation( text.raw );
    }
    return result;
}

std::vector<str_or_var> read_dialogue_string_values( const sol::table &values )
{
    std::vector<str_or_var> result;
    const std::size_t count = values.size();
    result.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        result.push_back( read_dialogue_string_value( values.raw_get<sol::object>( i ) ) );
    }
    return result;
}

static_dialogue_predicate combine_dialogue_predicates( const sol::table &values, bool all )
{
    std::vector<talk_predicate> rules;
    const std::size_t count = values.size();
    rules.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        rules.push_back( values.raw_get<const static_dialogue_predicate &>( i ).test );
    }
    return { [rules = std::move( rules ), all]( const const_dialogue & d )
    {
        const auto matches = [&]( const talk_predicate & rule ) {
            return rule( d );
        };
        return all ? std::all_of( rules.begin(), rules.end(), matches ) :
               std::any_of( rules.begin(), rules.end(), matches );
    } };
}
} // namespace

void install_static_dialogue_predicates( sol::state &lua, sol::table &content,
        const std::string &mod_id )
{
    sol::table predicates = lua.create_table();
    predicates.set_function( "handler", [&mod_id]( const std::string & id ) {
        if( id.empty() ) {
            throw std::invalid_argument( "dialogue predicate handler id must not be empty" );
        }
        return static_dialogue_predicate{ [owner = mod_id, id]( const const_dialogue & d )
        {
            return detail::invoke_ordered_dialogue_predicate( owner, id, d );
        } };
    } );
    predicates.set_function( "all", []( const sol::table & values ) {
        return combine_dialogue_predicates( values, true );
    } );
    predicates.set_function( "any", []( const sol::table & values ) {
        return combine_dialogue_predicates( values, false );
    } );
    predicates.set_function( "negate", []( const static_dialogue_predicate & value ) {
        return static_dialogue_predicate{ [test = value.test]( const const_dialogue & d )
        {
            return !test( d );
        } };
    } );
    predicates.set_function( "any_equal", []( const sol::table & values ) {
        return static_dialogue_predicate{ dialogue_data::any_equal(
                                              read_dialogue_string_values( values ) ) };
    } );
    predicates.set_function( "has_trait", []( const std::string & role, const sol::object & id ) {
        return static_dialogue_predicate{ dialogue_data::has_trait( read_dialogue_string_value( id ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_any_trait", []( const std::string & role, const sol::table & ids ) {
        return static_dialogue_predicate{ dialogue_data::has_any_trait( read_dialogue_string_values( ids ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_flag", []( const std::string & role, const sol::object & id ) {
        return static_dialogue_predicate{ dialogue_data::has_flag( read_dialogue_string_value( id ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "wears", []( const std::string & role, const sol::object & id ) {
        return static_dialogue_predicate{ dialogue_data::wears( read_dialogue_string_value( id ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_item", []( const std::string & role, const sol::object & id ) {
        return static_dialogue_predicate{ dialogue_data::has_item( read_dialogue_string_value( id ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_inventory", []( const std::string & role, const sol::object & id,
    sol::optional<double> count, sol::optional<double> charges ) {
        if( !count && !charges ) {
            throw std::invalid_argument( "dialogue inventory check requires a count or charges" );
        }
        return static_dialogue_predicate{ dialogue_data::has_items( read_dialogue_string_value( id ),
                dbl_or_var( count.value_or( 0.0 ) ), dbl_or_var( charges.value_or( 0.0 ) ),
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_effect", []( const std::string & role, const sol::object & id,
    sol::optional<double> intensity, const sol::optional<sol::object> &body_part ) {
        return static_dialogue_predicate{ dialogue_data::has_effect( read_dialogue_string_value( id ),
                dbl_or_var( intensity.value_or( -1.0 ) ),
                body_part ? read_dialogue_string_value( *body_part ) : str_or_var{},
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "has_mission", []( const sol::object & id ) {
        return static_dialogue_predicate{ dialogue_data::has_mission( read_dialogue_string_value( id ) ) };
    } );
    predicates.set_function( "actor_state", []( const std::string & role, const std::string & state ) {
        return static_dialogue_predicate{ dialogue_data::actor_state( state,
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "conversation_state", []( const std::string & state ) {
        return static_dialogue_predicate{ dialogue_data::conversation_state( state ) };
    } );
    predicates.set_function( "minimum_attribute", []( const std::string & role,
    const std::string & attribute, double minimum ) {
        return static_dialogue_predicate{ dialogue_data::minimum_attribute( attribute, minimum,
                dialogue_participant_is_interlocutor( role ) ) };
    } );
    predicates.set_function( "assigned_missions", []( unsigned int minimum,
    sol::optional<unsigned int> maximum ) {
        return static_dialogue_predicate{ dialogue_data::assigned_missions( minimum,
                maximum ? std::optional<std::size_t>( *maximum ) : std::nullopt ) };
    } );
    predicates.set_function( "available_missions", []( const std::string & role, unsigned int minimum,
    sol::optional<unsigned int> maximum ) {
        return static_dialogue_predicate{ dialogue_data::available_missions(
                                              dialogue_participant_is_interlocutor( role ), minimum,
                                              maximum ? std::optional<std::size_t>( *maximum ) : std::nullopt ) };
    } );
    content["dialogue_predicates"] = predicates;
}

dynamic_line_t read_static_dialogue_line( const sol::object &line, const std::string &source )
{
    if( line.get_type() == sol::type::nil ) {
        return {};
    }
    if( line.get_type() == sol::type::string ) {
        return dynamic_line_t( to_translation( line.as<std::string>() ) );
    }
    if( line.get_type() != sol::type::table ) {
        return dynamic_line_t( detail::read_singular_text( line, {}, "dialogue line" ).native() );
    }
    const sol::table options = line.as<sol::table>();
    const auto choices = options.get<sol::optional<sol::table>>( "choices" );
    const auto joined = options.get<sol::optional<sol::table>>( "joined" );
    const auto gendered = options.get<sol::optional<std::string>>( "gendered" );
    const auto condition = options.get<sol::optional<static_dialogue_predicate>>( "when" );
    const auto special = options.get<sol::optional<std::string>>( "special" );
    const auto handler = options.get<sol::optional<std::string>>( "handler" );
    if( choices.has_value() + joined.has_value() + gendered.has_value() + condition.has_value() +
        special.has_value() + handler.has_value() != 1 ) {
        throw std::invalid_argument( "dialogue line requires choices, joined lines, gendered text, a predicate, a handler, or a native line" );
    }
    if( choices || joined ) {
        const sol::table &lines = choices ? *choices : *joined;
        if( choices && lines.size() == 0 ) {
            throw std::invalid_argument( "random dialogue line requires at least one choice" );
        }
        std::vector<dynamic_line_t> entries;
        const std::size_t count = lines.size();
        entries.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            entries.push_back( read_static_dialogue_line( lines.raw_get<sol::object>( i ), source ) );
        }
        return choices ? dynamic_line_t::choose( std::move( entries ) ) :
               dynamic_line_t::join( std::move( entries ) );
    }
    if( condition ) {
        return dynamic_line_t::branch( condition->test,
                                       read_static_dialogue_line( options.raw_get<sol::object>( "yes" ), source ),
                                       read_static_dialogue_line( options.raw_get<sol::object>( "no" ), source ) );
    }
    if( handler ) {
        if( handler->empty() ) {
            throw std::invalid_argument( "dialogue line handler id must not be empty" );
        }
        return dynamic_line_t::callback( [mod_id = source, handler_id = *handler]( dialogue & d ) {
            return detail::invoke_ordered_dialogue_line( mod_id, handler_id, d );
        } );
    }
    if( special ) {
        if( *special == "hint" ) {
            return dynamic_line_t::hint();
        }
        if( *special == "consume_reason" ) {
            return dynamic_line_t::use_reason();
        }
        if( *special == "list_faction_camp_sites" ) {
            return dynamic_line_t::list_faction_camp_sites();
        }
        throw std::invalid_argument( "unsupported native dialogue line: " + *special );
    }
    const sol::table roles = options.get<sol::table>( "participants" );
    std::vector<std::string> participants = bounded_string_array( roles, "participants", 2,
        "gendered dialogue" );
    for( std::string &role : participants ) {
        role = dialogue_participant_is_interlocutor( role ) ? "npc" : "u";
    }
    return dynamic_line_t::gendered( *gendered, std::move( participants ) );
}

void validate_builtin_dialogue_action( const std::string &name )
{
    static const std::set<std::string_view> available = {
        "assign_mission", "mission_success", "mission_failure", "clear_mission", "mission_reward",
        "start_trade", "assign_guard", "stop_guard", "npc_die", "wake_up", "reveal_stats", "end_conversation",
        "insult_combat", "give_equipment", "give_aid", "give_all_aid", "bionic_install",
        "bionic_remove", "follow", "follow_only", "deny_follow", "deny_lead", "deny_equipment",
        "deny_train", "deny_personal_info", "hostile", "flee", "leave", "stop_following",
        "goto_location", "stranger_neutral", "start_mugging", "player_leaving", "drop_weapon",
        "drop_stolen_item", "remove_stolen_status", "player_weapon_away", "player_weapon_drop",
        "lead_to_safety", "start_training", "start_training_npc", "start_training_seminar",
        "npc_rules_menu", "clear_overrides", "npc_thankful", "nothing",
        "dismount", "find_mount", "morale_chat_activity", "drop_items_in_place",
        "start_camp", "basecamp_mission", "return_to_camp_duties", "repair_bionic_limbs",
        "bionic_install_allies", "bionic_remove_allies",
        "sort_loot", "do_chop_plank", "do_vehicle_deconstruct", "do_vehicle_repair",
        "select_vehicle_part_service", "quote_vehicle_full_repair", "start_vehicle_full_repair",
        "do_chop_trees", "do_fishing", "do_construction", "do_mining", "do_mopping",
        "do_read", "do_eread", "do_read_repeatedly", "do_study", "do_craft",
        "do_butcher", "do_farming", "assign_camp", "abandon_camp",
        "buy_cow", "buy_chicken", "buy_horse", "lesser_give_aid", "lesser_give_all_aid",
        "barber_beard", "barber_hair", "buy_haircut", "buy_shave",
        "revert_activity", "copy_npc_rules", "set_npc_pickup", "pick_style",
        "do_disassembly", "distribute_food_auto",
        "u_bulk_trade_accept", "npc_bulk_trade_accept", "u_bulk_donate", "npc_bulk_donate",
        "lightning", "u_vomit", "npc_vomit", "u_marlossify", "npc_marlossify",
        "u_die", "u_cancel_activity", "npc_cancel_activity", "u_prevent_death", "npc_prevent_death",
        "next_weather", "npc_gets_item", "npc_gets_item_to_use",
        "u_ranged_attack", "npc_ranged_attack",
        "open_dialogue", "take_control", "take_control_menu",
        "u_make_radio_representative", "npc_make_radio_representative",
        "u_wants_to_talk", "npc_wants_to_talk",
    };
    if( available.count( name ) == 0 ) {
        throw std::invalid_argument( "unsupported native dialogue action: " + name );
    }
}

namespace
{

static_dialogue_action make_give_equipment_dialogue_action( const sol::object &allowance )
{
    native_flex_writer json;
    json.start_object();
    json.member( "give_equipment" );
    json.start_object();
    json.member( "allowance" );
    if( allowance.is<int>() ) {
        json.write( allowance.as<int>() );
    } else if( allowance.get_type() == sol::type::table ) {
        const sol::table modifiers = allowance.as<sol::table>();
        const std::size_t count = checked_dense_array_size( modifiers, "give_equipment modifiers",
                                  std::numeric_limits<std::size_t>::max() );
        json.start_array();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table modifier = modifiers.raw_get<sol::table>( i );
            json.start_array();
            json.write( modifier.get<std::string>( "score" ) );
            json.write( modifier.get<int>( "scale" ) );
            json.end_array();
        }
        json.end_array();
    } else {
        throw std::invalid_argument( "dialogue give_equipment allowance must be an integer or modifier array" );
    }
    json.end_object();
    json.end_object();
    const JsonObject parsed_json = json.finish().get_object();
    talk_effect_t parsed;
    parsed.parse_sub_effect( parsed_json, {} );
    if( parsed.effects.size() != 1 ) {
        throw std::invalid_argument( "dialogue give_equipment failed to parse" );
    }
    return static_dialogue_action{ std::move( parsed.effects.front() ) };
}

std::vector<talk_effect_fun_t> read_conditional_dialogue_branch( const sol::object &value )
{
    std::vector<talk_effect_fun_t> branch;
    if( value.get_type() == sol::type::nil ) {
        return branch;
    }
    if( value.is<static_dialogue_action>() ) {
        branch.push_back( value.as<const static_dialogue_action &>().effect );
        return branch;
    }
    if( value.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue conditional branch must be an action or action array" );
    }
    const sol::table actions = value.as<sol::table>();
    const std::size_t count = checked_dense_array_size( actions, "dialogue conditional branch",
                              std::numeric_limits<std::size_t>::max() );
    branch.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        branch.push_back( actions.raw_get<const static_dialogue_action &>( i ).effect );
    }
    return branch;
}

static_dialogue_action make_conditional_dialogue_action( const static_dialogue_predicate &when,
        const sol::object &then_actions, const sol::optional<sol::object> &else_actions )
{
    std::vector<talk_effect_fun_t> on_true = read_conditional_dialogue_branch( then_actions );
    std::vector<talk_effect_fun_t> on_false =
        else_actions ? read_conditional_dialogue_branch( *else_actions )
        : std::vector<talk_effect_fun_t> {};
    return static_dialogue_action{
        talk_effect_fun_t( talk_effect_fun_t::func(
                               [test = when.test, on_true = std::move( on_true ),
                                on_false = std::move( on_false )]( ::dialogue & d )
    {
        const auto &selected = test( d ) ? on_true : on_false;
        for( const talk_effect_fun_t &step : selected ) {
            step( d );
        }
    } ) )
    };
}

void install_dialogue_variable_and_mission_actions( sol::table &actions,
        const std::string &mod_id )
{
    actions.set_function( "handler", [&mod_id]( const std::string & id ) {
        if( id.empty() ) {
            throw std::invalid_argument( "dialogue action handler id must not be empty" );
        }
        return static_dialogue_action{ talk_effect_fun_t( talk_effect_fun_t::func( [owner = mod_id, id]( ::dialogue & d )
        {
            detail::invoke_ordered_dialogue_action( owner, id, d );
        } ) ) };
    } );
    actions.set_function( "update_map", []( const sol::object & id,
    const sol::optional<sol::object> &terrain ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::update_map(
                    read_dialogue_string_value( id ), terrain ? read_dialogue_string_value( *terrain ) : str_or_var{} ) ) };
    } );
    actions.set_function( "notify_player", []( const sol::object & message,
    sol::optional<std::string> severity ) {
        const auto type = io::string_to_enum_optional<game_message_type>( severity.value_or( "neutral" ) );
        if( !type ) {
            throw std::invalid_argument( "unknown dialogue message severity" );
        }
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::notify_player(
                    read_dialogue_translation_value( message ), *type ) ) };
    } );
    actions.set_function( "open_conversation", []( const sol::object & topic ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::open_conversation(
                    read_dialogue_string_value( topic ) ) ) };
    } );
    actions.set_function( "record_time", []( const sol::table & target ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::record_time(
                    read_dialogue_variable( target ) ) ) };
    } );
    actions.set_function( "set_actor_value", []( const std::string & role, const std::string & key,
    const sol::object & value ) {
        std::vector<std::string> choices = value.get_type() == sol::type::string ?
                                           std::vector<std::string> { value.as<std::string>() } :
                                           bounded_string_array( value.as<sol::table>(), "values",
                                                   std::numeric_limits<std::size_t>::max(), "dialogue action" );
        if( choices.empty() ) {
            throw std::invalid_argument( "dialogue variable assignment needs at least one value" );
        }
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::set_actor_value(
                    dialogue_participant_is_interlocutor( role ), key, std::move( choices ) ) ) };
    } );
    actions.set_function( "record_turn", []( const std::string & role, const std::string & key ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::record_turn(
                    dialogue_participant_is_interlocutor( role ), key ) ) };
    } );
    actions.set_function( "clear_actor_value", []( const std::string & role, const std::string & key ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::clear_actor_value(
                    dialogue_participant_is_interlocutor( role ), key ) ) };
    } );
    actions.set_function( "set_string", []( const sol::table & target, const sol::table & values,
    sol::optional<bool> expand_tags ) {
        const std::size_t count = checked_dense_array_size( values, "dialogue string values",
                                  std::numeric_limits<std::size_t>::max() );
        if( count == 0 ) {
            throw std::invalid_argument( "dialogue variable assignment needs at least one value" );
        }
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::set_string(
                    read_dialogue_variable( target ), read_dialogue_string_values( values ),
                    expand_tags.value_or( false ) ) ) };
    } );
    actions.set_function( "set_translated_string", []( const sol::table & target,
            const sol::table & values,
    sol::optional<bool> expand_tags ) {
        const std::size_t count = checked_dense_array_size( values, "dialogue translation values",
                                  std::numeric_limits<std::size_t>::max() );
        if( count == 0 ) {
            throw std::invalid_argument( "dialogue variable assignment needs at least one translation" );
        }
        std::vector<translation_or_var> choices;
        choices.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            choices.push_back( read_dialogue_translation_value( values.raw_get<sol::object>( i ) ) );
        }
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::set_translated_string(
                    read_dialogue_variable( target ), std::move( choices ), expand_tags.value_or( false ) ) ) };
    } );
    actions.set_function( "assign_mission", []( const sol::object & id,
    sol::optional<double> deadline ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::assign_mission(
                    read_dialogue_string_value( id ), dbl_or_var( deadline.value_or( 0.0 ) ) ) ) };
    } );
    actions.set_function( "offer_mission", []( const sol::object & id ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::offer_mission(
                    read_dialogue_string_value( id ) ) ) };
    } );
    actions.set_function( "finish_mission", []( const sol::object & id, const sol::table & result ) {
        const auto success = result.get<sol::optional<bool>>( "success" );
        const auto step = result.get<sol::optional<int>>( "step" );
        if( success.has_value() == step.has_value() ) {
            throw std::invalid_argument( "dialogue mission completion requires one of success or step" );
        }
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::finish_mission(
                    read_dialogue_string_value( id ), success.value_or( false ),
                    step ? std::optional<int>( *step ) : std::nullopt ) ) };
    } );
    actions.set_function( "set_first_topic", []( const sol::object & topic ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::set_first_topic(
                    read_dialogue_string_value( topic ) ) ) };
    } );
    actions.set_function( "adjust_faction_trust", []( double amount ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::adjust_faction_trust(
                    dbl_or_var( amount ) ) ) };
    } );
    actions.set_function( "conditional", make_conditional_dialogue_action );
}

void install_dialogue_actor_and_trade_actions( sol::table &actions )
{
    actions.set_function( "add_effect", []( const std::string & role, const sol::object & id,
    const sol::table & options ) {
        const bool permanent = options.get_or( "permanent", false );
        const auto turns = options.get<sol::optional<int>>( "turns" );
        if( permanent == turns.has_value() ) {
            throw std::invalid_argument( "dialogue effect needs a turn duration or permanent flag" );
        }
        const auto body_part = options.get<sol::optional<sol::object>>( "body_part" );
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::add_effect(
                    dialogue_participant_is_interlocutor( role ), read_dialogue_string_value( id ),
                    duration_or_var( time_duration::from_turns( turns.value_or( 1 ) ) ),
                    body_part ? read_dialogue_string_value( *body_part ) : str_or_var( "bp_null" ),
                    permanent, options.get_or( "force", false ),
                    dbl_or_var( options.get_or( "intensity", 0.0 ) ) ) ) };
    } );
    actions.set_function( "remove_effects", []( const std::string & role, const sol::table & ids,
    const sol::optional<sol::object> &body_part ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::remove_effects(
                    dialogue_participant_is_interlocutor( role ), read_dialogue_string_values( ids ),
                    body_part ? read_dialogue_string_value( *body_part ) : str_or_var( "bp_null" ) ) ) };
    } );
    actions.set_function( "replace_mutation", []( const std::string & role, const sol::object & id,
    const sol::optional<sol::object> &variant ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::replace_mutation(
                    dialogue_participant_is_interlocutor( role ), read_dialogue_string_value( id ),
                    variant ? read_dialogue_string_value( *variant ) : str_or_var{} ) ) };
    } );
    actions.set_function( "remove_items", []( const std::string & role, const sol::object & id ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::remove_items(
                    dialogue_participant_is_interlocutor( role ), read_dialogue_string_value( id ) ) ) };
    } );
    actions.set_function( "set_ally_rule", []( const sol::object & rule, bool enabled ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::set_ally_rule(
                    read_dialogue_string_value( rule ), enabled ) ) };
    } );
    actions.set_function( "purchase_pet", []( const sol::object & id, const sol::table & options ) {
        const auto name = options.get<sol::optional<sol::object>>( "name" );
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::purchase_pet(
                    read_dialogue_string_value( id ), dbl_or_var( options.get_or( "cost", 0 ) ),
                    dbl_or_var( options.get_or( "count", 1 ) ), options.get_or( "pacified", false ),
                    name ? read_dialogue_translation_value( *name ) : translation_or_var{} ) ) };
    } );
    actions.set_function( "transfer_items", []( const sol::object & id, sol::optional<int> count,
    sol::optional<int> debt ) {
        return static_dialogue_action{ talk_effect_fun_t( dialogue_action::transfer_items(
                    read_dialogue_string_value( id ), dbl_or_var( count.value_or( 1 ) ),
                    dbl_or_var( debt.value_or( 0 ) ) ) ) };
    } );
    actions.set_function( "give_equipment", make_give_equipment_dialogue_action );
}

} // namespace

void install_static_dialogue_actions( sol::state &lua, sol::table &content,
                                      const std::string &mod_id )
{
    sol::table actions = lua.create_table();
    install_dialogue_variable_and_mission_actions( actions, mod_id );
    install_dialogue_actor_and_trade_actions( actions );
    content["dialogue_actions"] = actions;
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
