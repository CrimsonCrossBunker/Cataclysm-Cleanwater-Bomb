#include "domains/combat/combat_system.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_mutation_log.h"
#include "domains/systems/translations.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::combat
{
namespace
{

void record_combat_event( ccb::sim::WorldMutationLog *const log, const Character &actor,
                          const std::optional<int> target_id, const tripoint_abs_ms &from_abs,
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
    if( target_id ) {
        ev.target = protocol::entity_ref::from_character( *target_id );
        log->entity_changed( ev.target );
    }
    ev.from_pos = protocol::world_coord{ from_abs.x(), from_abs.y(), from_abs.z() };
    ev.to_pos = protocol::world_coord{ to_abs.x(), to_abs.y(), to_abs.z() };
    ev.value = moves_spent;
    ev.tag = tag;
    log->emit( std::move( ev ) );
}

void record_combat_event( ccb::sim::WorldMutationLog *const log, const Character &actor,
                          const safe_reference<Creature> &victim, const tripoint_abs_ms &from_abs,
                          const tripoint_abs_ms &to_abs, const std::int64_t moves_spent,
                          const char *const tag )
{
    record_combat_event( log, actor, victim ? victim->character_stable_id() : std::nullopt,
                         from_abs, to_abs, moves_spent, tag );
}

Creature *resolve_victim( const map &here, const tripoint_abs_ms &target )
{
    return here.inbounds( target )
           ? ( ( here.world() != nullptr && here.world()->creatures() != nullptr )
               ? here.world()->creatures()->creature_at( here.get_bub( target ), true )
               : nullptr )
           : nullptr;
}

safe_reference<Creature> resolve_victim_ref( const map &here, const tripoint_abs_ms &target )
{
    Creature *victim = resolve_victim( here, target );
    return victim ? victim->get_safe_reference() : safe_reference<Creature>();
}

std::optional<character::melee_impact> perform_melee( Character &actor,
        const protocol::MeleeAttackCmd &cmd, const tripoint_bub_ms &target, Creature *victim )
{
    if( cmd.action == protocol::MeleeActionKind::reach ) {
        return character::reach_attack( actor, target, -1, cmd.allow_collateral );
    }
    if( !victim ) {
        return std::nullopt;
    }
    const character::melee_impact impact{ victim->pos_abs(), victim->character_stable_id() };
    const bool executed = cmd.action == protocol::MeleeActionKind::technique ?
                          character::use_active_technique( actor, *victim, matec_id( cmd.technique ) ) :
                          actor.melee_attack( *victim, true );
    if( !executed ) {
        return std::nullopt;
    }
    return impact;
}

} // namespace

const CombatSystem &default_combat_system()
{
    static const CombatSystem instance;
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
        return execute_melee( actor, here, *melee, log );
    }
    if( const auto *thr = std::get_if<protocol::ThrowCmd>( &cmd.payload ) ) {
        return execute_throw( actor, here, *thr, peek, log );
    }
    if( const auto *fire = std::get_if<protocol::FirearmActionCmd>( &cmd.payload ) ) {
        const sim::session::IMpSessionHooks *hooks =
            here.world() != nullptr ? here.world()->mp_hooks() : nullptr;
        if( hooks == nullptr ) {
            return protocol::CommandResult::rejected( "firearm_rejected" );
        }
        const int moves_before = actor.get_moves();
        const tripoint_abs_ms target_abs( fire->target.x, fire->target.y, fire->target.z );
        const safe_reference<Creature> victim_ref = resolve_victim_ref( here, target_abs );
        const int outcome = static_cast<int>( hooks->execute_firearm_cmd_stateless( actor, here, *fire ) );
        if( outcome == 0 ) {
            return protocol::CommandResult::rejected( "firearm_rejected" );
        }
        const std::int64_t spent = moves_before > actor.get_moves()
                                   ? static_cast<std::int64_t>( moves_before - actor.get_moves() )
                                   : 0;
        if( outcome == 2 ) {
            record_combat_event( log, actor, victim_ref,
                                 tripoint_abs_ms( fire->origin.x, fire->origin.y, fire->origin.z ),
                                 target_abs, spent, "firearm" );
        }
        return protocol::CommandResult::applied( spent );
    }
    return protocol::CommandResult::rejected( "unsupported_combat_command" );
}

protocol::CommandResult CombatSystem::execute_melee( Character &actor, map &here,
        const protocol::MeleeAttackCmd &cmd, ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime || actor.is_dead_state() ) {
        return protocol::CommandResult::rejected( "invalid_actor" );
    }
    const tripoint_abs_ms origin_abs( cmd.origin.x, cmd.origin.y, cmd.origin.z );
    const tripoint_abs_ms target_abs( cmd.target.x, cmd.target.y, cmd.target.z );
    if( actor.pos_abs() != origin_abs || !here.inbounds( target_abs ) ||
        origin_abs == target_abs ||
        actor.has_flag( json_character_flag( "CANNOT_ATTACK" ) ) ||
        actor.has_effect( efftype_id( "incorporeal" ) ) ) {
        return protocol::CommandResult::rejected( "invalid_melee_target" );
    }
    const tripoint_bub_ms target = here.get_bub( target_abs );
    Creature *victim = resolve_victim( here, target_abs );
    if( cmd.action != protocol::MeleeActionKind::reach && ( !victim || victim->is_dead_state() ) ) {
        return protocol::CommandResult::rejected( "melee_target_missing" );
    }
    if( cmd.action == protocol::MeleeActionKind::reach ) {
        const item_location weapon = actor.get_wielded_item();
        if( weapon && !actor.used_weapon() && !weapon->is_gun() ) {
            return protocol::CommandResult::rejected( "invalid_reach_weapon" );
        }
        const int reach = weapon ? ccb::domains::items::current_reach_range( *( weapon ),
                          actor ).first : std::max( 1,
                                  static_cast<int>( actor.calculate_by_enchantment( 1,
                                          enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
        if( static_cast<int>( std::round( rl_dist_exact( origin_abs, target_abs ) ) ) > reach ||
            ( victim && !ccb::domains::character::can_reach_attack( actor,  *victim ) ) ) {
            return protocol::CommandResult::rejected( "out_of_reach" );
        }
    } else if( cmd.action == protocol::MeleeActionKind::strike &&
               !actor.is_adjacent( victim, false ) &&
               !here.on_matching_stairs( actor.pos_bub( here ), target ) ) {
        return protocol::CommandResult::rejected( "not_adjacent" );
    }
    if( !ccb::domains::character::try_break_relax_gas( actor,
            _( "Your willpower asserts itself, and so do you!" ),
            _( "You're too pacified to strike anything." ) ) ) {
        return protocol::CommandResult::rejected( "pacified" );
    }
    const int before = actor.get_moves();
    const auto impact = perform_melee( actor, cmd, target, victim );
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "actor_destroyed" );
    }
    if( !impact ) {
        return protocol::CommandResult::rejected( "melee_failed", "Melee attack could not be performed" );
    }
    const std::int64_t spent = actor.get_moves() < before
                               ? static_cast<std::int64_t>( before - actor.get_moves() )
                               : 0;
    record_combat_event( log, actor, impact->target_character_id, origin_abs, impact->position,
                         spent, "melee" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult CombatSystem::execute_throw( Character &actor, map &here,
        const protocol::ThrowCmd &cmd, const cata_mp::peek_authorization *const peek,
        ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "invalid_actor" );
    }
    const sim::session::IMpSessionHooks *hooks =
        here.world() != nullptr ? here.world()->mp_hooks() : nullptr;
    if( hooks == nullptr ) {
        return protocol::CommandResult::rejected( "throw_failed" );
    }
    const int before = actor.get_moves();
    const tripoint_abs_ms origin_abs( cmd.origin.x, cmd.origin.y, cmd.origin.z );
    const std::optional<tripoint_abs_ms> target_abs =
        cmd.target ? std::make_optional( tripoint_abs_ms( cmd.target->x, cmd.target->y, cmd.target->z ) )
        : std::nullopt;
    const safe_reference<Creature> victim_ref = target_abs
            ? resolve_victim_ref( here, *target_abs )
            : safe_reference<Creature>();
    if( !hooks->execute_throw_cmd( actor, here, cmd, peek ) ) {
        return protocol::CommandResult::rejected( "throw_failed" );
    }
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "actor_destroyed" );
    }
    const std::int64_t spent = actor.get_moves() < before
                               ? static_cast<std::int64_t>( before - actor.get_moves() )
                               : 0;
    record_combat_event( log, actor, victim_ref, origin_abs,
                         target_abs.value_or( origin_abs ), spent, "throw" );
    return protocol::CommandResult::applied( spent );
}

cata_mp::firearm_outcome CombatSystem::execute_firearm( Character &actor, map &here,
        cata_mp::firearm_state &state, const protocol::FirearmActionCmd &cmd,
        ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    const sim::session::IMpSessionHooks *hooks =
        here.world() != nullptr ? here.world()->mp_hooks() : nullptr;
    if( !lifetime || hooks == nullptr ) {
        return static_cast<cata_mp::firearm_outcome>( 0 );
    }
    const int before = actor.get_moves();
    const tripoint_abs_ms origin_abs( cmd.origin.x, cmd.origin.y, cmd.origin.z );
    const tripoint_abs_ms target_abs( cmd.target.x, cmd.target.y, cmd.target.z );
    const safe_reference<Creature> victim_ref = resolve_victim_ref( here, target_abs );
    const cata_mp::firearm_outcome outcome = hooks->execute_firearm_cmd( actor, here, state, cmd );
    if( lifetime && static_cast<int>( outcome ) == 2 ) {
        const std::int64_t spent = actor.get_moves() < before
                                   ? static_cast<std::int64_t>( before - actor.get_moves() )
                                   : 0;
        record_combat_event( log, actor, victim_ref, origin_abs, target_abs, spent, "firearm" );
    }
    return outcome;
}

} // namespace ccb::domains::combat
