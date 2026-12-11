#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_MUTATION_LOG_H
#define CATA_SRC_SIM_WORLD_WORLD_MUTATION_LOG_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim
{

enum class DomainEventKind : std::uint8_t {
    tile_changed = 0,
    entity_moved,
    entity_changed,
    entity_spawned,
    entity_removed,
    combat_hit,
    item_transferred,
    activity_started,
    activity_finished,
    message_emitted,
    custom
};

enum class MessageSeverity : std::uint8_t {
    info = 0,
    good,
    bad,
    warning,
    mixed,
    debug
};

struct MessageArg {
    std::string key;
    std::string value;
};

struct MessageSpec {
    std::string template_id;
    MessageSeverity severity = MessageSeverity::info;
    protocol::entity_ref subject;
    protocol::entity_ref target;
    std::optional<protocol::world_coord> location;
    std::string first_person_template;
    std::string third_person_template;
    std::vector<MessageArg> args;
};

struct DomainEvent {
    std::uint64_t sequence = 0;
    std::int64_t turn = 0;
    DomainEventKind kind = DomainEventKind::custom;
    protocol::entity_ref actor;
    protocol::entity_ref target;
    std::optional<protocol::world_coord> from_pos;
    std::optional<protocol::world_coord> to_pos;
    std::string tag;
    std::int64_t value = 0;
    std::optional<MessageSpec> message;
};

struct SequencedMessage {
    std::uint64_t sequence = 0;
    MessageSpec spec;
};

/**
 * Single-turn/transaction log of mutated tiles, entities, structured domain
 * events, and observer-relative message templates.
 */
class WorldMutationLog
{
    public:
        void tile_changed( protocol::world_coord pos );
        void entity_changed( protocol::entity_ref ref );
        std::uint64_t emit( DomainEvent ev );
        std::uint64_t emit_message( MessageSpec spec, std::int64_t turn = 0 );
        void merge_from( const WorldMutationLog &other );

        void clear();
        void reset();

        bool empty() const noexcept {
            return dirty_tiles_.empty() && dirty_entities_.empty() &&
                   events_.empty() && messages_.empty();
        }

        const std::vector<protocol::world_coord> &dirty_tiles() const noexcept {
            return dirty_tiles_;
        }
        const std::vector<protocol::entity_ref> &dirty_entities() const noexcept {
            return dirty_entities_;
        }
        const std::vector<DomainEvent> &events() const noexcept {
            return events_;
        }
        const std::vector<SequencedMessage> &messages() const noexcept {
            return messages_;
        }
        std::uint64_t next_sequence() const noexcept {
            return next_seq_;
        }

    private:
        std::uint64_t next_seq_ = 1;
        std::vector<protocol::world_coord> dirty_tiles_;
        std::vector<protocol::entity_ref> dirty_entities_;
        std::vector<DomainEvent> events_;
        std::vector<SequencedMessage> messages_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_WORLD_MUTATION_LOG_H
