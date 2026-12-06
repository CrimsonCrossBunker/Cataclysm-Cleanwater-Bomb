#include "scripting/lua_platform/lua_platform_content_presentation.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_presentation/impl.h"

namespace cata::lua_platform
{

namespace
{

void require_valid_presentation_id( const std::string &id, const char *kind )
{
    if( id.empty() || id.find( '#' ) != std::string::npos ||
        id.find( '\0' ) != std::string::npos || id.size() > 256 ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" + id + "'" );
    }
}

void validate_presentation_operation(
    const bool check_engine_state,
    const definition_operation operation,
    const bool exists,
    const std::string &id,
    const char *kind )
{
    if( !check_engine_state ) {
        return;
    }
    if( operation == definition_operation::add && exists ) {
        throw std::runtime_error( std::string( "add would overwrite existing " ) +
                                  kind + " '" + id + "'; use replace explicitly" );
    }
    if( operation == definition_operation::replace && !exists ) {
        throw std::runtime_error( std::string( "replace requires existing " ) +
                                  kind + " '" + id + "'" );
    }
}

void validate_scores_overlays_zones_speech(
    const std::vector<score_registration> &scores,
    const std::vector<overlay_order_registration> &overlay_orders,
    const std::vector<zone_type_registration> &zone_types,
    const std::vector<speech_pool_registration> &speech_pools,
    const bool check_engine_state,
    const std::set<std::string> &staged_event_statistics,
    const std::set<std::string> &staged_field_types )
{
    std::set<std::string> score_ids;
    for( const score_registration &entry : scores ) {
        const score_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "score" );
        if( !score_ids.insert( definition.id ).second || definition.statistic.empty() ||
            ( check_engine_state &&
              staged_event_statistics.count( definition.statistic ) == 0 &&
              !event_statistic_id( definition.statistic ).is_valid() ) ) {
            throw std::runtime_error( "score '" + definition.id +
                                      "' has an invalid statistic or duplicate registration" );
        }
        validate_presentation_operation( check_engine_state, entry.operation,
                                         score_id( definition.id ).is_valid(),
                                         definition.id, "score" );
    }

    if( overlay_orders.size() > 1 ) {
        throw std::runtime_error(
            "overlay order singleton is registered more than once per transaction" );
    }
    for( const overlay_order_registration &entry : overlay_orders ) {
        const overlay_order_definition_data &definition = *entry.definition;
        if( definition.id != "global" || definition.orders.empty() ) {
            throw std::runtime_error(
                "overlay order requires the global singleton and at least one mutation" );
        }
        for( const auto &[mutation_id, order] : definition.orders ) {
            if( mutation_id.empty() || order < std::numeric_limits<int>::min() ||
                order > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "overlay order for mutation '" + mutation_id +
                                          "' is outside the native integer range" );
            }
            validate_presentation_operation( check_engine_state, entry.operation,
                                             base_mutation_overlay_ordering.count( mutation_id ) != 0,
                                             mutation_id, "mutation overlay order" );
        }
    }

    std::set<std::string> zone_type_ids;
    for( const zone_type_registration &entry : zone_types ) {
        const zone_type_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "zone type" );
        if( !zone_type_ids.insert( definition.id ).second || definition.name.empty() ||
            definition.display_field.empty() ||
            ( check_engine_state && staged_field_types.count( definition.display_field ) == 0 &&
              !field_type_str_id( definition.display_field ).is_valid() ) ) {
            throw std::runtime_error( "zone type '" + definition.id +
                                      "' has invalid presentation or a duplicate registration" );
        }
        validate_presentation_operation( check_engine_state, entry.operation,
                                         zone_type_id( definition.id ).is_valid(),
                                         definition.id, "zone type" );
    }

    std::set<std::string> speech_pool_ids;
    for( const speech_pool_registration &entry : speech_pools ) {
        const speech_pool_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "speech pool" );
        if( !speech_pool_ids.insert( definition.id ).second || definition.lines.empty() ) {
            throw std::runtime_error( "speech pool '" + definition.id +
                                      "' requires lines and one registration per transaction" );
        }
        for( const auto &[sound, volume] : definition.lines ) {
            if( sound.empty() || volume < std::numeric_limits<int>::min() ||
                volume > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "speech pool '" + definition.id +
                                          "' has an invalid line" );
            }
        }
        validate_presentation_operation( check_engine_state, entry.operation,
                                         detail::speech_registry_find( definition.id ) != nullptr,
                                         definition.id, "speech pool" );
    }
}

void validate_end_screens_and_activities(
    const std::vector<end_screen_registration> &end_screens,
    const std::vector<activity_type_registration> &activity_types,
    const runtime &owner_runtime,
    const bool check_engine_state,
    const std::set<std::string> &staged_ascii_arts )
{
    std::set<std::string> end_screen_ids;
    for( const end_screen_registration &entry : end_screens ) {
        const end_screen_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "end screen" );
        const bool staged_picture = staged_ascii_arts.count( definition.picture ) != 0;
        if( !end_screen_ids.insert( definition.id ).second || definition.picture.empty() ||
            definition.condition_handler.empty() ||
            definition.priority < std::numeric_limits<int>::min() ||
            definition.priority > std::numeric_limits<int>::max() ||
            ( check_engine_state && !staged_picture &&
              !ascii_art_id( definition.picture ).is_valid() ) ) {
            throw std::runtime_error( "end screen '" + definition.id +
                                      "' has invalid presentation, policy, or a duplicate registration" );
        }
        for( const auto &[column, row, text] : definition.information ) {
            if( text.empty() || column < std::numeric_limits<int>::min() ||
                column > std::numeric_limits<int>::max() ||
                row < std::numeric_limits<int>::min() ||
                row > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "end screen '" + definition.id +
                                          "' has invalid positioned information" );
            }
        }
        if( owner_runtime.handlers.count( definition.condition_handler ) == 0 ) {
            throw std::runtime_error( "end screen '" + definition.id +
                                      "' references missing condition handler '" +
                                      definition.condition_handler + "'" );
        }
        validate_presentation_operation( check_engine_state, entry.operation,
                                         end_screen_id( definition.id ).is_valid(),
                                         definition.id, "end screen" );
    }

    std::set<std::string> activity_type_ids;
    for( const activity_type_registration &entry : activity_types ) {
        const activity_type_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "activity type" );
        const std::optional<based_on_type> based_on =
            platform_activity_based_on( definition.based_on );
        if( !activity_type_ids.insert( definition.id ).second || definition.verb.empty() ||
            !based_on || !std::isfinite( definition.activity_level ) ||
            definition.activity_level <= 0.0 ||
            definition.activity_level > std::numeric_limits<float>::max() ) {
            throw std::runtime_error( "activity type '" + definition.id +
                                      "' has invalid timing, exertion, presentation, or a duplicate registration" );
        }
        for( const std::string &distraction : definition.ignored_distractions ) {
            if( !io::enum_is_valid<distraction_type>( distraction ) ) {
                throw std::runtime_error( "activity type '" + definition.id +
                                          "' has an invalid ignored distraction '" +
                                          distraction + "'" );
            }
        }
        if( !definition.do_turn_handler.empty() &&
            owner_runtime.handlers.count( definition.do_turn_handler ) == 0 ) {
            throw std::runtime_error( "activity type '" + definition.id +
                                      "' references missing turn handler '" +
                                      definition.do_turn_handler + "'" );
        }
        if( !definition.completion_handler.empty() &&
            owner_runtime.handlers.count( definition.completion_handler ) == 0 ) {
            throw std::runtime_error( "activity type '" + definition.id +
                                      "' references missing completion handler '" +
                                      definition.completion_handler + "'" );
        }
        const activity_id id( definition.id );
        const bool has_actor = activity_actors::deserialize_functions.count( id ) != 0;
        if( *based_on == based_on_type::NEITHER &&
            definition.do_turn_handler.empty() && !has_actor ) {
            throw std::runtime_error( "activity type '" + definition.id +
                                      "' is based on neither time nor speed and requires a Lua turn policy or native actor" );
        }
        validate_presentation_operation( check_engine_state, entry.operation, id.is_valid(),
                                         definition.id, "activity type" );
    }
}

void validate_audio_registrations(
    const std::vector<playlist_registration> &playlists,
    const std::vector<sound_effect_registration> &sound_effects,
    const std::vector<sound_effect_preload_registration> &sound_effect_preloads,
    const bool check_engine_state )
{
    std::set<std::string> playlist_ids;
    for( const playlist_registration &entry : playlists ) {
        const playlist_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "playlist" );
        if( !playlist_ids.insert( definition.id ).second || definition.tracks.empty() ) {
            throw std::runtime_error( "playlist '" + definition.id +
                                      "' requires tracks and one registration per transaction" );
        }
        for( const auto &[file, volume] : definition.tracks ) {
            const std::filesystem::path path = std::filesystem::u8path( file );
            const bool traverses_parent = std::any_of(
            path.begin(), path.end(), []( const auto & part ) {
                return part == std::filesystem::u8path( ".." );
            } );
            if( file.empty() || file.size() > 4096 || file.find( '\0' ) != std::string::npos ||
                path.is_absolute() || traverses_parent || volume < 0 || volume > 128 ) {
                throw std::runtime_error( "playlist '" + definition.id +
                                          "' has an invalid relative track or volume" );
            }
        }
        validate_presentation_operation( check_engine_state, entry.operation,
                                         sfx::playlist_registry_get( definition.id ).has_value(),
                                         definition.id, "playlist" );
    }

    for( const sound_effect_registration &entry : sound_effects ) {
        const sound_effect_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "sound effect" );
        require_valid_presentation_id( definition.variant, "sound effect variant" );
        if( definition.volume < 0 || definition.volume > 128 ) {
            throw std::runtime_error( "sound effect '" + definition.id +
                                      "' has a volume outside 0..128" );
        }
        for( const std::string &file : definition.files ) {
            const std::filesystem::path path = std::filesystem::u8path( file );
            const bool traverses_parent = std::any_of(
            path.begin(), path.end(), []( const auto & part ) {
                return part == std::filesystem::u8path( ".." );
            } );
            if( file.empty() || file.size() > 4096 || file.find( '\0' ) != std::string::npos ||
                path.is_absolute() || traverses_parent ) {
                throw std::runtime_error( "sound effect '" + definition.id +
                                          "' has an invalid relative file" );
            }
        }
        validate_presentation_operation( check_engine_state, entry.operation, false,
                                         definition.id, "sound effect" );
    }
    for( const sound_effect_preload_registration &entry : sound_effect_preloads ) {
        const sound_effect_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "sound effect preload" );
        require_valid_presentation_id( definition.variant, "sound effect variant" );
        validate_presentation_operation( check_engine_state, entry.operation, false,
                                         definition.id, "sound effect preload" );
    }
}

} // namespace

void presentation_content_transaction::impl::validate_help_topics_and_snippets(
    const runtime &owner_runtime,
    const bool check_engine_state ) const
{
    std::set<std::string> help_topic_ids;
    std::set<int> help_topic_orders;
    for( const help_topic_registration &entry : help_topics ) {
        const help_topic_definition_data &definition = *entry.definition;
        require_valid_presentation_id( definition.id, "help topic" );
        if( !help_topic_ids.insert( definition.id ).second || definition.title.empty() ||
            definition.paragraphs.empty() ||
            ( definition.order &&
              ( *definition.order < std::numeric_limits<int>::min() ||
                *definition.order > std::numeric_limits<int>::max() ||
                !help_topic_orders.insert( static_cast<int>( *definition.order ) ).second ) ) ) {
            throw std::runtime_error( "help topic '" + definition.id +
                                      "' has invalid presentation, order, or a duplicate registration" );
        }
        if( std::any_of( definition.paragraphs.begin(), definition.paragraphs.end(),
        []( const detail::authored_text & paragraph ) {
        return paragraph.empty();
    } ) ) {
            throw std::runtime_error( "help topic '" + definition.id +
                                      "' has an empty paragraph" );
        }
        const auto existing_id = get_help().platform_help_topic_orders.find( definition.id );
        const bool exists = existing_id != get_help().platform_help_topic_orders.end();
        if( check_engine_state && definition.order ) {
            const auto existing_order = get_help().help_texts.find(
                                            static_cast<int>( *definition.order ) );
            const bool order_owned_by_self = exists &&
                                             existing_id->second == *definition.order;
            if( existing_order != get_help().help_texts.end() && !order_owned_by_self ) {
                throw std::runtime_error( "help topic '" + definition.id +
                                          "' collides with an existing display order" );
            }
        }
        validate_presentation_operation( check_engine_state, entry.operation, exists,
                                         definition.id, "help topic" );
    }

    std::set<std::string> snippet_category_ids;
    std::set<std::string> staged_snippet_ids;
    for( const snippet_category_registration &entry : snippet_categories ) {
        const snippet_category_definition_data &definition = *entry.definition;
        // Snippet categories are text expansion tags, which can include '#' (e.g. "<A#>").
        if( definition.id.empty() || definition.id.size() > 256 ||
            definition.id.find( '\0' ) != std::string::npos ) {
            throw std::runtime_error( "invalid snippet category id '" + definition.id + "'" );
        }
        if( !snippet_category_ids.insert( definition.id ).second ||
            definition.entries.empty() ) {
            throw std::runtime_error( "snippet category '" + definition.id +
                                      "' requires entries and one registration per transaction" );
        }
        std::set<snippet_id> existing_category_ids;
        const auto existing_category = SNIPPET.snippets_by_category.find( definition.id );
        if( existing_category != SNIPPET.snippets_by_category.end() ) {
            for( const snippet_library::weighted_id &value : existing_category->second.ids ) {
                existing_category_ids.insert( value.value );
            }
        }
        std::uint64_t category_weight = 0;
        for( const snippet_entry_definition_data &snippet : definition.entries ) {
            if( ( !snippet.id.empty() && snippet.text.empty() ) || snippet.weight <= 0 ) {
                throw std::runtime_error( "snippet category '" + definition.id +
                                          "' has an invalid text or weight" );
            }
            const std::uint64_t weight = static_cast<std::uint64_t>( snippet.weight );
            if( category_weight > std::numeric_limits<std::uint64_t>::max() - weight ) {
                throw std::runtime_error( "snippet category '" + definition.id +
                                          "' cumulative weight overflows" );
            }
            category_weight += weight;
            if( snippet.id.empty() ) {
                if( !snippet.name.empty() || !snippet.examine_handler.empty() ) {
                    throw std::runtime_error( "anonymous snippet in category '" +
                                              definition.id +
                                              "' cannot have a name or examine policy" );
                }
                continue;
            }
            require_valid_presentation_id( snippet.id, "snippet" );
            if( !staged_snippet_ids.insert( snippet.id ).second ) {
                throw std::runtime_error( "snippet id '" + snippet.id +
                                          "' is registered more than once per transaction" );
            }
            const snippet_id id( snippet.id );
            if( check_engine_state && id.is_valid() &&
                ( entry.operation == definition_operation::add ||
                  existing_category_ids.count( id ) == 0 ) ) {
                throw std::runtime_error( "snippet id '" + snippet.id +
                                          "' would duplicate an existing snippet" );
            }
            if( !snippet.examine_handler.empty() &&
                owner_runtime.handlers.count( snippet.examine_handler ) == 0 ) {
                throw std::runtime_error( "snippet '" + snippet.id +
                                          "' references missing examine handler '" +
                                          snippet.examine_handler + "'" );
            }
        }
        if( check_engine_state && entry.operation == definition_operation::replace &&
            existing_category == SNIPPET.snippets_by_category.end() ) {
            throw std::runtime_error( "replace requires existing snippet category '" +
                                      definition.id + "'" );
        }
    }
}

bool presentation_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state,
        const std::set<std::string> &staged_event_statistics,
        const std::set<std::string> &staged_field_types,
        const std::set<std::string> &staged_ascii_arts,
        std::string &error ) const
{
    try {
        validate_scores_overlays_zones_speech(
            pimpl_->scores, pimpl_->overlay_orders, pimpl_->zone_types, pimpl_->speech_pools,
            check_engine_state, staged_event_statistics, staged_field_types );
        validate_end_screens_and_activities(
            pimpl_->end_screens, pimpl_->activity_types, owner_runtime,
            check_engine_state, staged_ascii_arts );
        pimpl_->validate_help_topics_and_snippets( owner_runtime, check_engine_state );
        validate_audio_registrations(
            pimpl_->playlists, pimpl_->sound_effects, pimpl_->sound_effect_preloads,
            check_engine_state );
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
    error.clear();
    return true;
}


bool presentation_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "presentation content transaction is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "presentation content finalization was already validated";
        return false;
    }
    for( const score_registration &entry : pimpl_->scores ) {
        if( !score_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first score '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const overlay_order_registration &entry : pimpl_->overlay_orders ) {
        for( const auto &[mutation_id, order] : entry.definition->orders ) {
            const auto found = base_mutation_overlay_ordering.find( mutation_id );
            if( found == base_mutation_overlay_ordering.end() ||
                found->second != static_cast<int>( order ) ) {
                error = "Lua-first overlay order for mutation '" + mutation_id +
                        "' did not survive global finalization";
                return false;
            }
        }
    }
    for( const zone_type_registration &entry : pimpl_->zone_types ) {
        if( !zone_type_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first zone type '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const speech_pool_registration &entry : pimpl_->speech_pools ) {
        const std::vector<SpeechBubble> *const found =
            detail::speech_registry_find( entry.definition->id );
        // Later Mods can append to or replace the same pool before finalization.
        if( found == nullptr || found->empty() ) {
            error = "Lua-first speech pool '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const end_screen_registration &entry : pimpl_->end_screens ) {
        if( !end_screen_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first end screen '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const activity_type_registration &entry : pimpl_->activity_types ) {
        if( !activity_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first activity type '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const help_topic_registration &entry : pimpl_->help_topics ) {
        const auto found = get_help().platform_help_topic_orders.find( entry.definition->id );
        if( found == get_help().platform_help_topic_orders.end() ||
            ( entry.definition->order && found->second != *entry.definition->order ) ||
            get_help().help_texts.count( found->second ) == 0 ) {
            error = "Lua-first help topic '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const snippet_category_registration &entry : pimpl_->snippet_categories ) {
        const auto found = SNIPPET.snippets_by_category.find( entry.definition->id );
        if( found == SNIPPET.snippets_by_category.end() ) {
            error = "Lua-first snippet category '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
        for( const snippet_entry_definition_data &snippet : entry.definition->entries ) {
            if( !snippet.id.empty() && !snippet_id( snippet.id ).is_valid() ) {
                error = "Lua-first snippet '" + snippet.id +
                        "' did not survive global finalization";
                return false;
            }
        }
    }
    for( const playlist_registration &entry : pimpl_->playlists ) {
        const std::optional<sfx::playlist_definition> found =
            sfx::playlist_registry_get( entry.definition->id );
        if( !found || found->entries.size() != entry.definition->tracks.size() ) {
            error = "Lua-first playlist '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}


void presentation_content_transaction::append_fingerprint( std::uint64_t &state ) const
{
    for( const score_registration &entry : pimpl_->scores ) {
        hash_part( state, "score" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->statistic );
        hash_part( state, entry.definition->description );
    }
    for( const overlay_order_registration &entry : pimpl_->overlay_orders ) {
        hash_part( state, "overlay_order" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const auto &[mutation_id, order] : entry.definition->orders ) {
            hash_part( state, mutation_id );
            hash_part( state, std::to_string( order ) );
        }
    }
    for( const zone_type_registration &entry : pimpl_->zone_types ) {
        hash_part( state, "zone_type" );
        hash_part( state, operation_name( entry.operation ) );
        const zone_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.display_field );
        hash_part( state, value.can_be_personal ? "personal" : "faction_only" );
        hash_part( state, value.hidden ? "hidden" : "visible" );
    }
    for( const speech_pool_registration &entry : pimpl_->speech_pools ) {
        hash_part( state, "speech_pool" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const auto &[text, volume] : entry.definition->lines ) {
            hash_part( state, text );
            hash_part( state, std::to_string( volume ) );
        }
    }
    for( const end_screen_registration &entry : pimpl_->end_screens ) {
        hash_part( state, "end_screen" );
        hash_part( state, operation_name( entry.operation ) );
        const end_screen_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.picture );
        hash_part( state, std::to_string( value.priority ) );
        hash_part( state, value.last_words_label );
        hash_part( state, value.condition_handler );
        for( const auto &[column, row, text] : value.information ) {
            hash_part( state, std::to_string( column ) );
            hash_part( state, std::to_string( row ) );
            hash_part( state, text );
        }
    }
    for( const activity_type_registration &entry : pimpl_->activity_types ) {
        hash_part( state, "activity_type" );
        hash_part( state, operation_name( entry.operation ) );
        const activity_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.verb );
        hash_part( state, value.rooted ? "rooted" : "mobile" );
        hash_part( state, value.interruptable ? "interruptable" : "uninterruptable" );
        hash_part( state, value.interruptable_with_keyboard ?
                   "keyboard_interruptable" : "keyboard_uninterruptable" );
        hash_part( state, value.based_on );
        hash_part( state, value.can_resume ? "resumable" : "not_resumable" );
        hash_part( state, value.multi_activity ? "multi" : "single" );
        hash_part( state, value.fetch_items_to_zone ? "fetch" : "no_fetch" );
        hash_part( state, value.refuel_fires ? "refuel" : "no_refuel" );
        hash_part( state, value.auto_needs ? "auto_needs" : "manual_needs" );
        if( value.mute_npc_completion ) {
            hash_part( state, "mute_npc_completion" );
        }
        hash_part( state, std::to_string( value.activity_level ) );
        for( const std::string &distraction : value.ignored_distractions ) {
            hash_part( state, distraction );
        }
        hash_part( state, value.do_turn_handler );
        hash_part( state, value.completion_handler );
    }
    for( const help_topic_registration &entry : pimpl_->help_topics ) {
        hash_part( state, "help_topic" );
        hash_part( state, operation_name( entry.operation ) );
        const help_topic_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.title );
        hash_part( state, value.order ? std::to_string( *value.order ) : "automatic" );
        for( const detail::authored_text &paragraph : value.paragraphs ) {
            hash_part( state, paragraph );
        }
    }
    for( const snippet_category_registration &entry : pimpl_->snippet_categories ) {
        hash_part( state, "snippet_category" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const snippet_entry_definition_data &snippet : entry.definition->entries ) {
            hash_part( state, snippet.id );
            hash_part( state, snippet.text );
            hash_part( state, snippet.name );
            hash_part( state, std::to_string( snippet.weight ) );
            hash_part( state, snippet.examine_handler );
        }
    }
    for( const playlist_registration &entry : pimpl_->playlists ) {
        hash_part( state, "playlist" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->shuffle ? "shuffle" : "ordered" );
        for( const auto &[file, volume] : entry.definition->tracks ) {
            hash_part( state, file );
            hash_part( state, std::to_string( volume ) );
        }
    }
}

bool presentation_content_transaction::find_end_screen_handler(
    const std::string_view end_screen_id_value, std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->end_screens.rbegin(), pimpl_->end_screens.rend(),
    [end_screen_id_value]( const end_screen_registration & entry ) {
        return entry.definition->id == end_screen_id_value;
    } );
    if( found == pimpl_->end_screens.rend() ) {
        return false;
    }
    handler_id = found->definition->condition_handler;
    return true;
}

bool presentation_content_transaction::find_activity_type_handler(
    const std::string_view activity_type_id_value, const std::string_view phase,
    std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->activity_types.rbegin(),
                                     pimpl_->activity_types.rend(),
    [activity_type_id_value]( const activity_type_registration & entry ) {
        return entry.definition->id == activity_type_id_value;
    } );
    if( found == pimpl_->activity_types.rend() ) {
        return false;
    }
    if( phase == "do_turn" ) {
        handler_id = found->definition->do_turn_handler;
    } else if( phase == "completion" ) {
        handler_id = found->definition->completion_handler;
    } else {
        handler_id.clear();
    }
    return true;
}

bool presentation_content_transaction::find_snippet_handler(
    const std::string_view snippet_id_value, std::string &category_id,
    std::string &handler_id ) const
{
    for( auto category = pimpl_->snippet_categories.rbegin();
         category != pimpl_->snippet_categories.rend(); ++category ) {
        const auto found = std::find_if( category->definition->entries.begin(),
                                         category->definition->entries.end(),
        [snippet_id_value]( const snippet_entry_definition_data & entry ) {
            return entry.id == snippet_id_value;
        } );
        if( found != category->definition->entries.end() ) {
            category_id = category->definition->id;
            handler_id = found->examine_handler;
            return true;
        }
    }
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
