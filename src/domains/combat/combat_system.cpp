#include "domains/combat/combat_system.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>

#include "character.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "domains/game/legacy_command_bridge.h"
#include "effect.h"
#include "enums.h"
#include "flag.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "magic_enchantment.h"
#include "map.h"
#include "npc.h"
#include "safe_reference.h"
#include "sim/world/world_mutation_log.h"
#include "translations.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::combat
{
namespace
{

void record_combat_event( ccb::sim::WorldMutationLog *const log, const Character &actor,
                          const safe_reference<Creature> &victim, const tripoint_abs_ms &from_abs,
                          const tripoint_abs_ms &to_abs, const std::int64_t moves_spent,
                          const char *const tag )
{
    if( log == nullptr ) {
        return;
    }
    const protocol::entity_ref actor_ref =
        protocol::entity_ref::from_character( actor.getID().get_value() );
    log->entity_changed( actor_ref );
    log->tile_changed( protocol::world_coord{ to_abs.x(), to_abs.y(), to_abs.z() } );
    ccb::sim::DomainEvent ev;
    ev.kind = ccb::sim::DomainEventKind::combat_hit;
    ev.actor = actor_ref;
    if( victim ) {
        if( const std::optional<int> target_id = victim->character_stable_id() ) {
            ev.target = protocol::entity_ref::from_character( *target_id );
            log->entity_changed( ev.target );
        }
    }
    ev.from_pos = protocol::world_coord{ from_abs.x(), from_abs.y(), from_abs.z() };
    ev.to_pos = protocol::world_coord{ to_abs.x(), to_abs.y(), to_abs.z() };
    ev.value = moves_spent;
    ev.tag = tag;
    log->emit( std::move( ev ) );
}

Creature *resolve_victim( const map &here, const tripoint_abs_ms &target )
{
    return here.inbounds( target )
           ? ( *( here.world() != nullptr &&
                  here.world()->creatures() != nullptr ? here.world()->creatures() :
                  g->runtime().creatures() ) ).creature_at( here.get_bub( target ), true )
           : nullptr;
}

safe_reference<Creature> resolve_victim_ref( const map &here, const tripoint_abs_ms &target )
{
    Creature *victim = resolve_victim( here, target );
    return victim ? victim->get_safe_reference() : safe_reference<Creature>();
}

} // namespace

CombatSystem &default_combat_system()
{
    static CombatSystem instance;
    return instance;
}

protocol::CommandResult CombatSystem::execute( const protocol::WorldCommand &cmd,
        Character &actor, map &here, const cata_mp::peek_authorization *const peek,
        ccb::sim::WorldMutationLog *const log ) const
{
    if( cmd.actor.is_valid() &&
        cmd.actor.entity != protocol::entity_ref::from_character( actor.getID().get_value() ) ) {
        return protocol::CommandResult::rejected( "actor_mismatch" );
    }
    if( const auto *melee = std::get_if<protocol::MeleeAttackCmd>( &cmd.payload ) ) {
        return execute_melee( actor, here, domains::game::from_melee_cmd( *melee ), log );
    }
    if( const auto *thr = std::get_if<protocol::ThrowCmd>( &cmd.payload ) ) {
        return execute_throw( actor, here, domains::game::from_throw_cmd( *thr ), peek, log );
    }
    if( const auto *fire = std::get_if<protocol::FirearmActionCmd>( &cmd.payload ) ) {
        cata_mp::firearm_state state;
        const cata_mp::firearm_intent intent = domains::game::from_firearm_cmd( *fire );
        const int moves_before = actor.get_moves();
        const cata_mp::firearm_outcome outcome =
            execute_firearm( actor, here, state, intent, log );
        if( outcome == cata_mp::firearm_outcome::rejected ) {
            return protocol::CommandResult::rejected( "firearm_rejected" );
        }
        const std::int64_t spent = moves_before > actor.get_moves()
                                   ? static_cast<std::int64_t>( moves_before - actor.get_moves() )
                                   : 0;
        return protocol::CommandResult::applied( spent );
    }
    return protocol::CommandResult::rejected( "unsupported_combat_command" );
}

protocol::CommandResult CombatSystem::execute_melee( Character &actor, map &here,
        const cata_mp::melee_intent &intent, ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime || actor.is_dead_state() ) {
        return protocol::CommandResult::rejected( "invalid_actor" );
    }
    if( actor.pos_abs() != intent.origin || !here.inbounds( intent.target ) ||
        intent.origin == intent.target ||
        actor.has_flag( json_character_flag( "CANNOT_ATTACK" ) ) ||
        actor.has_effect( efftype_id( "incorporeal" ) ) ) {
        return protocol::CommandResult::rejected( "invalid_melee_target" );
    }
    const tripoint_bub_ms target = here.get_bub( intent.target );
    Creature *victim = resolve_victim( here, intent.target );
    if( intent.action != cata_mp::melee_action::reach && ( !victim || victim->is_dead_state() ) ) {
        return protocol::CommandResult::rejected( "melee_target_missing" );
    }
    if( intent.action == cata_mp::melee_action::reach ) {
        const item_location weapon = actor.get_wielded_item();
        if( weapon && !actor.used_weapon() && !weapon->is_gun() ) {
            return protocol::CommandResult::rejected( "invalid_reach_weapon" );
        }
        const int reach = weapon ? ccb::domains::items::current_reach_range( *(weapon),  actor ).first : std::max( 1,
                          static_cast<int>( actor.calculate_by_enchantment( 1,
                                            enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
        if( rl_dist( intent.origin, intent.target ) > reach ||
            ( victim && !ccb::domains::character::can_reach_attack( actor,  *victim ) ) ) {
            return protocol::CommandResult::rejected( "out_of_reach" );
        }
    } else if( intent.action == cata_mp::melee_action::strike &&
               !actor.is_adjacent( victim, false ) &&
               !here.on_matching_stairs( actor.pos_bub( here ), target ) ) {
        return protocol::CommandResult::rejected( "not_adjacent" );
    }
    if( !ccb::domains::character::try_break_relax_gas( actor,  _( "Your willpower asserts itself, and so do you!" ),
                                    _( "You're too pacified to strike anything." ) ) ) {
        return protocol::CommandResult::rejected( "pacified" );
    }
    const safe_reference<Creature> victim_ref =
        victim ? victim->get_safe_reference() : safe_reference<Creature>();
    const int before = actor.get_moves();
    if( intent.action == cata_mp::melee_action::reach ) {
        ccb::domains::character::reach_attack( actor,  target, -1, intent.allow_collateral );
    } else if( intent.action == cata_mp::melee_action::technique ) {
        ccb::domains::character::use_active_technique( actor,  *victim, intent.technique );
    } else {
        actor.melee_attack( *victim, true );
    }
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "actor_destroyed" );
    }
    const std::int64_t spent = actor.get_moves() < before
                               ? static_cast<std::int64_t>( before - actor.get_moves() )
                               : 0;
    if( spent > 0 && victim_ref ) {
        victim_ref->on_attacked( actor );
    }
    record_combat_event( log, actor, victim_ref, intent.origin, intent.target, spent, "melee" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult CombatSystem::execute_throw( Character &actor, map &here,
        const cata_mp::throw_intent &intent, const cata_mp::peek_authorization *const peek,
        ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "invalid_actor" );
    }
    const int before = actor.get_moves();
    const safe_reference<Creature> victim_ref = intent.target
            ? resolve_victim_ref( here, *intent.target )
            : safe_reference<Creature>();
    if( !cata_mp::execute_throw_intent( actor, here, intent, peek ) ) {
        return protocol::CommandResult::rejected( "throw_failed" );
    }
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "actor_destroyed" );
    }
    const std::int64_t spent = actor.get_moves() < before
                               ? static_cast<std::int64_t>( before - actor.get_moves() )
                               : 0;
    record_combat_event( log, actor, victim_ref, intent.origin,
                         intent.target.value_or( intent.origin ), spent, "throw" );
    return protocol::CommandResult::applied( spent );
}

cata_mp::firearm_outcome CombatSystem::execute_firearm( Character &actor, map &here,
        cata_mp::firearm_state &state, const cata_mp::firearm_intent &intent,
        ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime ) {
        return cata_mp::firearm_outcome::rejected;
    }
    const int before = actor.get_moves();
    const safe_reference<Creature> victim_ref = resolve_victim_ref( here, intent.target );
    const cata_mp::firearm_outcome outcome =
        cata_mp::execute_firearm_intent( actor, here, state, intent );
    if( lifetime && outcome == cata_mp::firearm_outcome::finished ) {
        const std::int64_t spent = actor.get_moves() < before
                                   ? static_cast<std::int64_t>( before - actor.get_moves() )
                                   : 0;
        record_combat_event( log, actor, victim_ref, intent.origin, intent.target, spent, "firearm" );
    }
    return outcome;
}

} // namespace ccb::domains::combat
