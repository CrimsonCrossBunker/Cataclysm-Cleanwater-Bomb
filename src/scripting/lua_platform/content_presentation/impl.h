#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_presentation/handles.h" // IWYU pragma: export

namespace cata::lua_platform
{
using namespace presentation_detail;

struct presentation_content_transaction::impl {
    impl( std::string owner_id, const std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        token( std::make_shared<owner_token>( owner_token{ owner, generation,
                handle_lifecycle::building } ) ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<owner_token> token;
    bool applied = false;
    mutable bool finalization_validated = false;

    std::vector<score_registration> scores;
    std::vector<overlay_order_registration> overlay_orders;
    std::vector<zone_type_registration> zone_types;
    std::vector<speech_pool_registration> speech_pools;
    std::vector<end_screen_registration> end_screens;
    std::vector<activity_type_registration> activity_types;
    std::vector<help_topic_registration> help_topics;
    std::vector<snippet_category_registration> snippet_categories;
    std::vector<playlist_registration> playlists;
    std::vector<sound_effect_registration> sound_effects;
    std::vector<sound_effect_preload_registration> sound_effect_preloads;

    std::vector<std::pair<score_id, std::optional<score>>> score_undo;
    std::vector<std::pair<std::string, std::optional<int>>> overlay_order_undo;
    std::vector<std::pair<zone_type_id, std::optional<zone_type>>> zone_type_undo;
    std::vector<std::pair<std::string, std::optional<std::vector<SpeechBubble>>>>
    speech_pool_undo;
    std::vector<std::pair<end_screen_id, std::optional<end_screen>>> end_screen_undo;
    std::vector<std::pair<activity_id, std::optional<activity_type>>> activity_type_undo;
    std::optional<help> help_undo;
    std::optional<snippet_library> snippet_library_undo;
    std::vector<std::pair<std::string, std::optional<sfx::playlist_definition>>>
    playlist_undo;
    std::vector<sfx::sound_effect_key> sound_effect_undo;
    std::vector<sfx::sound_effect_key> sound_effect_preload_undo;

    void apply_scores_overlays_zones_speech();
    void apply_end_screens_and_activities();
    void apply_help_topics_and_snippets();
    void apply_audio_registrations();

    void validate_help_topics_and_snippets( const runtime &owner_runtime,
                                            bool check_engine_state ) const;
};
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_PRESENTATION_IMPL_H
