#include "domains/game/world_command_handlers.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/combat_system.h"
#include "domains/game/legacy_command_bridge.h"
#include "domains/items/inventory_system.h"
#include "domains/items/item_combat_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/map/gates.h"
#include "item.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"

namespace ccb::domains::game
{
namespace
{

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms( c.x, c.y, c.z );
}

map *resolve_map( sim::WorldRuntime &rt ) noexcept
{
    if( rt.services().active_map != nullptr ) {
        return &rt.services().active_map->get();
    }
    return rt.services().primary_map;
}

Character *resolve_actor( sim::WorldRuntime &rt, const protocol::ActorRef &actor_ref )
{
    const std::optional<int> cid_raw = actor_ref.entity.as_character_id();
    if( !cid_raw ) {
        return nullptr;
    }
    const character_id cid( *cid_raw );
    if( !cid.is_valid() ) {
        return nullptr;
    }
    WorldCommandExecContext *const ctx = active_world_command_exec_context( rt );
    if( ctx != nullptr && ctx->actor_override != nullptr &&
        ctx->actor_override->getID() == cid ) {
        return ctx->actor_override->is_dead_state() ? nullptr : ctx->actor_override;
    }
    Character *primary = rt.services().primary_character;
    if( primary != nullptr && primary->getID() == cid ) {
        return primary->is_dead_state() ? nullptr : primary;
    }
    if( rt.services().overmaps != nullptr ) {
        const shared_ptr_fast<npc> guy = rt.services().overmaps->find_npc( cid );
        if( guy && !guy->is_dead_state() ) {
            return guy.get();
        }
    }
    return nullptr;
}

item_location find_carried_item( Character &who, const std::string &item_id )
{
    if( item_location w = who.get_wielded_item(); w && w->typeId().str() == item_id ) {
        return w;
    }
    for( const item_location &loc : who.all_items_loc() ) {
        if( loc && loc->typeId().str() == item_id ) {
            return loc;
        }
    }
    return item_location::nowhere;
}

item extract_item_or_charges( Character &who, item_location &loc, const int max_count, int &taken )
{
    if( loc->count_by_charges() && loc->charges > max_count ) {
        item partial( *loc );
        partial.charges = max_count;
        loc->charges -= max_count;
        loc.on_contents_changed();
        taken = max_count;
        return partial;
    }
    taken = loc->count_by_charges() ? std::max( 1, loc->charges ) : 1;
    return who.i_rem( loc.get_item() );
}

void emit_event( sim::WorldMutationLog &log, const sim::DomainEventKind kind,
                 const Character &actor, const tripoint_abs_ms &from_pos,
                 const tripoint_abs_ms &to_pos, const std::int64_t value,
                 std::string tag )
{
    const protocol::entity_ref aref =
        protocol::entity_ref::from_character( actor.getID().get_value() );
    log.entity_changed( aref );
    log.tile_changed( to_wc( to_pos ) );
    sim::DomainEvent ev;
    ev.kind = kind;
    ev.actor = aref;
    ev.from_pos = to_wc( from_pos );
    ev.to_pos = to_wc( to_pos );
    ev.value = value;
    ev.tag = std::move( tag );
    log.emit( std::move( ev ) );
}

protocol::CommandResult handle_walk_move( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
        const protocol::WorldCommand &cmd, const protocol::WalkMoveCmd &walk )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    if( ( walk.dx == 0 && walk.dy == 0 && walk.dz == 0 ) ||
        std::abs( walk.dx ) > 1 || std::abs( walk.dy ) > 1 || std::abs( walk.dz ) > 1 ) {
        return protocol::CommandResult::rejected(
                   "invalid_delta", "Relative movement delta must be non-zero within [-1, 1]" );
    }
    const tripoint_bub_ms dest = who->pos_bub( *here ) + tripoint( walk.dx, walk.dy, walk.dz );
    if( !here->inbounds( dest ) ) {
        return protocol::CommandResult::rejected( "out_of_bounds", "Movement blocked or out of bounds" );
    }
    walk_move_choices choices = from_walk_move_cmd( walk );
    if( !choices.destination ) {
        choices.destination = here->get_abs( dest );
    }
    const int before_moves = who->get_moves();
    const bool ok = movement::default_movement_system().execute_walk(
                        *who, dest, walk.dz != 0, false, &choices, &log );
    if( !ok ) {
        return protocol::CommandResult::rejected(
                   "movement_blocked", "Movement blocked or out of bounds" );
    }
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_vertical_move( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
        const protocol::WorldCommand &cmd, const protocol::VerticalMoveCmd &vm )
{
    Character *who = resolve_actor( rt, cmd.actor );
    if( who == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor unavailable" );
    }
    vertical_move_choices choices;
    choices.allow_danger = vm.allow_danger;
    if( vm.push_direction ) {
        choices.drag_direction = tripoint_rel_ms( vm.push_direction->x, vm.push_direction->y,
                                 vm.push_direction->z );
    }
    if( vm.destination ) {
        choices.landing = to_abs( *vm.destination );
    }
    const int before_moves = who->get_moves();
    movement::default_movement_system().execute_vertical(
        *who, vm.dz, vm.force, vm.peeking, &choices, &log );
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_melee( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::MeleeAttackCmd &melee )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    // Authoritative CombatSystem path when origin matches actor (MP host & unified callers).
    if( to_abs( melee.origin ) == who->pos_abs() &&
        ( melee.action != protocol::MeleeActionKind::strike || melee.technique.empty() ) ) {
        return combat::default_combat_system().execute( cmd, *who, *here, nullptr, &log );
    }
    // Explicit target coordinate strike (including technique strike from MCP/SP).
    const tripoint_abs_ms target_abs = to_abs( melee.target );
    const tripoint_bub_ms bub = here->get_bub( target_abs );
    if( !here->inbounds( bub ) || rt.services().creatures == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_target", "Target tile is out of bounds" );
    }
    Creature *victim = rt.services().creatures->creature_at( bub, true );
    if( victim == nullptr || victim == who || victim->is_dead_state() ||
        ( !who->is_adjacent( victim, false ) &&
          !here->on_matching_stairs( who->pos_bub( *here ), bub ) ) ) {
        return protocol::CommandResult::rejected(
                   "no_target", "No reachable living target at melee coordinates" );
    }
    const matec_id tech( melee.technique );
    if( !melee.technique.empty() && !tech.is_valid() ) {
        return protocol::CommandResult::rejected(
                   "invalid_technique", "Invalid melee technique: " + melee.technique );
    }
    const int before_moves = who->get_moves();
    if( !who->melee_attack( *victim, true, tech ) ) {
        return protocol::CommandResult::rejected(
                   "melee_failed", "Melee attack could not be performed" );
    }
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    emit_event( log, sim::DomainEventKind::combat_hit, *who,
                who->pos_abs(), target_abs, spent, "melee" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_throw( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::ThrowCmd &thr )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    if( thr.item_id.empty() ) {
        WorldCommandExecContext *const ctx = active_world_command_exec_context( rt );
        const cata_mp::peek_authorization *peek = ctx != nullptr ? ctx->peek : nullptr;
        return combat::default_combat_system().execute( cmd, *who, *here, peek, &log );
    }
    if( !thr.target ) {
        return protocol::CommandResult::rejected( "missing_target", "Throw requires target" );
    }
    const tripoint_abs_ms target_abs = to_abs( *thr.target );
    const tripoint_bub_ms bub = here->get_bub( target_abs );
    if( !here->inbounds( bub ) ) {
        return protocol::CommandResult::rejected( "out_of_bounds", "Target tile is out of bounds" );
    }
    item_location loc = find_carried_item( *who, thr.item_id );
    if( !loc ) {
        return protocol::CommandResult::rejected(
                   "item_not_found", "Item not found in inventory: " + thr.item_id );
    }
    const int before_moves = who->get_moves();
    int taken = 0;
    const dealt_projectile_attack atk =
        who->throw_item( bub, extract_item_or_charges( *who, loc, 1, taken ) );
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    emit_event( log, sim::DomainEventKind::combat_hit, *who, who->pos_abs(), target_abs,
                std::max<std::int64_t>( 0, atk.dealt_dam.total_damage() ), "throw" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_firearm( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                        const protocol::WorldCommand &cmd,
                                        const protocol::FirearmActionCmd &fire )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    if( fire.action == "fire_simple" ) {
        const tripoint_abs_ms target_abs = to_abs( fire.target );
        const tripoint_bub_ms bub = here->get_bub( target_abs );
        if( !here->inbounds( bub ) ) {
            return protocol::CommandResult::rejected( "out_of_bounds", "Target tile is out of bounds" );
        }
        if( const item_location gun = who->get_wielded_item(); !gun || !gun->is_gun() ) {
            return protocol::CommandResult::rejected(
                       "no_firearm", "Actor is not wielding a firearm" );
        }
        const int before_moves = who->get_moves();
        if( who->fire_gun( bub, std::max( 1, fire.burst_rounds ) ) <= 0 ) {
            return protocol::CommandResult::rejected( "fire_failed", "Weapon failed to fire" );
        }
        const std::int64_t spent = before_moves > who->get_moves()
                                   ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                                   : 0;
        emit_event( log, sim::DomainEventKind::combat_hit, *who,
                    who->pos_abs(), target_abs, spent, "firearm" );
        return protocol::CommandResult::applied( spent );
    }
    WorldCommandExecContext *const ctx = active_world_command_exec_context( rt );
    if( fire.action == "cancel" && ctx != nullptr && ctx->firearm_state != nullptr ) {
        if( rt.mp_hooks() == nullptr ) {
            return protocol::CommandResult::rejected( "firearm_rejected", "MP hooks unavailable" );
        }
        rt.mp_hooks()->finish_firearm_activity( *who, *ctx->firearm_state, true,
                                                fire.burst_rounds != 0 );
        emit_event( log, sim::DomainEventKind::combat_hit, *who,
                    who->pos_abs(), who->pos_abs(), 0, "firearm_cancel" );
        return protocol::CommandResult::applied( 0 );
    }
    if( ctx != nullptr && ctx->firearm_state != nullptr ) {
        const int before_moves = who->get_moves();
        const cata_mp::firearm_outcome outcome =
            combat::default_combat_system().execute_firearm(
                *who, *here, *ctx->firearm_state, fire, &log );
        ctx->firearm_result = outcome;
        if( static_cast<int>( outcome ) == 0 ) {
            return protocol::CommandResult::rejected( "firearm_rejected", "Firearm intent rejected" );
        }
        const std::int64_t spent = before_moves > who->get_moves()
                                   ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                                   : 0;
        return protocol::CommandResult::applied( spent );
    }
    return combat::default_combat_system().execute( cmd, *who, *here, nullptr, &log );
}

protocol::CommandResult handle_interact_tile( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
        const protocol::WorldCommand &cmd, const protocol::InteractTileCmd &it )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    const tripoint_abs_ms target_abs = to_abs( it.target );
    const tripoint_bub_ms bub = here->get_bub( target_abs );
    if( !here->inbounds( bub ) ) {
        return protocol::CommandResult::rejected( "out_of_bounds", "Target tile is out of bounds" );
    }
    if( target_abs.z() != who->pos_abs().z() || rl_dist( who->pos_bub( *here ), bub ) > 1 ) {
        return protocol::CommandResult::rejected( "out_of_reach", "Target tile is out of reach" );
    }
    const int before_moves = who->get_moves();
    std::string desc;
    if( it.mode == "open" ) {
        doors::open_immediately( *here, *who, bub );
        desc = "opened door";
    } else if( it.mode == "close" ) {
        close_tile_activity_actor::close_immediately( *who, bub );
        desc = "closed door";
    } else {
        const bool inside = !here->is_outside( who->pos_bub( *here ) );
        if( here->open_door( *who, bub, inside, true ) && here->open_door( *who, bub, inside, false ) ) {
            desc = "opened door";
        } else if( here->close_door( bub, inside, true ) && here->close_door( bub, inside, false ) ) {
            desc = "closed door";
        } else {
            desc = here->has_furn( bub ) ? here->furn( bub ).obj().name() : here->ter( bub ).obj().name();
        }
    }
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    emit_event( log, sim::DomainEventKind::tile_changed, *who,
                who->pos_abs(), target_abs, spent, "interact_tile" );
    protocol::CommandResult res = protocol::CommandResult::applied( spent );
    res.detail = std::move( desc );
    return res;
}

protocol::CommandResult handle_drive( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                      const protocol::WorldCommand &cmd,
                                      const protocol::DriveVehicleCmd &drv )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    const int before_moves = who->get_moves();
    bool ok = false;
    if( drv.operation == "pldrive" ) {
        ok = drive_vehicle( *who, *here, tripoint_rel_ms( drv.dx, drv.dy, drv.dz ) );
    } else if( drv.operation == "cruise" ) {
        ok = adjust_vehicle_cruise( *who, *here, drv.dy );
    } else if( drv.operation == "handbrake" ) {
        ok = brake_vehicle( *who, *here );
    } else {
        return protocol::CommandResult::rejected( "invalid_drive_op", "Unknown drive operation" );
    }
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    emit_event( log, sim::DomainEventKind::entity_changed, *who,
                who->pos_abs(), who->pos_abs(), spent, drv.operation );
    return ok ? protocol::CommandResult::applied( spent )
           : protocol::CommandResult::rejected( "drive_failed", "Drive action did not apply" );
}

protocol::CommandResult handle_partner( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                        const protocol::WorldCommand &cmd,
                                        const protocol::PartnerActionCmd &pa )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    WorldCommandExecContext *const ctx = active_world_command_exec_context( rt );
    Character *target = ctx != nullptr ? ctx->partner_target : nullptr;
    if( pa.operation == "give_item" && ctx != nullptr &&
        ctx->pickup_state != nullptr && !pa.raw_request_json.empty() ) {
        if( rt.mp_hooks() == nullptr ) {
            return protocol::CommandResult::rejected( "partner_missing", "MP hooks unavailable" );
        }
        JsonValue jv = json_loader::from_string( pa.raw_request_json );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        bool transferred = false;
        ctx->raw_response =
            rt.mp_hooks()->execute_give_request( *who, target, jo, *ctx->pickup_state, transferred );
        ctx->partner_transferred = transferred;
        if( transferred ) {
            emit_event( log, sim::DomainEventKind::item_transferred, *who,
                        who->pos_abs(), target ? target->pos_abs() : who->pos_abs(), 1, "give_item" );
        }
        return protocol::CommandResult::applied( 0 );
    }
    if( target == nullptr ) {
        return protocol::CommandResult::rejected( "partner_missing", "Partner target not found" );
    }
    if( pa.operation == "swap_with_partner" ) {
        if( who->is_mounted() || target->is_mounted() || ctx == nullptr ||
            !ctx->swap_partner ) {
            return protocol::CommandResult::rejected( "swap_rejected", "Cannot swap with partner" );
        }
        ctx->swap_partner( *target, *who );
        ctx->partner_moved = true;
        emit_event( log, sim::DomainEventKind::entity_moved, *who,
                    target->pos_abs(), who->pos_abs(), 0, "swap_with_partner" );
        return protocol::CommandResult::applied( 0 );
    }
    if( pa.operation == "push_partner" ) {
        if( target->is_mounted() || rt.services().creatures == nullptr ) {
            return protocol::CommandResult::rejected( "push_rejected", "Cannot push partner" );
        }
        const tripoint_bub_ms from = who->pos_bub( *here );
        const tripoint_bub_ms to = target->pos_bub( *here );
        const auto sign = []( const int v ) {
            return ( v > 0 ) - ( v < 0 );
        };
        const tripoint_bub_ms dest = to + tripoint_rel_ms( sign( to.x() - from.x() ),
                                     sign( to.y() - from.y() ), 0 );
        if( !here->inbounds( dest ) || here->impassable( dest ) ||
            rt.services().creatures->creature_at<Creature>( dest ) != nullptr ) {
            return protocol::CommandResult::rejected( "push_blocked", "Push destination blocked" );
        }
        target->setpos( *here, dest );
        if( ctx != nullptr ) {
            ctx->partner_moved = true;
        }
        emit_event( log, sim::DomainEventKind::entity_moved, *target,
                    here->get_abs( to ), here->get_abs( dest ), 0, "push_partner" );
        return protocol::CommandResult::applied( 0 );
    }
    if( pa.operation == "tap_partner" && ctx != nullptr && ctx->tap_partner ) {
        ctx->tap_partner( *who, *target );
        emit_event( log, sim::DomainEventKind::custom, *who,
                    who->pos_abs(), target->pos_abs(), 0, "tap_partner" );
        return protocol::CommandResult::applied( 0 );
    }
    return protocol::CommandResult::rejected( "unsupported_partner_op", "Unsupported partner op" );
}

protocol::CommandResult handle_wait( sim::WorldRuntime &rt, sim::WorldMutationLog &log,
                                     const protocol::WorldCommand &cmd,
                                     const protocol::WaitCmd &wait )
{
    Character *who = resolve_actor( rt, cmd.actor );
    if( who == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor unavailable" );
    }
    const int spent = wait.moves > 0 ? wait.moves : std::max( 0, who->get_moves() );
    if( wait.moves > 0 ) {
        who->mod_moves( -wait.moves );
    }
    emit_event( log, sim::DomainEventKind::custom, *who,
                who->pos_abs(), who->pos_abs(), spent, "wait" );
    return protocol::CommandResult::applied( spent );
}

protocol::CommandResult handle_inventory_activity( sim::WorldRuntime &rt,
        sim::WorldMutationLog &log, const protocol::WorldCommand &cmd,
        const protocol::InventoryActivityCmd &inv_act )
{
    Character *who = resolve_actor( rt, cmd.actor );
    map *here = resolve_map( rt );
    if( who == nullptr || here == nullptr ) {
        return protocol::CommandResult::rejected( "invalid_actor", "Actor or map unavailable" );
    }
    WorldCommandExecContext *const ctx = active_world_command_exec_context( rt );
    if( ctx == nullptr || ctx->inventory_activity_state == nullptr ||
        ctx->pickup_state == nullptr || inv_act.raw_request_json.empty() ) {
        return protocol::CommandResult::rejected(
                   "missing_activity_context", "Inventory activity execution context missing" );
    }
    if( rt.mp_hooks() == nullptr ) {
        return protocol::CommandResult::rejected(
                   "missing_activity_context", "MP hooks unavailable" );
    }
    const character_action_guard lifetime( *who );
    const int before_moves = who->get_moves();
    const tripoint_abs_ms actor_pos = who->pos_abs();
    const int actor_id = who->getID().get_value();
    JsonValue jv = json_loader::from_string( inv_act.raw_request_json );
    jv.bind_world( &rt );
    JsonObject jo = jv.get_object();
    jo.allow_omitted_members();
    ctx->raw_response = rt.mp_hooks()->execute_inventory_activity_request(
                            *who, *here, jo, *ctx->inventory_activity_state,
                            *ctx->pickup_state, ctx->authorized );
    if( !lifetime ) {
        log.entity_changed( protocol::entity_ref::from_character( actor_id ) );
        log.tile_changed( to_wc( actor_pos ) );
        return protocol::CommandResult::applied( before_moves );
    }
    const std::int64_t spent = before_moves > who->get_moves()
                               ? static_cast<std::int64_t>( before_moves - who->get_moves() )
                               : 0;
    emit_event( log, sim::DomainEventKind::custom, *who,
                actor_pos, who->pos_abs(), spent, "inventory_activity" );
    return protocol::CommandResult::applied( spent );
}

} // namespace

void register_default_world_commands( sim::CommandDispatcher &dispatcher )
{
    dispatcher.register_handler<protocol::WalkMoveCmd>( handle_walk_move );
    dispatcher.register_handler<protocol::VerticalMoveCmd>( handle_vertical_move );
    register_item_world_commands( dispatcher );
    dispatcher.register_handler<protocol::MeleeAttackCmd>( handle_melee );
    dispatcher.register_handler<protocol::ThrowCmd>( handle_throw );
    dispatcher.register_handler<protocol::FirearmActionCmd>( handle_firearm );
    dispatcher.register_handler<protocol::InteractTileCmd>( handle_interact_tile );
    dispatcher.register_handler<protocol::DriveVehicleCmd>( handle_drive );
    dispatcher.register_handler<protocol::PartnerActionCmd>( handle_partner );
    dispatcher.register_handler<protocol::WaitCmd>( handle_wait );
    dispatcher.register_handler<protocol::InventoryActivityCmd>( handle_inventory_activity );
}

void register_default_world_commands( sim::WorldRuntime &runtime )
{
    register_default_world_commands( runtime.commands() );
}

} // namespace ccb::domains::game
