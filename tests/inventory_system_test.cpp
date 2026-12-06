#include "cata_catch.h"

#include "avatar.h"
#include "domains/items/inventory_system.h"
#include "item.h"
#include "domains/items/item_uid.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/world_mutation_log.h"
#include "domains/systems/type_id.h"

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_rock( "rock" );

TEST_CASE( "inventory_system_rejects_unsupported_and_mismatched_commands",
           "[inventory_system][refactor_safety]" )
{
    clear_map();
    clear_avatar();
    avatar &you = get_avatar();
    map &here = get_map();
    auto &sys = ccb::domains::items::default_inventory_system();

    ccb::protocol::WorldCommand wrong_kind;
    wrong_kind.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    wrong_kind.payload = ccb::protocol::WalkMoveCmd{};
    const auto r1 = sys.execute( wrong_kind, you, here );
    CHECK( r1.status == ccb::protocol::CommandStatus::rejected );
    CHECK( r1.reason_code == "unsupported_inventory_command" );

    ccb::protocol::WorldCommand wrong_actor;
    wrong_actor.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() + 999 );
    wrong_actor.payload = ccb::protocol::PickupCmd{};
    const auto r2 = sys.execute( wrong_actor, you, here );
    CHECK( r2.status == ccb::protocol::CommandStatus::rejected );
    CHECK( r2.reason_code == "actor_mismatch" );

    ccb::protocol::WorldCommand empty_pickup;
    empty_pickup.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    empty_pickup.payload = ccb::protocol::PickupCmd{};
    const auto r3 = sys.execute( empty_pickup, you, here );
    CHECK( r3.status == ccb::protocol::CommandStatus::rejected );
    CHECK( r3.reason_code == "empty_pickup" );
}

TEST_CASE( "inventory_system_pickup_cmd_stashes_ground_item_and_emits_mutation_log",
           "[inventory_system][refactor_safety]" )
{
    clear_map();
    clear_avatar();
    avatar &you = get_avatar();
    map &here = get_map();
    you.wear_item( item( itype_backpack ), false );
    const tripoint_bub_ms pos = you.pos_bub( here );
    item &ground_rock = here.add_item_or_charges( pos, item( itype_rock ) );
    const std::int64_t rock_uid = ground_rock.uid().get_value();
    const tripoint_abs_ms abs_pos = here.get_abs( pos );

    ccb::protocol::PickupCmd pcmd;
    ccb::protocol::PickupItemEntry entry;
    entry.item_uid = rock_uid;
    entry.pos = ccb::protocol::world_coord{ abs_pos.x(), abs_pos.y(), abs_pos.z() };
    entry.quantity = 0;
    pcmd.items.push_back( entry );

    ccb::protocol::WorldCommand cmd;
    cmd.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    cmd.payload = pcmd;

    ccb::sim::WorldMutationLog log;
    const auto res = ccb::domains::items::default_inventory_system().execute( cmd, you, here, &log );
    REQUIRE( res.status == ccb::protocol::CommandStatus::applied );
    CHECK( here.i_at( pos ).empty() );
    CHECK( you.has_amount( itype_rock, 1 ) );
    REQUIRE( !log.events().empty() );
    CHECK( log.events().front().kind == ccb::sim::DomainEventKind::item_transferred );
    CHECK( log.events().front().tag == "pickup" );
}
