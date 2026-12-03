#pragma once
#ifndef CATA_SRC_SIM_WORLD_MESSAGE_SINK_H
#define CATA_SRC_SIM_WORLD_MESSAGE_SINK_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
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

/**
 * Virtual backend interface allowing full engine or test message logs
 * (with cooldowns, formatting, and JSON serialization) to attach to a
 * WorldRuntime without pulling legacy message dependencies into L1.
 */
class IWorldMessageBackend
{
    public:
        virtual ~IWorldMessageBackend() = default;

        virtual void push( std::string text, int type, int flags,
                           const std::string *exclude_player_id ) = 0;
        virtual void clear() = 0;
        virtual void deactivate() = 0;
        virtual std::size_t size() const = 0;
        virtual std::vector<std::pair<std::string, std::string>> recent(
                    std::size_t count, bool formatted,
                    const std::string *recipient_player_id ) const = 0;
};

/**
 * Per-world gameplay message log owned by WorldRuntime.
 */
class WorldMessages
{
    public:
        void set_backend( std::shared_ptr<IWorldMessageBackend> backend ) noexcept {
            backend_ = std::move( backend );
        }
        const std::shared_ptr<IWorldMessageBackend> &backend() const noexcept {
            return backend_;
        }

        void push( std::string text, int type = 5 /* m_neutral */, int flags = 0 );
        void clear();
        void deactivate();
        std::size_t size() const;
        std::vector<std::pair<std::string, std::string>> recent(
                    std::size_t count, bool formatted = false ) const;

    private:
        std::vector<std::pair<std::string, std::string>> entries_;
        bool active_ = true;
        std::shared_ptr<IWorldMessageBackend> backend_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_MESSAGE_SINK_H
