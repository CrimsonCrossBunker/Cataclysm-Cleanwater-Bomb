#include "cata_catch.h"

#include <algorithm>
#include <string>
#include <vector>

#include "domains/npc/npc.h"

#include "avatar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_components.h"
#include "domains/character/character_types.h"
#include "domains/combat/combat_system.h"
#include "domains/combat/melee.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_reload.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/rng.h"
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
#include "sim/world/choice_session.h"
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

static ccb::protocol::world_coord melee_tile( const tripoint_abs_ms &pos )
{
    return { pos.x(), pos.y(), pos.z() };
}

static avatar &prepare_melee_actor()
{
    clear_map_without_vision();
    clear_avatar();
    return get_avatar();
}

static ccb::protocol::WorldCommand melee_command( const Character &actor,
        const tripoint_abs_ms &target, ccb::protocol::MeleeAttackCmd attack )
{
    attack.origin = melee_tile( actor.pos_abs() );
    attack.target = melee_tile( target );
    ccb::protocol::WorldCommand cmd;
    cmd.actor = ccb::protocol::ActorRef::from_character( actor.getID().get_value() );
    cmd.payload = attack;
    return cmd;
}

TEST_CASE( "reach_command_reports_the_actual_impact_tile", "[combat_system][reach]" )
{
    using ccb::protocol::CommandStatus;
    avatar &you = prepare_melee_actor();
    map &here = get_map();
    you.set_wielded_item( item( itype_id( "spear_steel" ) ) );
    you.set_skill_level( skill_id( "melee" ), 0 );
    you.set_moves( 1000 );
    you.mind().last_target_pos = you.pos_abs();
    you.body_state().recoil = 13;
    const tripoint_bub_ms between = you.pos_bub( here ) + tripoint_rel_ms::east;
    const tripoint_bub_ms dest = between + tripoint_rel_ms::east;
    ccb::protocol::MeleeAttackCmd attack;
    attack.action = ccb::protocol::MeleeActionKind::reach;
    ccb::sim::WorldMutationLog log;
    const auto perform = [&]() {
        const auto cmd = melee_command( you, here.get_abs( dest ), attack );
        return ccb::domains::combat::default_combat_system().execute( cmd, you, here, nullptr, &log );
    };
    const auto check_impact = [&]( const tripoint_bub_ms & tile ) {
        const auto result = perform();
        REQUIRE( result.status == CommandStatus::applied );
        CHECK( result.moves_spent > 0 );
        CHECK( result.moves_spent == 1000 - you.get_moves() );
        CHECK_FALSE( you.mind().last_target_pos );
        CHECK_FALSE( you.body_state().reach_attacking );
        CHECK( you.body_state().recoil == MAX_RECOIL );
        REQUIRE( log.events().size() == 1 );
        CHECK( log.events().front().to_pos == melee_tile( here.get_abs( tile ) ) );
        CHECK( log.events().front().value == result.moves_spent );
        const auto &tiles = log.dirty_tiles();
        REQUIRE( tiles.size() == 2 );
        CHECK( std::count( tiles.begin(), tiles.end(), melee_tile( you.pos_abs() ) ) == 1 );
        CHECK( std::count( tiles.begin(), tiles.end(), melee_tile( here.get_abs( tile ) ) ) == 1 );
        CHECK_FALSE( log.events().front().target.is_valid() );
    };
    SECTION( "a blind swing still costs stamina and moves" ) {
        const int stamina = you.get_stamina();
        check_impact( dest );
        CHECK( you.get_stamina() < stamina );
    }
    SECTION( "a wall takes the blow instead of the creature behind it" ) {
        monster &zed = spawn_test_monster( mon_zombie.str(), dest );
        here.ter_set( between, ter_id( "t_wall" ) );
        REQUIRE( here.impassable( between ) );
        check_impact( between );
        CHECK_FALSE( zed.has_effect( efftype_id( "hit_by_player" ) ) );
    }
    SECTION( "a pet can intercept only with explicit permission" ) {
        monster &zed = spawn_test_monster( mon_zombie.str(), dest );
        monster &pet = spawn_test_monster( mon_zombie.str(), between );
        pet.add_effect( efftype_id( "pet" ), 1_turns, true );
        const auto rng = ccb::sim::random::engine( you.world() );
        const auto rejected = perform();
        CHECK( rejected.status == CommandStatus::rejected );
        CHECK( rejected.moves_spent == 0 );
        CHECK( log.empty() );
        CHECK( you.get_moves() == 1000 );
        CHECK( you.mind().last_target_pos == you.pos_abs() );
        CHECK( you.body_state().recoil == 13 );
        CHECK( ccb::sim::random::engine( you.world() ) == rng );
        attack.allow_collateral = true;
        check_impact( between );
        CHECK( pet.has_effect( efftype_id( "hit_by_player" ) ) );
        CHECK_FALSE( zed.has_effect( efftype_id( "hit_by_player" ) ) );
    }
}

static npc &melee_ally( map &here, const tripoint_bub_ms &ally_pos, bool hit )
{
    npc &ally = spawn_npc( ally_pos.xy(), "test_talker" );
    ally.setpos( here, ally_pos );
    ally.set_attitude( NPCATT_FOLLOW );
    ally.set_fac( faction_id( "your_followers" ) );
    ally.personality.aggression = 0;
    ally.op_of_u.fear = 0;
    ally.op_of_u.trust = 20;
    ally.op_of_u.anger = 0;
    REQUIRE( ally.is_player_ally() );
    REQUIRE_FALSE( ally.hit_by_player );
    for( const bodypart_id &bp : ally.get_all_body_parts() ) {
        ally.set_part_hp_max( bp, 1000 );
    }
    ally.set_all_parts_hp_to_max();
    ally.set_stamina( ally.get_stamina_max() );
    ccb::domains::character::set_dodges_left( ally, 1 );
    ally.set_dodge_bonus( hit ? -10000 : 10000 );
    return ally;
}

TEST_CASE( "melee_command_notifies_only_the_attacked_npc_once", "[combat_system][npc]" )
{
    using ccb::protocol::MeleeActionKind;
    const bool hit = GENERATE( false, true );
    CAPTURE( hit );
    avatar &you = prepare_melee_actor();
    map &here = get_map();
    const tripoint_bub_ms between = you.pos_bub( here ) + tripoint_rel_ms::east;
    const tripoint_bub_ms dest = between + tripoint_rel_ms::east;
    ccb::protocol::MeleeAttackCmd attack;
    item spear( itype_id( "spear_steel" ) );
    tripoint_bub_ms aim = between;
    tripoint_bub_ms ally_pos = between;
    bool blocked = false;
    SECTION( "adjacent strike" ) {
        attack.action = MeleeActionKind::strike;
    }
    SECTION( "active technique" ) {
        attack.action = MeleeActionKind::technique;
        attack.technique = "tec_sojutsu_jab";
        ccb::domains::character::set_all_skills( you, 5 );
        ccb::domains::items::add_technique( spear, matec_id( attack.technique ) );
        ally_pos = aim = dest;
    }
    SECTION( "ally in the way" ) {
        attack.action = MeleeActionKind::reach;
        attack.allow_collateral = true;
        you.set_skill_level( skill_id( "melee" ), 0 );
        aim = dest;
    }
    SECTION( "ally behind a wall" ) {
        attack.action = MeleeActionKind::reach;
        ally_pos = aim = dest;
        blocked = true;
    }
    you.set_wielded_item( spear );
    you.set_moves( 1000 );
    const restore_on_out_of_scope restore_max_dex( character_max_dex );
    character_max_dex = 200;
    const int dex = you.get_dex_base();
    const on_out_of_scope restore_dex( [&]() {
        you.set_dex_base( dex );
    } );
    you.set_dex_base( hit ? 200 : 1 );
    npc &ally = melee_ally( here, ally_pos, hit );
    if( blocked ) {
        here.ter_set( between, ter_id( "t_wall" ) );
        REQUIRE( here.impassable( between ) );
    }
    const auto cmd = melee_command( you, here.get_abs( aim ), attack );
    ccb::sim::WorldMutationLog log;
    const int hits = melee::combat_stats().hit_count;
    const auto result = ccb::domains::combat::default_combat_system().execute( cmd, you, here,
                        nullptr, &log );
    REQUIRE( result.status == ccb::protocol::CommandStatus::applied );
    REQUIRE( log.events().size() == 1 );
    CHECK( log.events().front().to_pos == melee_tile( here.get_abs( blocked ? between : ally_pos ) ) );
    CHECK( melee::combat_stats().hit_count == hits + ( hit && !blocked ? 1 : 0 ) );
    CHECK( ally.hit_by_player == !blocked );
    CHECK( ally.op_of_u.trust == ( blocked ? 20 : 15 ) );
    CHECK( ally.op_of_u.anger == ( blocked ? 0 : 5 ) );
    CHECK( ally.is_player_ally() );
    if( blocked ) {
        CHECK_FALSE( log.events().front().target.is_valid() );
    } else {
        CHECK( log.events().front().target ==
               ccb::protocol::entity_ref::from_character( ally.getID().get_value() ) );
    }
}

TEST_CASE( "npc_menu_does_not_provoke_an_ally_before_melee_commits",
           "[combat_system][npc][choice]" )
{
    avatar &you = prepare_melee_actor();
    map &here = get_map();
    auto &world = *you.world();
    npc &ally = melee_ally( here, you.pos_bub( here ) + tripoint_rel_ms::east, false );
    you.set_wielded_item( item( itype_id( "spear_steel" ) ) );
    you.set_movement_mode( move_mode_id( "prone" ) );
    you.mind().melee_warning_turn = calendar::now( &world ) - 1_turns;
    you.set_moves( 1000 );
    const ccb::sim::ScopedNonBlockingChoices block( world );
    std::vector<ccb::protocol::ChoiceAnswer> answers( 1 );
    answers.front().choice_id = "game::npc_menu";
    answers.front().selected_id = "attack";
    const auto try_attack = [&]( const std::string & prompt ) {
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind( world, &session );
        REQUIRE( ccb::domains::game::npc_menu( world, ally ) );
        if( prompt.empty() ) {
            CHECK_FALSE( session.has_pending_choice() );
        } else {
            REQUIRE( session.pending_choice() );
            CHECK( session.pending_choice()->choice_id == prompt );
        }
    };
    const auto check_uncommitted = [&]() {
        CHECK( you.get_moves() == 1000 );
        CHECK_FALSE( ally.hit_by_player );
        CHECK( ally.op_of_u.trust == 20 );
        CHECK( ally.op_of_u.anger == 0 );
    };
    try_attack( "game::npc_attack" );
    check_uncommitted();
    answers.emplace_back().choice_id = "game::npc_attack";
    answers.back().confirmed = true;
    try_attack( "melee::slow_weapon_warning" );
    check_uncommitted();
    answers.emplace_back().choice_id = "melee::slow_weapon_warning";
    answers.back().cancelled = true;
    try_attack( "" );
    check_uncommitted();
    answers.back().cancelled = false;
    answers.back().selected_id = "YES";
    try_attack( "" );
    CHECK( you.get_moves() < 1000 );
    CHECK( ally.hit_by_player );
    CHECK( ally.op_of_u.trust == 15 );
    CHECK( ally.op_of_u.anger == 5 );
}
