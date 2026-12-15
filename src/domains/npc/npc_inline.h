#pragma once
#ifndef CATA_SRC_NPC_INLINE_H
#define CATA_SRC_NPC_INLINE_H

#include "domains/npc/npc_entity.h" // IWYU pragma: export
#include "domains/character/player_control.h"

inline bool npc_state_base::is_hallucination() const
{
    return hallucination;
}

inline bool npc_state_base::is_electrical() const
{
    // only beep on Rubik for now
    return has_trait( trait_id( "EXODII_BODY_1" ) );
}

inline const std::string &npc_state_base::autonomous_reason() const
{
    return autonomy.reason;
}

inline bool npc_state_base::has_identified( const itype_id &id ) const
{
    if( world() != nullptr && world()->controls() != nullptr ?
        world()->controls()->controlled( *this ) : has_native_player_control() ) {
        return Character::has_identified( id );
    }
    return true;
}

inline void npc_state_base::identify( const item &book )
{
    if( world() != nullptr && world()->controls() != nullptr ?
        world()->controls()->controlled( *this ) : has_native_player_control() ) {
        Character::identify( book );
    }
}

inline bool npc_state_base::has_job() const
{
    return job.has_job();
}

inline const std::shared_ptr<npc_attack> &npc_state_base::get_current_attack() const
{
    return ai_cache.current_attack;
}

inline const npc_attack_rating &npc_state_base::get_current_attack_evaluation() const
{
    return ai_cache.current_attack_evaluation;
}

inline float npc_state_base::get_ai_danger() const
{
    return ai_cache.danger;
}

inline void npc_state_base::set_ai_danger( float d )
{
    ai_cache.danger = d;
}

inline weak_ptr_fast<Creature> npc_state_base::get_ai_target() const
{
    return ai_cache.target;
}

inline bool npc_state_base::has_ai_sound_alerts() const
{
    return !ai_cache.sound_alerts.empty();
}

inline std::optional<tripoint_abs_ms> npc_state_base::get_ai_guard_pos() const
{
    return ai_cache.guard_pos;
}

inline const std::string &npc_state_base::get_committed_goal() const
{
    return ai_cache.committed_goal;
}

inline void npc_state_base::set_committed_goal( const std::string &goal )
{
    ai_cache.committed_goal = goal;
}

inline const npc_state_base::need_plan &npc_state_base::get_food_plan() const
{
    return ai_cache.food_plan;
}

inline const npc_state_base::need_plan &npc_state_base::get_water_plan() const
{
    return ai_cache.water_plan;
}

inline const npc_state_base::need_plan &npc_state_base::get_warmth_plan() const
{
    return ai_cache.warmth_plan;
}

inline const npc_state_base::need_plan &npc_state_base::get_sleep_plan() const
{
    return ai_cache.sleep_plan;
}

inline int npc_state_base::get_warmth_indoor_hold_turns() const
{
    return ai_cache.warmth_indoor_hold_turns;
}

inline std::optional<tripoint_abs_ms> npc_state_base::get_guard_post() const
{
    return guard_pos;
}

inline std::optional<tripoint_abs_ms> npc_state_base::get_effective_guard_pos() const
{
    if( ai_cache.guard_pos ) {
        return ai_cache.guard_pos;
    }
    return guard_pos;
}

inline void npc_state_base::clear_ai_guard_pos()
{
    ai_cache.guard_pos = std::nullopt;
}

inline void npc_state_base::set_ai_guard_pos( const tripoint_abs_ms &p )
{
    ai_cache.guard_pos = p;
}

inline void npc_state_base::push_ai_sound_alert( const tripoint_abs_ms &pos,
        sounds::sound_t type, int vol )
{
    ai_cache.sound_alerts.push_back( { pos, type, vol } );
}

#endif // CATA_SRC_NPC_INLINE_H
