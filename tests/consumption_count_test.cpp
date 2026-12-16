#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <list>
#include <memory>
#include <string>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/stomach.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/type_id.h"

static const itype_id itype_butter( "butter" );
static const itype_id itype_ghee( "ghee" );
static const itype_id itype_raw_butter( "raw_butter" );

namespace
{
struct consumption_lua_harness {
    consumption_lua_harness( avatar &guy, const int owner_id ) {
        namespace platform = cata::lua_platform;
        platform::clear_active_runtimes();
        lua.open_libraries( sol::lib::base );
        ccb = lua.create_table();
        owner = platform::make_runtime( "consumption_count_test", owner_id, lua );
        platform::install_runtime_api( owner, lua, ccb );
        platform::set_active_runtimes( { owner } );
        owner->world_is_ready = true;
        handle = platform::game_handle::from_creature(
                     guy, { "avatar", guy.getID().get_value(), 0, 0, 0, {} },
                     owner->handle_runtime(), platform::runtime_world_generation() );
        lua["services"] = ccb["services"];
        lua["actor"] = handle;
    }

    ~consumption_lua_harness() {
        cata::lua_platform::clear_active_runtimes();
    }

    int count_item( const std::string &item_id ) {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        lua["query_item_id"] = item_id;
        const sol::protected_function_result call = lua.safe_script( R"(
            local r = services.characters.consumption_count(
                actor, services.types.id("item", query_item_id))
            assert(r.ok)
            return r.value
        )", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        return call.get<int>();
    }

    int count_item_hours( const std::string &item_id, const int hours ) {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        lua["query_item_id"] = item_id;
        lua["query_hours"] = hours;
        const sol::protected_function_result call = lua.safe_script( R"(
            local r = services.characters.consumption_count(
                actor, services.types.id("item", query_item_id),
                services.time.duration(query_hours, "hour"))
            assert(r.ok)
            return r.value
        )", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        return call.get<int>();
    }

    int count_total() {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result call = lua.safe_script( R"(
            local r = services.characters.consumption_count(actor)
            assert(r.ok)
            return r.value
        )", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        return call.get<int>();
    }

    int count_total_hours( const int hours ) {
        cata::lua_platform::detail::callback_scope active_callback( *owner );
        lua["query_hours"] = hours;
        const sol::protected_function_result call = lua.safe_script( R"(
            local r = services.characters.consumption_count(
                actor, nil, services.time.duration(query_hours, "hour"))
            assert(r.ok)
            return r.value
        )", sol::script_pass_on_error );
        REQUIRE( call.valid() );
        return call.get<int>();
    }

    sol::state lua;
    sol::table ccb;
    std::shared_ptr<cata::lua_platform::runtime> owner;
    cata::lua_platform::game_handle handle;
};
} // namespace

TEST_CASE( "consumption_count_lua_service", "[lua][platform][consumption]" )
{
    clear_avatar();
    avatar &guy = get_avatar();
    consumption_lua_harness harness( guy, 9301 );

    SECTION( "returns 0 with no consumption history" ) {
        guy.metabolism().consumption_history.clear();
        CHECK( harness.count_item( "butter" ) == 0 );
    }

    SECTION( "counts matching items in history" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        CHECK( harness.count_item( "butter" ) == 3 );
        // Different item should not count
        CHECK( harness.count_item( "apple" ) == 0 );
    }

    SECTION( "hours window filters by time window" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );

        // Add a recent event (current turn)
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        // Add an old event (10 hours ago)
        consumption_event old_event( butter, calendar::turn );
        old_event.time = calendar::turn - 10_hours;
        guy.metabolism().consumption_history.push_back( old_event );

        // Default 48h window should see both
        CHECK( harness.count_item( "butter" ) == 2 );
        // 6h window should see only the recent one
        CHECK( harness.count_item_hours( "butter", 6 ) == 1 );
        // 12h window should see both
        CHECK( harness.count_item_hours( "butter", 12 ) == 2 );
    }

    SECTION( "eats_like groups related foods together" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        item ghee( itype_ghee );
        item raw_butter( itype_raw_butter );

        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( ghee, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( raw_butter, calendar::turn );

        // All three should count when querying butter (ghee and raw_butter have eats_like: butter)
        CHECK( harness.count_item( "butter" ) == 3 );
        // Querying ghee directly should also count all three (resolves to butter)
        CHECK( harness.count_item( "ghee" ) == 3 );
    }
}

TEST_CASE( "consumption_count_total_lua_service", "[lua][platform][consumption]" )
{
    clear_avatar();
    avatar &guy = get_avatar();
    consumption_lua_harness harness( guy, 9302 );

    SECTION( "returns 0 with no history" ) {
        guy.metabolism().consumption_history.clear();
        CHECK( harness.count_total() == 0 );
    }

    SECTION( "counts all items regardless of type" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );
        item ghee( itype_ghee );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );
        guy.metabolism().consumption_history.emplace_back( ghee, calendar::turn );

        CHECK( harness.count_total() == 3 );
    }

    SECTION( "hours window filters total count by time window" ) {
        guy.metabolism().consumption_history.clear();
        item butter( itype_butter );

        guy.metabolism().consumption_history.emplace_back( butter, calendar::turn );

        consumption_event old_event( butter, calendar::turn );
        old_event.time = calendar::turn - 10_hours;
        guy.metabolism().consumption_history.push_back( old_event );

        CHECK( harness.count_total() == 2 );
        CHECK( harness.count_total_hours( 6 ) == 1 );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
