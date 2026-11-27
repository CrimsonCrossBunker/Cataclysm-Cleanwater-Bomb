#pragma once
#ifndef CATA_SRC_SIM_WORLD_MESSAGE_SINK_H
#define CATA_SRC_SIM_WORLD_MESSAGE_SINK_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "protocol/handles.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim
{

using NameResolver = std::function<std::string( protocol::entity_ref )>;

struct ObserverContext {
    protocol::entity_ref observer;
    std::string fallback_subject_name = "Someone";
    std::string fallback_target_name = "something";
    std::optional<protocol::world_coord> observer_pos;
    int max_range = -1;
};

struct RenderedMessage {
    std::uint64_t sequence = 0;
    MessageSeverity severity = MessageSeverity::info;
    std::string template_id;
    std::string text;
};

/**
 * Buffers structured MessageSpecs and renders 1st/3rd-person text per observer.
 */
class MessageSink
{
    public:
        static std::string render_spec( const MessageSpec &spec,
                                        const ObserverContext &ctx,
                                        const NameResolver &resolve_name = {} );

        void record( std::uint64_t seq, MessageSpec spec );
        void ingest( const WorldMutationLog &log );

        std::vector<RenderedMessage> render_for( const ObserverContext &ctx,
                const NameResolver &resolve_name = {} ) const;

        void clear();
        std::size_t size() const noexcept {
            return buffer_.size();
        }
        bool empty() const noexcept {
            return buffer_.empty();
        }

    private:
        std::vector<SequencedMessage> buffer_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_MESSAGE_SINK_H
