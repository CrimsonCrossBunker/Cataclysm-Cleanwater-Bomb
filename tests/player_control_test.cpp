#include "cata_catch.h"
#include "legacy_frontends/legacy_world_globals.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/creatures/creature.h"
#include "game.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "options_helpers.h"
#include "domains/character/player_control.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "domains/systems/rng.h"
#include "sim/actors/actor_capabilities.h"
#include "sim/world/sim_world_iface.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

namespace
{
const player_id first_player( std::string( 32, '3' ) );
const player_id second_player( std::string( 32, '4' ) );

void prepare( Character &actor, int id )
{
    actor.normalize();
    ccb::domains::character::setID( actor,  character_id( id ), true );
}
} // namespace

TEST_CASE( "player_controls_share_one_world_and_exclude_duplicate_owners", "[player_control]" )
{
    avatar local;
    npc second;
    npc copied_id;
    prepare( local, 12100 );
    prepare( second, 12101 );
    prepare( copied_id, 12100 );
    player_control_registry world;
    player_control_registry unrelated;
    const auto before = rng_get_engine();
    monster mon;
    const Creature &local_creature = local;
    const Creature &copied_creature = copied_id;
    const Creature &second_creature = second;
    CHECK_FALSE( world.controlled( local_creature ) );
    CHECK_FALSE( world.controlled( second_creature ) );
    CHECK_FALSE( world.controlled( static_cast<const Creature &>( mon ) ) );
    auto first = world.claim( first_player, local );
    CHECK( world.controlled( local ) );
    CHECK( world.controlled( local_creature ) );
    CHECK( local.has_native_player_control() );
    CHECK_FALSE( world.controlled( copied_id ) );
    CHECK_FALSE( world.controlled( copied_creature ) );
    CHECK_FALSE( world.controlled( second_creature ) );
    CHECK_FALSE( world.controlled( static_cast<const Creature &>( mon ) ) );
    CHECK_THROWS( unrelated.claim( second_player, local ) );
    const auto first_reference = world.find( first_player );
    CHECK_THROWS( world.claim( first_player, second ) );
    CHECK_THROWS( world.claim( second_player, local ) );
    CHECK_THROWS( world.claim( second_player, copied_id ) );
    CHECK( first_reference.resolve( world ) == &local );
    auto other = world.claim( second_player, second );
    CHECK( world.controlled( second ) );
    CHECK( world.controlled( second_creature ) );
    const auto second_reference = world.find( second_player );
    CHECK( second_reference.resolve( world ) == &second );
    CHECK_FALSE( first_reference.resolve( unrelated ) );
    CHECK_FALSE( second_reference.resolve( unrelated ) );
    CHECK( rng_get_engine() == before );

    auto moved = std::move( first );
    CHECK_FALSE( first.get() );
    CHECK( moved.get() == &local );
    CHECK( first_reference.resolve( world ) == &local );
    moved.reset();
    CHECK_FALSE( world.controlled( local ) );
    CHECK_FALSE( world.controlled( local_creature ) );
    CHECK_FALSE( first_reference.resolve( world ) );
    CHECK( second_reference.resolve( world ) == &second );
    first = world.claim( first_player, local );
    CHECK_FALSE( first_reference.resolve( world ) );
    CHECK( world.find( first_player ).resolve( world ) == &local );
    world.reset();
    CHECK_FALSE( world.controlled( local ) );
    CHECK_FALSE( world.controlled( second ) );
    CHECK_FALSE( first.get() );
    CHECK_FALSE( other.get() );
    CHECK_FALSE( second_reference.resolve( world ) );
    first = world.claim( first_player, local );
    CHECK_FALSE( first_reference.resolve( world ) );
    CHECK( world.find( first_player ).resolve( world ) == &local );
}

TEST_CASE( "player_control_does_not_survive_actor_replacement_or_world_destruction",
           "[player_control][lifetime]" )
{
    auto actor = std::make_unique<npc>();
    prepare( *actor, 12102 );
    player_control lease;
    player_control_reference reference;
    {
        player_control_registry world;
        lease = world.claim( first_player, *actor );
        reference = world.find( first_player );
        REQUIRE( reference.resolve( world ) == actor.get() );
        // Replacing an actor must not let its earlier controller follow it.
        npc replacement;
        prepare( replacement, 12102 );
        *actor = std::move( replacement );
        CHECK_FALSE( world.controlled( *actor ) );
        CHECK_FALSE( lease.get() );
        CHECK_FALSE( reference.resolve( world ) );
        lease = world.claim( first_player, *actor );
        CHECK_FALSE( reference.resolve( world ) );
        reference = world.find( first_player );
        actor.reset();
        CHECK_FALSE( lease.get() );
        CHECK_FALSE( reference.resolve( world ) );
        actor = std::make_unique<npc>();
        prepare( *actor, 12102 );
        lease = world.claim( first_player, *actor );
        reference = world.find( first_player );
    }
    CHECK_FALSE( lease.get() );
    player_control_registry another_world;
    CHECK_FALSE( another_world.controlled( *actor ) );
    CHECK_FALSE( another_world.controlled( static_cast<const Creature &>( *actor ) ) );
    CHECK_FALSE( actor->has_native_player_control() );
    CHECK_FALSE( reference.resolve( another_world ) );
}

TEST_CASE( "player_control_rejects_invalid_claims_and_retains_dead_actor_for_save",
           "[player_control][lifetime]" )
{
    npc actor;
    actor.normalize();
    player_control_registry world;
    CHECK_THROWS( world.claim( first_player, actor ) );
    ccb::domains::character::setID( actor,  character_id( 12103 ), true );
    CHECK_THROWS( world.claim( player_id(), actor ) );
    auto lease = world.claim( first_player, actor );
    const auto reference = world.find( first_player );
    actor.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    REQUIRE( actor.is_dead_state() );
    CHECK_FALSE( reference.resolve( world ) );
    CHECK( lease.get() == &actor );
    CHECK( world.is_claimed( actor ) );
    CHECK( world.is_reserved( first_player ) );
    npc successor;
    prepare( successor, 12104 );
    CHECK_THROWS( world.claim( first_player, successor ) );
    lease.reset();
    CHECK_THROWS( world.claim( first_player, actor ) );
    CHECK_FALSE( world.is_reserved( first_player ) );
    lease = world.claim( first_player, successor );
    CHECK( lease.get() == &successor );
    CHECK_FALSE( reference.resolve( world ) );
}

TEST_CASE( "world_phase_dispatch_requires_exact_live_controlled_actor",
           "[player_control][dispatch]" )
{
    npc actor;
    npc copied;
    prepare( actor, 12105 );
    prepare( copied, 12105 );
    player_control_registry world;
    player_control_registry unrelated;
    auto control = world.claim( first_player, actor );
    const auto before = rng_get_engine();
    CHECK_FALSE( world.update_body( copied ) );
    CHECK_FALSE( world.process_turn( copied ) );
    CHECK_FALSE( unrelated.update_body( actor ) );
    CHECK_FALSE( unrelated.process_turn( actor ) );
    control.reset();
    CHECK_FALSE( world.update_body( actor ) );
    CHECK_FALSE( world.process_turn( actor ) );
    control = world.claim( first_player, actor );
    world.reset();
    CHECK_FALSE( world.update_body( actor ) );
    CHECK_FALSE( world.process_turn( actor ) );
    control = world.claim( first_player, actor );
    actor.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    REQUIRE( actor.is_dead_state() );
    CHECK( world.is_claimed( actor ) );
    CHECK_FALSE( world.update_body( actor ) );
    CHECK_FALSE( world.process_turn( actor ) );
    CHECK( rng_get_engine() == before );
}

TEST_CASE( "legacy_proxy_control_does_not_adopt_native_physiology_or_clock",
           "[player_control][dispatch][multiplayer]" )
{
    npc actor;
    prepare( actor, 12106 );
    player_control_registry world;
    auto control = world.claim( first_player, actor, player_control_kind::legacy_proxy );
    REQUIRE( world.controlled( actor ) );
    CHECK_FALSE( actor.has_native_player_control() );
    const auto rng_before = rng_get_engine();
    actor.set_stamina( 123 );
    CHECK( actor.get_stamina() == actor.get_stamina_max() );
    CHECK_FALSE( world.update_body( actor ) );
    CHECK_FALSE( world.process_turn( actor ) );
    CHECK_THROWS( control.update_body() );
    CHECK_THROWS( control.process_turn() );
    CHECK( rng_get_engine() == rng_before );
    control.reset();
    CHECK_FALSE( world.controlled( actor ) );
}

TEST_CASE( "moving_character_state_does_not_transfer_player_authority",
           "[player_control][lifetime]" )
{
    npc actor;
    prepare( actor, 12107 );
    player_control_registry world;
    auto control = world.claim( first_player, actor );
    npc moved( std::move( actor ) );
    CHECK_FALSE( world.controlled( actor ) );
    CHECK_FALSE( world.controlled( moved ) );
    CHECK_FALSE( moved.has_native_player_control() );
    CHECK_FALSE( world.process_turn( moved ) );
    CHECK_FALSE( world.update_body( moved ) );
    control = world.claim( first_player, moved );
    CHECK( moved.has_native_player_control() );
}

TEST_CASE( "native_player_needs_do_not_inherit_foodless_npc_policy",
           "[player_control][character_turn]" )
{
    const override_option no_npc_food( "NO_NPC_FOOD", "true" );
    npc actor;
    actor.bind_world( &g->runtime() );
    prepare( actor, 12108 );
    REQUIRE_FALSE( ccb::domains::character::needs_food( actor ) );
    player_control_registry world;
    auto control = world.claim( first_player, actor );
    CHECK( ccb::domains::character::needs_food( actor ) );
    control.reset();
    CHECK_FALSE( ccb::domains::character::needs_food( actor ) );
    control = world.claim( first_player, actor, player_control_kind::legacy_proxy );
    CHECK_FALSE( ccb::domains::character::needs_food( actor ) );
}

TEST_CASE( "control_release_during_native_dispatch_revokes_authority_immediately",
           "[player_control][dispatch][lifetime]" )
{
    struct callback_npc : npc {
        std::function<void()> callback;
        bool process_turn() override {
            callback();
            return true;
        }
    } actor;
    npc replacement;
    prepare( actor, 12109 );
    prepare( replacement, 12110 );
    player_control_registry world;
    auto control = std::make_unique<player_control>( world.claim( first_player, actor ) );
    const auto reference = world.find( first_player );
    const int release = GENERATE( 0, 1, 2 );
    CAPTURE( release );
    actor.callback = [&]() {
        REQUIRE( world.controlled( actor ) );
        if( release == 0 ) {
            control->reset();
        } else if( release == 1 ) {
            *control = world.claim( second_player, replacement );
        } else {
            control.reset();
        }
        CHECK_FALSE( world.controlled( actor ) );
        CHECK_FALSE( reference.resolve( world ) );
        CHECK_FALSE( world.is_reserved( first_player ) );
    };
    CHECK( world.process_turn( actor ) );
    CHECK_FALSE( world.process_turn( actor ) );
    CHECK_FALSE( world.update_body( actor ) );
}

TEST_CASE( "player_control_registry_unifies_actor_claims_and_modes",
           "[player_control]" )
{
    struct stub_sim_world final : public ccb::sim::sim_world_iface {
        std::vector<ccb::sim::actor_summary> actors;

        std::int64_t current_turn() const override {
            return 1;
        }
        bool actor_exists( const ccb::protocol::actor_handle handle ) const override {
            return std::any_of( actors.begin(), actors.end(),
            [&]( const ccb::sim::actor_summary & a ) {
                return a.handle == handle && a.alive;
            } );
        }
        std::optional<ccb::protocol::world_coord> actor_position(
            const ccb::protocol::actor_handle handle ) const override {
            for( const ccb::sim::actor_summary &a : actors ) {
                if( a.handle == handle ) {
                    return a.pos;
                }
            }
            return std::nullopt;
        }
        std::vector<ccb::sim::actor_summary> list_actors_near(
            const ccb::protocol::world_coord, const int ) const override {
            return actors;
        }
    } sim_world;

    avatar local;
    npc companion;
    prepare( local, 12120 );
    prepare( companion, 12121 );

    const ccb::protocol::actor_handle local_handle{ local.getID().get_value() };
    const ccb::protocol::actor_handle companion_handle{ companion.getID().get_value() };
    const ccb::protocol::world_coord local_pos{ 10, 15, 0 };
    const ccb::protocol::world_coord companion_pos{ 25, 30, 0 };
    sim_world.actors.push_back( { local_handle, "Local", local_pos, true, true } );
    sim_world.actors.push_back( { companion_handle, "Companion", companion_pos, false, true } );

    player_control_registry world;
    auto local_lease = world.claim( first_player, local );
    auto companion_lease = world.claim( second_player, companion );
    REQUIRE( world.controlled( local ) );
    REQUIRE( world.controlled( companion ) );

    world.bind_primary_actor( local_handle );
    CHECK( world.primary_actor() == local_handle );
    CHECK( world.mode() == ccb::protocol::controller_mode::attached_actor );
    CHECK( world.attached_actor() == local_handle );
    CHECK( world.effective_view_center( sim_world ) == local_pos );

    const auto player_release = world.apply_control( {
        1,
        ccb::protocol::command_authority::player,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{}, 30 }
    }, sim_world );
    CHECK_FALSE( player_release.ok() );
    CHECK( player_release.code == ccb::core::status_code::unauthorized );

    const auto zeus_release = world.apply_control( {
        1,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{}, 40 }
    }, sim_world );
    REQUIRE( zeus_release.ok() );
    CHECK( world.mode() == ccb::protocol::controller_mode::zeus_observer );
    CHECK_FALSE( world.attached_actor().is_valid() );
    CHECK( world.observer_position() == local_pos );
    CHECK( world.effective_view_radius() == 40 );

    const auto possess_companion = world.apply_control( {
        2,
        ccb::protocol::command_authority::dev_mcp,
        ccb::protocol::possess_actor_cmd{ companion_handle }
    }, sim_world );
    REQUIRE( possess_companion.ok() );
    CHECK( world.mode() == ccb::protocol::controller_mode::attached_actor );
    CHECK( world.attached_actor() == companion_handle );
    CHECK( world.effective_view_center( sim_world ) == companion_pos );
    CHECK( world.modes().last_sequence() == 2 );

    const auto restored = world.restore_primary(
                              3, ccb::protocol::command_authority::zeus_gm, sim_world );
    REQUIRE( restored.ok() );
    CHECK( world.attached_actor() == local_handle );
    CHECK( world.effective_view_center( sim_world ) == local_pos );

    const std::uint64_t prompt_id = world.prompts().enqueue( ccb::protocol::prompt_request{
        0,
        ccb::protocol::prompt_kind::confirm_yn,
        "Confirm",
        "Proceed?",
        {}
    } );
    CHECK( prompt_id == 1 );
    CHECK_FALSE( world.prompts().empty() );

    // Resetting the unified registry revokes actor claims AND resets mode/prompt state.
    world.reset();
    CHECK_FALSE( world.controlled( local ) );
    CHECK_FALSE( world.controlled( companion ) );
    CHECK_FALSE( local_lease.get() );
    CHECK_FALSE( companion_lease.get() );
    CHECK_FALSE( world.primary_actor().is_valid() );
    CHECK_FALSE( world.attached_actor().is_valid() );
    CHECK( world.mode() == ccb::protocol::controller_mode::attached_actor );
    CHECK( world.last_sequence() == 0 );
    CHECK( world.prompts().empty() );
}

TEST_CASE( "player_control_claim_release_reclaim_keeps_actor_capabilities_equal",
           "[player_control][capabilities]" )
{
    avatar player_actor;
    npc companion_actor;
    prepare( player_actor, 12130 );
    prepare( companion_actor, 12131 );

    const ccb::sim::ActorCapabilities initial_player_caps = player_actor.capabilities();
    const ccb::sim::ActorCapabilities initial_companion_caps = companion_actor.capabilities();
    CHECK( initial_player_caps == initial_companion_caps );

    player_control_registry world;
    const Creature &companion_creature = companion_actor;
    CHECK_FALSE( world.controlled( companion_actor ) );
    CHECK_FALSE( world.controlled( companion_creature ) );
    CHECK( companion_actor.capabilities() == initial_companion_caps );

    auto lease = world.claim( first_player, companion_actor );
    CHECK( world.controlled( companion_actor ) );
    CHECK( world.controlled( companion_creature ) );
    CHECK( companion_actor.capabilities() == initial_companion_caps );

    lease.reset();
    CHECK_FALSE( world.controlled( companion_actor ) );
    CHECK_FALSE( world.controlled( companion_creature ) );
    CHECK( companion_actor.capabilities() == initial_companion_caps );

    lease = world.claim( second_player, companion_actor );
    CHECK( world.controlled( companion_actor ) );
    CHECK( world.controlled( companion_creature ) );
    CHECK( companion_actor.capabilities() == initial_companion_caps );
    CHECK( player_actor.capabilities() == initial_player_caps );
}
