#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "protocol/play_commands.h"
#include "session/live_sim_session.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

namespace
{

struct world_state_fingerprint {
    tripoint_abs_ms pos;
    std::string wielded_id;
    std::vector<std::string> worn_ids;
    std::vector<std::string> carried_ids;
    int ground_crowbars = 0;

    bool operator==( const world_state_fingerprint &other ) const {
        return pos == other.pos && wielded_id == other.wielded_id &&
               worn_ids == other.worn_ids && carried_ids == other.carried_ids &&
               ground_crowbars == other.ground_crowbars;
    }
};

world_state_fingerprint capture_fingerprint( Character &actor, map &here )
{
    world_state_fingerprint fp;
    fp.pos = actor.pos_abs();
    if( const item_location w = actor.get_wielded_item(); w ) {
        fp.wielded_id = w->typeId().str();
    }
    for( const item_location &loc : actor.all_items_loc() ) {
        if( loc ) {
            fp.carried_ids.push_back( loc->typeId().str() );
            if( actor.is_worn( *loc ) ) {
                fp.worn_ids.push_back( loc->typeId().str() );
            }
        }
    }
    const tripoint_bub_ms p = actor.pos_bub( here );
    for( const item &it : here.i_at( p ) ) {
        if( it.typeId() == itype_id( "crowbar" ) ) {
            ++fp.ground_crowbars;
        }
    }
    return fp;
}

void reset_parity_arena( avatar &you, map &here )
{
    clear_map_without_vision();
    clear_avatar();
    const tripoint_bub_ms center( 60, 60, 0 );
    for( int dx = -3; dx <= 3; ++dx ) {
        for( int dy = -3; dy <= 3; ++dy ) {
            const tripoint_bub_ms pt = center + tripoint( dx, dy, 0 );
            here.ter_set( pt, ter_id( "t_floor" ) );
            here.furn_set( pt, furn_id( "f_null" ) );
            here.i_clear( pt );
        }
    }
    you.setpos( here, center );
    you.set_moves( 1000 );
    you.wear_item( item( itype_id( "backpack" ) ), false );
    you.i_add( item( itype_id( "crowbar" ) ) );
    you.i_add( item( itype_id( "hat_cotton" ) ) );
}

} // namespace

TEST_CASE( "unified_command_dispatcher_parity_across_local_and_mcp",
           "[refactor_safety][command_pipeline]" )
{
    avatar &you = get_avatar();
    map &here = get_map();
    ccb::sim::WorldRuntime &rt = g->runtime();
    ccb::sim::CommandDispatcher &dispatcher = rt.commands();

    // Run 1: Direct authoritative CommandDispatcher sequence (local / host path)
    reset_parity_arena( you, here );
    const ccb::protocol::ActorRef actor_ref =
        ccb::protocol::ActorRef::from_character( you.getID().get_value() );
    ccb::sim::WorldMutationLog direct_log;

    {
        ccb::protocol::WalkMoveCmd walk;
        walk.dx = 1;
        walk.dy = 0;
        walk.dz = 0;
        walk.allow_danger = true;
        walk.allow_swimming = true;
        const ccb::protocol::CommandResult r1 = dispatcher.dispatch( rt, direct_log, {
            1, actor_ref, ccb::protocol::command_authority::player, walk
        } );
        REQUIRE( r1.status == ccb::protocol::CommandStatus::applied );

        const ccb::protocol::CommandResult r2 = dispatcher.dispatch( rt, direct_log, {
            2, actor_ref, ccb::protocol::command_authority::player,
            ccb::protocol::WieldItemCmd{ "crowbar", std::nullopt }
        } );
        REQUIRE( r2.status == ccb::protocol::CommandStatus::applied );

        const ccb::protocol::CommandResult r3 = dispatcher.dispatch( rt, direct_log, {
            3, actor_ref, ccb::protocol::command_authority::player,
            ccb::protocol::EquipItemCmd{ "hat_cotton", true, {} }
        } );
        REQUIRE( r3.status == ccb::protocol::CommandStatus::applied );

        const ccb::protocol::CommandResult r4 = dispatcher.dispatch( rt, direct_log, {
            4, actor_ref, ccb::protocol::command_authority::player,
            ccb::protocol::DropItemCmd{ "crowbar", 1, std::nullopt }
        } );
        REQUIRE( r4.status == ccb::protocol::CommandStatus::applied );

        ccb::protocol::PickupCmd pick;
        pick.item_id = "crowbar";
        pick.source_pos = ccb::protocol::world_coord{
            you.pos_abs().x(), you.pos_abs().y(), you.pos_abs().z()
        };
        pick.count = 1;
        const ccb::protocol::CommandResult r5 = dispatcher.dispatch( rt, direct_log, {
            5, actor_ref, ccb::protocol::command_authority::player, pick
        } );
        REQUIRE( r5.status == ccb::protocol::CommandStatus::applied );
    }
    const world_state_fingerprint direct_fp = capture_fingerprint( you, here );
    CHECK( !direct_log.dirty_tiles().empty() );
    CHECK( !direct_log.dirty_entities().empty() );

    // Run 2: Same sequence via MCP/session live_sim_session -> CommandDispatcher
    reset_parity_arena( you, here );
    ccb::session::live_sim_session &session = ccb::session::shared_live_sim_session();
    session.reset();
    session.sync( &rt );
    const ccb::protocol::actor_handle handle{ you.getID().get_value() };

    auto run_mcp = [&]( std::uint64_t seq, ccb::protocol::play_command_payload payload ) {
        ccb::protocol::play_command_envelope env;
        env.sequence = seq;
        env.authority = ccb::protocol::command_authority::dev_mcp;
        env.actor = handle;
        env.payload = std::move( payload );
        const ccb::session::dispatch_result res = session.submit_play( env, rt, dispatcher );
        REQUIRE( res.status.ok() );
    };

    run_mcp( 1, ccb::protocol::move_rel_cmd{ 1, 0, 0 } );
    run_mcp( 2, ccb::protocol::wield_item_cmd{ "crowbar" } );
    run_mcp( 3, ccb::protocol::wear_item_cmd{ "hat_cotton", true } );
    run_mcp( 4, ccb::protocol::drop_item_cmd{ "crowbar", 1 } );
    run_mcp( 5, ccb::protocol::pickup_items_cmd{
        ccb::protocol::world_coord{ you.pos_abs().x(), you.pos_abs().y(), you.pos_abs().z() },
        "crowbar", 1
    } );

    const world_state_fingerprint mcp_fp = capture_fingerprint( you, here );
    CHECK( mcp_fp == direct_fp );
}
