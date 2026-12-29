#include "domains/items/inventory_system.h"

#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_uid.h"
#include "domains/items/pickup.h"
#include "sim/world/world_mutation_log.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"

namespace ccb::domains::items
{
namespace
{

item_location resolve_pickup_entry( map &here, const protocol::PickupItemEntry &entry )
{
    const tripoint_abs_ms abs_pos( entry.pos.x, entry.pos.y, entry.pos.z );
    if( !here.inbounds( abs_pos ) ) {
        return item_location::nowhere;
    }
    const tripoint_bub_ms bub_pos = here.get_bub( abs_pos );
    for( item &it : here.i_at( bub_pos ) ) {
        if( it.uid().get_value() == entry.item_uid ) {
            return item_location( map_cursor( here, bub_pos ), &it );
        }
    }
    if( const optional_vpart_position vp = here.veh_at( bub_pos ) ) {
        for( const vpart_reference &cargo : vp.cargo_parts( true, true ) ) {
            vehicle &veh = cargo.vehicle();
            const std::ptrdiff_t part = static_cast<std::ptrdiff_t>( cargo.part_index() );
            for( item &it : cargo.items() ) {
                if( it.uid().get_value() == entry.item_uid ) {
                    return item_location( vehicle_cursor( veh, part ), &it );
                }
            }
        }
    }
    return item_location::nowhere;
}

void record_item_transfer( ccb::sim::WorldMutationLog *const log, const Character &actor,
                           const tripoint_abs_ms &from_abs, const std::int64_t item_uid,
                           const int quantity )
{
    if( log == nullptr ) {
        return;
    }
    const protocol::entity_ref actor_ref =
        protocol::entity_ref::from_character( actor.getID().get_value() );
    log->entity_changed( actor_ref );
    log->tile_changed( protocol::world_coord{ from_abs.x(), from_abs.y(), from_abs.z() } );
    ccb::sim::DomainEvent ev;
    ev.kind = ccb::sim::DomainEventKind::item_transferred;
    ev.actor = actor_ref;
    if( item_uid > 0 ) {
        ev.target = protocol::entity_ref::from_item( static_cast<std::uint64_t>( item_uid ) );
    }
    ev.from_pos = protocol::world_coord{ from_abs.x(), from_abs.y(), from_abs.z() };
    const tripoint_abs_ms to_abs = actor.pos_abs();
    ev.to_pos = protocol::world_coord{ to_abs.x(), to_abs.y(), to_abs.z() };
    ev.value = quantity;
    ev.tag = "pickup";
    log->emit( std::move( ev ) );
}

} // namespace

const InventorySystem &default_inventory_system()
{
    static const InventorySystem instance;
    return instance;
}

protocol::CommandResult InventorySystem::execute( const protocol::WorldCommand &cmd,
        Character &actor, map &here, ccb::sim::WorldMutationLog *const log ) const
{
    const auto *pickup = std::get_if<protocol::PickupCmd>( &cmd.payload );
    if( pickup == nullptr ) {
        return protocol::CommandResult::rejected( "unsupported_inventory_command" );
    }
    if( cmd.actor.is_valid() &&
        cmd.actor.entity != protocol::entity_ref::from_character( actor.getID().get_value() ) ) {
        return protocol::CommandResult::rejected( "actor_mismatch" );
    }
    if( pickup->items.empty() ) {
        return protocol::CommandResult::rejected( "empty_pickup" );
    }

    Pickup::selection selection;
    selection.autopickup = pickup->autopickup;
    selection.targets.reserve( pickup->items.size() );
    selection.quantities.reserve( pickup->items.size() );
    for( const protocol::PickupItemEntry &entry : pickup->items ) {
        item_location loc = resolve_pickup_entry( here, entry );
        if( !loc ) {
            return protocol::CommandResult::rejected( "pickup_target_missing" );
        }
        selection.targets.push_back( std::move( loc ) );
        selection.quantities.push_back( entry.quantity );
    }
    return execute_pickup_selection( actor, here, selection, log );
}

protocol::CommandResult InventorySystem::execute_pickup_selection( Character &actor, map & /*here*/,
        const Pickup::selection &selection, ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( actor );
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "invalid_actor" );
    }
    if( selection.targets.empty() || selection.targets.size() != selection.quantities.size() ) {
        return protocol::CommandResult::rejected( "invalid_pickup_selection" );
    }

    std::vector<std::pair<tripoint_abs_ms, std::int64_t>> sources;
    sources.reserve( selection.targets.size() );
    for( const item_location &loc : selection.targets ) {
        if( !loc ) {
            return protocol::CommandResult::rejected( "pickup_target_missing" );
        }
        sources.emplace_back( loc.pos_abs(), loc->uid().get_value() );
    }

    std::vector<item_location> targets = selection.targets;
    std::vector<int> quantities = selection.quantities;
    const int moves_before = actor.get_moves();
    bool stash_successful = true;
    Pickup::pick_info info;
    const bool ok = Pickup::do_pickup(
                        actor, targets, quantities, selection.autopickup, stash_successful,
                        info, Pickup::interaction::unattended );
    if( !lifetime ) {
        return protocol::CommandResult::rejected( "actor_destroyed" );
    }
    if( !ok || !stash_successful ) {
        return protocol::CommandResult::rejected( "pickup_failed" );
    }
    for( size_t i = 0; i < sources.size(); ++i ) {
        record_item_transfer( log, actor, sources[i].first, sources[i].second,
                              selection.quantities[i] );
    }
    const std::int64_t spent = moves_before > actor.get_moves()
                               ? static_cast<std::int64_t>( moves_before - actor.get_moves() )
                               : 0;
    return protocol::CommandResult::applied( spent );
}

} // namespace ccb::domains::items
