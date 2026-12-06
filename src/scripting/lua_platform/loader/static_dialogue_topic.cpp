#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <iterator>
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

#include "domains/dialogue/dialogue.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "domains/npc/npc_opinion.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"

namespace cata::lua_platform::loader_detail
{

talk_effect_fun_t read_static_mission_reward( const sol::table &reward )
{
    const auto item = reward.get<sol::optional<std::string>>( "item" );
    const auto group = reward.get<sol::optional<std::string>>( "group" );
    const auto container = reward.get<sol::optional<std::string>>( "container" );
    if( item.has_value() == group.has_value() || ( group && container ) ) {
        throw std::invalid_argument( "mission reward requires an item with optional container, or a group" );
    }
    return dialogue_action::mission_item_reward( item ? *item : *group, reward.get_or( "count", 1 ),
            container.value_or( "" ), group.has_value(), reward.get_or( "preview", true ) );
}

std::optional<talk_effect_t> read_static_dialogue_actions( const sol::table &outcome,
        const std::string &source, detail::mission_phase_handlers *handlers )
{
    const auto actions = outcome.get<sol::optional<sol::table>>( "actions" );
    if( !actions ) {
        return std::nullopt;
    }
    if( outcome.get<sol::optional<sol::table>>( "native_actions" ) ) {
        throw std::invalid_argument( "dialogue outcome cannot specify both actions and native_actions" );
    }
    const std::size_t count = checked_dense_array_size( *actions, "dialogue actions",
        std::numeric_limits<std::size_t>::max() );
    const JsonObject empty = empty_native_object();
    talk_effect_t result;
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object action = actions->raw_get<sol::object>( i );
        if( action.get_type() == sol::type::string ) {
            const std::string name = action.as<std::string>();
            validate_builtin_dialogue_action( name );
            result.parse_string_effect( name, empty, source );
        } else if( handlers && action.get_type() == sol::type::table ) {
            const sol::table step = action.as<sol::table>();
            if( const auto handler = step.get<sol::optional<std::string>>( "handler" ) ) {
                if( handler->empty() || std::distance( step.begin(), step.end() ) != 1 ) {
                    throw std::invalid_argument( "mission callback step requires a single nonempty handler" );
                }
                handlers->emplace_back( result.effects.size(), *handler );
            } else {
                result.set_effect( read_static_mission_reward( step ) );
            }
        } else {
            result.set_effect( action.as<const static_dialogue_action &>().effect );
        }
    }
    return result;
}

namespace
{
npc_opinion read_static_dialogue_opinion( const sol::table &t )
{
    npc_opinion result;
    result.trust = t.get_or( "trust", 0 );
    result.fear = t.get_or( "fear", 0 );
    result.value = t.get_or( "value", 0 );
    result.anger = t.get_or( "anger", 0 );
    result.owed = t.get_or( "owed", 0 );
    result.sold = t.get_or( "sold", 0 );
    return result;
}

talk_entry_rules read_static_dialogue_entry( const sol::table &entry, const std::string &source )
{
    talk_entry_rules rules;
    if( const auto predicate = entry.get<sol::optional<static_dialogue_predicate>>( "when" ) ) {
        rules.condition = predicate->test;
    }
    if( const auto once = entry.get<sol::optional<std::string>>( "once" ) ) {
        rules.once = *once;
    }
    auto actions = read_static_dialogue_actions( entry, source );
    const auto opinion = entry.get<sol::optional<sol::table>>( "opinion" );
    const auto mission_opinion = entry.get<sol::optional<sol::table>>( "mission_opinion" );
    if( !actions && !opinion && !mission_opinion ) {
        throw std::invalid_argument( "dialogue entry rule requires actions" );
    }
    if( actions ) {
        rules.actions = std::move( *actions );
    }
    if( opinion ) {
        rules.actions.opinion = read_static_dialogue_opinion( *opinion );
    }
    if( mission_opinion ) {
        rules.actions.mission_opinion = read_static_dialogue_opinion( *mission_opinion );
    }
    return rules;
}

talk_response_rules read_static_dialogue_rules( const sol::table &reply, const std::string &source )
{
    talk_response_rules rules;
    if( const auto predicate = reply.get<sol::optional<static_dialogue_predicate>>( "when" ) ) {
        rules.condition = predicate->test;
    }
    if( const auto predicate = reply.get<sol::optional<static_dialogue_predicate>>( "show_when" ) ) {
        if( reply.get_or( "show_always", false ) ) {
            throw std::invalid_argument( "dialogue reply cannot set both show_always and show_when" );
        }
        rules.show_condition = predicate->test;
    }
    const auto text_when = reply.get<sol::optional<static_dialogue_predicate>>( "text_when" );
    const sol::object raw_false_text = reply.raw_get<sol::object>( "false_text" );
    const bool has_false_text = raw_false_text.valid() && raw_false_text.get_type() != sol::type::nil;
    if( text_when.has_value() != has_false_text ) {
        throw std::invalid_argument(
            "dialogue reply text_when and false_text must be specified together" );
    }
    if( text_when ) {
        rules.text_condition = text_when->test;
        rules.false_text = detail::read_singular_text(
                               raw_false_text, {}, "dialogue reply false_text" ).native();
    }
    if( const auto trial = reply.get<sol::optional<sol::table>>( "trial" ) ) {
        if( const auto predicate = trial->get<sol::optional<static_dialogue_predicate>>( "when" ) ) {
            rules.trial_condition = predicate->test;
        }
    }
    rules.success_actions = read_static_dialogue_actions( reply, source );
    if( const auto success = reply.get<sol::optional<sol::table>>( "success" ) ) {
        if( rules.success_actions ) {
            throw std::invalid_argument( "dialogue reply actions belong inside its success outcome" );
        }
        rules.success_actions = read_static_dialogue_actions( *success, source );
    } else if( rules.success_actions && !reply.get<sol::optional<std::string>>( "next_topic" ) ) {
        throw std::invalid_argument( "dialogue reply actions require a next topic" );
    }
    if( const auto failure = reply.get<sol::optional<sol::table>>( "failure" ) ) {
        rules.failure_actions = read_static_dialogue_actions( *failure, source );
    }
    return rules;
}
} // namespace

void write_static_dialogue_native_actions( native_flex_writer &json, const sol::table &options,
        const char *context )
{
    if( const auto actions = options.get<sol::optional<sol::table>>( "native_actions" ) ) {
        const auto names = bounded_string_array( *actions, "native_actions",
            std::numeric_limits<std::size_t>::max(), context );
        for( const std::string &name : names ) {
            validate_builtin_dialogue_action( name );
        }
        json.member( "effect", names );
    }
}

namespace
{
void write_static_dialogue_outcome( native_flex_writer &json, const sol::table &outcome )
{
    write_placement_member<std::string>( json, outcome, "next_topic", "topic" );
    write_static_dialogue_native_actions( json, outcome, "dialogue reply" );
    for( const char *field : {
             "opinion", "mission_opinion"
         } ) {
        if( const auto opinion = outcome.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            json.start_object();
            write_item_fields<int>( json, *opinion, {
                { "trust", "trust" }, { "fear", "fear" }, { "value", "value" },
                { "anger", "anger" }, { "owed", "owed" }, { "sold", "sold" },
            } );
            json.end_object();
        }
    }
}

void write_static_dialogue_trial( native_flex_writer &json, const sol::table &trial )
{
    static const std::map<std::string_view, std::string_view> trial_kinds = {
        { "none", "NONE" }, { "lie", "LIE" }, { "persuade", "PERSUADE" },
        { "intimidate", "INTIMIDATE" }, { "skill_check", "SKILL_CHECK" },
        { "condition", "CONDITION" },
    };
    json.member( "trial" );
    json.start_object();
    if( const auto kind = trial.get<sol::optional<std::string>>( "kind" ) ) {
        const auto native = trial_kinds.find( *kind );
        if( native == trial_kinds.end() ) {
            throw std::invalid_argument( "unsupported dialogue trial: " + *kind );
        }
        json.member( "type", native->second );
    }
    write_placement_member<int>( json, trial, "difficulty", "difficulty" );
    write_placement_member<std::string>( json, trial, "skill", "skill_required" );
    if( const auto modifiers = trial.get<sol::optional<sol::table>>( "modifiers" ) ) {
        json.member( "mod" );
        json.start_array();
        for( std::size_t i = 1, count = modifiers->size(); i <= count; ++i ) {
            const sol::table modifier = modifiers->raw_get<sol::table>( i );
            json.start_array();
            json.write( modifier.get<std::string>( "score" ) );
            json.write( modifier.get<int>( "scale" ) );
            json.end_array();
        }
        json.end_array();
    }
    json.end_object();
}

void write_static_dialogue_reply( native_flex_writer &json, const sol::table &reply )
{
    json.start_object();
    write_item_text( json, "text", reply.raw_get<sol::object>( "text" ), false );
    write_static_dialogue_outcome( json, reply );
    write_item_fields<bool>( json, reply, {
        { "switch", "switch" }, { "default", "default" }, { "show_always", "show_always" },
    } );
    write_item_fields<std::string>( json, reply, {
        { "show_reason", "show_reason" }, { "failure_topic", "failure_topic" },
    } );
    write_item_text( json, "failure_explanation", reply.raw_get<sol::object>( "failure_explanation" ),
                     false );
    if( const auto trial = reply.get<sol::optional<sol::table>>( "trial" ) ) {
        write_static_dialogue_trial( json, *trial );
    }
    for( const char *field : {
             "success", "failure"
         } ) {
        if( const auto outcome = reply.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            json.start_object();
            write_static_dialogue_outcome( json, *outcome );
            json.end_object();
        }
    }
    json.end_object();
}
} // namespace

void load_static_dialogue_topic( const sol::table &options, const std::string &source )
{
    native_flex_writer json;
    json.start_object();
    json.member( "type", "talk_topic" );
    const sol::object id = options.raw_get<sol::object>( "id" );
    if( id.get_type() == sol::type::table ) {
        write_bounded_string_array( json, "id", id.as<sol::table>(), "id",
                                    std::numeric_limits<std::size_t>::max(), "dialogue topic",
                                    "dialogue topic requires at least one id" );
    } else {
        json.member( "id", id.as<std::string>() );
    }
    talk_topic_rules rules;
    const sol::object line = options.raw_get<sol::object>( "line" );
    if( line.get_type() != sol::type::nil ) {
        rules.line = read_static_dialogue_line( line, source );
    }
    write_item_fields<bool>( json, options, {
        { "insert_before_standard_exits", "insert_before_standard_exits" },
        { "replace_native_replies", "replace_built_in_responses" },
    } );
    if( const auto replies = options.get<sol::optional<sol::table>>( "replies" ) ) {
        json.member( "responses" );
        json.start_array();
        for( std::size_t i = 1, count = replies->size(); i <= count; ++i ) {
            const sol::table reply = replies->raw_get<sol::table>( i );
            rules.responses.push_back( read_static_dialogue_rules( reply, source ) );
            write_static_dialogue_reply( json, reply );
        }
        json.end_array();
    }
    if( const auto repeats = options.get<sol::optional<sol::table>>( "repeat_replies" ) ) {
        json.member( "repeat_responses" );
        json.start_array();
        for( std::size_t i = 1, count = repeats->size(); i <= count; ++i ) {
            const sol::table repeat = repeats->raw_get<sol::table>( i );
            json.start_object();
            write_item_ids( json, repeat, { { "items", "for_item" }, { "categories", "for_category" } } );
            if( repeat.get_or( "interlocutor_inventory", false ) ) {
                json.member( "is_npc", true );
            }
            if( repeat.get_or( "include_containers", false ) ) {
                json.member( "include_containers", true );
            }
            json.member( "response" );
            const sol::table reply = repeat.get<sol::table>( "reply" );
            rules.repeats.push_back( read_static_dialogue_rules( reply, source ) );
            write_static_dialogue_reply( json, reply );
            json.end_object();
        }
        json.end_array();
    }
    if( const auto entries = options.get<sol::optional<sol::table>>( "on_enter" ) ) {
        for( std::size_t i = 1, count = entries->size(); i <= count; ++i ) {
            rules.on_enter.push_back( read_static_dialogue_entry( entries->raw_get<sol::table>( i ), source ) );
        }
    }
    json.end_object();

    // Use the native accumulator so same-id contributions and aliases retain
    // their JSON/Lua interleaving, including replies inserted above exits.
    const JsonObject definition = json.finish().get_object();
    static_cast<void>( definition.get_string( "type" ) );
    load_ordered_talk_topic( definition, source, &rules );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
