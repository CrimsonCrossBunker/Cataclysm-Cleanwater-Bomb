#include "domains/character/character_action_guard.h"

#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/npc.h"
#include "sim/world/world_runtime.h"

namespace
{
bool is_dead_actor( const Character &who )
{
    const npc *npc_value = who.as_npc();
    return npc_value ? npc_value->is_dead() : ( !who.get_body().empty() && who.is_dead_state() );
}
} // namespace

character_action_guard::character_action_guard( Character &who, bool allow_dead ) :
    memory( who.get_safe_reference() ), identity( who.getID() ), allow_dead( allow_dead )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->creatures() != nullptr ) {
        retained = wr->creatures()->shared_from( who );
        if( npc *value = who.as_npc(); value && retained && ( allow_dead || !value->is_dead() ) &&
            wr->npc_lifetimes() != nullptr ) {
            npc_lifetime_registry &registry = *wr->npc_lifetimes();
            npc_owner = &registry;
            npc_reference = registry.track_active( *value, allow_dead );
        }
    }
}

Character *character_action_guard::get() const
{
    return get( allow_dead );
}

Character *character_action_guard::get( bool allow_dead_check ) const
{
    Creature *value = memory.get();
    Character *who = value ? value->as_character() : nullptr;
    if( !who || who->getID() != identity ) {
        return nullptr;
    }
    if( npc_owner ) {
        const ccb::sim::WorldRuntime *const wr = who->world();
        const npc_lifetime_registry *const owner =
            wr != nullptr ? wr->npc_lifetimes() : nullptr;
        return owner == npc_owner &&
               npc_reference.resolve( *npc_owner, allow_dead_check ) == who ? who : nullptr;
    }
    return allow_dead_check || !is_dead_actor( *who ) ? who : nullptr;
}

damage_event_participants::damage_event_participants( Character &target, Creature *source ) :
    target_guard( target, true ), self_inflicted( source == & target ),
    allow_dead_target( is_dead_actor( target ) )
{
    if( !source || self_inflicted ) {
        return;
    }
    if( Character *who = source->as_character() ) {
        source_guard.emplace( *who, is_dead_actor( *who ) );
    } else {
        other_source = source->get_safe_reference();
        ccb::sim::WorldRuntime *const wr = source->world() != nullptr ? source->world() : target.world();
        if( wr != nullptr && wr->creatures() != nullptr ) {
            retained_source = wr->creatures()->shared_from( *source );
        }
    }
}

void damage_event_participants::begin_notification()
{
    const Character *who = target_guard.get();
    allow_dead_target = who && is_dead_actor( *who );
}

bool damage_event_participants::same_target() const
{
    return target_guard.get( true ) != nullptr;
}

Character *damage_event_participants::target() const
{
    return target_guard.get( allow_dead_target );
}

Creature *damage_event_participants::source() const
{
    if( self_inflicted ) {
        return target();
    }
    if( source_guard ) {
        return source_guard->get();
    }
    Creature *src = other_source.get();
    if( !src ) {
        return nullptr;
    }
    if( !retained_source ) {
        return src;
    }
    ccb::sim::WorldRuntime *const wr = src->world();
    return wr != nullptr && wr->creatures() != nullptr &&
           wr->creatures()->shared_from( *src ) == retained_source ? src : nullptr;
}
