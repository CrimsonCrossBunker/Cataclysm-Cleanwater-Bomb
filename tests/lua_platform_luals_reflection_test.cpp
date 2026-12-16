#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

extern "C" {
#include <lua.h>
}

#include "cata_catch.h"
#include "domains/systems/path_info.h"
#include "scripting/lua_platform/loader/loader_internal.h"
#include "scripting/lua_platform/lua_platform_canvas.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace
{

struct luals_class_info {
    std::string base;
    std::map<std::string, std::string> fields;
    std::set<std::string> methods;
};

struct luals_surface {
    std::map<std::string, luals_class_info> classes;
    std::map<std::string, std::set<std::string>> table_functions;
    int return_ccb_count = 0;
    std::vector<std::string> trailing_after_return;
};

struct live_vm_surface {
    std::map<std::string, std::set<std::string>> table_functions;
    std::map<std::string, std::set<std::string>> usertypes;
};

bool is_ident_start( const char ch )
{
    return ( ch >= 'A' && ch <= 'Z' ) || ( ch >= 'a' && ch <= 'z' ) || ch == '_';
}

bool is_ident_char( const char ch )
{
    return is_ident_start( ch ) || ( ch >= '0' && ch <= '9' );
}

std::string_view trim_sv( std::string_view sv )
{
    while( !sv.empty() && ( sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' ) ) {
        sv.remove_prefix( 1 );
    }
    while( !sv.empty() && ( sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' ) ) {
        sv.remove_suffix( 1 );
    }
    return sv;
}

std::string_view read_ident( std::string_view &sv )
{
    if( sv.empty() || !is_ident_start( sv.front() ) ) {
        return {};
    }
    std::size_t len = 1;
    while( len < sv.size() && is_ident_char( sv[len] ) ) {
        ++len;
    }
    const std::string_view out = sv.substr( 0, len );
    sv.remove_prefix( len );
    return out;
}

bool is_value_leaf_class( const std::string &name )
{
    return name == "GameHandle" || name == "GameId" || name == "GameEnum" ||
           name == "PointCoord" || name == "TripointCoord" ||
           name == "TimeDuration" || name == "TimePoint" ||
           name == "ModDefinition";
}

bool is_sol_meta_key( const std::string_view key )
{
    return key.size() >= 2 && key[0] == '_' && key[1] == '_';
}

bool is_ignored_usertype_key( const std::string_view key )
{
    return is_sol_meta_key( key ) || key == "new" || key == "next";
}

std::filesystem::path find_declarations_path()
{
    const std::filesystem::path rel = std::filesystem::u8path( "lua/types/ccb_platform_v1.d.lua" );
    const std::filesystem::path datadir = PATH_INFO::datadir_path().get_unrelative_path();
    std::vector<std::filesystem::path> candidates;
    if( !datadir.empty() ) {
        candidates.push_back( datadir / rel );
    }
    candidates.push_back( std::filesystem::u8path( "data/lua/types/ccb_platform_v1.d.lua" ) );
    candidates.push_back( std::filesystem::u8path( "../data/lua/types/ccb_platform_v1.d.lua" ) );
    for( const std::filesystem::path &candidate : candidates ) {
        std::error_code ec;
        if( std::filesystem::is_regular_file( candidate, ec ) && !ec ) {
            return candidate;
        }
    }
    return {};
}

void resolve_luals_members(
    const std::map<std::string, luals_class_info> &classes,
    const std::string &class_name,
    std::map<std::string, std::string> &fields,
    std::set<std::string> &methods )
{
    std::vector<std::string> chain;
    std::set<std::string> seen;
    std::string cursor = class_name;
    while( !cursor.empty() && seen.insert( cursor ).second ) {
        const auto it = classes.find( cursor );
        if( it == classes.end() ) {
            break;
        }
        chain.push_back( cursor );
        cursor = it->second.base;
    }
    for( auto rit = chain.rbegin(); rit != chain.rend(); ++rit ) {
        const luals_class_info &info = classes.at( *rit );
        for( const auto &[fname, ftype] : info.fields ) {
            fields[fname] = ftype;
        }
        methods.insert( info.methods.begin(), info.methods.end() );
    }
}

std::string first_type_token( const std::string &ftype_full )
{
    const std::size_t space = ftype_full.find_first_of( " \t" );
    std::string token = space == std::string::npos ? ftype_full : ftype_full.substr( 0, space );
    if( !token.empty() && token.back() == '?' ) {
        token.pop_back();
    }
    return token;
}

bool is_luals_subtable_class(
    const std::map<std::string, luals_class_info> &classes,
    const std::string &class_name )
{
    if( classes.find( class_name ) == classes.end() || is_value_leaf_class( class_name ) ) {
        return false;
    }
    std::map<std::string, std::string> fields;
    std::set<std::string> methods;
    resolve_luals_members( classes, class_name, fields, methods );
    if( !methods.empty() ) {
        return true;
    }
    for( const auto &[unused_name, ftype_full] : fields ) {
        static_cast<void>( unused_name );
        const std::string token = first_type_token( ftype_full );
        if( token.rfind( "fun(", 0 ) == 0 || classes.find( token ) != classes.end() ) {
            return true;
        }
    }
    return false;
}

void walk_luals_tree(
    const std::map<std::string, luals_class_info> &classes,
    const std::string &prefix,
    const std::string &class_name,
    const int depth,
    std::map<std::string, std::set<std::string>> &table_functions )
{
    if( depth > 6 || classes.find( class_name ) == classes.end() ) {
        return;
    }
    std::map<std::string, std::string> fields;
    std::set<std::string> methods;
    resolve_luals_members( classes, class_name, fields, methods );
    std::set<std::string> &funcs = table_functions[prefix];
    funcs.insert( methods.begin(), methods.end() );
    for( const auto &[fname, ftype_full] : fields ) {
        const std::string token = first_type_token( ftype_full );
        if( token.rfind( "fun(", 0 ) == 0 ) {
            funcs.insert( fname );
        } else if( is_luals_subtable_class( classes, token ) ) {
            walk_luals_tree( classes, prefix + "." + fname, token, depth + 1, table_functions );
        }
    }
}

void parse_luals_line(
    const std::string_view raw_line,
    std::string &current_class,
    bool &seen_return_ccb,
    luals_surface &surface )
{
    const std::string_view trimmed = trim_sv( raw_line );
    if( seen_return_ccb ) {
        if( !trimmed.empty() &&
            ( trimmed.rfind( "---@", 0 ) == 0 || trimmed.rfind( "--", 0 ) != 0 ) ) {
            surface.trailing_after_return.emplace_back( trimmed );
        }
        return;
    }
    if( trimmed == "return ccb" ) {
        ++surface.return_ccb_count;
        seen_return_ccb = true;
        return;
    }
    if( raw_line.rfind( "---@class ", 0 ) == 0 ) {
        std::string_view rest = trim_sv( raw_line.substr( 10 ) );
        const std::string_view cname = read_ident( rest );
        if( cname.empty() ) {
            return;
        }
        current_class = std::string( cname );
        luals_class_info &info = surface.classes[current_class];
        rest = trim_sv( rest );
        if( !rest.empty() && rest.front() == ':' ) {
            rest = trim_sv( rest.substr( 1 ) );
            const std::string_view base = read_ident( rest );
            if( !base.empty() && info.base.empty() ) {
                info.base = std::string( base );
            }
        }
        return;
    }
    if( raw_line.rfind( "---@field ", 0 ) == 0 && !current_class.empty() ) {
        std::string_view rest = trim_sv( raw_line.substr( 10 ) );
        const std::string_view fname = read_ident( rest );
        if( fname.empty() ) {
            return;
        }
        if( !rest.empty() && rest.front() == '?' ) {
            rest.remove_prefix( 1 );
        }
        const std::string_view ftype = trim_sv( rest );
        if( !ftype.empty() ) {
            surface.classes[current_class].fields[std::string( fname )] = std::string( ftype );
        }
        return;
    }
    if( raw_line.rfind( "function ", 0 ) == 0 ) {
        std::string_view rest = trim_sv( raw_line.substr( 9 ) );
        const std::string_view owner = read_ident( rest );
        if( owner.empty() || rest.empty() || ( rest.front() != '.' && rest.front() != ':' ) ) {
            return;
        }
        rest.remove_prefix( 1 );
        const std::string_view method = read_ident( rest );
        if( !method.empty() ) {
            surface.classes[std::string( owner )].methods.emplace( method );
        }
    }
}

luals_surface parse_luals_file( const std::filesystem::path &path )
{
    std::ifstream input( path, std::ios::binary );
    REQUIRE( input.is_open() );
    luals_surface surface;
    std::string line;
    std::string current_class;
    bool seen_return_ccb = false;
    while( std::getline( input, line ) ) {
        parse_luals_line( line, current_class, seen_return_ccb, surface );
    }
    walk_luals_tree( surface.classes, "ccb", "CcbPlatformV1", 0, surface.table_functions );
    return surface;
}

sol::u_detail::usertype_storage_base *get_table_usertype_storage(
    lua_State *const L, const int table_index )
{
    const int abs_idx = lua_absindex( L, table_index );
    if( lua_type( L, abs_idx ) != LUA_TTABLE ) {
        return nullptr;
    }
    auto read_storage_field = [L]( const int tbl_idx ) -> sol::u_detail::usertype_storage_base * {
        sol::stack::get_field<false, true>( L, sol::meta_function::storage, tbl_idx );
        sol::u_detail::usertype_storage_base *found = nullptr;
        if( lua_type( L, -1 ) == LUA_TLIGHTUSERDATA ) {
            found = static_cast<sol::u_detail::usertype_storage_base *>(
                        lua_touserdata( L, -1 ) );
        }
        lua_pop( L, 1 );
        return found;
    };
    sol::u_detail::usertype_storage_base *storage = read_storage_field( abs_idx );
    if( storage == nullptr && lua_getmetatable( L, abs_idx ) != 0 ) {
        if( lua_type( L, -1 ) == LUA_TTABLE ) {
            storage = read_storage_field( lua_gettop( L ) );
        }
        lua_pop( L, 1 );
    }
    return storage;
}

void collect_storage_members(
    const sol::u_detail::usertype_storage_base &storage,
    std::set<std::string> &members )
{
    for( const auto &entry : storage.string_keys ) {
        const std::string_view key( entry.first.data(), entry.first.size() );
        if( !is_ignored_usertype_key( key ) ) {
            members.emplace( key );
        }
    }
}

template<typename T>
void collect_hidden_usertype(
    lua_State *const L, const std::string &lua_name, live_vm_surface &surface )
{
    const int saved_top = lua_gettop( L );
    auto maybe_storage = sol::u_detail::maybe_get_usertype_storage<T>( L );
    if( maybe_storage ) {
        collect_storage_members( *maybe_storage, surface.usertypes[lua_name] );
    }
    lua_settop( L, saved_top );
}

void walk_live_table(
    lua_State *const L,
    const sol::table &tbl,
    const std::string &prefix,
    const int depth,
    live_vm_surface &surface )
{
    if( depth > 6 ) {
        return;
    }
    std::vector<std::pair<std::string, sol::table>> subtables;
    for( const auto &pair : tbl ) {
        if( pair.first.get_type() != sol::type::string ) {
            continue;
        }
        const std::string key = pair.first.as<std::string>();
        if( is_sol_meta_key( key ) ) {
            continue;
        }
        if( pair.second.get_type() == sol::type::function ) {
            surface.table_functions[prefix].insert( key );
            continue;
        }
        if( pair.second.get_type() != sol::type::table ) {
            continue;
        }
        const sol::table child = pair.second.as<sol::table>();
        child.push( L );
        sol::u_detail::usertype_storage_base *const storage =
            get_table_usertype_storage( L, -1 );
        lua_pop( L, 1 );
        if( storage != nullptr ) {
            collect_storage_members( *storage, surface.usertypes[key] );
        } else {
            subtables.emplace_back( prefix + "." + key, child );
        }
    }
    for( const auto &[child_prefix, child_table] : subtables ) {
        walk_live_table( L, child_table, child_prefix, depth + 1, surface );
    }
}

void collect_global_usertypes( lua_State *const L, const sol::table &globals,
                               live_vm_surface &surface )
{
    for( const auto &pair : globals ) {
        if( pair.first.get_type() != sol::type::string ||
            pair.second.get_type() != sol::type::table ) {
            continue;
        }
        const std::string key = pair.first.as<std::string>();
        if( is_sol_meta_key( key ) ) {
            continue;
        }
        const sol::table candidate = pair.second.as<sol::table>();
        candidate.push( L );
        sol::u_detail::usertype_storage_base *const storage =
            get_table_usertype_storage( L, -1 );
        lua_pop( L, 1 );
        if( storage != nullptr ) {
            collect_storage_members( *storage, surface.usertypes[key] );
        }
    }
}

live_vm_surface collect_live_vm_surface()
{
    namespace platform = cata::lua_platform;
    live_vm_surface surface;
    const std::filesystem::path root = std::filesystem::current_path();

    // 1. Runtime VM (mod_source_type::mod): full runtime/services/dialogue/content/usertypes.
    sol::state runtime_lua;
    std::shared_ptr<platform::runtime> rt =
        platform::make_runtime( "luals-reflection", 1, runtime_lua, root, nullptr );
    const auto selected_mods = std::make_shared<std::set<std::string>>();
    platform::initialize_state(
        runtime_lua, root, rt, selected_mods, platform::mod_source_type::mod, true );
    const sol::protected_function_result rt_req =
        runtime_lua.safe_script( "return require('ccb')" );
    REQUIRE( rt_req.valid() );
    const sol::table rt_ccb = rt_req.get<sol::table>();
    walk_live_table( runtime_lua.lua_state(), rt_ccb, "ccb", 0, surface );
    collect_global_usertypes( runtime_lua.lua_state(), runtime_lua.globals(), surface );
    collect_hidden_usertype<platform::dialogue::context>(
        runtime_lua.lua_state(), "PlatformDialogueContext", surface );
    collect_hidden_usertype<platform::platform_canvas_context>(
        runtime_lua.lua_state(), "PlatformCanvasContext", surface );
    collect_hidden_usertype<platform::mod_definition>(
        runtime_lua.lua_state(), "ModDefinition", surface );

    // 2. Content-load (ordered-data) VM: static content builders & dialogue/widget helpers.
    // Declare captured references before ordered_lua so ordered_lua destroys first.
    const std::string source_id = "luals-reflection";
    const std::set<std::string> empty_mods;
    sol::state ordered_lua;
    platform::initialize_state(
        ordered_lua, root, nullptr, nullptr, platform::mod_source_type::mod, true );
    const sol::protected_function_result ord_req =
        ordered_lua.safe_script( "return require('ccb')" );
    REQUIRE( ord_req.valid() );
    sol::table ordered_ccb = ord_req.get<sol::table>();
    sol::table ordered_content = ordered_ccb["content"];
    platform::loader_detail::install_ordered_data_api(
        ordered_lua, ordered_content, source_id, empty_mods );
    walk_live_table( ordered_lua.lua_state(), ordered_content, "ccb.content", 1, surface );
    collect_global_usertypes( ordered_lua.lua_state(), ordered_lua.globals(), surface );

    return surface;
}

std::string join_sample( const std::vector<std::string> &items, const std::size_t limit = 30 )
{
    std::ostringstream out;
    const std::size_t count = std::min( items.size(), limit );
    for( std::size_t i = 0; i < count; ++i ) {
        if( i > 0 ) {
            out << ", ";
        }
        out << items[i];
    }
    if( items.size() > count ) {
        out << " ... (+" << ( items.size() - count ) << " more)";
    }
    return out.str();
}

} // namespace

TEST_CASE( "lua_platform_luals_reflection_matches_live_vm_and_usertypes",
           "[lua][platform][luals][reflection]" )
{
    const std::filesystem::path decl_path = find_declarations_path();
    REQUIRE_FALSE( decl_path.empty() );

    const luals_surface declared = parse_luals_file( decl_path );
    const live_vm_surface live = collect_live_vm_surface();

    // 1. Zero declarations or statements may appear after `return ccb`.
    CHECK( declared.return_ccb_count == 1 );
    INFO( "Trailing lines after return ccb: " << join_sample( declared.trailing_after_return ) );
    CHECK( declared.trailing_after_return.empty() );

    // 2. 100% of live VM exported functions are declared in ccb_platform_v1.d.lua,
    //    and 0 ghost functions are declared on live ccb.* tables.
    std::vector<std::string> missing_functions;
    std::vector<std::string> ghost_functions;
    std::size_t total_live_functions = 0;
    for( const auto &[path, live_fns] : live.table_functions ) {
        total_live_functions += live_fns.size();
        const auto decl_it = declared.table_functions.find( path );
        for( const std::string &fn : live_fns ) {
            if( decl_it == declared.table_functions.end() ||
                decl_it->second.find( fn ) == decl_it->second.end() ) {
                missing_functions.push_back( path + "." + fn );
            }
        }
    }
    for( const auto &[path, decl_fns] : declared.table_functions ) {
        const auto live_it = live.table_functions.find( path );
        for( const std::string &fn : decl_fns ) {
            if( live_it == live.table_functions.end() ||
                live_it->second.find( fn ) == live_it->second.end() ) {
                ghost_functions.push_back( path + "." + fn );
            }
        }
    }
    CHECK( total_live_functions >= 1390 );
    INFO( "Missing in d.lua (" << missing_functions.size() << "): "
          << join_sample( missing_functions ) );
    CHECK( missing_functions.empty() );
    INFO( "Ghost in d.lua (" << ghost_functions.size() << "): "
          << join_sample( ghost_functions ) );
    CHECK( ghost_functions.empty() );

    // 3. 100% of live registered sol2 usertypes & bound members match d.lua (0 missing, 0 ghost).
    std::vector<std::string> missing_usertypes;
    std::vector<std::string> missing_members;
    std::vector<std::string> ghost_members;
    CHECK( live.usertypes.size() >= 180 );
    for( const auto &[ut_name, live_members] : live.usertypes ) {
        if( declared.classes.find( ut_name ) == declared.classes.end() ) {
            missing_usertypes.push_back( ut_name );
            continue;
        }
        std::map<std::string, std::string> decl_fields;
        std::set<std::string> decl_methods;
        resolve_luals_members( declared.classes, ut_name, decl_fields, decl_methods );
        std::set<std::string> decl_all = decl_methods;
        for( const auto &[fname, unused_type] : decl_fields ) {
            static_cast<void>( unused_type );
            if( !is_sol_meta_key( fname ) ) {
                decl_all.insert( fname );
            }
        }
        for( const std::string &member : live_members ) {
            if( decl_all.find( member ) == decl_all.end() ) {
                missing_members.push_back( ut_name + "." + member );
            }
        }
        for( const std::string &member : decl_all ) {
            if( live_members.find( member ) == live_members.end() ) {
                ghost_members.push_back( ut_name + "." + member );
            }
        }
    }
    INFO( "Missing usertype classes: " << join_sample( missing_usertypes ) );
    CHECK( missing_usertypes.empty() );
    INFO( "Missing usertype members (" << missing_members.size() << "): "
          << join_sample( missing_members ) );
    CHECK( missing_members.empty() );
    INFO( "Ghost usertype members (" << ghost_members.size() << "): "
          << join_sample( ghost_members ) );
    CHECK( ghost_members.empty() );

    // 4. Spot-check key Stage E calibrated surfaces directly against the live VM.
    CHECK( live.table_functions.at( "ccb.services.spawns" ).count( "monster_configured" ) == 1 );
    CHECK( live.table_functions.at( "ccb.services.spawns" ).count( "monster_from_group" ) == 1 );
    CHECK( live.table_functions.at( "ccb.services.spawns" ).count( "hallucination" ) == 1 );
    CHECK( live.table_functions.at( "ccb.services.monsters" ).count( "modify_disposition" ) == 1 );
    CHECK( live.table_functions.at( "ccb.services.monsters" ).count( "set_summon" ) == 1 );
    CHECK( live.usertypes.at( "ZoneToken" ).count( "personal" ) == 1 );
    CHECK( live.usertypes.at( "PointCoord" ).count( "xy" ) == 0 );
    CHECK( live.usertypes.at( "TripointCoord" ).count( "xy" ) == 1 );
    CHECK( live.usertypes.at( "PlatformDialogueContext" )
           .count( "set_interlocutor_variable_string" ) == 1 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
