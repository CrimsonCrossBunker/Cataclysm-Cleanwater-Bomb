#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "map_helpers_tests.h"
#include "domains/map/map_helpers.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/mtype.h"
#include "session/multiplayer/mp_client_conn.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/overmap.h"
#include "overmap_test_helpers.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"

static const itype_id itype_test_rock( "test_rock" );

static const mission_type_id mission_TEST_MISSION_FIND_ITEM( "TEST_MISSION_FIND_ITEM" );
static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION1( "TEST_MISSION_GOAL_CONDITION1" );
static const mission_type_id mission_TEST_MISSION_GOAL_CONDITION2( "TEST_MISSION_GOAL_CONDITION2" );

static const morale_type morale_feeling_good( "morale_feeling_good" );

static const npc_template_id npc_template_test_talker( "test_talker" );

TEST_CASE( "mission_generic_reward_claim_persists_across_copy_and_save",
           "[mission][serialization]" )
{
    get_missions().clear_all();
    mission *original = get_missions().reserve_new(
                            mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    REQUIRE( original != nullptr );
    CHECK_FALSE( original->generic_reward_claimed() );

    original->commit_generic_reward_claim();
    CHECK( original->generic_reward_claimed() );
    const mission copied = *original;
    CHECK( copied.generic_reward_claimed() );

    std::ostringstream serialized;
    JsonOut json( serialized );
    original->serialize( json );
    JsonObject saved = json_loader::from_string( serialized.str() );
    mission loaded;
    loaded.deserialize( saved );
    CHECK( loaded.generic_reward_claimed() );

    JsonObject legacy = json_loader::from_string(
                            R"({
  "type_id": "TEST_MISSION_GENERIC_REWARD",
  "target": [ 0, 0, 0 ]
})" );
    loaded.deserialize( legacy );
    CHECK_FALSE( loaded.generic_reward_claimed() );
    get_missions().clear_all();
}

TEST_CASE( "mission_goal_condition_test", "[mission]" )
{
    avatar &u = get_avatar();
    clear_character( u, true );
    ccb::domains::character::reset_all_missions( u );
    get_missions().clear_all();
    clear_npcs();

    GIVEN( "no_npc" ) {
        WHEN( "mission_origin_start" ) {
            mission *m = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
            if( m->get_assigned_player_id() == u.getID() ) {
                // Due to some bizarre optimization, test binaries compiled with
                // RELEASE=1 and LTO=1 result in u.getID() == character_id( -1 ).
                // So set the mission's initial player_id to something else.
                m->set_assigned_player_id( character_id( -2 ) );
            }
            m->assign( u );
            WHEN( "condition_not_met" ) {
                REQUIRE( !u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_not_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                }
            }
            WHEN( "condition_met" ) {
                item rock( itype_test_rock );
                u.wield( rock );
                REQUIRE( u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == false );
                    CHECK( ccb::domains::character::get_completed_missions( u ).front()->mission_id() ==
                           mission_TEST_MISSION_GOAL_CONDITION1 );
                    CHECK( u.has_morale( morale_feeling_good ) == 10 );
                }
            }
        }
        WHEN( "mission_no_origin" ) {
            mission *m = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION2, character_id() );
            if( m->get_assigned_player_id() == u.getID() ) {
                m->set_assigned_player_id( character_id( -2 ) );
            }
            m->assign( u );
            WHEN( "condition_not_met" ) {
                REQUIRE( !u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_not_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                }
            }
            WHEN( "condition_met" ) {
                item rock( itype_test_rock );
                u.wield( rock );
                REQUIRE( u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_not_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                }
            }
        }
    }

    GIVEN( "with_npc" ) {
        const character_id guy_id = get_map().place_npc( point_bub_ms( 25, 25 ), npc_template_test_talker );
        g->load_npcs();
        WHEN( "mission_origin_start" ) {
            mission *m = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION1, guy_id );
            if( m->get_assigned_player_id() == u.getID() ) {
                m->set_assigned_player_id( character_id( -2 ) );
            }
            m->assign( u );
            WHEN( "condition_not_met" ) {
                REQUIRE( !u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_not_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( !ccb::domains::character::get_active_mission( u )->is_complete( guy_id ) );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                }
            }
            WHEN( "condition_met" ) {
                item rock( itype_test_rock );
                u.wield( rock );
                REQUIRE( u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_active_mission( u )->is_complete( guy_id ) );
                    ccb::domains::character::get_active_mission( u )->wrap_up();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == false );
                    CHECK( ccb::domains::character::get_completed_missions( u ).front()->mission_id() ==
                           mission_TEST_MISSION_GOAL_CONDITION1 );
                    CHECK( u.has_morale( morale_feeling_good ) == 10 );
                }
            }
        }
        WHEN( "mission_no_origin" ) {
            mission *m = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION2, guy_id );
            if( m->get_assigned_player_id() == u.getID() ) {
                m->set_assigned_player_id( character_id( -2 ) );
            }
            m->assign( u );
            WHEN( "condition_not_met" ) {
                REQUIRE( !u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_not_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( !ccb::domains::character::get_active_mission( u )->is_complete( guy_id ) );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                }
            }
            WHEN( "condition_met" ) {
                item rock( itype_test_rock );
                u.wield( rock );
                REQUIRE( u.has_item_with( []( const item & it ) {
                    return it.typeId() == itype_test_rock;
                } ) );
                THEN( "mission_complete" ) {
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    ccb::domains::character::get_active_mission( u )->process();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == true );
                    CHECK( u.has_morale( morale_feeling_good ) == 0 );
                    CHECK( ccb::domains::character::get_active_mission( u )->is_complete( guy_id ) );
                    ccb::domains::character::get_active_mission( u )->wrap_up();
                    CHECK( ccb::domains::character::get_completed_missions( u ).empty() == false );
                    CHECK( ccb::domains::character::get_completed_missions( u ).front()->mission_id() ==
                           mission_TEST_MISSION_GOAL_CONDITION2 );
                    CHECK( u.has_morale( morale_feeling_good ) == 10 );
                }
            }
        }
    }
}

namespace
{

mission *assign_test_find_item_mission( avatar &dude )
{
    mission *m = get_missions().reserve_new( mission_TEST_MISSION_FIND_ITEM, character_id() );
    if( m->get_assigned_player_id() == dude.getID() ) {
        m->set_assigned_player_id( character_id( -2 ) );
    }
    m->assign( dude );
    return m;
}

} // namespace

TEST_CASE( "automatic_find_item_mission_batch_processing", "[mission]" )
{
    avatar &dude = get_avatar();
    map &here = get_map();
    clear_character( dude, true );
    ccb::domains::character::reset_all_missions( dude );
    get_missions().clear_all();
    clear_map();

    SECTION( "missing item does not complete the mission" ) {
        const mission *m = assign_test_find_item_mission( dude );
        get_missions().process_all();
        CHECK( m->in_progress() );
    }

    SECTION( "item in character inventory completes the mission" ) {
        const mission *m = assign_test_find_item_mission( dude );
        item rock( itype_test_rock );
        dude.wield( rock );
        get_missions().process_all();
        CHECK_FALSE( m->in_progress() );
    }

    SECTION( "nearby item completes the mission" ) {
        const mission *m = assign_test_find_item_mission( dude );
        here.add_item( dude.pos_bub() + tripoint_rel_ms::east, item( itype_test_rock ) );
        get_missions().process_all();
        CHECK_FALSE( m->in_progress() );
    }

    SECTION( "one item cannot complete two missions" ) {
        const mission *first = assign_test_find_item_mission( dude );
        const mission *second = assign_test_find_item_mission( dude );
        item rock( itype_test_rock );
        dude.wield( rock );
        get_missions().process_all();
        CHECK( first->in_progress() != second->in_progress() );
    }
}

TEST_CASE( "automatic_find_item_mission_batch_performance", "[.][performance][mission]" )
{
    avatar &dude = get_avatar();
    clear_character( dude, true );
    ccb::domains::character::reset_all_missions( dude );
    get_missions().clear_all();
    clear_map();

    for( int i = 0; i < 100; ++i ) {
        assign_test_find_item_mission( dude );
    }

    BENCHMARK( "missing find-item mission" ) {
        get_missions().process_all();
    };

    SUCCEED();
}

TEST_CASE( "npc_characters_keep_independent_mission_ledgers", "[mission][multiplayer]" )
{
    clear_avatar();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );
    npc remote;
    remote.bind_world( host.world() );
    ccb::domains::character::setID( remote,  character_id( 700010 ) );
    mission *host_task = get_missions().reserve_new(
                             mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    mission *remote_task = get_missions().reserve_new(
                               mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    host_task->set_assigned_player_id( host.getID() );
    remote_task->set_assigned_player_id( remote.getID() );
    ccb::domains::character::on_mission_assignment( host,  *host_task );
    ccb::domains::character::on_mission_assignment( remote,  *remote_task );

    // Duplicate or other-player notifications cannot add or remove entries.
    ccb::domains::character::on_mission_assignment( remote,  *remote_task );
    ccb::domains::character::on_mission_assignment( host,  *remote_task );
    ccb::domains::character::on_mission_finished( host,  *remote_task );
    CHECK( host.get_active_missions() == std::vector<mission *> { host_task } );
    CHECK( remote.get_active_missions() == std::vector<mission *> { remote_task } );
    CHECK( ccb::domains::character::get_completed_missions( host ).empty() );
    CHECK( ccb::domains::character::get_active_mission( host ) == host_task );
    CHECK( ccb::domains::character::get_active_mission( remote ) == remote_task );
    CHECK( ccb::domains::character::has_mission_id( remote,  mission_TEST_MISSION_GENERIC_REWARD ) );

    ccb::domains::character::reset_all_missions( remote );
    CHECK( remote.get_active_missions().empty() );
    CHECK( ccb::domains::character::get_active_mission( remote ) == nullptr );
    CHECK( ccb::domains::character::get_active_mission( host ) == host_task );
}

TEST_CASE( "remote_character_missions_round_trip_without_replaying_effects",
           "[mission][save][multiplayer]" )
{
    clear_avatar();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );
    npc remote;
    remote.bind_world( host.world() );
    ccb::domains::character::setID( remote,  character_id( 700010 ) );
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    task->set_assigned_player_id( remote.getID() );
    ccb::domains::character::on_mission_assignment( remote,  *task );
    std::ostringstream saved;
    JsonOut out( saved );
    remote.serialize( out );

    npc restored;
    restored.bind_world( host.world() );
    const auto rng_before = rng_get_engine();
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    CHECK( restored.getID() == remote.getID() );
    CHECK( restored.get_active_missions() == std::vector<mission *> { task } );
    CHECK( ccb::domains::character::get_active_mission( restored ) == task );
    CHECK( ccb::domains::character::get_completed_missions( restored ).empty() );
    CHECK( rng_get_engine() == rng_before );
    CHECK( host.get_active_missions().empty() );

    // Reusing a native object for a different save must clear its old ledger.
    ccb::domains::character::reset_all_missions( remote );
    std::ostringstream empty_save;
    JsonOut empty_out( empty_save );
    remote.serialize( empty_out );
    restored.deserialize( json_loader::from_string( empty_save.str() ).get_object() );
    CHECK( restored.get_active_missions().empty() );
    CHECK( ccb::domains::character::get_active_mission( restored ) == nullptr );
}

TEST_CASE( "saved_character_reconciles_a_failed_mission_once", "[mission][save][multiplayer]" )
{
    clear_avatar();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );
    avatar owner;
    owner.bind_world( host.world() );
    clear_character( owner, true );
    ccb::domains::character::setID( owner,  character_id( 700010 ), true );
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    task->assign( owner );
    npc stored_owner;
    stored_owner.bind_world( host.world() );
    ccb::domains::character::setID( stored_owner,  owner.getID() );
    ccb::domains::character::on_mission_assignment( stored_owner,  *task );
    std::ostringstream saved;
    JsonOut out( saved );
    stored_owner.serialize( out );
    task->fail( owner );
    REQUIRE( task->has_failed() );
    REQUIRE( ccb::domains::character::get_failed_missions( host ).empty() );

    npc restored;
    restored.bind_world( host.world() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    ccb::domains::character::on_mission_finished( restored,  *task );
    CHECK( restored.get_active_missions().empty() );
    CHECK( ccb::domains::character::get_active_mission( restored ) == nullptr );
    CHECK( ccb::domains::character::get_failed_missions( restored ) == std::vector<mission *> { task } );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    CHECK( ccb::domains::character::get_failed_missions( restored ) == std::vector<mission *> { task } );
    CHECK( ccb::domains::character::get_failed_missions( host ).empty() );
}

TEST_CASE( "portable_character_import_cannot_replace_world_mission_ownership",
           "[mission][multiplayer]" )
{
    clear_avatar();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
    } );
    npc remote;
    remote.bind_world( host.world() );
    clear_character( remote, true );
    ccb::domains::character::setID( remote,  character_id( 700010 ) );
    mission *host_task = get_missions().reserve_new(
                             mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    mission *remote_task = get_missions().reserve_new(
                               mission_TEST_MISSION_GENERIC_REWARD, character_id() );
    host_task->set_assigned_player_id( host.getID() );
    remote_task->set_assigned_player_id( remote.getID() );
    ccb::domains::character::on_mission_assignment( host,  *host_task );
    ccb::domains::character::on_mission_assignment( remote,  *remote_task );
    std::ostringstream imported;
    JsonOut out( imported );
    ccb::domains::character::store_player_state( host,  out );
    remote.load_player_state( json_loader::from_string( imported.str() ).get_object() );
    CHECK( remote.getID() != host.getID() );
    CHECK( remote.get_active_missions() == std::vector<mission *> { remote_task } );
    CHECK( ccb::domains::character::get_active_mission( remote ) == remote_task );
    CHECK( host.get_active_missions() == std::vector<mission *> { host_task } );
}

TEST_CASE( "mission_goal_and_completion_effects_use_the_assigned_character",
           "[mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &remote = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GOAL_CONDITION1, character_id() );
    task->assign( remote );
    REQUIRE( task->get_assigned_player_id() == remote.getID() );
    remote.i_add( item( itype_test_rock ) );
    CHECK( task->is_complete( character_id(), remote ) );
    CHECK_FALSE( task->is_complete( character_id(), host ) );

    // An explicit wrong owner must not consume inputs or finish either ledger.
    task->wrap_up( host );
    task->fail( host );
    REQUIRE( task->in_progress() );
    REQUIRE( ccb::domains::character::get_active_mission( remote ) == task );
    CHECK( ccb::domains::character::get_completed_missions( host ).empty() );
    task->wrap_up( remote );
    CHECK( task->has_succeeded() );
    CHECK( ccb::domains::character::get_completed_missions( remote ) == std::vector<mission *> { task } );
    CHECK( remote.has_morale( morale_feeling_good ) == 10 );
    CHECK( host.has_morale( morale_feeling_good ) == 0 );
    task->wrap_up( remote );
    task->fail( remote );
    CHECK( task->has_succeeded() );
    CHECK( ccb::domains::character::get_completed_missions( remote ).size() == 1 );
    CHECK( ccb::domains::character::get_failed_missions( remote ).empty() );
    CHECK( remote.has_morale( morale_feeling_good ) == 10 );
}

