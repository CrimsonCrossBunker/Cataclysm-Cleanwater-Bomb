#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_components.h"
#include "domains/character/effect.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

static const json_character_flag json_flag_GLIDING( "GLIDING" );
static const json_character_flag json_flag_PHASE_MOVEMENT( "PHASE_MOVEMENT" );

void Character::gravity_check()
{
    if( has_flag( json_flag_PHASE_MOVEMENT ) ) {
        return; // debug trait immunity to gravity, walls etc
    }
    if( world() != nullptr && world()->mp_hooks() != nullptr &&
        world()->mp_hooks()->client_suppress_self_gravity( *this ) ) {
        return; // host-authoritative: client avatar never self-falls
    }
    const character_action_guard lifetime( *this );
    map &here = active_map();
    if( ccb::domains::maps::is_open_air( here,  pos_bub() ) && !body_state_.in_vehicle &&
        !has_effect_with_flag( json_flag_GLIDING ) &&
        ccb::domains::maps::try_fall( here,  pos_bub(), this ) && lifetime ) {
        const tripoint_bub_ms landing = pos_bub( here );
        if( here.inbounds( landing ) ) {
            here.update_visibility_cache( landing.z() );
        }
    }
}

void Character::gravity_check( map *here )
{
    if( has_flag( json_flag_PHASE_MOVEMENT ) ) {
        return; // debug trait immunity to gravity, walls etc
    }
    if( world() != nullptr && world()->mp_hooks() != nullptr &&
        world()->mp_hooks()->client_suppress_self_gravity( *this ) ) {
        return; // host-authoritative: client avatar never self-falls
    }
    const character_action_guard lifetime( *this );
    const tripoint_bub_ms pos = pos_bub( *here );
    if( ccb::domains::maps::is_open_air( *( here ),  pos ) && !body_state_.in_vehicle &&
        !has_effect_with_flag( json_flag_GLIDING ) &&
        ccb::domains::maps::try_fall( *( here ),  pos, this ) && lifetime ) {
        // Falling can slide the loaded altitude window past the original position.
        const tripoint_bub_ms landing = pos_bub( *here );
        if( here->inbounds( landing ) ) {
            here->update_visibility_cache( landing.z() );
        }
    }
}
