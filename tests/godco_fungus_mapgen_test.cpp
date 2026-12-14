#include <functional>
#include <limits>
#include <optional>
#include <string>

#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "scripting/lua_platform/loader/static_writers.h"
#include "scripting/lua_platform/lua_platform_content_text.h"

static const furn_str_id furn_f_thistle( "f_thistle" );
static const ter_str_id ter_t_grass( "t_grass" );

TEST_CASE( "godco_fungus_mission_clears_preexisting_weeds", "[mapgen][mission]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms target( 21, 21, 0 );
    const tripoint_bub_ms outside( 30, 30, 0 );
    here.ter_set( target, ter_t_grass );
    here.furn_set( target, furn_f_thistle );
    here.furn_set( outside, furn_f_thistle );
    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::package );
    sol::table ccb_mod = lua.create_table();
    sol::table content = lua.create_table();
    cata::lua_platform::detail::install_content_text( content );
    cata::lua_platform::loader_detail::install_static_dialogue_actions( lua, content, "dda" );
    std::optional<JsonValue> layout_json;
    content.set_function( "define_mission", [&layout_json]( const sol::table & options ) {
        if( options.get_or( "id", std::string() ) != "MISSION_GODCO_GREENWOOD_1" ) {
            return;
        }
        const sol::table start = options.get<sol::table>( "start" );
        const sol::table updates = start.get<sol::table>( "map_updates" );
        const sol::table first_update = updates.get<sol::table>( 1 );
        const sol::table layout = first_update.get<sol::table>( "layout" );
        cata::lua_platform::loader_detail::native_flex_writer writer;
        writer.start_object();
        cata::lua_platform::loader_detail::write_static_mapgen_layout_fields(
            writer, layout, std::numeric_limits<std::size_t>::max() );
        writer.end_object();
        layout_json.emplace( writer.finish() );
    } );
    ccb_mod["content"] = content;
    lua["package"]["loaded"]["ccb"] = ccb_mod;
    const cata_path missions_path =
        PATH_INFO::datadir_path() / "json/npcs/godco/godco_missions.data.lua";
    const sol::protected_function_result loaded = lua.safe_script_file(
                missions_path.generic_u8string(), sol::script_pass_on_error );
    if( !loaded.valid() ) {
        const sol::error err = loaded;
        FAIL_CHECK( err.what() );
    }
    REQUIRE( loaded.valid() );
    REQUIRE( layout_json.has_value() );
    update_mapgen_function_json generator(
        layout_json->get_object(), "godco fungus mission" );
    generator.setup();
    generator.finalize_parameters();
    mapgendata md( here, mapgendata::dummy_settings );
    const std::string diagnostics = capture_debugmsg_during( [&generator, &md]() {
        CHECK( generator.update_map( md ).success() );
    } );
    CHECK( diagnostics.empty() );
    CHECK( here.furn( target ) != furn_f_thistle );
    CHECK( here.furn( outside ) == furn_f_thistle );
}

