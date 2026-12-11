#include "sim/world/message_sink.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace ccb::sim
{
namespace
{

void replace_all( std::string &target, const std::string &needle, const std::string &replacement )
{
    if( needle.empty() ) {
        return;
    }
    std::size_t pos = 0;
    while( ( pos = target.find( needle, pos ) ) != std::string::npos ) {
        target.replace( pos, needle.size(), replacement );
        pos += replacement.size();
    }
}

std::string resolve_entity_label( const protocol::entity_ref ref,
                                  const ObserverContext &ctx,
                                  const NameResolver &resolve_name,
                                  const bool is_subject )
{
    if( ctx.observer.is_valid() && ref == ctx.observer ) {
        return "you";
    }
    if( resolve_name ) {
        std::string custom = resolve_name( ref );
        if( !custom.empty() ) {
            return custom;
        }
    }
    return is_subject ? ctx.fallback_subject_name : ctx.fallback_target_name;
}

bool within_observer_range( const MessageSpec &spec, const ObserverContext &ctx ) noexcept
{
    if( ctx.observer.is_valid() && ctx.observer == spec.subject ) {
        return true;
    }
    if( ctx.max_range < 0 || !ctx.observer_pos || !spec.location ) {
        return true;
    }
    const int dx = std::abs( ctx.observer_pos->x - spec.location->x );
    const int dy = std::abs( ctx.observer_pos->y - spec.location->y );
    const int dz = std::abs( ctx.observer_pos->z - spec.location->z );
    return std::max( { dx, dy, dz } ) <= ctx.max_range;
}

} // namespace

std::string MessageSink::render_spec( const MessageSpec &spec,
                                      const ObserverContext &ctx,
                                      const NameResolver &resolve_name )
{
    const bool is_first_person = ctx.observer.is_valid() && ctx.observer == spec.subject;
    std::string out = is_first_person
                      ? ( !spec.first_person_template.empty() ? spec.first_person_template
                          : spec.third_person_template )
                      : ( !spec.third_person_template.empty() ? spec.third_person_template
                          : spec.first_person_template );

    if( spec.subject.is_valid() ) {
        replace_all( out, "{subject}",
                     resolve_entity_label( spec.subject, ctx, resolve_name, true ) );
    }
    if( spec.target.is_valid() ) {
        replace_all( out, "{target}",
                     resolve_entity_label( spec.target, ctx, resolve_name, false ) );
    }
    for( const MessageArg &arg : spec.args ) {
        replace_all( out, "{" + arg.key + "}", arg.value );
    }
    return out;
}

void MessageSink::record( const std::uint64_t seq, MessageSpec spec )
{
    buffer_.push_back( SequencedMessage{ seq, std::move( spec ) } );
}

void MessageSink::ingest( const WorldMutationLog &log )
{
    for( const SequencedMessage &msg : log.messages() ) {
        buffer_.push_back( msg );
    }
}

std::vector<RenderedMessage> MessageSink::render_for( const ObserverContext &ctx,
        const NameResolver &resolve_name ) const
{
    std::vector<RenderedMessage> result;
    result.reserve( buffer_.size() );
    for( const SequencedMessage &entry : buffer_ ) {
        if( !within_observer_range( entry.spec, ctx ) ) {
            continue;
        }
        result.push_back( RenderedMessage{
            entry.sequence,
            entry.spec.severity,
            entry.spec.template_id,
            render_spec( entry.spec, ctx, resolve_name )
        } );
    }
    return result;
}

void MessageSink::clear()
{
    buffer_.clear();
}

void WorldMessages::push( std::string text, const int type, const int flags )
{
    if( backend_ ) {
        backend_->push( std::move( text ), type, flags, nullptr );
        return;
    }
    if( !active_ || text.empty() ) {
        return;
    }
    entries_.emplace_back( std::string(), std::move( text ) );
}

void WorldMessages::clear()
{
    if( backend_ ) {
        backend_->clear();
        return;
    }
    entries_.clear();
    active_ = true;
}

void WorldMessages::deactivate()
{
    if( backend_ ) {
        backend_->deactivate();
        return;
    }
    active_ = false;
}

std::size_t WorldMessages::size() const
{
    if( backend_ ) {
        return backend_->size();
    }
    return entries_.size();
}

std::vector<std::pair<std::string, std::string>> WorldMessages::recent(
            std::size_t count, const bool formatted ) const
{
    if( backend_ ) {
        return backend_->recent( count, formatted, nullptr );
    }
    count = std::min( count, entries_.size() );
    return { entries_.end() - static_cast<std::ptrdiff_t>( count ), entries_.end() };
}

} // namespace ccb::sim
