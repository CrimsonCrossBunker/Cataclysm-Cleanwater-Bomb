#include "cata_catch.h"

#include "avatar.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/combat_system.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_throw.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "sim/world/world_mutation_log.h"
#include "domains/systems/type_id.h"

static const itype_id itype_rock( "rock" );
static const mtype_id mon_zombie( "mon_zombie" );

TEST_CASE( "combat_system_rejects_unsupported_and_mismatched_commands",
           "[combat_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &you = get_avatar();
    map &here = get_map();
    const auto &sys = ccb::domains::combat::default_combat_system();

    ccb::protocol::WorldCommand wrong_kind;
    wrong_kind.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    wrong_kind.payload = ccb::protocol::WalkMoveCmd{};
    const auto r1 = sys.execute( wrong_kind, you, here );
    CHECK( r1.status == ccb::protocol::CommandStatus::rejected );
    CHECK( r1.reason_code == "unsupported_combat_command" );

    ccb::protocol::WorldCommand wrong_actor;
    wrong_actor.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() + 999 );
    wrong_actor.payload = ccb::protocol::MeleeAttackCmd{};
    const auto r2 = sys.execute( wrong_actor, you, here );
    CHECK( r2.status == ccb::protocol::CommandStatus::rejected );
    CHECK( r2.reason_code == "actor_mismatch" );
}

TEST_CASE( "combat_system_melee_and_throw_cmds_execute_and_emit_events",
           "[combat_system][refactor_safety]" )
{
    clear_map_without_vision();
    clear_avatar();
    avatar &you = get_avatar();
    map &here = get_map();
    you.set_moves( 300 );
    const tripoint_bub_ms actor_pos = you.pos_bub( here );
    const tripoint_bub_ms zed_pos = actor_pos + tripoint_rel_ms::east;
    monster &zed = spawn_test_monster( mon_zombie.str(), zed_pos );
    REQUIRE_FALSE( zed.is_dead_state() );

    ccb::protocol::MeleeAttackCmd melee_payload;
    melee_payload.action = ccb::protocol::MeleeActionKind::strike;
    const tripoint_abs_ms actor_abs = you.pos_abs();
    const tripoint_abs_ms zed_abs = here.get_abs( zed_pos );
    melee_payload.origin = ccb::protocol::world_coord{ actor_abs.x(), actor_abs.y(), actor_abs.z() };
    melee_payload.target = ccb::protocol::world_coord{ zed_abs.x(), zed_abs.y(), zed_abs.z() };

    ccb::protocol::WorldCommand melee_cmd;
    melee_cmd.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    melee_cmd.payload = melee_payload;

    ccb::sim::WorldMutationLog melee_log;
    const auto melee_res =
        ccb::domains::combat::default_combat_system().execute( melee_cmd, you, here, nullptr, &melee_log );
    REQUIRE( melee_res.status == ccb::protocol::CommandStatus::applied );
    CHECK( melee_res.moves_spent > 0 );
    REQUIRE_FALSE( melee_log.events().empty() );
    CHECK( melee_log.events().front().kind == ccb::sim::DomainEventKind::combat_hit );
    CHECK( melee_log.events().front().tag == "melee" );

    you.set_wielded_item( item( itype_rock ) );
    you.set_moves( 300 );
    const tripoint_bub_ms throw_dest = actor_pos + tripoint_rel_ms{ 2, 0, 0 };
    const tripoint_abs_ms throw_abs = here.get_abs( throw_dest );

    cata_mp::throw_intent throw_intent = cata_mp::make_throw_intent( you, you.get_wielded_item() );
    throw_intent.target = throw_abs;
    const ccb::protocol::ThrowCmd throw_payload = ccb::session::mp::to_throw_cmd( throw_intent );

    ccb::protocol::WorldCommand throw_cmd;
    throw_cmd.actor = ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    throw_cmd.payload = throw_payload;

    ccb::sim::WorldMutationLog throw_log;
    const auto throw_res =
        ccb::domains::combat::default_combat_system().execute( throw_cmd, you, here, nullptr, &throw_log );
    REQUIRE( throw_res.status == ccb::protocol::CommandStatus::applied );
    CHECK_FALSE( you.is_armed() );
    REQUIRE_FALSE( throw_log.events().empty() );
    CHECK( throw_log.events().front().kind == ccb::sim::DomainEventKind::combat_hit );
    CHECK( throw_log.events().front().tag == "throw" );
}
