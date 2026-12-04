#include "mp_player_feedback.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <utility>
#include <vector>

#include "creature.h"
#include "creature_tracker.h"
#include "event_bus.h"
#include "game.h"
#include "game_constants.h"
#include "json.h"
#include "messages.h"
#include "mp_world_session.h"
#include "npc.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_runtime.h"

namespace cata_mp
{
namespace
{
std::string bounded_utf8( const std::string &text, size_t limit )
{
    if( text.size() <= limit ) {
        return text;
    }
    size_t end = limit;
    while( end > 0 && ( static_cast<unsigned char>( text[end] ) & 0xc0 ) == 0x80 ) {
        --end;
    }
    return text.substr( 0, end );
}

game_message_type severity_to_msg_type( ccb::sim::MessageSeverity severity )
{
    switch( severity ) {
        case ccb::sim::MessageSeverity::good:
            return m_good;
        case ccb::sim::MessageSeverity::bad:
            return m_bad;
        case ccb::sim::MessageSeverity::warning:
            return m_warning;
        case ccb::sim::MessageSeverity::mixed:
            return m_mixed;
        case ccb::sim::MessageSeverity::debug:
            return m_debug;
        case ccb::sim::MessageSeverity::info:
        default:
            return m_info;
    }
}

std::string resolve_entity_display_name( const ccb::sim::WorldRuntime &rt,
        const ccb::protocol::entity_ref ref )
{
    const std::optional<int> char_id = ref.as_character_id();
    if( !char_id ) {
        return {};
    }
    if( rt.primary_character() != nullptr ) {
        const Character &local_player = rt.player();
        if( local_player.getID().get_value() == *char_id ) {
            return local_player.get_name();
        }
    }
    if( rt.creatures() != nullptr ) {
        if( const Creature *who = rt.creatures()->critter_by_id<Creature>( character_id( *char_id ) ) ) {
            return who->get_name();
        }
    }
    return {};
}
} // namespace

std::optional<player_id> queue_player_feedback( const npc &actor,
        const game_message_params &params, const std::string &text )
{
    ccb::sim::WorldRuntime *const world = actor.world();
    if( !world ) {
        return std::nullopt;
    }
    auto &session = *world->multiplayer_session();
    auto *recipient = session.find_remote( actor.getID() );
    if( !recipient || !recipient->admission.active() || !recipient->credentials.id.valid() ||
        !recipient->actor.owns_instance( &actor, *world->npc_lifetimes() ) ) {
        return std::nullopt;
    }
    if( !text.empty() ) {
        auto &queue = recipient->feedback;
        if( queue.pending.size() == player_feedback_queue::max_pending ) {
            queue.pending.pop_front();
        }
        queue.pending.push_back( { ++queue.sequence, params,
                                   bounded_utf8( text, player_feedback_queue::max_text_bytes ) } );
    }
    return recipient->credentials.id;
}

std::string take_player_feedback( remote_player_session &recipient )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_array();
    if( recipient.connected && recipient.admission.active() ) {
        for( const player_feedback_message &entry : recipient.feedback.pending ) {
            out.start_object();
            out.member( "sequence", entry.sequence );
            out.member( "type", static_cast<int>( entry.params.type ) );
            out.member( "flags", static_cast<int>( entry.params.flags ) );
            out.member( "text", entry.text );
            out.end_object();
        }
    }
    out.end_array();
    recipient.feedback.pending.clear();
    return encoded.str();
}

void apply_player_feedback( ccb::sim::WorldRuntime &rt, const JsonObject &state )
{
    if( !state.has_array( "player_feedback" ) ) {
        return;
    }
    std::vector<player_feedback_message> messages;
    for( const JsonObject entry : state.get_array( "player_feedback" ) ) {
        const int64_t sequence = entry.get_int64( "sequence" );
        const int type = entry.get_int( "type" );
        const int flags = entry.get_int( "flags" );
        const std::string text = entry.get_string( "text" );
        if( sequence <= 0 || type < m_good || type >= num_game_message_type ||
            flags < gmf_none || flags > gmf_bypass_cooldown ||
            text.size() > player_feedback_queue::max_text_bytes ||
            messages.size() >= player_feedback_queue::max_pending ) {
            entry.throw_error( "Invalid player feedback" );
        }
        messages.push_back( { sequence, { static_cast<game_message_type>( type ),
                                          static_cast<game_message_flags>( flags )
                                        }, text } );
    }
    auto &session = *rt.multiplayer_session();
    for( const player_feedback_message &entry : messages ) {
        if( entry.sequence > session.client_feedback_sequence ) {
            ccb::sim::messages::push( session.world(), entry.params, entry.text );
            session.client_feedback_sequence = entry.sequence;
        }
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void apply_player_feedback( const JsonObject &state )
{
    ccb::sim::WorldRuntime *const world = state.world() != nullptr ? state.world() :
                                          ( g != nullptr ? &g->runtime() : nullptr );
    if( world != nullptr ) {
        apply_player_feedback( *world, state );
    }
}

void queue_observer_message( remote_player_session &recipient,
                             ccb::sim::MessageSpec spec,
                             std::string subject_name,
                             std::string target_name )
{
    if( !recipient.admission.active() || !recipient.credentials.id.valid() ) {
        return;
    }
    if( spec.first_person_template.empty() && spec.third_person_template.empty() ) {
        return;
    }
    spec.template_id = bounded_utf8( spec.template_id, 256 );
    spec.first_person_template = bounded_utf8(
                                     spec.first_person_template, observer_message_queue::max_text_bytes );
    spec.third_person_template = bounded_utf8(
                                     spec.third_person_template, observer_message_queue::max_text_bytes );
    if( spec.args.size() > 32 ) {
        spec.args.resize( 32 );
    }
    for( ccb::sim::MessageArg &arg : spec.args ) {
        arg.key = bounded_utf8( arg.key, 128 );
        arg.value = bounded_utf8( arg.value, observer_message_queue::max_text_bytes );
    }
    auto &queue = recipient.observer_messages;
    if( queue.pending.size() == observer_message_queue::max_pending ) {
        queue.pending.pop_front();
    }
    queue.pending.push_back( {
        ++queue.sequence,
        std::move( spec ),
        bounded_utf8( subject_name, 256 ),
        bounded_utf8( target_name, 256 )
    } );
}

void broadcast_observer_message( ccb::sim::WorldRuntime &rt,
                                 const ccb::sim::MessageSpec &spec,
                                 const std::string &subject_name,
                                 const std::string &target_name,
                                 const std::optional<player_id> &exclude )
{
    auto &session = *rt.multiplayer_session();
    for( auto &entry : session.remote_players ) {
        remote_player_session *recipient = entry.second.get();
        if( !recipient || !recipient->connected || recipient->detach_pending ||
            !recipient->admission.active() ) {
            continue;
        }
        if( exclude && recipient->credentials.id == *exclude ) {
            continue;
        }
        if( spec.location && rt.creatures() != nullptr ) {
            if( const npc *actor = recipient->actor.resolve_loaded(
                                       rt.creatures()->critter_by_id<npc>( recipient->actor.id() ),
                                       *rt.npc_lifetimes() ) ) {
                const ccb::protocol::entity_ref actor_ref =
                    ccb::protocol::entity_ref::from_character( actor->getID().get_value() );
                if( actor_ref != spec.subject && actor_ref != spec.target ) {
                    const tripoint_abs_ms pos = actor->pos_abs();
                    if( pos.z() != spec.location->z ||
                        std::max( std::abs( pos.x() - spec.location->x ),
                                  std::abs( pos.y() - spec.location->y ) ) > MAX_VIEW_DISTANCE ) {
                        continue;
                    }
                }
            }
        }
        queue_observer_message( *recipient, spec, subject_name, target_name );
    }
}

// WAVE2-CROSS-SHARD
void broadcast_observer_message( const ccb::sim::MessageSpec &spec,
                                 const std::string &subject_name,
                                 const std::string &target_name,
                                 const std::optional<player_id> &exclude )
{
    if( g != nullptr ) {
        broadcast_observer_message( g->runtime(), spec, subject_name, target_name, exclude );
    }
}

void publish_mutation_log( ccb::sim::WorldRuntime &rt, const ccb::sim::WorldMutationLog &log )
{
    rt.events()->publish_mutation_log( log );
    if( log.messages().empty() ) {
        return;
    }
    for( const ccb::sim::SequencedMessage &msg : log.messages() ) {
        broadcast_observer_message(
            rt,
            msg.spec,
            resolve_entity_display_name( rt, msg.spec.subject ),
            resolve_entity_display_name( rt, msg.spec.target ) );
    }
}

std::string take_observer_messages( remote_player_session &recipient )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_array();
    if( recipient.connected && recipient.admission.active() ) {
        for( const observer_message_entry &entry : recipient.observer_messages.pending ) {
            out.start_object();
            out.member( "seq", static_cast<int64_t>( entry.sequence ) );
            out.member( "template_id", entry.spec.template_id );
            out.member( "severity", static_cast<int>( entry.spec.severity ) );
            out.member( "subject_kind", static_cast<int>( entry.spec.subject.kind() ) );
            out.member( "subject_id", static_cast<int64_t>( entry.spec.subject.raw_id() ) );
            out.member( "target_kind", static_cast<int>( entry.spec.target.kind() ) );
            out.member( "target_id", static_cast<int64_t>( entry.spec.target.raw_id() ) );
            out.member( "first_person", entry.spec.first_person_template );
            out.member( "third_person", entry.spec.third_person_template );
            out.member( "subject_name", entry.subject_name );
            out.member( "target_name", entry.target_name );
            out.member( "args" );
            out.start_array();
            for( const ccb::sim::MessageArg &arg : entry.spec.args ) {
                out.start_object();
                out.member( "k", arg.key );
                out.member( "v", arg.value );
                out.end_object();
            }
            out.end_array();
            out.end_object();
        }
    }
    out.end_array();
    recipient.observer_messages.pending.clear();
    return encoded.str();
}

void apply_observer_messages( ccb::sim::WorldRuntime &rt, const JsonObject &state )
{
    if( !state.has_array( "message_specs" ) ) {
        return;
    }
    std::vector<observer_message_entry> entries;
    for( const JsonObject entry : state.get_array( "message_specs" ) ) {
        const int64_t seq = entry.get_int64( "seq" );
        const int sev = entry.get_int( "severity", 0 );
        const int subj_kind = entry.get_int( "subject_kind", 0 );
        const int64_t subj_id = entry.has_int( "subject_id" ) ? entry.get_int64( "subject_id" ) : 0;
        const int tgt_kind = entry.get_int( "target_kind", 0 );
        const int64_t tgt_id = entry.has_int( "target_id" ) ? entry.get_int64( "target_id" ) : 0;
        std::string template_id = entry.get_string( "template_id", "" );
        std::string first_person = entry.get_string( "first_person", "" );
        std::string third_person = entry.get_string( "third_person", "" );
        std::string subject_name = entry.get_string( "subject_name", "" );
        std::string target_name = entry.get_string( "target_name", "" );
        if( seq <= 0 || sev < static_cast<int>( ccb::sim::MessageSeverity::info ) ||
            sev > static_cast<int>( ccb::sim::MessageSeverity::debug ) ||
            subj_kind < 0 || subj_kind > static_cast<int>( ccb::protocol::entity_kind::trap ) ||
            tgt_kind < 0 || tgt_kind > static_cast<int>( ccb::protocol::entity_kind::trap ) ||
            subj_id < 0 || tgt_id < 0 ||
            first_person.size() > observer_message_queue::max_text_bytes ||
            third_person.size() > observer_message_queue::max_text_bytes ||
            entries.size() >= observer_message_queue::max_pending ) {
            entry.throw_error( "Invalid observer message spec" );
        }
        observer_message_entry item;
        item.sequence = static_cast<uint64_t>( seq );
        item.spec.template_id = std::move( template_id );
        item.spec.severity = static_cast<ccb::sim::MessageSeverity>( sev );
        item.spec.subject = ccb::protocol::entity_ref::from_raw(
                                static_cast<ccb::protocol::entity_kind>( subj_kind ),
                                static_cast<uint64_t>( subj_id ) );
        item.spec.target = ccb::protocol::entity_ref::from_raw(
                               static_cast<ccb::protocol::entity_kind>( tgt_kind ),
                               static_cast<uint64_t>( tgt_id ) );
        item.spec.first_person_template = std::move( first_person );
        item.spec.third_person_template = std::move( third_person );
        item.subject_name = std::move( subject_name );
        item.target_name = std::move( target_name );
        if( entry.has_array( "args" ) ) {
            for( const JsonObject ao : entry.get_array( "args" ) ) {
                if( item.spec.args.size() >= 32 ) {
                    entry.throw_error( "Too many observer message arguments" );
                }
                std::string k = ao.get_string( "k" );
                std::string v = ao.get_string( "v" );
                if( v.size() > observer_message_queue::max_text_bytes ) {
                    entry.throw_error( "Oversized observer message argument" );
                }
                item.spec.args.push_back( { std::move( k ), std::move( v ) } );
            }
        }
        entries.push_back( std::move( item ) );
    }
    const Character *local_player = rt.primary_character();
    const int64_t self_actor_id = state.has_int( "self_actor_id" ) ? state.get_int64( "self_actor_id" )
                                  :
                                  ( local_player != nullptr ? local_player->getID().get_value() : 0 );
    const int64_t host_actor_id = state.has_int( "host_actor_id" ) ? state.get_int64( "host_actor_id" )
                                  :
                                  0;
    const std::string host_name = state.get_string( "host_name", "" );
    ccb::sim::ObserverContext ctx;
    if( self_actor_id > 0 ) {
        ctx.observer = ccb::protocol::entity_ref::from_character( self_actor_id );
    }
    auto &session = *rt.multiplayer_session();
    for( const observer_message_entry &entry : entries ) {
        if( entry.sequence <= session.client_observer_message_sequence ) {
            continue;
        }
        const ccb::sim::NameResolver resolve_name = [&]( const ccb::protocol::entity_ref ref ) {
            if( ref == entry.spec.subject && !entry.subject_name.empty() ) {
                return entry.subject_name;
            }
            if( ref == entry.spec.target && !entry.target_name.empty() ) {
                return entry.target_name;
            }
            if( ref.kind() == ccb::protocol::entity_kind::character ) {
                if( self_actor_id > 0 && ref.raw_id() == static_cast<uint64_t>( self_actor_id ) &&
                    local_player != nullptr ) {
                    return local_player->identity().name;
                }
                if( host_actor_id > 0 && ref.raw_id() == static_cast<uint64_t>( host_actor_id ) &&
                    !host_name.empty() ) {
                    return host_name;
                }
            }
            return std::string();
        };
        const std::string rendered = ccb::sim::MessageSink::render_spec( entry.spec, ctx, resolve_name );
        if( !rendered.empty() ) {
            ccb::sim::messages::push( &rt,
                                      severity_to_msg_type( entry.spec.severity ), rendered );
        }
        session.client_observer_message_sequence = entry.sequence;
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
void apply_observer_messages( const JsonObject &state )
{
    ccb::sim::WorldRuntime *const world = state.world() != nullptr ? state.world() :
                                          ( g != nullptr ? &g->runtime() : nullptr );
    if( world != nullptr ) {
        apply_observer_messages( *world, state );
    }
}
} // namespace cata_mp
