#include "character_action_guard.h"

#include "character.h"
#include "creature.h"
#include "creature_tracker.h"
#include "npc.h"
#include "sim/world/world_runtime.h"

character_action_guard::character_action_guard( Character &who, bool allow_dead ) :
    memory( who.get_safe_reference() ), identity( who.getID() ), allow_dead( allow_dead )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->creatures() != nullptr ) {
        retained = wr->creatures()->shared_from( who );
        if( npc *value = who.as_npc(); value && retained && !value->is_dead() &&
            wr->npc_lifetimes() != nullptr ) {
            npc_owner = wr->npc_lifetimes();
            npc_reference = wr->npc_lifetimes()->track_active( *value );
        }
    }
}

Character *character_action_guard::get() const
{
    Creature *value = memory.get();
    Character *who = value ? value->as_character() : nullptr;
    if( !who || who->getID() != identity ) {
        return nullptr;
    }
    if( !allow_dead && who->is_npc_dead_state() ) {
        return nullptr;
    }
    const ccb::sim::WorldRuntime *const wr = who->world();
    const npc_lifetime_registry *const owner =
        ( wr != nullptr && wr->npc_lifetimes() != nullptr ) ? wr->npc_lifetimes() : current_npc_lifetimes();
    if( npc_owner && ( owner != npc_owner ||
                       npc_reference.resolve( *npc_owner ) != who ) ) {
        return nullptr;
    }
    return who;
}
