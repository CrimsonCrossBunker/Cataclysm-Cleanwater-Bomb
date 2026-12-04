#pragma once
#ifndef CATA_SRC_SESSION_LIVE_DIALOGUE_SESSION_H
#define CATA_SRC_SESSION_LIVE_DIALOGUE_SESSION_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include "protocol/ui_model.h"

class Character;
struct dialogue;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

/**
 * Manages active headless NPC dialogue sessions for live play adapters and
 * dev_bridge without instantiating modal dialogue_window or ui_adaptor objects.
 */
class live_dialogue_session_manager
{
    public:
        live_dialogue_session_manager();
        ~live_dialogue_session_manager();

        live_dialogue_session_manager( const live_dialogue_session_manager & ) = delete;
        live_dialogue_session_manager &operator=( const live_dialogue_session_manager & ) = delete;

        void bind_runtime( sim::WorldRuntime *runtime ) noexcept {
            runtime_ = runtime;
        }
        sim::WorldRuntime *bound_runtime() const noexcept {
            return runtime_;
        }

        std::optional<protocol::dialogue_view_model> start_dialogue(
            Character &speaker_avatar, Character &target_npc, std::string &err );

        std::optional<protocol::dialogue_view_model> start_dialogue_nearest(
            sim::WorldRuntime *runtime, Character &speaker_avatar,
            std::int64_t preferred_npc_id, std::string &err );

        std::optional<protocol::dialogue_view_model> start_dialogue_nearest(
            Character &speaker_avatar, std::int64_t preferred_npc_id, std::string &err );

        std::optional<protocol::dialogue_view_model> advance_dialogue(
            std::uint64_t session_id, int response_index, std::string &err );

        void clear();
        std::size_t active_session_count() const noexcept;

    private:
        std::uint64_t next_session_id_ = 1;
        std::unordered_map<std::uint64_t, std::unique_ptr<dialogue>> sessions_;
        sim::WorldRuntime *runtime_ = nullptr;
};

/** Returns the shared process-wide live dialogue session manager. */
live_dialogue_session_manager &shared_live_dialogue_sessions();

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_DIALOGUE_SESSION_H
