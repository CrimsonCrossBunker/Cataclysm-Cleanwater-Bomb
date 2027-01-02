#include <algorithm>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vision_ops.h"

static const spell_id spell_AO_CLOSE_TEAR( "AO_CLOSE_TEAR" );
static const spell_id spell_test_line_spell( "test_line_spell" );

TEST_CASE( "artifact_mutation_spell_uses_world_probability_and_preserves_calorie_cost",
           "[magic][artifacts]" )
{
    const spell_id spell_to_cast = GENERATE( spell_id( "AEA_MUTATE" ), spell_id( "MoM_AEA_MUTATE" ) );
    const bool psionic_artifact = spell_to_cast == spell_id( "MoM_AEA_MUTATE" );
    if( psionic_artifact && !spell_to_cast.is_valid() ) {
        return;
    }
    REQUIRE( spell_to_cast.is_valid() );
    if( psionic_artifact ) {
        REQUIRE( spell_to_cast->additional_spells.size() == 1 );
        CHECK( spell_to_cast->additional_spells.front().self );
    }
    REQUIRE( world_generator->current_world );
    const auto &mods = world_generator->current_world->active_mod_order;
    const bool magiclysm = std::find( mods.begin(), mods.end(), mod_id( "magiclysm" ) ) != mods.end();
    const unsigned int seed = GENERATE( 1u, 2u, 3u );
    CAPTURE( spell_to_cast, magiclysm, seed );

    clear_avatar();
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_avatar();
    } );
    cata::lua_platform::runtime_world_ready( true );
    avatar &player = get_avatar();
    player.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    player.set_stored_kcal( 60000 );
    const auto before = player.get_mutations();

    rng_set_engine_seed( seed );
    const double threshold_roll = rng_float( 0, 1 );
    const bool should_mutate = threshold_roll <= ( magiclysm ? 1.0 / 4.0 : 1.0 / 3.0 );
    rng_set_engine_seed( seed );
    const spell mutation( spell_to_cast );
    mutation.cast_all_effects( player, player.pos_bub() );

    const int next_draw = rng( 0, 1000000 );
    const auto traits = player.get_mutations();
    CAPTURE( threshold_roll, traits, next_draw );
    CHECK( ( traits != before ) == should_mutate );
    const int calorie_cost = 60000 - player.get_stored_kcal();
    if( psionic_artifact ) {
        CHECK( calorie_cost >= 100 );
        CHECK( calorie_cost <= 250 );
    } else {
        CHECK( calorie_cost == 0 );
    }
}

static std::set<tripoint_abs_ms> count_fields_near(
    const tripoint_abs_ms &p, const field_type_str_id &field_type )
{
    map &m = get_map();
    std::set<tripoint_abs_ms> live_fields;
    for( const tripoint_abs_ms &cursor : closest_points_first( p, 10 ) ) {
        field_entry *entry = m.get_field( m.get_bub( cursor ), field_type );
        if( entry && entry->is_field_alive() ) {
            live_fields.insert( cursor );
        }
    }
    return live_fields;
}

TEST_CASE( "line_attack", "[magic]" )
{
    map &here = get_map();
    // manually construct a testable spell
    JsonObject obj = json_loader::from_string(
                         "  {\n"
                         "    \"id\": \"test_line_spell\",\n"
                         "    \"name\": { \"str\": \"Test Line Spell\" },\n"
                         "    \"description\": \"Spews a line of magic\",\n"
                         "    \"valid_targets\": [ \"ground\" ],\n"
                         "    \"damage_type\": \"none\",\n"
                         "    \"min_range\": 5,\n"
                         "    \"max_range\": 5,\n"
                         "    \"effect\": \"attack\",\n"
                         "    \"shape\": \"line\","
                         "    \"min_aoe\": 0,\n"
                         "    \"max_aoe\": 0,\n"
                         "    \"flags\": [ \"VERBAL\", \"NO_HANDS\", \"NO_LEGS\" ]\n"
                         "  }\n" );

    spell_type::load_spell( obj, "" );

    spell sp( spell_test_line_spell );

    // set up Character to test with, only need position
    npc &c = spawn_npc( point_bub_ms::zero, "test_talker" );
    clear_character( c );
    c.setpos( here, tripoint_bub_ms::zero );

    // target point 5 tiles east of zero
    tripoint_bub_ms target = c.pos_bub() + tripoint_rel_ms::east * 5;

    // Ensure that AOE=0 spell covers the 5 tiles along vector towards target
    SECTION( "aoe=0" ) {
        const std::set<tripoint_bub_ms> reference( {
            c.pos_bub( here ) + tripoint_rel_ms::east * 1,
            c.pos_bub( here ) + tripoint_rel_ms::east * 2,
            c.pos_bub( here ) + tripoint_rel_ms::east * 3,
            c.pos_bub( here ) + tripoint_rel_ms::east * 4,
            c.pos_bub( here ) + tripoint_rel_ms::east * 5,
        } );

        std::set<tripoint_bub_ms> targets = calculate_spell_effect_area( sp, target, c );

        CHECK( reference == targets );
    }
}

TEST_CASE( "remove_field_fd_fatigue", "[magic]" )
{
    // Test relies on lighting conditions, so ensure we control the level of
    // daylight.
    set_time( calendar::turn_zero );
    clear_map_without_vision();

    map &m = get_map();
    spell sp( spell_AO_CLOSE_TEAR );

    avatar &dummy = get_avatar();
    clear_avatar();
    tripoint_abs_ms player_initial_pos = dummy.pos_abs();

    const auto setup_and_remove_fields = [&]( const bool & with_light ) {
        CAPTURE( with_light );
        CHECK( dummy.pos_abs() == player_initial_pos );

        // create fd_fatigue of each intensity near player
        tripoint_abs_ms p1 = player_initial_pos + tripoint::east * 10;
        tripoint_abs_ms p2 = player_initial_pos + tripoint::east * 11;
        tripoint_abs_ms p3 = player_initial_pos + tripoint::east * 12;
        tripoint_abs_ms p4 = player_initial_pos + tripoint::east * 13;
        m.add_field( m.get_bub( p1 ), fd_fatigue, 1, 1_hours );
        m.add_field( m.get_bub( p2 ), fd_fatigue, 2, 1_hours );
        m.add_field( m.get_bub( p3 ), fd_fatigue, 3, 1_hours );
        m.add_field( m.get_bub( p4 ), fd_fatigue, 3, 1_hours );

        if( with_light ) {
            player_add_headlamp();
        }

        m.invalidate_visibility_cache();
        m.update_visibility_cache( 0 );
        m.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( m,  0 );
        ccb::domains::character::recalc_sight_limits( dummy );

        CHECK( m.get_abs( dummy.pos_bub() ) == player_initial_pos );
        CHECK( count_fields_near( p1, fd_fatigue ) == std::set<tripoint_abs_ms> { p1, p2, p3, p4 } );

        spell_effect::remove_field( sp, dummy, m.get_bub( player_initial_pos ) );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );

        CHECK( m.get_abs( dummy.pos_bub() ) == player_initial_pos );
        CHECK( count_fields_near( p1, fd_fatigue ) == std::set<tripoint_abs_ms> { p2, p3, p4 } );

        spell_effect::remove_field( sp, dummy, m.get_bub( player_initial_pos ) );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );

        CHECK( m.get_abs( dummy.pos_bub() ) == player_initial_pos );
        CHECK( count_fields_near( p1, fd_fatigue ) == std::set<tripoint_abs_ms> { p3, p4 } );

        spell_effect::remove_field( sp, dummy, m.get_bub( player_initial_pos ) );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );
        calendar::turn += 1_turns;
        ccb::domains::maps::process_fields( m );

        CHECK( count_fields_near( p1, fd_fatigue ) == std::set<tripoint_abs_ms> { p4 } );
    };

    setup_and_remove_fields( true );

    std::string odd_ripple_msg;
    std::string swirling_air_msg;
    std::string tear_in_reality_msg;

    const auto capture_removal_messages = [ &odd_ripple_msg, &swirling_air_msg,
                     &tear_in_reality_msg ]() {
        odd_ripple_msg = "";
        swirling_air_msg = "";
        tear_in_reality_msg = "";

        std::vector<std::pair<std::string, std::string>> msgs = Messages::recent_messages(
                    Messages::size() );

        for( std::pair<std::string, std::string> msg_pair : msgs ) {
            std::string msg = std::get<1>( msg_pair );

            if( msg.find( "odd ripple" ) != std::string::npos ) {
                odd_ripple_msg = msg;
            } else if( msg.find( "swirling air" ) != std::string::npos ) {
                swirling_air_msg = msg;
            } else if( msg.find( "tear in reality" ) != std::string::npos ) {
                tear_in_reality_msg = msg;
            }
        }
    };

    CAPTURE( calendar::turn );

    capture_removal_messages();

    CHECK( odd_ripple_msg == "The odd ripple fades.  You feel strange." );
    CHECK( swirling_air_msg == "The swirling air dissipates.  You feel strange." );
    CHECK( tear_in_reality_msg ==
           "The tear in reality pulls you in as it closes and ejects you violently!" );

    // check that the player got teleported
    CHECK( dummy.pos_abs() != player_initial_pos );

    // remove 3 fields again but without lighting this time
    clear_avatar();
    clear_map_without_vision();
    Messages::clear_messages();

    player_initial_pos = dummy.pos_abs();
    setup_and_remove_fields( false );
    capture_removal_messages();

    CHECK( odd_ripple_msg.empty() );
    CHECK( swirling_air_msg.empty() );
    CHECK( tear_in_reality_msg ==
           "A nearby tear in reality pulls you in as it closes and ejects you violently!" );
}

TEST_CASE( "debug_menu_spell_description_evaluates_max_level_on_target_character",
           "[magic][debug_menu]" )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    namespace platform = cata::lua_platform;
    clear_avatar();
    avatar &you = get_avatar();

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
                "debug_menu_spell_max_level_test", 1, lua );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    const on_out_of_scope clear_runtimes( []() {
        platform::clear_active_runtimes();
    } );
    owner->world_is_ready = true;
    lua["ccb"] = ccb;
    const sol::protected_function_result reg = lua.safe_script( R"(
        ccb.runtime.handler("test_debug_vita_max_level", function(payload)
            assert(payload and payload.has_speaker and payload.speaker)
            local snap = ccb.services.characters.snapshot(payload.speaker)
            assert(snap.ok and snap.value ~= nil)
            return 5
        end)
    )", sol::script_pass_on_error );
    REQUIRE( reg.valid() );

    JsonObject obj = json_loader::from_string(
                         "  {\n"
                         "    \"id\": \"test_debug_body_scaled_spell\",\n"
                         "    \"name\": { \"str\": \"Test Body Scaled Spell\" },\n"
                         "    \"description\": \"Scales max_level from character snapshot.\",\n"
                         "    \"valid_targets\": [ \"hostile\" ],\n"
                         "    \"effect\": \"attack\",\n"
                         "    \"shape\": \"blast\",\n"
                         "    \"damage_type\": \"pure\",\n"
                         "    \"max_level\": 0,\n"
                         "    \"//ccb_lua_spell\": { \"stats\": { \"max_level\": \"test_debug_vita_max_level\" } },\n"
                         "    \"min_damage\": 4,\n"
                         "    \"max_damage\": 24,\n"
                         "    \"damage_increment\": 4,\n"
                         "    \"min_range\": 2,\n"
                         "    \"max_range\": 12,\n"
                         "    \"range_increment\": 2\n"
                         "  }\n" );
    spell_type::load_spell( obj, "debug_menu_spell_max_level_test" );

    const spell_id sp_id( "test_debug_body_scaled_spell" );
    REQUIRE( sp_id.is_valid() );
    std::tuple<spell_type, int, std::string> spl_data{ sp_id.obj(), 3, std::string{} };

    const std::string captured = capture_debugmsg_during( [&]() {
        debug_menu::spell_description( spl_data, 80, you );
    } );
    CHECK( captured.empty() );
    CHECK( std::get<2>( spl_data ).find( "3 / 5" ) != std::string::npos );
    CHECK( std::get<2>( spl_data ).find( "Range: 8" ) != std::string::npos );
#endif
}
