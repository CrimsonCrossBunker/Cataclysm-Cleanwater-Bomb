#include "cata_catch.h"

#include <locale>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/character.h"
#include "domains/character/player_control.h"
#include "domains/character/player_session_state.h"
#include "legacy_frontends/game.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_range.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "mp_test_helpers.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"

namespace
{

class comma_numpunct : public std::numpunct<char>
{
    protected:
        char do_decimal_point() const override {
            return ',';
        }
};

vehicle &spawn_subtile_test_vehicle( map &here, const tripoint_bub_ms &pos )
{
    vehicle *veh = here.add_vehicle( vproto_id( "none" ), pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    veh->grid_scale = 8;
    veh->ensure_uid();
    return *veh;
}

cata_mp::remote_player_session &bind_subtile_test_peer( cata_mp::world_session &session )
{
    const cata_mp::player_id pid( std::string( 32, '7' ) );
    cata_mp::remote_player_session &peer = make_test_remote( session );
    peer.credentials.id = pid;
    npc &actor = spawn_npc( { 58, 60 }, "test_talker" );
    actor.set_value( "mp_proxy", std::string( "1" ) );
    actor.set_value( "mp_player_id", pid.str() );
    peer.actor.bind_player( actor, pid, g->npc_lifetimes(),
                            g->player_controls().claim( pid, actor ) );
    peer.connected = true;
    return peer;
}

} // namespace

TEST_CASE( "mp_format_json_double_uses_classic_dot_in_comma_locales",
           "[multiplayer][vehicles][locale]" )
{
    const std::locale prior = std::locale::global( std::locale( std::locale::classic(),
                              new comma_numpunct() ) );
    const on_out_of_scope restore_loc( [&]() {
        std::locale::global( prior );
    } );

    std::ostringstream default_fmt;
    default_fmt << 0.5;
    REQUIRE( default_fmt.str() == "0,5" );

    CHECK( cata_mp::format_json_double( 0.0 ) == "0" );
    CHECK( cata_mp::format_json_double( 0.25 ) == "0.25" );
    CHECK( cata_mp::format_json_double( 0.5 ) == "0.5" );
    CHECK( cata_mp::format_json_double( 1.0 ) == "1" );
}

TEST_CASE( "mp_subtile_cargo_sync_preserves_distinct_compartments_on_same_tile",
           "[multiplayer][vehicles][subtile][cargo]" )
{
    clear_avatar();
    ccb::domains::character::ensure_player_id( get_avatar() );
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_npcs();
        clear_vehicles();
        clear_map_without_vision();
        clear_avatar();
    } );

    map &here = get_map();
    vehicle &veh = spawn_subtile_test_vehicle( here, tripoint_bub_ms( 60, 60, 0 ) );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 0, 0 ), vpart_id( "frame" ) ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 1, 0 ), vpart_id( "frame" ) ) >= 0 );
    const int cargo_a = ccb::domains::vehicles::topology::install_part(
                            veh, here, point_rel_ms( 0, 0 ), vpart_id( "trunk" ) );
    const int cargo_b = ccb::domains::vehicles::topology::install_part(
                            veh, here, point_rel_ms( 1, 0 ), vpart_id( "trunk" ) );
    REQUIRE( cargo_a >= 0 );
    REQUIRE( cargo_b >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();

    const tripoint_abs_ms abs_a = here.get_abs( veh.bub_part_pos( here, cargo_a ) );
    const tripoint_abs_ms abs_b = here.get_abs( veh.bub_part_pos( here, cargo_b ) );
    REQUIRE( abs_a == abs_b );

    REQUIRE( veh.add_item( here, veh.part( cargo_a ), item( itype_id( "chocolate" ) ) ).has_value() );
    REQUIRE( veh.add_item( here, veh.part( cargo_b ), item( itype_id( "screwdriver" ) ) ).has_value() );

    session.host_mode = true;
    cata_mp::remote_player_session &peer = bind_subtile_test_peer( session );

    const std::string initial_payload = cata_mp::serialize_remote_player_state( peer );
    CHECK( peer.replication.host_veh_cargo_baseline.size() == 2 );
    const JsonValue initial_doc = json_loader::from_string( initial_payload );
    const JsonObject initial_state = initial_doc.get_object();
    initial_state.allow_omitted_members();
    REQUIRE( initial_state.get_array( "vehicles" ).size() == 1 );
    const JsonObject first_veh = initial_state.get_array( "vehicles" ).next_object();
    first_veh.allow_omitted_members();
    CHECK( first_veh.get_array( "cargo" ).size() == 2 );

    // Update both compartments independently and capture the delta packet.
    veh.get_items( veh.part( cargo_a ) ).clear();
    veh.get_items( veh.part( cargo_b ) ).clear();
    REQUIRE( veh.add_item( here, veh.part( cargo_a ), item( itype_id( "crackers" ) ) ).has_value() );
    REQUIRE( veh.add_item( here, veh.part( cargo_b ), item( itype_id( "hammer" ) ) ).has_value() );
    const std::string delta_payload = cata_mp::serialize_remote_player_state( peer );

    // Replay host initial snapshot + delta update into a clean client world.
    const int64_t expected_uid = veh.uid().get_value();
    clear_map_without_vision();
    session.reset();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_apply_message( initial_payload ) );
    REQUIRE( cata_mp::client_apply_message( delta_payload ) );

    vehicle *synced = nullptr;
    for( const wrapped_vehicle &wv : get_map().get_vehicles() ) {
        if( wv.v && wv.v->uid().get_value() == expected_uid ) {
            synced = wv.v;
            break;
        }
    }
    REQUIRE( synced != nullptr );
    std::vector<std::string> trunk_contents;
    for( const vpart_reference &vpr : synced->get_any_parts( VPFLAG_CARGO ) ) {
        std::string names;
        for( const item &it : synced->get_items( vpr.part() ) ) {
            if( !names.empty() ) {
                names += ',';
            }
            names += it.typeId().str();
        }
        trunk_contents.push_back( std::move( names ) );
    }
    REQUIRE( trunk_contents.size() == 2 );
    CHECK( trunk_contents[0] == "crackers" );
    CHECK( trunk_contents[1] == "hammer" );
}

TEST_CASE( "mp_vehicle_lock_and_part_lock_round_trip",
           "[multiplayer][vehicles][locks]" )
{
    clear_avatar();
    ccb::domains::character::ensure_player_id( get_avatar() );
    clear_map_without_vision();
    auto &session = g->multiplayer_session();
    session.reset();
    const on_out_of_scope cleanup( [&]() {
        session.reset();
        clear_npcs();
        clear_vehicles();
        clear_map_without_vision();
        clear_avatar();
    } );

    map &here = get_map();
    vehicle &veh = spawn_subtile_test_vehicle( here, tripoint_bub_ms( 60, 60, 0 ) );
    REQUIRE( ccb::domains::vehicles::topology::install_part(
                 veh, here, point_rel_ms( 0, 0 ), vpart_id( "frame" ) ) >= 0 );
    const int door_idx = ccb::domains::vehicles::topology::install_part(
                             veh, here, point_rel_ms( 0, 0 ), vpart_id( "door" ) );
    REQUIRE( door_idx >= 0 );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.face.dir(), point_rel_ms::zero );
    veh.rebuild_world_tile_parts();

    veh.has_electronic_lock = true;
    veh.is_locked = true;
    veh.part( door_idx ).locked = true;

    session.host_mode = true;
    cata_mp::remote_player_session &peer = bind_subtile_test_peer( session );

    const std::string initial_payload = cata_mp::serialize_remote_player_state( peer );
    veh.is_locked = false;
    veh.part( door_idx ).locked = false;
    const std::string unlock_payload = cata_mp::serialize_remote_player_state( peer );

    const int64_t expected_uid = veh.uid().get_value();
    clear_map_without_vision();
    session.reset();
    cata_mp::set_client_mode( true );
    REQUIRE( cata_mp::client_apply_message( initial_payload ) );

    vehicle *synced = nullptr;
    for( const wrapped_vehicle &wv : get_map().get_vehicles() ) {
        if( wv.v && wv.v->uid().get_value() == expected_uid ) {
            synced = wv.v;
            break;
        }
    }
    REQUIRE( synced != nullptr );
    CHECK( synced->has_electronic_lock );
    CHECK( synced->is_locked );
    CHECK( synced->part( door_idx ).locked );

    REQUIRE( cata_mp::client_apply_message( unlock_payload ) );
    CHECK( synced->has_electronic_lock );
    CHECK_FALSE( synced->is_locked );
    CHECK_FALSE( synced->part( door_idx ).locked );
}
