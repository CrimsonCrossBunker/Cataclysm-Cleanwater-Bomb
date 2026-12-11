#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_HANDLES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_HANDLES_H

#include "scripting/lua_platform/lua_platform_content_presentation.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/dialogue/dialogue.h"
#include "domains/systems/game_constants.h"
#include <exception>
#include <functional>
#include <iterator>
#include <type_traits>
#include <unordered_map>

enum class distraction_type : int;


#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_type.h"
#include "domains/map/clzones.h"
#include "domains/systems/end_screen.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/event_statistics.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/help.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"


namespace cata::lua_platform::presentation_detail
{
enum class definition_operation : int {
    add,
    replace,
    edit,
    append,
    upsert
};

enum class handle_lifecycle : int {
    building,
    committed,
    discarded
};

struct owner_token {
    std::string mod_id;
    std::size_t generation = 0;
    handle_lifecycle lifecycle = handle_lifecycle::building;
};

struct score_definition_data {
    std::string id;
    std::string statistic;
    detail::authored_text description;
    bool registered = false;
};

struct overlay_order_definition_data {
    std::string id = "global";
    std::map<std::string, std::int64_t> orders;
    bool registered = false;
};

struct zone_type_definition_data {
    std::string id;
    detail::authored_text name;
    detail::authored_text description;
    std::string display_field;
    bool can_be_personal = false;
    bool hidden = false;
    bool registered = false;
};

struct speech_pool_definition_data {
    std::string id;
    std::vector<std::pair<detail::authored_text, std::int64_t>> lines;
    bool registered = false;
};

struct end_screen_definition_data {
    std::string id;
    std::string picture;
    std::int64_t priority = 0;
    std::vector<std::tuple<std::int64_t, std::int64_t, std::string>> information;
    std::string last_words_label;
    std::string condition_handler;
    bool registered = false;
};

struct activity_type_definition_data {
    std::string id;
    detail::authored_text verb;
    bool rooted = false;
    bool interruptable = true;
    bool interruptable_with_keyboard = true;
    std::string based_on = "speed";
    bool can_resume = true;
    bool multi_activity = false;
    bool fetch_items_to_zone = true;
    bool refuel_fires = false;
    bool auto_needs = false;
    bool mute_npc_completion = false;
    double activity_level = NO_EXERCISE;
    std::set<std::string> ignored_distractions;
    std::string do_turn_handler;
    std::string completion_handler;
    bool registered = false;
};

struct help_topic_definition_data {
    std::string id;
    detail::authored_text title;
    std::optional<std::int64_t> order;
    std::vector<detail::authored_text> paragraphs;
    bool registered = false;
};

struct snippet_entry_definition_data {
    std::string id;
    detail::authored_text text;
    detail::authored_text name;
    std::int64_t weight = 1;
    std::string examine_handler;
};

struct snippet_category_definition_data {
    std::string id;
    std::vector<snippet_entry_definition_data> entries;
    bool registered = false;
};

struct playlist_definition_data {
    std::string id;
    bool shuffle = false;
    std::vector<std::pair<std::string, std::int64_t>> tracks;
    bool registered = false;
};

struct sound_effect_definition_data {
    std::string id;
    std::string variant = "default";
    std::string season;
    std::optional<bool> indoors;
    std::optional<bool> night;
    std::int64_t volume = 100;
    std::vector<std::string> files;
    bool registered = false;
};

template<typename Definition>
void require_building_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &definition, const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
    if( definition.registered ) {
        throw std::runtime_error( std::string( kind ) +
                                  " definition is already registered" );
    }
}

template<typename Definition>
void require_readable_handle( const std::shared_ptr<owner_token> &token,
                              const Definition &, const char *kind )
{
    if( !token || token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( std::string( "stale " ) + kind +
                                  " definition handle" );
    }
}

struct score_definition_handle {
    std::shared_ptr<score_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "score" );
        return definition->id;
    }
};

struct overlay_order_definition_handle {
    std::shared_ptr<overlay_order_definition_data> definition;
    std::shared_ptr<owner_token> token;

    overlay_order_definition_handle &mutation( const std::string &mutation_id,
            const std::int64_t order ) {
        require_building_handle( token, *definition, "overlay order" );
        if( mutation_id.empty() || !definition->orders.emplace( mutation_id, order ).second ) {
            throw std::runtime_error( "overlay order requires unique non-empty mutation ids" );
        }
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "overlay order" );
        return definition->id;
    }
};

struct zone_type_definition_handle {
    std::shared_ptr<zone_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "zone type" );
        return definition->id;
    }
};

struct speech_pool_definition_handle {
    std::shared_ptr<speech_pool_definition_data> definition;
    std::shared_ptr<owner_token> token;

    speech_pool_definition_handle &line( const sol::object &sound,
                                         const std::int64_t volume ) {
        require_building_handle( token, *definition, "speech pool" );
        detail::authored_text text = detail::read_singular_text(
                                         sound, {}, "SpeechPool.line" );
        if( text.empty() ) {
            throw std::runtime_error( "speech-pool line cannot be empty" );
        }
        definition->lines.emplace_back( std::move( text ), volume );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "speech pool" );
        return definition->id;
    }
};

struct end_screen_definition_handle {
    std::shared_ptr<end_screen_definition_data> definition;
    std::shared_ptr<owner_token> token;

    end_screen_definition_handle &info( const std::int64_t column,
                                        const std::int64_t row,
                                        const std::string &text ) {
        require_building_handle( token, *definition, "end screen" );
        if( text.empty() ) {
            throw std::runtime_error( "end-screen information text cannot be empty" );
        }
        definition->information.emplace_back( column, row, text );
        return *this;
    }

    end_screen_definition_handle &condition( const std::string &handler_id ) {
        require_building_handle( token, *definition, "end screen" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "end-screen condition handler cannot be empty" );
        }
        definition->condition_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "end screen" );
        return definition->id;
    }
};

struct activity_type_definition_handle {
    std::shared_ptr<activity_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    activity_type_definition_handle &ignore( const std::string &distraction ) {
        require_building_handle( token, *definition, "activity type" );
        if( distraction.empty() ||
            !definition->ignored_distractions.insert( distraction ).second ) {
            throw std::runtime_error(
                "activity type requires unique non-empty ignored distractions" );
        }
        return *this;
    }

    activity_type_definition_handle &on_turn( const std::string &handler_id ) {
        require_building_handle( token, *definition, "activity type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "activity-type turn handler cannot be empty" );
        }
        definition->do_turn_handler = handler_id;
        return *this;
    }

    activity_type_definition_handle &on_finish( const std::string &handler_id ) {
        require_building_handle( token, *definition, "activity type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "activity-type completion handler cannot be empty" );
        }
        definition->completion_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "activity type" );
        return definition->id;
    }
};

struct help_topic_definition_handle {
    std::shared_ptr<help_topic_definition_data> definition;
    std::shared_ptr<owner_token> token;

    help_topic_definition_handle &paragraph( const sol::object &value ) {
        require_building_handle( token, *definition, "help topic" );
        detail::authored_text text = detail::read_singular_text(
                                         value, {}, "HelpTopic.paragraph" );
        if( text.empty() ) {
            throw std::runtime_error( "help-topic paragraph cannot be empty" );
        }
        definition->paragraphs.push_back( std::move( text ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "help topic" );
        return definition->id;
    }
};

struct snippet_category_definition_handle {
    std::shared_ptr<snippet_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    snippet_category_definition_handle &text( const sol::object &value,
            const sol::optional<std::int64_t> &weight ) {
        require_building_handle( token, *definition, "snippet category" );
        if( !value.valid() || value.get_type() == sol::type::nil ) {
            throw std::runtime_error( "snippet text is required" );
        }
        detail::authored_text text = detail::read_singular_text(
                                         value, {}, "SnippetCategory.text" );
        definition->entries.push_back( snippet_entry_definition_data{
            std::string(), std::move( text ), {}, weight.value_or( 1 ), std::string()
        } );
        return *this;
    }

    snippet_category_definition_handle &entry( const sol::table &options ) {
        require_building_handle( token, *definition, "snippet category" );
        snippet_entry_definition_data value;
        const std::string id = options.get_or( "id", std::string() );
        const detail::authored_text text = detail::read_singular_text(
                                               options.get<sol::object>( "text" ), {},
                                               "SnippetCategory.entry text" );
        const detail::authored_text name = detail::read_singular_text(
                                               options.get<sol::object>( "name" ), {},
                                               "SnippetCategory.entry name" );
        const std::int64_t weight = options.get_or<std::int64_t>( "weight", 1 );
        const std::string examine_handler = options.get_or(
                                                "on_examine", std::string() );
        if( id.empty() || text.empty() ) {
            throw std::runtime_error(
                "named snippet entries require non-empty id and text" );
        }
        value.id = std::move( id );
        value.text = std::move( text );
        value.name = std::move( name );
        value.weight = weight;
        value.examine_handler = std::move( examine_handler );
        definition->entries.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "snippet category" );
        return definition->id;
    }
};

struct playlist_definition_handle {
    std::shared_ptr<playlist_definition_data> definition;
    std::shared_ptr<owner_token> token;

    playlist_definition_handle &track( const std::string &file,
                                       const sol::optional<std::int64_t> &volume ) {
        require_building_handle( token, *definition, "playlist" );
        if( file.empty() ) {
            throw std::runtime_error( "playlist track file cannot be empty" );
        }
        definition->tracks.emplace_back( file, volume.value_or( 100 ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "playlist" );
        return definition->id;
    }
};

struct sound_effect_definition_handle {
    std::shared_ptr<sound_effect_definition_data> definition;
    std::shared_ptr<owner_token> token;

    sound_effect_definition_handle &file( const std::string &path ) {
        require_building_handle( token, *definition, "sound effect" );
        if( path.empty() ) {
            throw std::runtime_error( "sound effect file cannot be empty" );
        }
        definition->files.push_back( path );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "sound effect" );
        return definition->id;
    }
};

template<typename Definition>
struct catalog_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<Definition> definition;
};

using score_registration = catalog_registration<score_definition_data>;

using overlay_order_registration = catalog_registration<overlay_order_definition_data>;

using zone_type_registration = catalog_registration<zone_type_definition_data>;

using speech_pool_registration = catalog_registration<speech_pool_definition_data>;

using end_screen_registration = catalog_registration<end_screen_definition_data>;

using activity_type_registration = catalog_registration<activity_type_definition_data>;

using help_topic_registration = catalog_registration<help_topic_definition_data>;

using snippet_category_registration = catalog_registration<snippet_category_definition_data>;

using playlist_registration = catalog_registration<playlist_definition_data>;

using sound_effect_registration = catalog_registration<sound_effect_definition_data>;

using sound_effect_preload_registration = catalog_registration<sound_effect_definition_data>;

std::string operation_name( const definition_operation operation );
std::optional<based_on_type> platform_activity_based_on( std::string value );
std::uint64_t fnv1a( const std::string_view value,
                     std::uint64_t state = 1469598103934665603ULL );
void hash_part( std::uint64_t &state, const std::string_view value );
void hash_part( std::uint64_t &state, const detail::authored_text &value );
} // namespace cata::lua_platform::presentation_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_HANDLES_H
