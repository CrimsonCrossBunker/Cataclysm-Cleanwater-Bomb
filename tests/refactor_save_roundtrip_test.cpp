#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "activities/fill_liquid_activity.h"
#include "activities/repair_item_activity.h"
#include "activities/travel_activity.h"
#include "legacy_frontends/avatar.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/character/player_session_state.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/mapgendata.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_player_store.h"
#include "session/multiplayer/mp_queue.h"
#include "mp_test_helpers.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "player_helpers.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "activities/repair_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_runtime_internal.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
    #include "scripting/lua_platform/lua_platform_state.h"
#endif

namespace
{

struct isolated_save_world {
    std::filesystem::path root;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    std::string old_last_world;
    std::string old_last_character;
    std::string world_name;
    WORLD *world = nullptr;

    time_point old_turn = calendar::turn;
    bool old_eternal_season = calendar::eternal_season( &g->runtime() );
    time_duration old_season_length = calendar::season_length( &g->runtime() );
    time_point old_start_of_cataclysm = calendar::start_of_cataclysm_for( &g->runtime() );
    time_point old_start_of_game = calendar::start_of_game_for( &g->runtime() );
    season_type old_initial_season = calendar::initial_season_for( &g->runtime() );
    unsigned int old_seed = g->get_seed();
    bool old_north_america = g->sim_world().north_america_world;
    std::optional<point_abs_ms> old_climate_origin = get_weather().climate_origin;
    std::optional<units::temperature> old_forced_temp = get_weather().forced_temperature;
    overmap_global_state old_overmap_state = overmap_buffer.global_state;
    restore_on_out_of_scope<time_point> restore_turn{ calendar::turn };
    restore_on_out_of_scope<cata_default_random_engine> restore_rng{ rng_get_engine() };
    restore_on_out_of_scope<quit_status> restore_quit{ g->sim_world().uquit };
    restore_on_out_of_scope<bool> restore_new_game{ g->sim_world().new_game };
    restore_on_out_of_scope<bool> restore_should_draw{ g->should_draw };
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    std::vector<std::shared_ptr<cata::lua_platform::runtime>> old_runtimes;
#endif

    explicit isolated_save_world( const std::string &name_prefix )
        : old_savedir( PATH_INFO::savedir() )
        , old_world( world_generator->current_world )
        , old_last_world( world_generator->last_world_name )
        , old_last_character( world_generator->last_character_name )
        , world_name( name_prefix ) {
        REQUIRE( world_generator != nullptr );
        REQUIRE( old_world != nullptr );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        {
            const auto &active = cata::lua_platform::detail::active_runtime_values();
            old_runtimes.assign( active.begin(), active.end() );
        }
#endif

        const std::filesystem::path temp_base = std::filesystem::temp_directory_path();
        std::error_code ec;
        for( int i = 0; i < 100; ++i ) {
            const std::filesystem::path candidate = temp_base /
                                                    std::filesystem::u8path( "ccb-" + name_prefix + "-" + std::to_string( i ) );
            if( std::filesystem::create_directory( candidate, ec ) ) {
                root = candidate;
                break;
            }
            REQUIRE( ( !ec || ec == std::errc::file_exists ) );
            ec.clear();
        }
        REQUIRE_FALSE( root.empty() );

        cata_mp::mp_on_world_exit();
        PATH_INFO::set_savedir( root.generic_u8string() + "/" );
        REQUIRE_FALSE( world_generator->has_world( world_name ) );
        world = world_generator->make_new_world( world_name, old_world->active_mod_order );
        REQUIRE( world != nullptr );
        world_generator->set_active_world( world );

        clear_overmaps();
        clear_avatar();
        clear_map_without_vision();
        clear_npcs();
        get_creature_tracker().clear();
        g->sim_world().uquit = QUIT_NO;
        g->sim_world().new_game = false;
        g->should_draw = false;
    }

    ~isolated_save_world() {
        cata_mp::mp_on_world_exit();
        cata_mp::get_mp_queue().clear();
        ccb::domains::character::clear_turn_tasks( get_avatar() );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        cata::lua_platform::set_active_runtimes( old_runtimes );
#endif
        world_generator->set_active_world( old_world );
        if( !world_name.empty() && world_generator->has_world( world_name ) ) {
            world_generator->remove_world( world_name );
        }
        PATH_INFO::set_savedir( old_savedir );
        world_generator->last_world_name = old_last_world;
        world_generator->last_character_name = old_last_character;

        calendar::turn = old_turn;
        g->reset_game_state();
        calendar::set_eternal_season( g->runtime(), old_eternal_season );
        calendar::set_season_length( g->runtime(), to_days<int>( old_season_length ) );
        calendar::set_start_of_cataclysm( g->runtime(), old_start_of_cataclysm );
        calendar::set_start_of_game( g->runtime(), old_start_of_game );
        calendar::set_initial_season( g->runtime(), old_initial_season );
        g->set_seed( old_seed );
        g->sim_world().north_america_world = old_north_america;
        overmap_buffer.clear();
        MAPBUFFER.clear();
        overmap_buffer.global_state = old_overmap_state;
        overmap_buffer.init_region_layout();
        get_map() = map();
        get_map().bind_world( &g->runtime() );
        overmap_special_batch empty_specials( point_abs_om{} );
        overmap_buffer.create_custom_overmap( point_abs_om{}, empty_specials );
        map &restored_map = get_map();
        restored_map.load( tripoint_abs_sm::zero, false );
        g->sim_world().faction_manager_ptr->create_if_needed();
        get_avatar() = avatar();
        get_avatar().bind_world( &g->runtime() );
        ccb::legacy_frontends::create_avatar( get_avatar(), character_type::NOW );
        ccb::domains::character::setID( get_avatar(), g->assign_npc_id(), false );
        clear_avatar();
        ccb::domains::character::ensure_player_id( get_avatar() );
        g->bind_local_player_control();
        clear_map_without_vision();
        g->reset_light_level();
        get_weather().climate_origin = old_climate_origin;
        get_weather().forced_temperature = old_forced_temp;
        get_weather().weather_id = WEATHER_CLEAR;
        get_weather().weather_override = WEATHER_NULL;
        get_weather().clear_temp_cache();
        get_weather().update_solar_location();
        get_weather().update_weather();
        clear_plant_climate_cache( &g->runtime() );
        ccb::domains::maps::build_map_cache( get_map(), 0, false );
        ccb::domains::character::recalc_sight_limits( get_avatar() );
        clear_npcs();
        get_creature_tracker().clear();
        get_zone_manager().clear();

        std::error_code ec;
        std::filesystem::remove_all( root, ec );
    }

    void save_and_reload( const std::string &save_id ) {
        REQUIRE( capture_debugmsg_during( [&]() {
            REQUIRE( g->save() );
        } ).empty() );
        REQUIRE( capture_debugmsg_during( [&]() {
            REQUIRE( g->reload_active_save( save_t::from_save_id( save_id ) ) );
        } ).empty() );
    }
};

} // namespace

TEST_CASE( "new_character_save_roundtrip_preserves_key_fields",
           "[refactor_safety][save_roundtrip]" )
{
    isolated_save_world env( "refactor_save_new_char" );
    avatar &you = get_avatar();
    map &here = get_map();

    const std::string save_id = "refactor_roundtrip_char";
    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "Safety Net Survivor";
    you.set_str_base( 12 );
    you.set_dex_base( 10 );
    you.set_int_base( 11 );
    you.set_per_base( 9 );
    const skill_id skill_survival( "survival" );
    you.set_skill_level( skill_survival, 3 );
    you.set_knowledge_level( skill_survival, 3 );
    const trait_id trait_fast( "FASTHEALER" );
    you.set_mutation( trait_fast );

    const tripoint_bub_ms start_bub( 60, 60, 0 );
    here.ter_set( start_bub, ter_id( "t_floor" ) );
    you.setpos( here, start_bub );
    calendar::turn = calendar::turn_zero + 6_hours;

    REQUIRE( you.wear_item( item( itype_id( "backpack" ) ), false ).has_value() );
    item crowbar( itype_id( "crowbar" ) );
    you.set_wielded_item( crowbar );
    item bandages( itype_id( "bandages" ), calendar::turn, 4 );
    you.i_add( bandages );

    const tripoint_abs_ms expected_pos = you.pos_abs();
    const time_point expected_turn = calendar::turn;

    env.save_and_reload( save_id );

    avatar &reloaded = get_avatar();
    CHECK( ccb::domains::character::get_save_id( reloaded ) == save_id );
    CHECK( reloaded.identity().name == "Safety Net Survivor" );
    CHECK( reloaded.pos_abs() == expected_pos );
    CHECK( calendar::turn == expected_turn );
    CHECK( reloaded.get_str_base() == 12 );
    CHECK( reloaded.get_dex_base() == 10 );
    CHECK( reloaded.get_int_base() == 11 );
    CHECK( reloaded.get_per_base() == 9 );
    CHECK( reloaded.get_skill_level( skill_survival ) == 3 );
    CHECK( reloaded.has_trait( trait_fast ) );
    REQUIRE( reloaded.get_wielded_item() );
    CHECK( reloaded.get_wielded_item()->typeId() == itype_id( "crowbar" ) );
    CHECK( reloaded.charges_of( itype_id( "bandages" ) ) == 4 );
}

TEST_CASE( "character_with_vehicle_save_roundtrip_preserves_boarding_and_cargo",
           "[refactor_safety][save_roundtrip]" )
{
    isolated_save_world env( "refactor_save_vehicle" );
    avatar &you = get_avatar();
    map &here = get_map();

    const std::string save_id = "refactor_roundtrip_veh";
    ccb::domains::character::set_save_id( you, save_id );
    you.identity().name = "Vehicle Driver";

    const tripoint_bub_ms park( 60, 60, 0 );
    for( int dx = -3; dx <= 3; ++dx ) {
        for( int dy = -3; dy <= 3; ++dy ) {
            here.ter_set( park + tripoint( dx, dy, 0 ), ter_id( "t_pavement" ) );
        }
    }

    vehicle *bike = here.add_vehicle( vproto_id( "bicycle" ), park, 0_degrees, 0,
                                      veh_spawn_status::UNDAMAGED );
    REQUIRE( bike != nullptr );
    bike->name = "Refactor Bike";
    bike->cruise_velocity = 1200;
    const int64_t veh_uid = bike->uid().get_value();
    REQUIRE( veh_uid > 0 );
    const int expected_parts = bike->part_count();
    const std::set<tripoint_abs_ms> expected_footprint = bike->get_points();

    std::optional<vpart_reference> cargo = here.veh_at( park ).cargo();
    if( !cargo ) {
        for( const tripoint_abs_ms &pt : expected_footprint ) {
            cargo = here.veh_at( here.get_bub( pt ) ).cargo();
            if( cargo ) {
                break;
            }
        }
    }
    REQUIRE( cargo.has_value() );
    REQUIRE( bike->add_item( here, cargo->part(), item( itype_id( "nail" ), calendar::turn, 15 ) ) );

    const std::optional<vpart_reference> seat =
        here.veh_at( park ).part_with_feature( VPFLAG_BOARDABLE, false );
    REQUIRE( seat.has_value() );
    const tripoint_bub_ms seat_bub = seat->pos_bub( here );
    you.setpos( here, seat_bub );
    ccb::domains::maps::board_vehicle( here,  seat_bub, &you );
    REQUIRE( you.body_state().in_vehicle );
    const tripoint_abs_ms expected_pos = you.pos_abs();

    env.save_and_reload( save_id );

    avatar &reloaded_you = get_avatar();
    map &reloaded_map = get_map();
    CHECK( reloaded_you.body_state().in_vehicle );
    CHECK( reloaded_you.pos_abs() == expected_pos );

    vehicle *reloaded_bike = vehicle::find_vehicle_by_uid( reloaded_map, veh_uid );
    REQUIRE( reloaded_bike != nullptr );
    CHECK( reloaded_bike->name == "Refactor Bike" );
    CHECK( reloaded_bike->cruise_velocity == 1200 );
    CHECK( reloaded_bike->part_count() == expected_parts );
    CHECK( reloaded_bike->get_points() == expected_footprint );

    const std::optional<vpart_reference> reloaded_boarded =
        reloaded_map.veh_at( reloaded_you.pos_bub() ).part_with_feature( "BOARDABLE", true );
    REQUIRE( reloaded_boarded.has_value() );
    CHECK( reloaded_boarded->part().passenger_id == reloaded_you.getID() );

    bool found_nails = false;
    for( const tripoint_abs_ms &pt : reloaded_bike->get_points() ) {
        if( const std::optional<vpart_reference> c =
                reloaded_map.veh_at( reloaded_map.get_bub( pt ) ).cargo() ) {
            for( const item &it : c->items() ) {
                if( it.typeId() == itype_id( "nail" ) && it.charges == 15 ) {
                    found_nails = true;
                }
            }
        }
    }
    CHECK( found_nails );
}

TEST_CASE( "basecamp_state_save_roundtrip_preserves_camp_zones_and_larder",
           "[refactor_safety][save_roundtrip]" )
{
    isolated_save_world env( "refactor_save_camp" );
    avatar &you = get_avatar();
    map &here = get_map();

    const std::string save_id = "refactor_roundtrip_camp";
    ccb::domains::character::set_save_id( you, save_id );
    // Keep camp OMT away from tripoint_abs_omt() (0,0,0), which basecamp::serialize skips.
    const tripoint_bub_ms camp_tile( 84, 84, 0 );
    here.ter_set( camp_tile, ter_id( "t_floor" ) );
    you.setpos( here, camp_tile );

    const tripoint_abs_ms dump_abs = here.get_abs( camp_tile );
    const tripoint_abs_omt camp_omt = project_to<coords::omt>( dump_abs );

    here.add_camp( camp_omt, "faction_camp" );
    std::optional<basecamp *> bcp = overmap_buffer.find_camp( camp_omt.xy() );
    REQUIRE( bcp.has_value() );
    basecamp *camp = *bcp;
    camp->set_owner( faction_id( "your_followers" ) );
    camp->define_camp( camp_omt, "faction_base_bare_bones_NPC_camp_0", false );
    camp->set_name( "Refactor Outpost" );
    camp->set_dumping_spot( dump_abs );

    mapgen_place_zone( dump_abs, dump_abs, zone_type_id( "CAMP_FOOD" ),
                       faction_id( "your_followers" ), {}, "food" );
    mapgen_place_zone( dump_abs, dump_abs, zone_type_id( "CAMP_STORAGE" ),
                       faction_id( "your_followers" ), {}, "storage" );

    faction *camp_fac = you.get_faction();
    REQUIRE( camp_fac != nullptr );
    camp_fac->empty_food_supply();
    std::map<time_point, nutrients> added_food;
    added_food[calendar::turn_zero].calories = 250000;
    camp_fac->add_to_food_supply( added_food );
    REQUIRE( camp_fac->food_supply().kcal() == 250 );

    env.save_and_reload( save_id );

    // Touch the camp OMT so overmapbuffer loads the persisted overmap from disk.
    ( void )overmap_buffer.ter( camp_omt );
    const std::optional<basecamp *> reloaded_bcp = overmap_buffer.find_camp( camp_omt.xy() );
    REQUIRE( reloaded_bcp.has_value() );
    basecamp *reloaded_camp = *reloaded_bcp;
    CHECK( reloaded_camp->camp_name() == "Refactor Outpost" );
    CHECK( reloaded_camp->get_owner() == faction_id( "your_followers" ) );
    CHECK( reloaded_camp->camp_omt_pos() == camp_omt );
    CHECK( reloaded_camp->get_dumping_spot() == dump_abs );

    faction *reloaded_fac = get_avatar().get_faction();
    REQUIRE( reloaded_fac != nullptr );
    CHECK( reloaded_fac->food_supply().kcal() == 250 );
    CHECK( get_zone_manager().has_near(
               zone_type_id( "CAMP_FOOD" ), dump_abs, MAX_VIEW_DISTANCE,
               faction_id( "your_followers" ) ) );
    CHECK( get_zone_manager().has_near(
               zone_type_id( "CAMP_STORAGE" ), dump_abs, MAX_VIEW_DISTANCE,
               faction_id( "your_followers" ) ) );
}

TEST_CASE( "multiplayer_touched_world_state_save_roundtrip_preserves_actor_and_map",
           "[refactor_safety][save_roundtrip]" )
{
    isolated_save_world env( "refactor_save_mp" );
    avatar &host = get_avatar();
    map &here = get_map();

    const std::string save_id = "refactor_roundtrip_mp";
    ccb::domains::character::set_save_id( host, save_id );
    host.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );

    auto &session = g->multiplayer_session();
    const cata_mp::player_credentials creds{
        cata_mp::player_id( std::string( 32, 'a' ) ),
        std::string( 64, 'b' )
    };
    const cata_mp::peer_admission admission = cata_mp::peer_admission::create( 901 );
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::connect, "RemotePeer", "", admission, creds
    } ) );
    cata_mp::process_mp_events();

    std::string init_packet;
    {
        std::ostringstream oss;
        JsonOut out( oss );
        out.start_object();
        out.member( "action", "player_create" );
        out.member( "player_state" );
        ccb::domains::character::store_player_state( host,  out );
        out.end_object();
        init_packet = oss.str();
    }
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::action, "RemotePeer", init_packet, admission
    } ) );
    cata_mp::process_mp_events();

    auto *peer = session.find_remote( admission );
    REQUIRE( peer != nullptr );
    npc *remote = peer->actor.retained( g->npc_lifetimes() );
    REQUIRE( remote != nullptr );
    const character_id remote_id = remote->getID();
    remote->identity().name = "Remote Survivor";
    remote->set_value( "refactor_mp_marker", std::string( "persisted_v1" ) );
    remote->set_wielded_item( item( itype_id( "chocolate" ), calendar::turn, 5 ) );

    const tripoint_bub_ms touched_tile( 62, 62, 0 );
    const tripoint_abs_ms touched_abs = here.get_abs( touched_tile );
    here.ter_set( touched_tile, ter_id( "t_floor" ) );
    here.add_item_or_charges( touched_tile, item( itype_id( "rock" ), calendar::turn, 2 ) );
    remote->setpos( here, touched_tile );

    env.save_and_reload( save_id );

    // After reload in solo save mode, verify host map mutations & persistent MP actor record.
    map &reloaded_map = get_map();
    const tripoint_bub_ms reloaded_tile = reloaded_map.get_bub( touched_abs );
    CHECK( reloaded_map.ter( reloaded_tile ) == ter_id( "t_floor" ) );
    bool found_rock = false;
    for( const item &it : reloaded_map.i_at( reloaded_tile ) ) {
        if( it.typeId() == itype_id( "rock" ) && it.charges == 2 ) {
            found_rock = true;
        }
    }
    CHECK( found_rock );

    cata_mp::player_store store( PATH_INFO::world_base_save_path() );
    const std::optional<std::string> stored = store.load( creds );
    REQUIRE( stored.has_value() );

    // Reconnect the peer on the reloaded world and verify its authoritative actor state.
    const cata_mp::peer_admission rejoin = cata_mp::peer_admission::create( 902 );
    REQUIRE( cata_mp::get_mp_queue().push( {
        cata_mp::mp_event::type::connect, "RemotePeer", "", rejoin, creds
    } ) );
    cata_mp::process_mp_events();
    auto *rejoined = g->multiplayer_session().find_remote( rejoin );
    REQUIRE( rejoined != nullptr );
    CHECK( rejoined->actor.id() == remote_id );
    npc *reloaded_remote = g->critter_by_id<npc>( remote_id );
    REQUIRE( reloaded_remote != nullptr );
    CHECK( reloaded_remote->identity().name == "Remote Survivor" );
    CHECK( reloaded_remote->get_value( "refactor_mp_marker" ).str() == "persisted_v1" );
    REQUIRE( reloaded_remote->get_wielded_item() );
    CHECK( reloaded_remote->get_wielded_item()->typeId() == itype_id( "chocolate" ) );
    CHECK( reloaded_remote->get_wielded_item()->charges == 5 );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "lua_mod_persistent_state_save_roundtrip_preserves_world_and_character_state",
           "[refactor_safety][save_roundtrip]" )
{
    namespace platform = cata::lua_platform;
    sol::state lua_before;
    sol::state lua_after;
    isolated_save_world env( "refactor_save_lua" );
    const on_out_of_scope clear_runtimes_before_lua_destruction( []() {
        platform::clear_active_runtimes();
    } );
    platform::set_active_runtimes( {} );
    const restore_on_out_of_scope restore_char_lua( get_avatar().identity().lua_character_state );
    get_avatar().identity().lua_character_state = {};

    const std::string save_id = "refactor_roundtrip_lua";
    ccb::domains::character::set_save_id( get_avatar(), save_id );

    sol::table ccb_before = lua_before.create_table();
    const std::shared_ptr<platform::runtime> rt_before =
        platform::make_runtime( "refactor-safety-mod", 2201, lua_before );
    platform::install_runtime_api( rt_before, lua_before, ccb_before );
    lua_before.set_function( "noop_task", []() {} );
    REQUIRE( ccb_before["runtime"]["handler"]( "tick_handler", lua_before["noop_task"] ).valid() );
    platform::set_active_runtimes( { rt_before } );
    platform::runtime_world_ready( true );

    platform::assign_persistent_value( rt_before->world_state, "counter", std::int64_t( 42 ) );
    platform::assign_persistent_value( rt_before->world_state, "label", std::string( "world_ok" ) );
    platform::assign_persistent_value(
        get_avatar().identity().lua_character_state.for_mod( "refactor-safety-mod" ), "score", 3.5 );
    const sol::protected_function_result scheduled =
        ccb_before["tasks"]["after"]( 50, "tick_handler", lua_before.create_table(), 1, "world" );
    REQUIRE( scheduled.valid() );

    REQUIRE( capture_debugmsg_during( [&]() {
        REQUIRE( g->save() );
    } ).empty() );

    platform::clear_active_runtimes();
    get_avatar().identity().lua_character_state = {};

    sol::table ccb_after = lua_after.create_table();
    const std::shared_ptr<platform::runtime> rt_after =
        platform::make_runtime( "refactor-safety-mod", 2202, lua_after );
    platform::install_runtime_api( rt_after, lua_after, ccb_after );
    lua_after.set_function( "noop_task", []() {} );
    REQUIRE( ccb_after["runtime"]["handler"]( "tick_handler", lua_after["noop_task"] ).valid() );
    platform::set_active_runtimes( { rt_after } );

    REQUIRE( capture_debugmsg_during( [&]() {
        REQUIRE( g->reload_active_save( save_t::from_save_id( save_id ) ) );
    } ).empty() );

    REQUIRE( rt_after->world_state.count( "counter" ) == 1 );
    CHECK( std::get<std::int64_t>( rt_after->world_state.at( "counter" ) ) == 42 );
    REQUIRE( rt_after->world_state.count( "label" ) == 1 );
    CHECK( std::get<std::string>( rt_after->world_state.at( "label" ) ) == "world_ok" );

    const auto &reloaded_char_state =
        get_avatar().identity().lua_character_state.for_mod( "refactor-safety-mod" );
    REQUIRE( reloaded_char_state.count( "score" ) == 1 );
    CHECK( std::get<double>( reloaded_char_state.at( "score" ) ) == 3.5 );

    REQUIRE( rt_after->tasks.size() == 1 );
    CHECK( rt_after->tasks.front().handler_id == "tick_handler" );
}
#endif

TEST_CASE( "converted_activity_actors_save_roundtrip_and_legacy_deserialization",
           "[refactor_safety][save_roundtrip][activity]" )
{
    SECTION( "fill_liquid_activity_actor_roundtrip" ) {
        isolated_save_world env( "refactor_save_fill_liquid" );
        avatar &you = get_avatar();
        map &here = get_map();
        const std::string save_id = "refactor_roundtrip_fill_liquid";
        ccb::domains::character::set_save_id( you, save_id );

        const tripoint_bub_ms pos( 60, 60, 0 );
        here.ter_set( pos, ter_id( "t_floor" ) );
        you.setpos( here, pos );
        const item_location bottle = you.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
        REQUIRE( bottle );
        item water( itype_id( "water" ), calendar::turn, 2 );
        item &ground_water = here.add_item_or_charges( pos, water );
        REQUIRE( ground_water.charges == 2 );

        liquid_dest_opt dest;
        dest.dest_opt = LD_ITEM;
        dest.item_loc = bottle;
        REQUIRE( liquid_handler::perform_liquid_transfer( g->runtime(), ground_water, &pos, nullptr, -1,
                dest, true ) );
        REQUIRE( you.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
        REQUIRE( dynamic_cast<const fill_liquid_activity_actor *>( you.mind().activity.actor.get() ) != nullptr );

        env.save_and_reload( save_id );

        avatar &reloaded = get_avatar();
        REQUIRE( reloaded.mind().activity.id() == activity_id( "ACT_FILL_LIQUID" ) );
        REQUIRE( dynamic_cast<const fill_liquid_activity_actor *>( reloaded.mind().activity.actor.get() ) !=
                 nullptr );
        reloaded.set_moves( 100 );
        reloaded.mind().activity.do_turn( reloaded );
        CHECK( get_map().i_at( reloaded.pos_bub() ).empty() );
        REQUIRE( reloaded.get_wielded_item() );
        REQUIRE_FALSE( reloaded.get_wielded_item()->empty() );
        CHECK( reloaded.get_wielded_item()->only_item().charges == 2 );
    }

    SECTION( "repair_item_activity_actor_roundtrip" ) {
        isolated_save_world env( "refactor_save_repair_item" );
        avatar &you = get_avatar();
        map &here = get_map();
        const std::string save_id = "refactor_roundtrip_repair_item";
        ccb::domains::character::set_save_id( you, save_id );
        set_time_to_day();
        calendar::turn += 1_turns;

        const tripoint_bub_ms pos( 60, 60, 0 );
        here.ter_set( pos, ter_id( "t_floor" ) );
        you.setpos( here, pos );
        you.set_skill_level( skill_id( "tailor" ), 10 );

        item &thread = here.add_item_or_charges( pos, item( itype_id( "thread" ), calendar::turn, 400 ) );
        item &tailor = here.add_item_or_charges( pos, item( itype_id( "tailors_kit" ), calendar::turn ) );
        item_location tailor_loc( map_cursor( here, pos ), &tailor );
        ccb::domains::items::reload( tailor,  you, item_location( map_cursor( here, pos ), &thread ), 400 );
        REQUIRE( tailor.ammo_remaining() > 0 );
        item leather( itype_id( "leather" ), calendar::turn, 10 );
        you.i_add_or_drop( leather, 10 );

        item baseball( itype_id( "test_baseball" ), calendar::turn );
        baseball.set_damage( 1000 );
        REQUIRE( you.wield( baseball ) );
        item_location fix_loc = you.get_wielded_item();
        REQUIRE( fix_loc );

        repair_item_activity_actor actor( "repair_fabric", repair_repeat::FULL, tailor_loc, fix_loc,
                                          true );
        you.assign_activity( actor );
        REQUIRE( you.mind().activity.id() == activity_id( "ACT_REPAIR_ITEM" ) );
        REQUIRE( dynamic_cast<const repair_item_activity_actor *>( you.mind().activity.actor.get() ) != nullptr );

        env.save_and_reload( save_id );

        avatar &reloaded = get_avatar();
        set_time_to_day();
        calendar::turn += 1_turns;
        REQUIRE( reloaded.mind().activity.id() == activity_id( "ACT_REPAIR_ITEM" ) );
        auto *reloaded_actor = dynamic_cast<repair_item_activity_actor *>( reloaded.mind().activity.actor.get() );
        REQUIRE( reloaded_actor != nullptr );
        reloaded_actor->set_no_menu( true );
        for( int iter = 0; iter < 200 && reloaded.mind().activity &&
             reloaded.mind().activity.id() == activity_id( "ACT_REPAIR_ITEM" ); ++iter ) {
            reloaded.set_moves( 100 );
            reloaded.mind().activity.moves_left = 0;
            reloaded.mind().activity.do_turn( reloaded );
            calendar::turn += 1_turns;
        }
        CHECK_FALSE( reloaded.mind().activity );
        REQUIRE( reloaded.get_wielded_item() );
        CHECK( reloaded.get_wielded_item()->damage() < 1000 );
    }

    SECTION( "travel_activity_actor_roundtrip" ) {
        isolated_save_world env( "refactor_save_travel" );
        avatar &you = get_avatar();
        map &here = get_map();
        const std::string save_id = "refactor_roundtrip_travel";
        ccb::domains::character::set_save_id( you, save_id );

        const tripoint_bub_ms pos( 60, 60, 0 );
        for( int dx = -2; dx <= 24; ++dx ) {
            for( int dy = -2; dy <= 2; ++dy ) {
                here.ter_set( pos + tripoint( dx, dy, 0 ), ter_id( "t_floor" ) );
            }
        }
        you.setpos( here, pos );
        const tripoint_abs_omt start_omt = you.pos_abs_omt();
        const tripoint_abs_omt next_omt = start_omt + tripoint_rel_omt::east;
        you.mind().omt_path = { next_omt, start_omt };
        you.assign_activity( travel_activity_actor() );
        REQUIRE( you.mind().activity.id() == activity_id( "ACT_TRAVELLING" ) );
        REQUIRE( dynamic_cast<const travel_activity_actor *>( you.mind().activity.actor.get() ) != nullptr );

        env.save_and_reload( save_id );

        avatar &reloaded = get_avatar();
        REQUIRE( reloaded.mind().activity.id() == activity_id( "ACT_TRAVELLING" ) );
        REQUIRE( dynamic_cast<const travel_activity_actor *>( reloaded.mind().activity.actor.get() ) != nullptr );
        reloaded.mind().activity.do_turn( reloaded );
        CHECK_FALSE( reloaded.mind().activity );
        CHECK( reloaded.has_destination() );
        CHECK( ccb::domains::character::get_destination_activity( reloaded ).id() == activity_id( "ACT_TRAVELLING" ) );
        CHECK( dynamic_cast<const travel_activity_actor *>
               ( ccb::domains::character::peek_destination_activity( reloaded ).actor.get() ) != nullptr );
        ccb::domains::character::clear_destination( reloaded );
        reloaded.mind().omt_path.clear();
    }

    SECTION( "actorless_legacy_travel_deserializes_to_travel_activity_actor" ) {
        JsonValue legacy_json = json_loader::from_string(
                                    R"({"type":"ACT_TRAVELLING","actor":null,"moves_total":0,"moves_left":0})" );
        player_activity restored;
        restored.deserialize( legacy_json.get_object() );
        CHECK( restored.id() == activity_id( "ACT_TRAVELLING" ) );
        CHECK( dynamic_cast<const travel_activity_actor *>( restored.actor.get() ) != nullptr );
    }

    SECTION( "actorless_legacy_fill_liquid_deserializes_to_fill_liquid_activity_actor" ) {
        clear_avatar();
        clear_map_without_vision();
        avatar &you = get_avatar();
        map &here = get_map();
        const tripoint_bub_ms pos( 60, 60, 0 );
        here.ter_set( pos, ter_id( "t_floor" ) );
        you.setpos( here, pos );
        const item_location bottle = you.i_add( item( itype_id( "bottle_plastic" ), calendar::turn ) );
        REQUIRE( bottle );
        here.add_item_or_charges( pos, item( itype_id( "water" ), calendar::turn, 2 ) );

        std::ostringstream target_json;
        {
            JsonOut out( target_json );
            out.start_array();
            out.write( bottle );
            out.end_array();
        }
        std::ostringstream coords_json;
        {
            JsonOut out( coords_json );
            out.start_array();
            out.write( here.get_abs( pos ) );
            out.write( tripoint_abs_ms() );
            out.end_array();
        }
        const std::string encoded = string_format(
                                        R"({"type":"ACT_FILL_LIQUID","actor":null,"values":[%d,0,%d,0],"str_values":[""],"coords":%s,"targets":%s})",
                                        static_cast<int>( liquid_source_type::MAP_ITEM ),
                                        static_cast<int>( liquid_target_type::CONTAINER ),
                                        coords_json.str(), target_json.str() );
        JsonValue legacy_json = json_loader::from_string( encoded );
        legacy_json.bind_world( &g->runtime() );
        player_activity restored;
        restored.deserialize( legacy_json.get_object() );
        REQUIRE( restored.id() == activity_id( "ACT_FILL_LIQUID" ) );
        REQUIRE( dynamic_cast<const fill_liquid_activity_actor *>( restored.actor.get() ) != nullptr );
        you.mind().activity = std::move( restored );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        REQUIRE_FALSE( bottle->empty() );
        CHECK( bottle->only_item().charges == 2 );
    }
}

TEST_CASE( "item_location_and_item_ref_save_roundtrip_across_containers_and_legacy_fallback",
           "[refactor_safety][save_roundtrip][item_location]" )
{
    isolated_save_world env( "refactor_save_item_loc" );
    avatar &you = get_avatar();
    map &here = get_map();

    const std::string save_id = "refactor_roundtrip_item_loc";
    ccb::domains::character::set_save_id( you, save_id );

    const tripoint_bub_ms pos( 60, 60, 0 );
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            here.ter_set( pos + tripoint( dx, dy, 0 ), ter_id( "t_pavement" ) );
        }
    }
    you.setpos( here, pos );

    // Character item + nested container item.
    const auto pack_iter = you.wear_item( item( itype_id( "backpack" ) ), false );
    REQUIRE( pack_iter.has_value() );
    item_location pack_loc( you, & **pack_iter );
    REQUIRE( pack_loc );
    const item_location nested_loc = you.i_add( item( itype_id( "tshirt" ) ) );
    REQUIRE( nested_loc );
    const int64_t expected_nested_uid = nested_loc->uid().get_value();
    REQUIRE( expected_nested_uid > 0 );
    CHECK( nested_loc.to_ref().item_uid == expected_nested_uid );

    // Map item.
    const tripoint_bub_ms ground_pos = pos + tripoint::east;
    item &ground_item = here.add_item( ground_pos, item( itype_id( "crowbar" ) ) );
    const item_location map_loc( map_cursor( here, ground_pos ), &ground_item );
    REQUIRE( map_loc );
    const int64_t expected_map_uid = ground_item.uid().get_value();
    REQUIRE( expected_map_uid > 0 );
    CHECK( map_loc.to_ref().item_uid == expected_map_uid );

    // Vehicle cargo item + vehicle base item.
    const tripoint_bub_ms veh_pos = pos + tripoint::south;
    vehicle *veh = here.add_vehicle( vproto_id( "bicycle" ), veh_pos, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    std::optional<vpart_reference> cargo = here.veh_at( veh_pos ).cargo();
    if( !cargo ) {
        for( const tripoint_abs_ms &pt : veh->get_points() ) {
            cargo = here.veh_at( here.get_bub( pt ) ).cargo();
            if( cargo ) {
                break;
            }
        }
    }
    REQUIRE( cargo.has_value() );
    const int cargo_part = cargo->part_index();
    const std::optional<vehicle_stack::iterator> added_cargo =
        veh->add_item( here, cargo->part(), item( itype_id( "nail" ), calendar::turn, 5 ) );
    REQUIRE( added_cargo.has_value() );
    const item_location veh_cargo_loc( vehicle_cursor( *veh, cargo_part ), & **added_cargo );
    const item_location veh_base_loc( vehicle_cursor( *veh, cargo_part ), &veh->part( cargo_part ).base );
    REQUIRE( veh_cargo_loc );
    REQUIRE( veh_base_loc );
    const int64_t expected_cargo_uid = veh_cargo_loc->uid().get_value();
    const int64_t expected_base_uid = veh_base_loc->uid().get_value();
    REQUIRE( expected_cargo_uid > 0 );
    CHECK( veh_cargo_loc.to_ref().item_uid == expected_cargo_uid );

    auto serialize_loc = []( const item_location & loc ) {
        std::ostringstream oss;
        JsonOut out( oss );
        loc.serialize( out );
        return oss.str();
    };
    auto deserialize_loc = []( const std::string & s ) {
        item_location loc;
        JsonValue jv = json_loader::from_string( s );
        loc.deserialize( jv.get_object(), &g->runtime() );
        return loc;
    };

    const std::string nested_json = serialize_loc( nested_loc );
    const std::string map_json = serialize_loc( map_loc );
    const std::string veh_cargo_json = serialize_loc( veh_cargo_loc );
    const std::string veh_base_json = serialize_loc( veh_base_loc );

    // Full save & reload cycle.
    env.save_and_reload( save_id );

    // All four item_location forms resolve by preserved uid / vehicle base sentinel after reload.
    const item_location reloaded_nested = deserialize_loc( nested_json );
    REQUIRE( reloaded_nested );
    CHECK( reloaded_nested->typeId() == itype_id( "tshirt" ) );
    CHECK( reloaded_nested->uid().get_value() == expected_nested_uid );
    CHECK( reloaded_nested.to_ref().item_uid == expected_nested_uid );

    const item_location reloaded_map = deserialize_loc( map_json );
    REQUIRE( reloaded_map );
    CHECK( reloaded_map->typeId() == itype_id( "crowbar" ) );
    CHECK( reloaded_map->uid().get_value() == expected_map_uid );
    CHECK( reloaded_map.to_ref().item_uid == expected_map_uid );

    const item_location reloaded_veh_cargo = deserialize_loc( veh_cargo_json );
    REQUIRE( reloaded_veh_cargo );
    CHECK( reloaded_veh_cargo->typeId() == itype_id( "nail" ) );
    CHECK( reloaded_veh_cargo->uid().get_value() == expected_cargo_uid );
    CHECK( reloaded_veh_cargo.to_ref().item_uid == expected_cargo_uid );

    const item_location reloaded_veh_base = deserialize_loc( veh_base_json );
    REQUIRE( reloaded_veh_base );
    CHECK( reloaded_veh_base->uid().get_value() == expected_base_uid );

    // Legacy save (no uid field -> uid == 0) still falls back to positional index.
    const tripoint_abs_ms abs_ground = get_map().get_abs( ground_pos );
    std::ostringstream legacy_map_oss;
    {
        JsonOut out( legacy_map_oss );
        out.start_object();
        out.member( "type", "map" );
        out.member( "position", abs_ground );
        out.member( "idx", 0 );
        out.end_object();
    }
    const item_location legacy_loaded = deserialize_loc( legacy_map_oss.str() );
    REQUIRE( legacy_loaded );
    CHECK( legacy_loaded->typeId() == itype_id( "crowbar" ) );
    CHECK( legacy_loaded.to_ref().item_uid == expected_map_uid );

    // Non-zero stale uid must NOT silently bind to an unrelated item at idx 0 (#85905).
    std::ostringstream stale_uid_oss;
    {
        JsonOut out( stale_uid_oss );
        out.start_object();
        out.member( "type", "map" );
        out.member( "position", abs_ground );
        out.member( "idx", 0 );
        out.member( "uid", static_cast<int64_t>( 999999999 ) );
        out.end_object();
    }
    item_location stale_loaded;
    const std::string stale_diag = capture_debugmsg_during( [&]() {
        stale_loaded = deserialize_loc( stale_uid_oss.str() );
        static_cast<void>( stale_loaded.get_item() );
    } );
    CHECK_FALSE( stale_loaded );
    CHECK_FALSE( stale_diag.empty() );
}
