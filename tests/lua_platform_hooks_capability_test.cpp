#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/character/script_persistent_state.h"
#include "domains/game/worldfactory.h"
#include "domains/items/itype.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/hook_cli.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace platform = cata::lua_platform;

const itype_id itype_rock( "rock" );
const vproto_id vehicle_prototype_bicycle( "bicycle" );

std::filesystem::path fixture_mod_dir( const std::string &name )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "tests" / "data" / name;
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path() / "data" / name;
}

platform::mod_source load_fixture_source( const std::string &name )
{
    const std::filesystem::path root = fixture_mod_dir( name );
    platform::mod_definition def;
    std::string error;
    const bool ok = platform::read_mod_definition( root, def, error );
    INFO( error );
    REQUIRE( ok );
    return platform::mod_source {
        def.id,
        root,
        root / def.entry,
        platform::mod_source_type::mod
    };
}

platform::mod_source write_inline_cap_mod(
    const platform_lua_test_directory &dir, const std::string &mod_id,
    const std::string &deps_lua, const std::string &main_lua )
{
    dir.write( std::filesystem::u8path( "mod.lua" ),
               "local ccb = require(\"ccb\")\nreturn ccb.ModDefinition {\n"
               "    id = '" + mod_id + "', name = '" + mod_id + "', version = '0.1.0',\n"
               "    dependencies = { " + deps_lua + " },\n}\n" );
    dir.write( std::filesystem::u8path( "main.lua" ), main_lua );
    return platform::mod_source {
        mod_id, dir.root, dir.root / "main.lua", platform::mod_source_type::mod
    };
}

struct hook_cap_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    global_variables::impl_t old_globals;
    WORLD isolated_world;

    explicit hook_cap_session( const std::string &world_suffix ) :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        old_globals( get_globals().get_global_values() ),
        isolated_world( temp.root.filename().u8string() + "_" + world_suffix ) {
        REQUIRE( g != nullptr );
        REQUIRE( world_generator != nullptr );
        platform::shutdown();
        clear_avatar();
        clear_npcs();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 4701 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~hook_cap_session() {
        if( g != nullptr ) {
            g->runtime().set_domain_slot(
                ccb::sim::WorldDomainSlot::lua_hook_registry, old_domain_slot );
        }
        platform::shutdown();
        if( world_generator != nullptr ) {
            world_generator->current_world = old_world;
        }
        if( g != nullptr ) {
            g->runtime().set_current_world( old_world );
        }
        PATH_INFO::set_savedir( old_savedir );
        calendar::turn = old_turn;
        get_globals().set_global_values( std::move( old_globals ) );
        Messages::clear_messages();
        clear_avatar();
        clear_npcs();
    }

    std::string load_world( const std::vector<platform::mod_source> &sources,
                            const bool trigger_char_ready ) {
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );

        std::ostringstream captured_logs;
        std::streambuf *const orig_cerr = std::cerr.rdbuf( captured_logs.rdbuf() );
        const on_out_of_scope restore_cerr( [orig_cerr]() {
            std::cerr.rdbuf( orig_cerr );
        } );

        std::string error;
        const bool prepared = platform::prepare_mods( sources, error );
        INFO( error );
        REQUIRE( prepared );
        const bool applied = platform::apply_prepared_content( error );
        INFO( error );
        REQUIRE( applied );
        const bool finalized = platform::validate_finalized_prepared_content( error );
        INFO( error );
        REQUIRE( finalized );
        platform::commit_prepared_mods();
        if( trigger_char_ready ) {
            platform::notify_character_ready( get_avatar(), true );
        }
        platform::runtime_world_ready( true, &g->runtime() );
        return captured_logs.str();
    }
};

template<typename T>
T eval_lua_one( platform::runtime &rt, const std::string &code )
{
    const platform::detail::callback_scope scope( rt );
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
    return res.get<T>();
}

void exec_lua_ok( platform::runtime &rt, const std::string &code )
{
    const platform::detail::callback_scope scope( rt );
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
}

} // namespace

TEST_CASE( "lua_platform_hooks_override_onion_sibling_and_lifecycle_order",
           "[lua][platform][hooks]" )
{
    hook_cap_session session( "cap_main" );
    const platform::mod_source base = load_fixture_source( "hook_cap_base" );
    const platform::mod_source overlay = load_fixture_source( "hook_cap_overlay" );
    const platform::mod_source sibling = load_fixture_source( "hook_cap_sibling" );

    const std::string logs = session.load_world( { base, overlay, sibling }, true );

    CHECK( logs.find(
               "Hook 'hook_cap_base:cap.sibling_target' has sibling conflict between "
               "'hook_cap_overlay' and 'hook_cap_sibling'; consider hooks.wrap "
               "(winner: 'hook_cap_sibling')" ) != std::string::npos );

    const std::shared_ptr<platform::runtime> base_rt =
        platform::detail::find_active_runtime( "hook_cap_base" );
    const std::shared_ptr<platform::runtime> overlay_rt =
        platform::detail::find_active_runtime( "hook_cap_overlay" );
    const std::shared_ptr<platform::runtime> sibling_rt =
        platform::detail::find_active_runtime( "hook_cap_sibling" );
    REQUIRE( base_rt );
    REQUIRE( overlay_rt );
    REQUIRE( sibling_rt );
    REQUIRE( base_rt->hook_registry );
    REQUIRE( base_rt->hook_registry->is_frozen() );
    CHECK( base_rt->mod_dependencies == std::vector<std::string> { "ccb" } );
    CHECK( overlay_rt->mod_dependencies == std::vector<std::string> { "ccb", "hook_cap_base" } );
    CHECK( sibling_rt->mod_dependencies == std::vector<std::string> { "ccb", "hook_cap_base" } );

    const platform::ResolvedHook *sibling_resolved =
        base_rt->hook_registry->find_by_id( "hook_cap_base:cap.sibling_target" );
    REQUIRE( sibling_resolved != nullptr );
    REQUIRE( sibling_resolved->sibling_conflicts.size() == 1 );
    CHECK( sibling_resolved->sibling_conflicts.front().mod_a == "hook_cap_overlay" );
    CHECK( sibling_resolved->sibling_conflicts.front().mod_b == "hook_cap_sibling" );
    CHECK( sibling_resolved->sibling_conflicts.front().winner_mod_id == "hook_cap_sibling" );

    exec_lua_ok( *base_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        local w = ccb.state.world
        assert(w.get("lifecycle_order") == "hooks_frozen->character_ready->world_ready")
        assert(w.get("char_ready_frozen_seen") == true)
        assert(w.get("char_ready_val") == 70 and w.get("char_ready_src") == "overlay")
        assert(w.get("frozen_compute_run_owner") == "hook_cap_overlay")
        assert(w.get("frozen_compute_when_owner") == "hook_cap_base")

        local v1, s1 = hooks.call("hook_cap_base:cap.dispatch_internal", { x = 5 })
        assert(v1 == 50 and s1 == "overlay")

        assert(hooks.query("hook_cap_base:cap.compute", { x = 5 }) == true)
        assert(hooks.query("hook_cap_base:cap.compute", { x = -5 }) == false)
        local v2, s2 = hooks.call("hook_cap_base:cap.compute", { x = -5 })
        assert(v2 == -50 and s2 == "overlay")

        assert(hooks.query("hook_cap_base:cap.when_only_query", { x = 5 }) == 105)
        assert(hooks.query("hook_cap_base:cap.when_only_query", { x = 1 }) == false)

        local trace = hooks.call("hook_cap_base:cap.onion", { trace = {} })
        assert(table.concat(trace, ",") ==
            "sibling:before,overlay:before,base:before,base:run,base:after,overlay:after,sibling:after")

        local sib_v, sib_w = hooks.query("hook_cap_base:cap.sibling_target", { n = 3 })
        assert(sib_v == 23 and sib_w == "sibling")

        hooks.emit("hook_cap_base:cap.on_event", { tag = "go" })
        local ev_res = ccb.services.variables.get_global("hook_cap_event_log")
        assert(ev_res.ok and ev_res.value.exists and ev_res.value.value == "base:go;overlay:go;sibling:go;")
    )lua" );

    std::ostringstream cli_json;
    std::string cli_err;
    REQUIRE( platform::execute_list_hooks_cli( { "hook_cap_overlay" }, true, cli_json, cli_err ) );
    INFO( cli_err );
    CHECK( cli_err.empty() );
    CHECK( cli_json.str().find( "\"hook_cap_base:cap.sibling_target\"" ) != std::string::npos );
    CHECK( cli_json.str().find( "\"winner\": \"hook_cap_sibling\"" ) != std::string::npos );
}

TEST_CASE( "lua_platform_hooks_reversed_sibling_order_and_single_state_fast_path",
           "[lua][platform][hooks]" )
{
    hook_cap_session session( "cap_rev" );
    const platform::mod_source base = load_fixture_source( "hook_cap_base" );
    const platform::mod_source overlay = load_fixture_source( "hook_cap_overlay" );
    const platform::mod_source sibling = load_fixture_source( "hook_cap_sibling" );

    const std::string logs = session.load_world( { base, sibling, overlay }, false );
    CHECK( logs.find( "(winner: 'hook_cap_overlay')" ) != std::string::npos );

    {
        const std::shared_ptr<platform::runtime> base_rt =
            platform::detail::find_active_runtime( "hook_cap_base" );
        REQUIRE( base_rt );
        exec_lua_ok( *base_rt, R"lua(
            local hooks = require("ccb_hooks")
            local sib_v, sib_w = hooks.query("hook_cap_base:cap.sibling_target", { n = 3 })
            assert(sib_v == 13 and sib_w == "overlay")
            local trace = hooks.call("hook_cap_base:cap.onion", { trace = {} })
            assert(table.concat(trace, ",") ==
                "overlay:before,sibling:before,base:before,base:run,base:after,sibling:after,overlay:after")
        )lua" );
    }

    session.load_world( { base }, false );
    const std::shared_ptr<platform::runtime> single_rt =
        platform::detail::find_active_runtime( "hook_cap_base" );
    REQUIRE( single_rt );
    REQUIRE( single_rt->hook_registry );
    const platform::ResolvedHook *local_hook =
        single_rt->hook_registry->find_by_id( "hook_cap_base:cap.local_action" );
    REQUIRE( local_hook != nullptr );
    CHECK( single_rt->hook_registry->is_single_state_for( *local_hook, "hook_cap_base" ) );

    exec_lua_ok( *single_rt, R"lua(
        local hooks = require("ccb_hooks")
        assert(hooks.query("hook_cap_base:cap.local_action", { flag = false }) == false)
        assert(hooks.call("hook_cap_base:cap.local_action", { flag = false }) == "local:false")
        assert(hooks.query("hook_cap_base:cap.local_action", { flag = true }) == true)
    )lua" );
}

TEST_CASE( "lua_platform_hooks_cross_state_marshalling_and_closure_rejection",
           "[lua][platform][hooks]" )
{
    hook_cap_session session( "cap_marshal" );
    const platform::mod_source base = load_fixture_source( "hook_cap_base" );
    const platform::mod_source overlay = load_fixture_source( "hook_cap_overlay" );
    session.load_world( { base, overlay }, false );

    avatar &player = get_avatar();
    player.i_add( item( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() ) );
    map &here = get_map();
    const tripoint_bub_ms veh_local = here.get_bub( player.pos_abs() ) + tripoint::east;
    vehicle *const veh = here.add_vehicle( vehicle_prototype_bicycle, veh_local, 0_degrees );
    REQUIRE( veh != nullptr );
    const tripoint_abs_ms veh_abs = here.get_abs( veh_local );

    const std::shared_ptr<platform::runtime> base_rt =
        platform::detail::find_active_runtime( "hook_cap_base" );
    REQUIRE( base_rt );

    const platform::game_handle veh_handle = platform::game_handle::from_vehicle(
            *veh,
    { "map_vehicle", 0, veh_abs.x(), veh_abs.y(), veh_abs.z(), {} },
            base_rt->handle_runtime(),
            platform::detail::runtime_world_generation_storage() );
    ( *base_rt->lua )["test_veh_handle"] = veh_handle;

    const auto &zone_types = get_zone_manager().get_types();
    const auto valid_zone_type = std::find_if(
                                     zone_types.begin(), zone_types.end(),
                                     []( const auto & entry ) {
        return entry.first.is_valid();
    } );
    REQUIRE( valid_zone_type != zone_types.end() );
    ( *base_rt->lua )["test_zone_type_id"] =
        platform::script_game_id( "zone", valid_zone_type->first.str() );

    exec_lua_ok( *base_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")

        local actor = ccb.services.creatures.avatar()
        assert(actor ~= nil and actor:is_valid())
        local actor_snap = ccb.services.creatures.snapshot(actor)
        assert(actor_snap.ok)

        local item_page = ccb.services.items.page({
            kind = "character",
            character = actor,
            slot = "wielded",
        })
        assert(item_page.ok and #item_page.value.items >= 1)
        local rock = item_page.value.items[1].handle
        assert(rock ~= nil and rock:is_valid())

        local tp = ccb.services.coords.tripoint_abs_ms(12, 34, 2)
        local pt = tp:xy()

        local zone_res = ccb.services.zones.create({
            name = "hook_marshal_zone",
            type = test_zone_type_id,
            start = tp,
            ["end"] = tp,
            kind = "global",
        })
        assert(zone_res.ok and zone_res.value.token ~= nil)
        local zone_tok = zone_res.value.token

        local zone_tbl = {
            kind = "global", name = "plain_zone", faction = "your_followers",
            start = tp, ["end"] = tp,
        }
        local out, tag = hooks.call("hook_cap_base:cap.marshal_echo", {
            prim_int = 42, prim_num = 3.5, prim_bool = true, prim_str = "hello_hook",
            pt = pt, tp = tp, actor = actor, item = rock, veh = test_veh_handle,
            zone = zone_tbl, zone_token = zone_tok,
            nested = { inner = { { label = "first" }, { label = "deep_ok" } } },
        })
        assert(tag == "overlay_echo")
        assert(out.summary.prim_int == 42 and out.summary.prim_num == 3.5)
        assert(out.summary.prim_bool == true and out.summary.prim_str == "hello_hook")
        assert(out.summary.pt_x == 12 and out.summary.pt_y == 34 and out.summary.tp_z == 2)
        assert(out.summary.actor_valid == true and out.summary.actor_name == actor_snap.value.name)
        assert(out.summary.item_valid == true and out.summary.item_id == "rock")
        assert(out.summary.veh_valid == true and type(out.summary.veh_name) == "string")
        assert(out.summary.zone_kind == "global" and out.summary.zone_name == "plain_zone")
        assert(out.summary.zone_token_valid == true and out.summary.zone_token_name == "hook_marshal_zone")
        assert(out.summary.nested_val == "deep_ok")
        assert(out.pt.x == 12 and out.tp.z == 2)
        assert(out.actor:is_valid() and out.item:is_valid() and out.veh:is_valid())
        assert(out.zone_token:is_valid() and out.zone_token.name == "hook_marshal_zone")
        assert(ccb.services.creatures.snapshot(out.actor).ok)
        assert(ccb.services.items.snapshot(out.item, 0).ok)
        assert(ccb.services.vehicles.get(out.veh).ok)
        assert(out.nested.inner[2].label == "deep_ok")

        local ok_fn_arg, err_fn_arg = pcall(hooks.call, "hook_cap_base:cap.marshal_any", {
            cb = function() return 1 end,
        })
        assert(not ok_fn_arg and tostring(err_fn_arg) ~= "")

        local ok_fn_ret, err_fn_ret = pcall(hooks.call, "hook_cap_overlay:cap.return_closure", {})
        assert(not ok_fn_ret and tostring(err_fn_ret) ~= "")
    )lua" );
}

TEST_CASE( "lua_platform_hooks_cross_state_schedule_chain_and_optional_provider",
           "[lua][platform][hooks]" )
{
    hook_cap_session session( "cap_chain" );
    const platform_lua_test_directory a_dir;
    const platform_lua_test_directory b_dir;
    const platform_lua_test_directory c_dir;

    const platform::mod_source mod_a = write_inline_cap_mod( a_dir, "chain_a", "", R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        hooks.define {
            id = "chain_a:ns.act", kind = "action",
            params = { actor = "character?", target = "character?", amount = "number?", label = "string?" },
            run = function(p)
                local w = ccb.state.world
                w.set("a_calls", (tonumber(w.get("a_calls")) or 0) + 1)
                w.set("a_last_amount", tonumber(p.amount) or 0)
                w.set("a_label", p.label or "")
                w.set("a_has_actor", p.actor ~= nil and p.actor:is_valid())
                w.set("a_has_target", p.target ~= nil and p.target:is_valid())
                w.set("a_target_is_npc", p.target ~= nil and p.target.subtype == "npc")
                if p.actor ~= nil then
                    ccb.services.variables.set(p.actor, "chain_a_actor_amount", tonumber(p.amount) or 0)
                end
                return true
            end,
        }
        hooks.define {
            id = "chain_a:ns.cond", kind = "query", params = { threshold = "number?" },
            run = function(p) return (tonumber(p.threshold) or 0) >= 10 end,
        }
        hooks.define {
            id = "chain_a:ns.overridden", kind = "action", params = { tag = "string?" },
            run = function(p) ccb.state.world.set("over_src", "a"); return "a:" .. (p.tag or "") end,
        }
    )lua" );
    const platform::mod_source mod_b = write_inline_cap_mod( b_dir, "chain_b", "'chain_a'", R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        hooks.override("chain_a:ns.overridden", {
            run = function(p) ccb.state.world.set("over_src", "b"); return "b:" .. (p.tag or "") end,
        })
        package.loaded["chain_b_api"] = {
            call_a = function(amt)
                local av = ccb.services.characters.avatar()
                return hooks.call("chain_a:ns.act", { actor = av, target = av, amount = amt })
            end,
            query_a = function(thr) return hooks.query("chain_a:ns.cond", { threshold = thr }) end,
            sched_a = function(turns, amt)
                local av = ccb.services.characters.avatar()
                local nr = ccb.services.npcs.loaded()
                assert(nr.ok and #nr.value >= 1)
                local npc = type(nr.value[1]) == "table" and nr.value[1].handle or nr.value[1]
                return hooks.schedule(turns, "chain_a:ns.act",
                    { actor = av, target = npc, amount = amt, label = "ok" })
            end,
        }
    )lua" );
    const platform::mod_source mod_c = write_inline_cap_mod( c_dir, "chain_c", "'chain_b'", R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        hooks.override("chain_a:ns.overridden", {
            run = function(p) ccb.state.world.set("over_src", "c"); return "c:" .. (p.tag or "") end,
        })
        hooks.wrap("chain_a:ns.overridden", function(next_fn, p)
            return "wrap(" .. next_fn(p) .. ")"
        end)
    )lua" );

    const std::string logs = session.load_world( { mod_a, mod_b, mod_c }, true );
    CHECK( logs.find( "sibling conflict" ) == std::string::npos );

    avatar &player = get_avatar();
    player.setpos( get_map(), tripoint_bub_ms( 25, 25, 0 ) );
    player.i_add( item( itype_rock, calendar::turn, item::default_charges_tag{}, &g->runtime() ) );
    const character_id npc_id =
        get_map().place_npc( point_bub_ms( 26, 25 ), npc_template_id( "test_talker" ) );
    g->load_npcs();
    REQUIRE( g->find_npc( npc_id ) != nullptr );

    const std::shared_ptr<platform::runtime> a_rt = platform::detail::find_active_runtime( "chain_a" );
    const std::shared_ptr<platform::runtime> b_rt = platform::detail::find_active_runtime( "chain_b" );
    const std::shared_ptr<platform::runtime> c_rt = platform::detail::find_active_runtime( "chain_c" );
    REQUIRE( ( a_rt && b_rt && c_rt && a_rt->hook_registry ) );
    const platform::ResolvedHook *over_hook =
        a_rt->hook_registry->find_by_id( "chain_a:ns.overridden" );
    REQUIRE( over_hook != nullptr );
    CHECK( over_hook->sibling_conflicts.empty() );

    exec_lua_ok( *b_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        local api = require("chain_b_api")
        local info = hooks.provider_info("chain_a:ns.overridden")
        assert(info ~= nil and info.owner_mod_id == "chain_a"
            and info.run_owner_mod_id == "chain_c"
            and info.single_state == false and info.kind == "action")
        assert(hooks.provider_info("unloaded_mod:foo.bar") == nil)
        assert(hooks.call("unloaded_mod:foo.bar", {}, { optional = true }) == nil)
        assert(hooks.query("unloaded_mod:foo.bar", {}, { optional = true }) == false)
        assert(not pcall(hooks.call, "unloaded_mod:foo.bar", "bad", { optional = true }))
        local ok_req_c, err_req_c = pcall(hooks.call, "unloaded_mod:foo.bar", {})
        assert(not ok_req_c and tostring(err_req_c):find("unknown hook", 1, true) ~= nil)
        local ok_req_q, err_req_q = pcall(hooks.query, "unloaded_mod:foo.bar", {})
        assert(not ok_req_q and tostring(err_req_q):find("unknown hook", 1, true) ~= nil)
        assert(hooks.call("chain_a:ns.overridden", { tag = "x" }) == "wrap(c:x)")
        assert(api.call_a(42) == true)
        assert(api.query_a(15) == true and api.query_a(5) == false)
        local items = ccb.services.inventory.carried_items(ccb.services.characters.avatar()).value
        assert(#items >= 1 and not pcall(hooks.schedule, 1, "chain_a:ns.act", { item = items[1] }))
        assert(tonumber(api.sched_a(1, 7)) > 0)
    )lua" );

    exec_lua_ok( *c_rt, R"lua(assert(require("ccb").state.world.get("over_src") == "c"))lua" );
    exec_lua_ok( *a_rt, R"lua(assert(require("ccb").state.world.get("over_src") == nil))lua" );
    exec_lua_ok( *b_rt, R"lua(assert(require("ccb").state.world.get("over_src") == nil))lua" );

    auto check_a_state = [&]( const std::string & expected ) {
        CHECK( eval_lua_one<std::string>( *a_rt, R"lua(
            local w = require("ccb").state.world
            local av = require("ccb").services.characters.avatar()
            local r = require("ccb").services.variables.get(av, "chain_a_actor_amount")
            local v = (r.ok and r.value.exists and tonumber(r.value.value)) or 0
            return string.format("%d|%d|%s|%s|%s|%s|%d",
                tonumber(w.get("a_calls")) or 0, tonumber(w.get("a_last_amount")) or 0,
                w.get("a_label") or "", tostring(w.get("a_has_actor") == true),
                tostring(w.get("a_has_target") == true),
                tostring(w.get("a_target_is_npc") == true), v)
        )lua" ) == expected );
    };

    check_a_state( "1|42||true|true|false|42" );
    REQUIRE( b_rt->tasks.size() == 1 );
    CHECK( b_rt->tasks.front().owner == "character" );
    CHECK( b_rt->tasks.front().actor_character_id == player.getID() );
    REQUIRE( b_rt->tasks.front().participants.size() == 1 );
    CHECK( b_rt->tasks.front().participants.front().role == "target" );
    const auto &sched_args =
        std::get<ccb::sim::scripting::script_map_value>(
            b_rt->tasks.front().payload.at( "args" ) ).get().values;
    CHECK( sched_args.size() == 2 );
    CHECK( std::get<std::int64_t>( sched_args.at( "amount" ) ) == 7 );
    CHECK( std::get<std::string>( sched_args.at( "label" ) ) == "ok" );
    CHECK( sched_args.count( "actor" ) == 0 );
    CHECK( sched_args.count( "target" ) == 0 );
    calendar::turn += 1_turns;
    platform::runtime_process_tasks();
    check_a_state( "2|7|ok|true|true|true|7" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
