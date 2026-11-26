#include "lua_platform_content_presentation.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_presentation/impl.h"

namespace cata::lua_platform
{
bool presentation_content_transaction::apply( std::string &error )
{
    if( pimpl_->applied ) {
        error = "presentation content transaction for '" + pimpl_->owner +
                "' was already applied";
        return false;
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        error = "presentation content transaction for '" + pimpl_->owner +
                "' is no longer building";
        return false;
    }
    try {
        for( const score_registration &entry : pimpl_->scores ) {
            const score_id id( entry.definition->id );
            pimpl_->score_undo.emplace_back(
                id, id.is_valid() ? std::optional<score>( id.obj() ) : std::nullopt );
            const score_definition_data &source = *entry.definition;
            score native;
            native.id = id;
            native.src.emplace_back( id, mod_id( pimpl_->owner ) );
            native.was_loaded = true;
            native.stat_ = event_statistic_id( source.statistic );
            native.description_ = source.description.empty() ? translation() :
                                  source.description.native();
            detail::score_registry().restore( native );
        }
        if( !pimpl_->scores.empty() ) {
            detail::score_registry().finalize();
        }

        for( const overlay_order_registration &entry : pimpl_->overlay_orders ) {
            for( const auto &[mutation_id, order] : entry.definition->orders ) {
                const auto existing = base_mutation_overlay_ordering.find( mutation_id );
                pimpl_->overlay_order_undo.emplace_back(
                    mutation_id,
                    existing == base_mutation_overlay_ordering.end() ? std::nullopt :
                    std::optional<int>( existing->second ) );
                base_mutation_overlay_ordering[mutation_id] = static_cast<int>( order );
            }
        }

        for( const zone_type_registration &entry : pimpl_->zone_types ) {
            const zone_type_id id( entry.definition->id );
            pimpl_->zone_type_undo.emplace_back(
                id, id.is_valid() ? std::optional<zone_type>( id.obj() ) : std::nullopt );
            const zone_type_definition_data &source = *entry.definition;
            const translation description = source.description.empty() ? translation() :
                                            source.description.native();
            zone_type native( source.name.native(), description,
                              field_type_str_id( source.display_field ) );
            native.id = id;
            native.src.emplace_back( id, mod_id( pimpl_->owner ) );
            native.was_loaded = true;
            native.can_be_personal = source.can_be_personal;
            native.hidden = source.hidden;
            detail::zone_type_registry().restore( native );
        }
        if( !pimpl_->zone_types.empty() ) {
            detail::zone_type_registry().finalize();
        }

        for( const speech_pool_registration &entry : pimpl_->speech_pools ) {
            const speech_pool_definition_data &source = *entry.definition;
            const std::vector<SpeechBubble> *const previous =
                detail::speech_registry_find( source.id );
            pimpl_->speech_pool_undo.emplace_back(
                source.id, previous == nullptr ? std::nullopt :
                std::optional<std::vector<SpeechBubble>>( *previous ) );
            std::vector<SpeechBubble> native;
            if( entry.operation == definition_operation::append && previous != nullptr ) {
                native = *previous;
            }
            native.reserve( native.size() + source.lines.size() );
            for( const auto &[text, volume] : source.lines ) {
                native.push_back( SpeechBubble{ text.native(),
                                                static_cast<int>( volume ) } );
            }
            detail::speech_registry_set( source.id, std::move( native ) );
        }

        for( const end_screen_registration &entry : pimpl_->end_screens ) {
            const end_screen_id id( entry.definition->id );
            pimpl_->end_screen_undo.emplace_back(
                id, id.is_valid() ? std::optional<end_screen>( id.obj() ) : std::nullopt );
            const end_screen_definition_data &source = *entry.definition;
            end_screen native;
            native.id = id;
            native.picture_id = ascii_art_id( source.picture );
            native.priority = static_cast<int>( source.priority );
            native.last_words_label = source.last_words_label;
            for( const auto &[column, row, text] : source.information ) {
                native.added_info.push_back( {
                    { static_cast<int>( column ), static_cast<int>( row ) }, text
                } );
            }
            native.condition = []( const const_dialogue & ) {
                return false;
            };
            native.was_loaded = true;
            detail::end_screen_registry().restore( native );
        }
        if( !pimpl_->end_screens.empty() ) {
            detail::end_screen_registry().finalize();
        }

        for( const activity_type_registration &entry : pimpl_->activity_types ) {
            const activity_id id( entry.definition->id );
            pimpl_->activity_type_undo.emplace_back(
                id, detail::activity_type_registry_get( id ) );
            const activity_type_definition_data &source = *entry.definition;
            activity_type native;
            native.id_ = id;
            native.rooted_ = source.rooted;
            native.verb_ = source.verb.native();
            native.interruptable_ = source.interruptable;
            native.interruptable_with_kb_ = source.interruptable_with_keyboard;
            native.based_on_ = *platform_activity_based_on( source.based_on );
            native.can_resume_ = source.can_resume;
            native.multi_activity_ = source.multi_activity;
            native.fetch_items_to_zone_ = source.fetch_items_to_zone;
            native.refuel_fires = source.refuel_fires;
            native.auto_needs = source.auto_needs;
            native.mute_npc_completion = source.mute_npc_completion;
            native.has_lua_turn_handler_ = !source.do_turn_handler.empty();
            native.has_lua_completion_handler_ = !source.completion_handler.empty();
            native.activity_level = static_cast<float>( source.activity_level );
            for( const std::string &distraction : source.ignored_distractions ) {
                native.default_ignored_distractions_.insert(
                    io::string_to_enum<distraction_type>( distraction ) );
            }
            native.completion_EOC = effect_on_condition_id();
            native.do_turn_EOC = effect_on_condition_id();
            native.was_loaded = true;
            detail::activity_type_registry_set( native );
        }

        if( !pimpl_->help_topics.empty() ) {
            pimpl_->help_undo = get_help();
        }
        for( const help_topic_registration &entry : pimpl_->help_topics ) {
            const help_topic_definition_data &source = *entry.definition;
            help &registry = get_help();
            const auto previous = registry.platform_help_topic_orders.find( source.id );
            if( previous != registry.platform_help_topic_orders.end() ) {
                registry.help_texts.erase( previous->second );
            }
            std::vector<translation> paragraphs;
            paragraphs.reserve( source.paragraphs.size() );
            for( const detail::authored_text &paragraph : source.paragraphs ) {
                paragraphs.push_back( paragraph.native() );
            }
            int order = 0;
            if( source.order ) {
                order = static_cast<int>( *source.order );
            } else if( previous != registry.platform_help_topic_orders.end() ) {
                order = previous->second;
            } else if( !registry.help_texts.empty() ) {
                if( registry.help_texts.crbegin()->first == std::numeric_limits<int>::max() ) {
                    throw std::runtime_error( "automatic help-topic display order is exhausted" );
                }
                order = registry.help_texts.crbegin()->first + 1;
            }
            registry.help_texts[order] = std::make_pair(
                                             source.title.native(),
                                             std::move( paragraphs ) );
            registry.platform_help_topic_orders[source.id] = order;
        }

        if( !pimpl_->snippet_categories.empty() ) {
            pimpl_->snippet_library_undo = SNIPPET;
            SNIPPET.hash_to_id_migration.reset();
        }
        for( const snippet_category_registration &entry : pimpl_->snippet_categories ) {
            const snippet_category_definition_data &source = *entry.definition;
            auto previous = SNIPPET.snippets_by_category.find( source.id );
            const bool replaces_category = entry.operation == definition_operation::replace ||
                                           entry.operation == definition_operation::upsert;
            if( replaces_category && previous != SNIPPET.snippets_by_category.end() ) {
                for( const snippet_library::weighted_id &value : previous->second.ids ) {
                    SNIPPET.snippets_by_id.erase( value.value );
                    SNIPPET.name_by_id.erase( value.value );
                    SNIPPET.EOC_by_id.erase( value.value );
                }
            }
            snippet_library::category_snippets &category =
                SNIPPET.snippets_by_category[source.id];
            if( replaces_category ) {
                category.ids.clear();
                category.no_id.clear();
            }
            for( const snippet_entry_definition_data &snippet : source.entries ) {
                const std::uint64_t weight = static_cast<std::uint64_t>( snippet.weight );
                if( snippet.id.empty() ) {
                    const std::uint64_t accumulated = category.no_id.empty() ? weight :
                                                      category.no_id.back().weight_acc + weight;
                    category.no_id.push_back( snippet_library::weighted_translation{
                        accumulated, snippet.text.native()
                    } );
                } else {
                    const snippet_id id( snippet.id );
                    const std::uint64_t accumulated = category.ids.empty() ? weight :
                                                      category.ids.back().weight_acc + weight;
                    category.ids.push_back( snippet_library::weighted_id{ accumulated, id } );
                    SNIPPET.snippets_by_id[id] = snippet.text.native();
                    SNIPPET.name_by_id[id] = snippet.name.empty() ? translation() :
                                             snippet.name.native();
                    // Lua-authored snippets deliberately do not populate EOC_by_id.
                    SNIPPET.EOC_by_id.erase( id );
                }
            }
        }

        for( const playlist_registration &entry : pimpl_->playlists ) {
            const playlist_definition_data &source = *entry.definition;
            pimpl_->playlist_undo.emplace_back(
                source.id, sfx::playlist_registry_get( source.id ) );
            sfx::playlist_definition native;
            native.id = source.id;
            native.shuffle = source.shuffle;
            for( const auto &[file, volume] : source.tracks ) {
                native.entries.push_back( sfx::playlist_entry_definition{
                    file, static_cast<int>( volume )
                } );
            }
            sfx::playlist_registry_set( native );
        }

        for( const sound_effect_registration &entry : pimpl_->sound_effects ) {
            const sound_effect_definition_data &source = *entry.definition;
            sfx::sound_effect_key key{
                source.id, source.variant, source.season, source.indoors, source.night
            };
            pimpl_->sound_effect_undo.push_back( key );
            sfx::register_sound_effect( key, static_cast<int>( source.volume ), source.files );
        }
        for( const sound_effect_preload_registration &entry : pimpl_->sound_effect_preloads ) {
            const sound_effect_definition_data &source = *entry.definition;
            sfx::sound_effect_key key{
                source.id, source.variant, source.season, source.indoors, source.night
            };
            pimpl_->sound_effect_preload_undo.push_back( key );
            sfx::register_sound_effect_preload( key );
        }

        pimpl_->applied = true;
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}


void presentation_content_transaction::rollback()
{
    for( auto it = pimpl_->playlist_undo.rbegin();
         it != pimpl_->playlist_undo.rend(); ++it ) {
        if( it->second ) {
            sfx::playlist_registry_set( *it->second );
        } else {
            sfx::playlist_registry_erase( it->first );
        }
    }
    pimpl_->playlist_undo.clear();

    for( auto it = pimpl_->sound_effect_undo.rbegin();
         it != pimpl_->sound_effect_undo.rend(); ++it ) {
        sfx::erase_sound_effect( *it );
    }
    pimpl_->sound_effect_undo.clear();

    for( auto it = pimpl_->sound_effect_preload_undo.rbegin();
         it != pimpl_->sound_effect_preload_undo.rend(); ++it ) {
        sfx::erase_sound_effect_preload( *it );
    }
    pimpl_->sound_effect_preload_undo.clear();

    if( pimpl_->snippet_library_undo ) {
        SNIPPET = *pimpl_->snippet_library_undo;
    }
    pimpl_->snippet_library_undo.reset();

    if( pimpl_->help_undo ) {
        get_help() = *pimpl_->help_undo;
    }
    pimpl_->help_undo.reset();

    for( auto it = pimpl_->activity_type_undo.rbegin();
         it != pimpl_->activity_type_undo.rend(); ++it ) {
        if( it->second ) {
            detail::activity_type_registry_set( *it->second );
        } else {
            detail::activity_type_registry_erase( it->first );
        }
    }
    pimpl_->activity_type_undo.clear();

    for( auto it = pimpl_->end_screen_undo.rbegin();
         it != pimpl_->end_screen_undo.rend(); ++it ) {
        if( it->second ) {
            detail::end_screen_registry().restore( *it->second );
        } else {
            detail::end_screen_registry().erase( it->first );
        }
    }
    if( !pimpl_->end_screen_undo.empty() ) {
        detail::end_screen_registry().finalize();
    }
    pimpl_->end_screen_undo.clear();

    for( auto it = pimpl_->speech_pool_undo.rbegin();
         it != pimpl_->speech_pool_undo.rend(); ++it ) {
        if( it->second ) {
            detail::speech_registry_set( it->first, *it->second );
        } else {
            detail::speech_registry_erase( it->first );
        }
    }
    pimpl_->speech_pool_undo.clear();

    for( auto it = pimpl_->zone_type_undo.rbegin();
         it != pimpl_->zone_type_undo.rend(); ++it ) {
        if( it->second ) {
            detail::zone_type_registry().restore( *it->second );
        } else {
            detail::zone_type_registry().erase( it->first );
        }
    }
    if( !pimpl_->zone_type_undo.empty() ) {
        detail::zone_type_registry().finalize();
    }
    pimpl_->zone_type_undo.clear();

    for( auto it = pimpl_->overlay_order_undo.rbegin();
         it != pimpl_->overlay_order_undo.rend(); ++it ) {
        if( it->second ) {
            base_mutation_overlay_ordering[it->first] = *it->second;
        } else {
            base_mutation_overlay_ordering.erase( it->first );
        }
    }
    pimpl_->overlay_order_undo.clear();

    for( auto it = pimpl_->score_undo.rbegin(); it != pimpl_->score_undo.rend(); ++it ) {
        if( it->second ) {
            detail::score_registry().restore( *it->second );
        } else {
            detail::score_registry().erase( it->first );
        }
    }
    if( !pimpl_->score_undo.empty() ) {
        detail::score_registry().finalize();
    }
    pimpl_->score_undo.clear();

    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

void presentation_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->score_undo.clear();
    pimpl_->overlay_order_undo.clear();
    pimpl_->zone_type_undo.clear();
    pimpl_->speech_pool_undo.clear();
    pimpl_->end_screen_undo.clear();
    pimpl_->activity_type_undo.clear();
    pimpl_->help_undo.reset();
    pimpl_->snippet_library_undo.reset();
    pimpl_->playlist_undo.clear();
    pimpl_->token->lifecycle = handle_lifecycle::committed;
}

void presentation_content_transaction::seal()
{
    if( !pimpl_->applied ) {
        return;
    }
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::committed;
    }
}

void presentation_content_transaction::discard()
{
    rollback();
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
