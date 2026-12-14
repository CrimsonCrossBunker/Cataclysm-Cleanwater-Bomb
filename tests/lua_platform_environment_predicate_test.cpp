#include "lua_platform_environment_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/game/worldfactory.h"
#include "domains/map/field.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"
#if defined(LOCALIZE)
    #include "domains/systems/translation_manager.h"
    #include "domains/systems/translations.h"
#endif

#include <array>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

static const field_type_str_id field_fd_web( "fd_web" );
static const mod_id MOD_INFORMATION_aftershock( "aftershock" );
static const mod_id MOD_INFORMATION_ccb( "ccb" );
static const mod_id MOD_INFORMATION_dda( "dda" );
static const ter_str_id ter_t_floor( "t_floor" );

TEST_CASE( "lua_platform_environment_strings_match_native_predicates",
           "[lua][platform][environment_predicate][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    restore_on_out_of_scope restore_turn( calendar::turn );
    restore_on_out_of_scope restore_weather( get_weather().weather_id );
    const bool old_eternal = calendar::eternal_season();
    sol::state lua;
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_strings", 4902, lua );
    on_out_of_scope cleanup( [old_eternal]() {
        clear_active_runtimes();
        calendar::set_eternal_season( old_eternal );
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    const std::array<std::string, 4> season_ids = { "spring", "summer", "autumn", "winter" };
    sol::protected_function season_query = lua.load(
            "return services.time_snapshot().season_id == wanted" );
    for( const bool eternal : {
             false, true
         } ) {
        calendar::set_eternal_season( eternal );
        for( int season = 0; season <= 8; ++season ) {
            for( const time_duration offset : {
                     -1_turns, 0_turns, 1_turns
                 } ) {
                if( season == 0 && offset < 0_turns ) {
                    continue;
                }
                calendar::turn = calendar::turn_zero + calendar::season_length() * season + offset;
                for( const std::string wanted : {
                         "spring", "summer", "autumn", "winter", "", "unknown"
                     } ) {
                    CAPTURE( eternal, season, to_turns<int>( offset ), wanted );
                    lua["wanted"] = wanted;
                    const bool expected = season_ids[season_of_year( calendar::turn )] == wanted;
                    const sol::protected_function_result actual = season_query();
                    REQUIRE( actual.valid() );
                    CHECK( actual.get<bool>() == expected );
                }
            }
        }
    }

    sol::protected_function weather_query = lua.load(
            "return services.weather.current().weather.value == wanted" );
    std::vector<std::string> weather_ids;
    weather_ids.reserve( weather_types::get_all().size() );
    for( const weather_type &definition : weather_types::get_all() ) {
        weather_ids.push_back( definition.id.str() );
    }
    REQUIRE_FALSE( weather_ids.empty() );
    std::vector<std::string> wanted_ids = weather_ids;
    wanted_ids.emplace_back( "" );
    wanted_ids.emplace_back( "unknown" );
    for( const std::string &current : weather_ids ) {
        get_weather().weather_id = weather_type_id( current );
        for( const std::string &wanted : wanted_ids ) {
            CAPTURE( current, wanted );
            lua["wanted"] = wanted;
            const bool expected = get_weather().weather_id.str() == wanted;
            const sol::protected_function_result actual = weather_query();
            REQUIRE( actual.valid() );
            CHECK( actual.get<bool>() == expected );
        }
    }

    const std::string &translated_season_source =
        season_ids[season_of_year( calendar::turn )];
    lua["wanted"] = translated_season_source;
    sol::protected_function translated_season_query = lua.load(
            "return services.time_snapshot().season_id == services.translate(wanted)" );
    const sol::protected_function_result translated_season_result = translated_season_query();
    REQUIRE( translated_season_result.valid() );
    CHECK( translated_season_result.get<bool>() ==
           ( season_ids[season_of_year( calendar::turn )] ==
             to_translation( translated_season_source ).translated() ) );

    const std::string translated_weather_source = weather_ids.front();
    get_weather().weather_id = weather_type_id( translated_weather_source );
    lua["wanted"] = translated_weather_source;
    sol::protected_function translated_weather_query = lua.load(
            "return services.weather.current().weather.value == services.translate(wanted)" );
    const sol::protected_function_result translated_weather_result = translated_weather_query();
    REQUIRE( translated_weather_result.valid() );
    CHECK( translated_weather_result.get<bool>() ==
           ( get_weather().weather_id.str() ==
             to_translation( translated_weather_source ).translated() ) );

#if defined(LOCALIZE)
    TranslationManager &translation_manager = TranslationManager::GetInstance();
    const std::string old_language = translation_manager.GetCurrentLanguage();
    const std::string intermediate_language = old_language == "en" ? "ru" : "en";
    on_out_of_scope restore_language( [&old_language, &intermediate_language]() {
        set_language( intermediate_language );
        set_language( old_language );
    } );
    set_language( "ru" );
    translation_manager.LoadDocuments( {
        "./data/mods/TEST_DATA/lang/mo/ru/LC_MESSAGES/TEST_DATA.mo"
    } );

    calendar::set_eternal_season( true );
    restore_on_out_of_scope restore_initial_season( calendar::initial_season );
    calendar::initial_season = SPRING;
    calendar::turn = calendar::turn_zero;
    REQUIRE( season_of_year( calendar::turn ) == SPRING );
    const std::string localized_spring_source = "__ccb_test_environment_spring__";
    lua["wanted"] = localized_spring_source;
    const sol::protected_function_result translated_spring = translated_season_query();
    REQUIRE( translated_spring.valid() );
    sol::protected_function translate_query = lua.load( "return services.translate(wanted)" );
    const sol::protected_function_result translated_spring_text = translate_query();
    REQUIRE( translated_spring_text.valid() );
    const std::string translated_spring_value = translated_spring_text.get<std::string>();
    CHECK( translated_spring_value == "spring" );
    CHECK( translated_spring_value != localized_spring_source );
    CHECK( to_translation( localized_spring_source ).translated() == "spring" );
    CHECK( translated_spring.get<bool>() );
#endif

    map &here = get_map();
    const tripoint_abs_ms origin = get_avatar().pos_abs();
    const tripoint_abs_ms outside_position = origin + tripoint_rel_ms(
            here.getmapsize() * SEEX, 0, 0 );
    const tripoint_bub_ms outside_bubble = here.get_bub( outside_position );
    REQUIRE_FALSE( here.inbounds( outside_bubble ) );
    lua["outside_position"] = script_tripoint_coord::from_native(
                                  coords::origin::abs, coords::scale::map_square,
                                  outside_position.raw() );
    const sol::protected_function outside_query = lua.load(
            "return services.gameplay.environment.is_outside(outside_position)" );
    const sol::protected_function_result outside_result = outside_query();
    REQUIRE( outside_result.valid() );
    CHECK( outside_result.get<bool>() == here.is_outside( outside_bubble ) );

    const sol::protected_function character_snapshot_query = lua.load(
            "local snapshot = services.characters.snapshot(services.characters.avatar()); "
            "return snapshot.ok and snapshot.value.environment.outside" );
    const sol::protected_function_result character_snapshot_result =
        character_snapshot_query();
    REQUIRE( character_snapshot_result.valid() );
    CHECK( character_snapshot_result.get<bool>() == is_creature_outside( get_avatar() ) );

    const sol::protected_function creature_snapshot_query = lua.load(
            "local snapshot = services.creatures.snapshot(services.characters.avatar()); "
            "return snapshot.ok and snapshot.value.outside" );
    const sol::protected_function_result creature_snapshot_result =
        creature_snapshot_query();
    REQUIRE( creature_snapshot_result.valid() );
    CHECK( creature_snapshot_result.get<bool>() == is_creature_outside( get_avatar() ) );
}

TEST_CASE( "lua_platform_environment_line_of_sight_matches_map_semantics",
           "[lua][platform][environment_predicate][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    clear_map_without_vision();
    sol::state lua;
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "environment_line_of_sight", 4903, lua );
    on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    map &here = get_map();
    const int map_width = here.getmapsize() * SEEX;
    const tripoint_bub_ms from( map_width / 2, map_width / 2, 0 );
    const tripoint_bub_ms range_from = from;
    const tripoint_bub_ms range_middle = from + tripoint_rel_ms( 1, 0, 0 );
    const tripoint_bub_ms range_to = from + tripoint_rel_ms( 2, 0, 0 );
    const tripoint_bub_ms field_from = from + tripoint_rel_ms( 0, 2, 0 );
    const tripoint_bub_ms field_middle = from + tripoint_rel_ms( 0, 3, 0 );
    const tripoint_bub_ms field_to = from + tripoint_rel_ms( 0, 4, 0 );
    for( const tripoint_bub_ms &position : {
             range_from, range_middle, range_to,
             field_from, field_middle, field_to
         } ) {
        REQUIRE( here.inbounds( position ) );
        here.ter_set( position, ter_t_floor );
    }
    REQUIRE( here.add_field( field_middle, field_fd_web.id(), 3, 0_turns, false ) );
    ccb::domains::maps::build_map_cache( here, 0, false );

    auto set_positions = [&]( const tripoint_bub_ms & source,
    const tripoint_bub_ms & target ) {
        lua["from"] = script_tripoint_coord::from_native(
                          coords::origin::abs, coords::scale::map_square,
                          here.get_abs( source ).raw() );
        lua["to"] = script_tripoint_coord::from_native(
                        coords::origin::abs, coords::scale::map_square,
                        here.get_abs( target ).raw() );
    };
    set_positions( field_from, field_to );
    lua["range"] = 2.0;
    const sol::protected_function default_fields_query = lua.load(
            "return services.gameplay.environment.line_of_sight(from, to, range)" );
    const sol::protected_function_result with_fields = default_fields_query();
    REQUIRE( with_fields.valid() );
    CHECK_FALSE( here.sees( field_from, field_to, 2 ) );
    CHECK( with_fields.get<bool>() == here.sees( field_from, field_to, 2 ) );

    const sol::protected_function no_fields_query = lua.load(
            "return services.gameplay.environment.line_of_sight(from, to, range, false)" );
    const sol::protected_function_result without_fields = no_fields_query();
    REQUIRE( without_fields.valid() );
    CHECK( here.sees( field_from, field_to, 2, false ) );
    CHECK( without_fields.get<bool>() == here.sees( field_from, field_to, 2, false ) );

    set_positions( range_from, range_to );
    for( const double range : std::array<double, 6> {
    -1.9, -0.9, 1.9, 2.9,
    static_cast<double>( std::numeric_limits<int>::lowest() ),
    static_cast<double>( std::numeric_limits<int>::max() )
} ) {
        CAPTURE( range );
        lua["range"] = range;
        const sol::protected_function_result actual = no_fields_query();
        REQUIRE( actual.valid() );
        CHECK( actual.get<bool>() == here.sees(
                   range_from, range_to, static_cast<int>( range ), false ) );
    }
    for( const double invalid_range : std::array<double, 5> {
    static_cast<double>( std::numeric_limits<int>::lowest() ) - 1.0,
    static_cast<double>( std::numeric_limits<int>::max() ) + 1.0,
    std::numeric_limits<double>::max(),
    std::numeric_limits<double>::infinity(),
    std::numeric_limits<double>::quiet_NaN()
} ) {
        CAPTURE( invalid_range );
        lua["range"] = invalid_range;
        CHECK_FALSE( no_fields_query().valid() );
    }

    const tripoint_bub_ms edge_target( map_width - 1, range_from.y(), range_from.z() );
    const tripoint_bub_ms outside_source( map_width, range_from.y(), range_from.z() );
    REQUIRE( here.inbounds( edge_target ) );
    REQUIRE_FALSE( here.inbounds( outside_source ) );
    set_positions( outside_source, edge_target );
    lua["range"] = 1.0;
    const sol::protected_function_result outside_source_result = default_fields_query();
    REQUIRE( outside_source_result.valid() );
    CHECK( outside_source_result.get<bool>() == here.sees( outside_source, edge_target, 1 ) );

    set_positions( edge_target, outside_source );
    const sol::protected_function_result outside_target_result = default_fields_query();
    REQUIRE( outside_target_result.valid() );
    CHECK_FALSE( outside_target_result.get<bool>() );
    CHECK( outside_target_result.get<bool>() == here.sees( edge_target, outside_source, 1 ) );
}

TEST_CASE( "lua_platform_mod_world_query_matches_native_alias_predicate",
           "[lua][platform][mods][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    REQUIRE( world_generator != nullptr );
    WORLD *old_world = world_generator->current_world;
    WORLD isolated_world( "mod_active_order_semantics" );
    sol::state lua;
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "runtime_only_mod", 4904, lua );
    on_out_of_scope cleanup( [old_world]() {
        clear_active_runtimes();
        world_generator->current_world = old_world;
        g->runtime().set_current_world( old_world );
    } );
    world_generator->current_world = &isolated_world;
    g->runtime().set_current_world( &isolated_world );
    isolated_world.active_mod_order = { MOD_INFORMATION_dda, MOD_INFORMATION_aftershock };
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    runtime_world_ready( true );
    lua["services"] = ccb["services"];

    const sol::protected_function world_query = lua.load(
            "return services.gameplay.mods.is_active_in_world(mod_id)" );
    const std::array<std::pair<std::string, bool>, 5> legacy_world_cases = {{
            { "ccb", true },
            { "dda", true },
            { "aftershock", true },
            { "runtime_only_mod", false },
            { "missing_mod", false },
        }
    };
    for( const auto &test_case : legacy_world_cases ) {
        const std::string &id = test_case.first;
        CAPTURE( id );
        lua["mod_id"] = id;
        const sol::protected_function_result actual = world_query();
        REQUIRE( actual.valid() );
        const bool native = mod_id_is_in_active_order(
                                mod_id( id ), isolated_world.active_mod_order );
        CHECK( actual.get<bool>() == native );
        CHECK( actual.get<bool>() == test_case.second );
    }

    isolated_world.active_mod_order = { MOD_INFORMATION_ccb };
    lua["mod_id"] = "dda";
    const sol::protected_function_result requested_alias = world_query();
    REQUIRE( requested_alias.valid() );
    CHECK( requested_alias.get<bool>() ==
           mod_id_is_in_active_order( mod_id( "dda" ), isolated_world.active_mod_order ) );
    CHECK( requested_alias.get<bool>() );

    lua["mod_id"] = "runtime_only_mod";
    const sol::protected_function loaded_query = lua.load(
            "return services.gameplay.mods.is_loaded(mod_id)" );
    const sol::protected_function_result runtime_loaded = loaded_query();
    REQUIRE( runtime_loaded.valid() );
    CHECK( runtime_loaded.get<bool>() );
    const sol::protected_function_result runtime_world_only = world_query();
    REQUIRE( runtime_world_only.valid() );
    CHECK_FALSE( runtime_world_only.get<bool>() );
}

#endif // CATA_ENABLE_LUA_PLATFORM
