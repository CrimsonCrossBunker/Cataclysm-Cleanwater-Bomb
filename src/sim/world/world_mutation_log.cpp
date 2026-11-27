#include "sim/world/world_mutation_log.h"

#include <algorithm>
#include <utility>

namespace ccb::sim
{

void WorldMutationLog::tile_changed( const protocol::world_coord pos )
{
    if( std::find( dirty_tiles_.begin(), dirty_tiles_.end(), pos ) == dirty_tiles_.end() ) {
        dirty_tiles_.push_back( pos );
    }
}

void WorldMutationLog::entity_changed( const protocol::entity_ref ref )
{
    if( !ref.is_valid() ) {
        return;
    }
    if( std::find( dirty_entities_.begin(), dirty_entities_.end(), ref ) == dirty_entities_.end() ) {
        dirty_entities_.push_back( ref );
    }
}

std::uint64_t WorldMutationLog::emit( DomainEvent ev )
{
    const std::uint64_t seq = next_seq_++;
    ev.sequence = seq;
    if( ev.actor.is_valid() ) {
        entity_changed( ev.actor );
    }
    if( ev.target.is_valid() ) {
        entity_changed( ev.target );
    }
    if( ev.from_pos ) {
        tile_changed( *ev.from_pos );
    }
    if( ev.to_pos ) {
        tile_changed( *ev.to_pos );
    }
    if( ev.message ) {
        if( ev.message->location ) {
            tile_changed( *ev.message->location );
        }
        messages_.push_back( SequencedMessage{ seq, *ev.message } );
    }
    events_.push_back( std::move( ev ) );
    return seq;
}

std::uint64_t WorldMutationLog::emit_message( MessageSpec spec, const std::int64_t turn )
{
    DomainEvent ev;
    ev.turn = turn;
    ev.kind = DomainEventKind::message_emitted;
    ev.actor = spec.subject;
    ev.target = spec.target;
    ev.to_pos = spec.location;
    ev.tag = spec.template_id;
    ev.message = std::move( spec );
    return emit( std::move( ev ) );
}

void WorldMutationLog::merge_from( const WorldMutationLog &other )
{
    for( const protocol::world_coord &pos : other.dirty_tiles_ ) {
        tile_changed( pos );
    }
    for( const protocol::entity_ref &ref : other.dirty_entities_ ) {
        entity_changed( ref );
    }
    for( DomainEvent ev : other.events_ ) {
        emit( std::move( ev ) );
    }
}

void WorldMutationLog::clear()
{
    dirty_tiles_.clear();
    dirty_entities_.clear();
    events_.clear();
    messages_.clear();
}

void WorldMutationLog::reset()
{
    clear();
    next_seq_ = 1;
}

} // namespace ccb::sim
