#include "scripting/lua_platform/lua_platform_content_presentation.h"

#include <exception>
#include <type_traits>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_presentation/impl.h"

namespace cata::lua_platform::presentation_detail
{
std::string operation_name( const definition_operation operation )
{
    switch( operation ) {
        case definition_operation::add:
            return "add";
        case definition_operation::replace:
            return "replace";
        case definition_operation::edit:
            return "edit";
        case definition_operation::append:
            return "append";
        case definition_operation::upsert:
            return "upsert";
    }
    return "unknown";
}

std::optional<based_on_type> platform_activity_based_on( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::tolower( ch ) );
    } );
    if( value == "time" ) {
        return based_on_type::TIME;
    }
    if( value == "speed" ) {
        return based_on_type::SPEED;
    }
    if( value == "neither" ) {
        return based_on_type::NEITHER;
    }
    return std::nullopt;
}

std::uint64_t fnv1a( const std::string_view value,
                     std::uint64_t state )
{
    for( const unsigned char byte : value ) {
        state ^= byte;
        state *= 1099511628211ULL;
    }
    return state;
}

void hash_part( std::uint64_t &state, const std::string_view value )
{
    state = fnv1a( std::to_string( value.size() ), state );
    state = fnv1a( ":", state );
    state = fnv1a( value, state );
    state = fnv1a( ";", state );
}

void hash_part( std::uint64_t &state, const detail::authored_text &value )
{
    hash_part( state, value.raw );
    hash_part( state, value.translated ? "localized" : "literal" );
    if( value.translated ) {
        hash_part( state, value.translated->context ? "context" : "no_context" );
        if( value.translated->context ) {
            hash_part( state, *value.translated->context );
        }
        hash_part( state, value.translated->plural ? "plural" : "singular" );
        if( value.translated->plural ) {
            hash_part( state, *value.translated->plural );
        }
    }
}

} // namespace cata::lua_platform::presentation_detail

namespace cata::lua_platform
{
presentation_content_transaction::presentation_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{
}

presentation_content_transaction::~presentation_content_transaction() = default;

namespace
{

template<typename Impl>
void install_presentation_constructors( Impl *const transaction,
                                        sol::table &content )
{
    content.set_function( "Score", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const std::string id = options.get_or( "id", std::string() );
        const std::string statistic = options.get_or( "statistic", std::string() );
        const detail::authored_text description = detail::read_singular_text(
                options.get<sol::object>( "description" ), {}, "Score.description" );
        auto definition = std::make_shared<score_definition_data>();
        definition->id = id;
        definition->statistic = statistic;
        definition->description = description;
        return score_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "OverlayOrder", [transaction]() {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        return overlay_order_definition_handle{
            std::make_shared<overlay_order_definition_data>(), transaction->token
        };
    } );
    content.set_function( "ZoneType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const std::string id = options.get_or( "id", std::string() );
        const detail::authored_text name = detail::read_singular_text(
                                               options.get<sol::object>( "name" ), {}, "ZoneType.name" );
        const detail::authored_text description = detail::read_singular_text(
                options.get<sol::object>( "description" ), {}, "ZoneType.description" );
        const std::string display_field = options.get_or(
                                              "display_field", std::string() );
        const bool can_be_personal = options.get_or( "can_be_personal", false );
        const bool hidden = options.get_or( "hidden", false );
        auto definition = std::make_shared<zone_type_definition_data>();
        definition->id = id;
        definition->name = name;
        definition->description = description;
        definition->display_field = display_field;
        definition->can_be_personal = can_be_personal;
        definition->hidden = hidden;
        return zone_type_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "SpeechPool", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<speech_pool_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return speech_pool_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "EndScreen", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<end_screen_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->picture = options.get_or( "picture", std::string() );
        definition->priority = options.get_or<std::int64_t>( "priority", 0 );
        definition->last_words_label = options.get_or(
                                           "last_words_label", std::string() );
        return end_screen_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ActivityType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const std::string id = options.get_or( "id", std::string() );
        const detail::authored_text verb = detail::read_singular_text(
                                               options.get<sol::object>( "verb" ), {}, "ActivityType.verb" );
        const bool rooted = options.get_or( "rooted", false );
        const bool interruptable = options.get_or( "interruptable", true );
        const bool interruptable_with_keyboard = options.get_or(
                "interruptable_with_keyboard", true );
        const std::string based_on = options.get_or( "based_on", std::string( "speed" ) );
        const bool can_resume = options.get_or( "can_resume", true );
        const bool multi_activity = options.get_or( "multi_activity", false );
        const bool fetch_items_to_zone = options.get_or( "fetch_items_to_zone", true );
        const bool refuel_fires = options.get_or( "refuel_fires", false );
        const bool auto_needs = options.get_or( "auto_needs", false );
        const bool mute_npc_completion = options.get_or( "mute_npc_completion", false );
        const double activity_level = options.get_or( "activity_level", 1.0 );
        auto definition = std::make_shared<activity_type_definition_data>();
        definition->id = id;
        definition->verb = verb;
        definition->rooted = rooted;
        definition->interruptable = interruptable;
        definition->interruptable_with_keyboard = interruptable_with_keyboard;
        definition->based_on = based_on;
        definition->can_resume = can_resume;
        definition->multi_activity = multi_activity;
        definition->fetch_items_to_zone = fetch_items_to_zone;
        definition->refuel_fires = refuel_fires;
        definition->auto_needs = auto_needs;
        definition->mute_npc_completion = mute_npc_completion;
        definition->activity_level = activity_level;
        return activity_type_definition_handle{ std::move( definition ), transaction->token };
    } );
}

template<typename Impl>
void install_presentation_audio_and_help_constructors(
    Impl *const transaction, sol::table &content )
{
    content.set_function( "HelpTopic", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const std::string id = options.get_or( "id", std::string() );
        const detail::authored_text title = detail::read_singular_text(
                                                options.get<sol::object>( "title" ), {}, "HelpTopic.title" );
        std::optional<std::int64_t> order;
        if( const sol::optional<std::int64_t> requested_order =
                options.get<sol::optional<std::int64_t>>( "order" ) ) {
            order = *requested_order;
        }
        auto definition = std::make_shared<help_topic_definition_data>();
        definition->id = id;
        definition->title = title;
        definition->order = order;
        return help_topic_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "SnippetCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<snippet_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return snippet_category_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Playlist", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<playlist_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->shuffle = options.get_or( "shuffle", false );
        return playlist_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "SoundEffect", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<sound_effect_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->variant = options.get_or( "variant", std::string( "default" ) );
        definition->season = options.get_or( "season", std::string() );
        if( const sol::optional<bool> indoors =
                options.get<sol::optional<bool>>( "is_indoors" ) ) {
            definition->indoors = *indoors;
        }
        if( const sol::optional<bool> night =
                options.get<sol::optional<bool>>( "is_night" ) ) {
            definition->night = *night;
        }
        definition->volume = options.get_or<std::int64_t>( "volume", 100 );
        return sound_effect_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "SoundEffectPreload", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<sound_effect_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->variant = options.get_or( "variant", std::string( "default" ) );
        definition->season = options.get_or( "season", std::string() );
        if( const sol::optional<bool> indoors =
                options.get<sol::optional<bool>>( "is_indoors" ) ) {
            definition->indoors = *indoors;
        }
        if( const sol::optional<bool> night =
                options.get<sol::optional<bool>>( "is_night" ) ) {
            definition->night = *night;
        }
        return sound_effect_definition_handle{ std::move( definition ), transaction->token };
    } );
}

template<typename Impl>
void install_presentation_editors( Impl *const transaction,
                                   sol::table &content )
{
    auto edit_catalog = [transaction]( const std::string & id, auto & registrations,
    const char *kind ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const auto found = std::find_if( registrations.rbegin(), registrations.rend(),
        [&id]( const auto & entry ) {
            return entry.definition->id == id;
        } );
        if( found == registrations.rend() ) {
            throw std::runtime_error( std::string( "edit_" ) + kind +
                                      " requires a definition staged earlier by this Mod" );
        }
        auto definition = std::make_shared < std::decay_t < decltype( *found->definition ) >> (
                              *found->definition );
        definition->registered = false;
        return definition;
    };
    content.set_function( "edit_score", [transaction, edit_catalog]( const std::string & id ) {
        return score_definition_handle{
            edit_catalog( id, transaction->scores, "score" ), transaction->token
        };
    } );
    content.set_function( "edit_overlay_order", [transaction, edit_catalog]() {
        return overlay_order_definition_handle{
            edit_catalog( "global", transaction->overlay_orders, "overlay_order" ),
            transaction->token
        };
    } );
    content.set_function( "edit_zone_type", [transaction, edit_catalog]( const std::string & id ) {
        return zone_type_definition_handle{
            edit_catalog( id, transaction->zone_types, "zone_type" ), transaction->token
        };
    } );
    content.set_function( "edit_speech_pool", [transaction, edit_catalog]( const std::string & id ) {
        return speech_pool_definition_handle{
            edit_catalog( id, transaction->speech_pools, "speech_pool" ), transaction->token
        };
    } );
    content.set_function( "append_speech_pool", [transaction]( const speech_pool_definition_handle &
    handle ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot register a speech pool owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "speech pool" );
        handle.definition->registered = true;
        transaction->speech_pools.push_back( { definition_operation::append, handle.definition } );
    } );
    content.set_function( "edit_end_screen", [transaction, edit_catalog]( const std::string & id ) {
        return end_screen_definition_handle{
            edit_catalog( id, transaction->end_screens, "end_screen" ), transaction->token
        };
    } );
    content.set_function( "edit_activity_type", [transaction, edit_catalog]( const std::string & id ) {
        return activity_type_definition_handle{
            edit_catalog( id, transaction->activity_types, "activity_type" ), transaction->token
        };
    } );
    content.set_function( "edit_help_topic", [transaction, edit_catalog]( const std::string & id ) {
        return help_topic_definition_handle{
            edit_catalog( id, transaction->help_topics, "help_topic" ), transaction->token
        };
    } );
    content.set_function( "edit_snippet_category", [transaction,
    edit_catalog]( const std::string & id ) {
        return snippet_category_definition_handle{
            edit_catalog( id, transaction->snippet_categories, "snippet_category" ),
            transaction->token
        };
    } );
    content.set_function( "edit_playlist", [transaction, edit_catalog]( const std::string & id ) {
        return playlist_definition_handle{
            edit_catalog( id, transaction->playlists, "playlist" ), transaction->token
        };
    } );
}

} // namespace

void presentation_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype<score_definition_handle>(
        "ScoreDefinition", sol::no_constructor,
        "id", sol::property( &score_definition_handle::id ) );
    ccb.new_usertype<overlay_order_definition_handle>(
        "OverlayOrderDefinition", sol::no_constructor,
        "id", sol::property( &overlay_order_definition_handle::id ),
        "mutation", &overlay_order_definition_handle::mutation );
    ccb.new_usertype<zone_type_definition_handle>(
        "ZoneTypeDefinition", sol::no_constructor,
        "id", sol::property( &zone_type_definition_handle::id ) );
    ccb.new_usertype<speech_pool_definition_handle>(
        "SpeechPoolDefinition", sol::no_constructor,
        "id", sol::property( &speech_pool_definition_handle::id ),
        "line", &speech_pool_definition_handle::line );
    ccb.new_usertype<end_screen_definition_handle>(
        "EndScreenDefinition", sol::no_constructor,
        "id", sol::property( &end_screen_definition_handle::id ),
        "info", &end_screen_definition_handle::info,
        "condition", &end_screen_definition_handle::condition );
    ccb.new_usertype<activity_type_definition_handle>(
        "ActivityTypeDefinition", sol::no_constructor,
        "id", sol::property( &activity_type_definition_handle::id ),
        "ignore", &activity_type_definition_handle::ignore,
        "on_turn", &activity_type_definition_handle::on_turn,
        "on_finish", &activity_type_definition_handle::on_finish );
    ccb.new_usertype<help_topic_definition_handle>(
        "HelpTopicDefinition", sol::no_constructor,
        "id", sol::property( &help_topic_definition_handle::id ),
        "paragraph", &help_topic_definition_handle::paragraph );
    ccb.new_usertype<snippet_category_definition_handle>(
        "SnippetCategoryDefinition", sol::no_constructor,
        "id", sol::property( &snippet_category_definition_handle::id ),
        "text", &snippet_category_definition_handle::text,
        "entry", &snippet_category_definition_handle::entry );
    ccb.new_usertype<playlist_definition_handle>(
        "PlaylistDefinition", sol::no_constructor,
        "id", sol::property( &playlist_definition_handle::id ),
        "track", &playlist_definition_handle::track );
    ccb.new_usertype<sound_effect_definition_handle>(
        "SoundEffectDefinition", sol::no_constructor,
        "id", sol::property( &sound_effect_definition_handle::id ),
        "file", &sound_effect_definition_handle::file );

    impl *const transaction = pimpl_.get();
    install_presentation_constructors( transaction, content );
    install_presentation_audio_and_help_constructors( transaction, content );
    install_presentation_editors( transaction, content );

    static_cast<void>( lua );
}

bool presentation_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const definition_operation operation = raw_operation == 4 ?
                                           definition_operation::upsert :
                                           static_cast<definition_operation>( raw_operation );
    const auto register_catalog = [this, operation]( auto handle, auto & registrations,
    const char *kind ) {
        if( handle.token != pimpl_->token ) {
            throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                      " definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, kind );
        handle.definition->registered = true;
        if( operation == definition_operation::edit ) {
            const auto target = std::find_if( registrations.rbegin(), registrations.rend(),
            [&handle]( const auto & entry ) {
                return entry.definition->id == handle.definition->id;
            } );
            if( target == registrations.rend() ) {
                handle.definition->registered = false;
                throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                          " staged earlier by this Mod" );
            }
            target->definition = handle.definition;
            return;
        }
        registrations.push_back( { operation, handle.definition } );
    };

    if( value.is<score_definition_handle>() ) {
        register_catalog( value.as<score_definition_handle>(), pimpl_->scores, "score" );
        return true;
    }
    if( value.is<overlay_order_definition_handle>() ) {
        register_catalog( value.as<overlay_order_definition_handle>(), pimpl_->overlay_orders,
                          "overlay order" );
        return true;
    }
    if( value.is<zone_type_definition_handle>() ) {
        register_catalog( value.as<zone_type_definition_handle>(), pimpl_->zone_types,
                          "zone type" );
        return true;
    }
    if( value.is<speech_pool_definition_handle>() ) {
        register_catalog( value.as<speech_pool_definition_handle>(), pimpl_->speech_pools,
                          "speech pool" );
        return true;
    }
    if( value.is<end_screen_definition_handle>() ) {
        register_catalog( value.as<end_screen_definition_handle>(), pimpl_->end_screens,
                          "end screen" );
        return true;
    }
    if( value.is<activity_type_definition_handle>() ) {
        register_catalog( value.as<activity_type_definition_handle>(), pimpl_->activity_types,
                          "activity type" );
        return true;
    }
    if( value.is<help_topic_definition_handle>() ) {
        register_catalog( value.as<help_topic_definition_handle>(), pimpl_->help_topics,
                          "help topic" );
        return true;
    }
    if( value.is<snippet_category_definition_handle>() ) {
        register_catalog( value.as<snippet_category_definition_handle>(),
                          pimpl_->snippet_categories, "snippet category" );
        return true;
    }
    if( value.is<playlist_definition_handle>() ) {
        register_catalog( value.as<playlist_definition_handle>(), pimpl_->playlists,
                          "playlist" );
        return true;
    }
    if( value.is<sound_effect_definition_handle>() ) {
        sound_effect_definition_handle handle = value.as<sound_effect_definition_handle>();
        if( handle.token != pimpl_->token ) {
            throw std::runtime_error(
                "cannot register a sound effect definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "sound effect" );
        handle.definition->registered = true;
        if( operation == definition_operation::edit ) {
            throw std::runtime_error( "sound effects cannot be edited" );
        }
        if( handle.definition->files.empty() ) {
            pimpl_->sound_effect_preloads.push_back( { operation, handle.definition } );
        } else {
            pimpl_->sound_effects.push_back( { operation, handle.definition } );
        }
        return true;
    }
    return false;
}
} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct presentation_content_transaction::impl {};

presentation_content_transaction::presentation_content_transaction( std::string,
        std::size_t ) : pimpl_( std::make_unique<impl>() )
{
}

presentation_content_transaction::~presentation_content_transaction() = default;

bool presentation_content_transaction::validate( const runtime &, bool,
        const std::set<std::string> &, const std::set<std::string> &,
        const std::set<std::string> &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool presentation_content_transaction::apply( std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool presentation_content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void presentation_content_transaction::rollback() {}
void presentation_content_transaction::commit() {}
void presentation_content_transaction::seal() {}
void presentation_content_transaction::discard() {}
void presentation_content_transaction::append_fingerprint( std::uint64_t & ) const {}

bool presentation_content_transaction::find_end_screen_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

bool presentation_content_transaction::find_activity_type_handler( std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

bool presentation_content_transaction::find_snippet_handler( std::string_view,
        std::string &category_id, std::string &handler_id ) const
{
    category_id.clear();
    handler_id.clear();
    return false;
}

} // namespace cata::lua_platform

#endif
