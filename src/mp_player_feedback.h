#pragma once
#ifndef CATA_SRC_MP_PLAYER_FEEDBACK_H
#define CATA_SRC_MP_PLAYER_FEEDBACK_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

#include "enums.h"
#include "player_identity.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class JsonObject;
class npc;

namespace cata_mp
{
struct remote_player_session;

struct player_feedback_message {
    int64_t sequence = 0;
    game_message_params params = m_neutral;
    std::string text;
};

// A bounded recent log owned by one admission. It never borrows the host's
// message-log size, which can stop growing after coalescing or eviction.
struct player_feedback_queue {
    static constexpr size_t max_pending = 128;
    static constexpr size_t max_text_bytes = 8192;
    int64_t sequence = 0;
    std::deque<player_feedback_message> pending;
};

struct observer_message_entry {
    uint64_t sequence = 0;
    ccb::sim::MessageSpec spec;
    std::string subject_name;
    std::string target_name;
};

struct observer_message_queue {
    static constexpr size_t max_pending = 128;
    static constexpr size_t max_text_bytes = 8192;
    uint64_t sequence = 0;
    std::deque<observer_message_entry> pending;
};

// Only the exact, explicitly bound body can address this channel. The returned
// identity is solely for excluding the matching observer description.
std::optional<player_id> queue_player_feedback( const npc &actor,
        const game_message_params &params, const std::string &text );
std::string take_player_feedback( remote_player_session &recipient );
void apply_player_feedback( ccb::sim::WorldRuntime &rt, const JsonObject &state );
void apply_player_feedback( const JsonObject &state );

void queue_observer_message( remote_player_session &recipient,
                             ccb::sim::MessageSpec spec,
                             std::string subject_name = {},
                             std::string target_name = {} );
void broadcast_observer_message( ccb::sim::WorldRuntime &rt,
                                 const ccb::sim::MessageSpec &spec,
                                 const std::string &subject_name = {},
                                 const std::string &target_name = {},
                                 const std::optional<player_id> &exclude = std::nullopt );
void broadcast_observer_message( const ccb::sim::MessageSpec &spec,
                                 const std::string &subject_name = {},
                                 const std::string &target_name = {},
                                 const std::optional<player_id> &exclude = std::nullopt );
void publish_mutation_log( ccb::sim::WorldRuntime &rt, const ccb::sim::WorldMutationLog &log );
std::string take_observer_messages( remote_player_session &recipient );
void apply_observer_messages( ccb::sim::WorldRuntime &rt, const JsonObject &state );
void apply_observer_messages( const JsonObject &state );
} // namespace cata_mp

#endif // CATA_SRC_MP_PLAYER_FEEDBACK_H
