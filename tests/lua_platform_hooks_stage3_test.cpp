#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/character/script_persistent_state.h"
#include "domains/game/worldfactory.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/rt_lifecycle/task_migration.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace platform = cata::lua_platform;
namespace persistence = ccb::sim::scripting;

std::string lua_quote_str( const std::string &value )
{
    std::string out = "'";
    for( const char ch : value ) {
        if( ch == '\\' || ch == '\'' ) {
            out.push_back( '\\' );
        }
        out.push_back( ch );
    }
    out.push_back( '\'' );
    return out;
}

std::filesystem::path stage3_mod_dir( const std::string &mod_folder )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "data" / "mods" / mod_folder;
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path().parent_path() / "data" / "mods" /
           mod_folder;
}

struct stage3_hook_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    WORLD isolated_world;

    explicit stage3_hook_session( const std::string &suffix ) :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        isolated_world( temp.root.filename().u8string() + "_" + suffix ) {
        REQUIRE( g != nullptr );
        REQUIRE( world_generator != nullptr );
        platform::shutdown();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 5701 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~stage3_hook_session() {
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
        Messages::clear_messages();
        clear_avatar();
    }

    void boot( const std::vector<platform::mod_source> &sources ) {
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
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
        platform::runtime_world_ready( true, &g->runtime() );
    }
};

void exec_lua( const platform::runtime &rt, const std::string &script )
{
    const sol::protected_function_result res = rt.lua->script( script, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
}

platform::mod_source make_mod( const platform_lua_test_directory &dir,
                               const std::string &mod_id,
                               const std::string &body,
                               const std::string &deps_lua = "" )
{
    if( !deps_lua.empty() ) {
        dir.write( std::filesystem::u8path( "mod.lua" ),
                   "local ccb = require(\"ccb\")\nreturn ccb.ModDefinition {\n"
                   "    id = " + lua_quote_str( mod_id ) + ", name = " + lua_quote_str( mod_id ) +
                   ", version = '0.1.0',\n    dependencies = { " + deps_lua + " },\n}\n" );
    }
    dir.write( std::filesystem::u8path( "main.lua" ), body );
    return platform::mod_source {
        mod_id,
        dir.root,
        dir.root / "main.lua",
        platform::mod_source_type::mod
    };
}

} // namespace

TEST_CASE( "lua_platform_hooks_stage3_native_queries_and_multi_provider",
           "[lua][platform][hooks][stage3]" )
{
    stage3_hook_session session( "native_hooks" );
    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory afs_dir;
    const platform_lua_test_directory mag_dir;
    const platform_lua_test_directory xed_dir;
    const platform_lua_test_directory bp_dir;
    const platform_lua_test_directory mom_dir;

    session.boot( {
        make_mod( ccb_dir, "ccb", "require('std.task_migrations').install_default_migrations()" ),
        make_mod( afs_dir, "aftershock_exoplanet", R"lua(
local hooks = require("ccb_hooks")
hooks.define({
    id = "aftershock_exoplanet:missions_encounters.can_data_salvage",
    kind = "query",
    params = { allow = "boolean?" },
    run = function(p) return p and p.allow == true end,
})
)lua" ),
        make_mod( mag_dir, "magiclysm", R"lua(
local hooks = require("ccb_hooks")
_G.__calls = {}
hooks.define({
    id = "magiclysm:conjuration_items.call_foraging_beetles.can",
    kind = "query",
    params = { ready = "boolean?" },
    run = function(p) return p and p.ready == true end,
})
hooks.define({
    id = "magiclysm:conjuration_items.call_foraging_beetles",
    kind = "action",
    params = { ready = "boolean?" },
    when = function(p) return p and p.ready == true end,
    run = function(p)
        if not (p and p.ready == true) then
            return false
        end
        _G.__calls[#_G.__calls + 1] = "beetles"
        return true
    end,
})
hooks.define({
    id = "magiclysm:encounters_perks.stare",
    kind = "action",
    params = {},
    run = function()
        _G.__calls[#_G.__calls + 1] = "mag_stare"
        return true
    end,
})
)lua" ),
        make_mod( bp_dir, "bombastic_perks", R"lua(
local hooks = require("ccb_hooks")
_G.__calls = {}
hooks.define({
    id = "bombastic_perks:perk_combat.absit_invidia_holy_symbol",
    kind = "action",
    params = {},
    run = function()
        _G.__calls[#_G.__calls + 1] = "bp_absit"
        return true
    end,
})
)lua" ),
        make_mod( mom_dir, "mindovermatter", R"lua(
local hooks = require("ccb_hooks")
_G.__calls = {}
hooks.define({
    id = "mom:refugee_factions.stare",
    kind = "action",
    params = {},
    run = function()
        _G.__calls[#_G.__calls + 1] = "mom_stare"
        return true
    end,
})
)lua" ),
        make_mod( xed_dir, "xedra_evolved", R"lua(
local hooks = require("ccb_hooks")
_G.__override_stare = false
hooks.override("magiclysm:encounters_perks.stare", {
    run = function()
        _G.__override_stare = true
        return true
    end,
})
function _G.__verify_stage3_hooks()
    local q1 = hooks.query("aftershock_exoplanet:missions_encounters.can_data_salvage", { allow = true })
    local q2 = hooks.query("aftershock_exoplanet:missions_encounters.can_data_salvage", { allow = false })
    local split_no = hooks.query("magiclysm:conjuration_items.call_foraging_beetles.can", { ready = false })
    local split_yes = hooks.query("magiclysm:conjuration_items.call_foraging_beetles.can", { ready = true })
    local when_no = hooks.query("magiclysm:conjuration_items.call_foraging_beetles", { ready = false })
    local when_yes = hooks.query("magiclysm:conjuration_items.call_foraging_beetles", { ready = true })
    local split_act_no = hooks.call("magiclysm:conjuration_items.call_foraging_beetles", { ready = false })
    local split_act = hooks.call("magiclysm:conjuration_items.call_foraging_beetles", { ready = true })
    local multi_absit = hooks.call("bombastic_perks:perk_combat.absit_invidia_holy_symbol", {})
    local multi_stare = hooks.call("mom:refugee_factions.stare", {})
    local ov_stare = hooks.call("magiclysm:encounters_perks.stare", {})
    return q1 == true and q2 == false and split_no == false and split_yes == true
        and when_no == false and when_yes == true and split_act_no == false
        and split_act == true and multi_absit == true and multi_stare == true
        and ov_stare == true
end
)lua", "'magiclysm'" )
    } );

    const std::shared_ptr<platform::runtime> xed_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    const std::shared_ptr<platform::runtime> mag_rt =
        platform::detail::find_active_runtime( "magiclysm" );
    const std::shared_ptr<platform::runtime> bp_rt =
        platform::detail::find_active_runtime( "bombastic_perks" );
    const std::shared_ptr<platform::runtime> mom_rt =
        platform::detail::find_active_runtime( "mindovermatter" );
    REQUIRE( xed_rt );
    REQUIRE( mag_rt );
    REQUIRE( bp_rt );
    REQUIRE( mom_rt );

    exec_lua( *xed_rt, "assert(_G.__verify_stage3_hooks() and _G.__override_stare == true)" );
    exec_lua( *mag_rt, "assert(#_G.__calls == 1 and _G.__calls[1] == 'beetles')" );
    exec_lua( *bp_rt, "assert(#_G.__calls == 1 and _G.__calls[1] == 'bp_absit')" );
    exec_lua( *mom_rt, "assert(#_G.__calls == 1 and _G.__calls[1] == 'mom_stare')" );
}

TEST_CASE( "lua_platform_hooks_stage3_prevent_death_and_cross_mod_interactions",
           "[lua][platform][hooks][stage3]" )
{
    stage3_hook_session session( "cross_mod" );
    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory def_dir;
    const platform_lua_test_directory bp_dir;
    const platform_lua_test_directory mom_dir;
    const platform_lua_test_directory xed_dir;
    const std::string mom_path = stage3_mod_dir( "MindOverMatter" ).generic_u8string();
    const std::string xed_path = stage3_mod_dir( "Xedra_Evolved" ).generic_u8string();

    session.boot( {
        make_mod( ccb_dir, "ccb", "require('std.task_migrations').install_default_migrations()" ),
        make_mod( def_dir, "defense_mode", R"lua(
local hooks = require("ccb_hooks")
for _, name in ipairs({ "wave_control", "bandit_attack", "random_npc_robber" }) do
    hooks.define({
        id = "defense_mode:defense_waves." .. name,
        kind = "action",
        params = { actor = "creature?" },
        run = function() return false end,
    })
end
)lua" ),
        make_mod( bp_dir, "bombastic_perks", R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
_G.__bp_runs = 0
hooks.define({
    id = "bombastic_perks:perk_combat.absit_invidia_holy_symbol",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    run = function()
        _G.__bp_runs = _G.__bp_runs + 1
        return false
    end,
})
hooks.define({
    id = "bombastic_perks:perk_combat.absit_invidia_salt",
    kind = "action",
    params = { actor = "character?" },
    run = function()
        _G.__bp_runs = _G.__bp_runs + 1
        return false
    end,
})
hooks.define({
    id = "bombastic_perks:perk_combat.test_fatal_rescue",
    kind = "action",
    params = { rescue = "boolean?" },
    run = function(p)
        return { prevent_death = (p and p.rescue == true) }
    end,
})
ccb.runtime.handler("bp_test_on_avatar_fatal", function()
    local res = hooks.call("bombastic_perks:perk_combat.test_fatal_rescue", {
        rescue = (_G.__allow_rescue == true),
    })
    return not (type(res) == "table" and res.prevent_death == true)
end)
ccb.runtime.hook("on_avatar_fatal", "bp_test_on_avatar_fatal")
)lua" ),
        make_mod( mom_dir, "mindovermatter",
                  "package.path = package.path .. ';' .. " + lua_quote_str( mom_path + "/?.lua" ) +
                  "\n" + R"lua(
local hooks = require("ccb_hooks")
_G.__premenitions = 0
hooks.define({
    id = "mom:psionic_learning.defense_mode_wave_control_premenition",
    kind = "action",
    params = { actor = "creature?" },
    run = function()
        _G.__premenitions = _G.__premenitions + 1
        return true
    end,
})
hooks.define({
    id = "mom:psionic_learning.defense_mode_bandit_attack_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function() return true end,
})
hooks.define({
    id = "mom:psionic_learning.defense_mode_random_npc_robber_actual",
    kind = "action",
    params = { actor = "creature?" },
    run = function() return true end,
})
require("mod_interactions.defense_mode.runtime_interaction")
)lua" ),
        make_mod( xed_dir, "xedra_evolved",
                  "package.path = package.path .. ';' .. " + lua_quote_str( xed_path + "/?.lua" ) +
                  "\n" + R"lua(
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
_G.__evil_eye_wrapped = 0
hooks.wrap("bombastic_perks:perk_combat.absit_invidia_holy_symbol", function(next_fn, p)
    local res = next_fn(p)
    if type(p) == "table" and p.effect == "effect_evil_eye" then
        _G.__evil_eye_wrapped = _G.__evil_eye_wrapped + 1
        return true
    end
    return res
end)
function _G.__fire_cross_mod_hooks()
    local wave_ok = hooks.call("defense_mode:defense_waves.wave_control", {
        actor = core.resolve_actor({}),
    })
    local wrap_ok = hooks.call("bombastic_perks:perk_combat.absit_invidia_holy_symbol", {
        effect = "effect_evil_eye",
    })
    assert(wave_ok == true and wrap_ok == true)
end
)lua" )
    } );

    const std::shared_ptr<platform::runtime> bp_rt =
        platform::detail::find_active_runtime( "bombastic_perks" );
    const std::shared_ptr<platform::runtime> mom_rt =
        platform::detail::find_active_runtime( "mindovermatter" );
    const std::shared_ptr<platform::runtime> xed_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    REQUIRE( bp_rt );
    REQUIRE( mom_rt );
    REQUIRE( xed_rt );

    exec_lua( *bp_rt, "_G.__allow_rescue = false" );
    CHECK( platform::dispatch_avatar_fatal( get_avatar(), nullptr ) );

    exec_lua( *bp_rt, "_G.__allow_rescue = true" );
    CHECK_FALSE( platform::dispatch_avatar_fatal( get_avatar(), nullptr ) );

    exec_lua( *xed_rt, "_G.__fire_cross_mod_hooks()" );
    exec_lua( *mom_rt, "assert(_G.__premenitions == 1)" );
    exec_lua( *bp_rt, "assert(_G.__bp_runs == 1)" );
    exec_lua( *xed_rt, "assert(_G.__evil_eye_wrapped == 1)" );
}

TEST_CASE( "lua_platform_hooks_stage3_real_task_handlers_migration",
           "[lua][platform][hooks][stage3]" )
{
    stage3_hook_session session( "tasks" );
    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory def_dir;
    const platform_lua_test_directory afs_dir;
    const platform_lua_test_directory mag_dir;
    const platform_lua_test_directory bp_dir;
    const platform_lua_test_directory xed_dir;
    const platform_lua_test_directory mom_dir;

    const std::string afs_path = stage3_mod_dir( "aftershock_exoplanet" ).generic_u8string();
    const std::string mag_path = stage3_mod_dir( "Magiclysm" ).generic_u8string();
    const std::string bp_path = stage3_mod_dir( "BombasticPerks" ).generic_u8string();
    const std::string xed_path = stage3_mod_dir( "Xedra_Evolved" ).generic_u8string();
    const std::string mom_path = stage3_mod_dir( "MindOverMatter" ).generic_u8string();

    session.boot( {
        make_mod( ccb_dir, "ccb", "require('std.task_migrations').install_default_migrations()" ),
        make_mod( def_dir, "defense_mode", R"lua(
local hooks = require("ccb_hooks")
hooks.define({ id = "defense_mode:defense_waves.wave_control", kind = "action", params = {}, run = function() return true end })
)lua" ),
        make_mod( afs_dir, "aftershock_exoplanet",
                  "package.path = package.path .. ';' .. " + lua_quote_str( afs_path + "/?.lua" ) +
                  "\nrequire('migrations.task_handlers')\nrequire('logic.cybernetics_hacking')\n" ),
        make_mod( mag_dir, "magiclysm",
                  "package.path = package.path .. ';' .. " + lua_quote_str( mag_path + "/?.lua" ) +
                  "\nrequire('migrations.task_handlers')\n" ),
        make_mod( bp_dir, "bombastic_perks",
                  "package.path = package.path .. ';' .. " + lua_quote_str( bp_path + "/?.lua" ) +
                  "\nrequire('migrations.task_handlers')\n" ),
        make_mod( xed_dir, "xedra_evolved",
                  "package.path = package.path .. ';' .. " + lua_quote_str( xed_path + "/?.lua" ) +
                  "\nrequire('migrations.task_handlers')\n" ),
        make_mod( mom_dir, "mindovermatter",
                  "package.path = package.path .. ';' .. " + lua_quote_str( mom_path + "/?.lua" ) +
                  "\nrequire('migrations.task_handlers')\n" ),
    } );

    const std::shared_ptr<platform::runtime> ccb_rt = platform::detail::find_active_runtime( "ccb" );
    const std::shared_ptr<platform::runtime> def_rt =
        platform::detail::find_active_runtime( "defense_mode" );
    const std::shared_ptr<platform::runtime> afs_rt =
        platform::detail::find_active_runtime( "aftershock_exoplanet" );
    const std::shared_ptr<platform::runtime> mag_rt =
        platform::detail::find_active_runtime( "magiclysm" );
    const std::shared_ptr<platform::runtime> bp_rt =
        platform::detail::find_active_runtime( "bombastic_perks" );
    const std::shared_ptr<platform::runtime> xed_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    const std::shared_ptr<platform::runtime> mom_rt =
        platform::detail::find_active_runtime( "mindovermatter" );
    REQUIRE( ccb_rt );
    REQUIRE( def_rt );
    REQUIRE( afs_rt );
    REQUIRE( mag_rt );
    REQUIRE( bp_rt );
    REQUIRE( xed_rt );
    REQUIRE( mom_rt );

    auto seed_task = [&]( const std::shared_ptr<platform::runtime> &rt,
                          const std::string & handler,
                          persistence::script_persistent_state payload ) {
        platform::persistent_task task;
        task.id = rt->next_world_task_id++;
        task.handler_id = handler;
        task.due_turn = to_turn<std::int64_t>( calendar::turn ) + 5;
        task.owner = "world";
        task.owner_mod_id = rt->mod_id;
        task.payload = std::move( payload );
        rt->tasks.push_back( std::move( task ) );
    };

    seed_task( afs_rt, "eoc:EOC_afs_hack_unlock", {
        { "furn_pos", persistence::script_persistent_value( std::string( "12,34,0" ) ) },
        { "difficulty", persistence::script_persistent_value( std::int64_t( 3 ) ) },
        { "t_radius", persistence::script_persistent_value( std::int64_t( 2 ) ) },
    } );
    seed_task( afs_rt, "eoc:EOC_LIEUTENANT_SPAWN_SHADOW", {} );
    seed_task( mag_rt, "eoc_glob:EOC_MANA_LEECH_PLAYER_NOT_WORN", {} );
    seed_task( bp_rt, "eoc:EOC_bombastic_perks_try_configure", {} );
    seed_task( xed_rt, "eoc:EOC_RESET_DREAM_COUNTER", {} );
    seed_task( mom_rt, "eoc_glob:DEFENSE_MODE_WAVE_CONTROL", {} );
    seed_task( mom_rt, "eoc:EOC_LIEUTENANT_SPAWN_SHADOW_PREMONITION", {} );

    platform::rt_lifecycle_detail::migrate_registered_task_handlers(
    { ccb_rt, def_rt, afs_rt, mag_rt, bp_rt, xed_rt, mom_rt } );

    REQUIRE( afs_rt->tasks.size() == 1 );
    CHECK( afs_rt->tasks[0].handler_id == "__ccb_hook_task" );
    CHECK( std::get<std::string>( afs_rt->tasks[0].payload.at( "hook_id" ) ) ==
           "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock" );
    const auto &afs_args =
        std::get<persistence::script_map_value>( afs_rt->tasks[0].payload.at( "args" ) ).get().values;
    CHECK( std::get<persistence::script_persistent_tripoint>( afs_args.at( "furn_pos" ) ).value ==
           tripoint( 12, 34, 0 ) );

    REQUIRE( mag_rt->tasks.size() == 1 );
    CHECK( std::get<std::string>( mag_rt->tasks[0].payload.at( "hook_id" ) ) ==
           "magiclysm:arcane_schools.mana_leech_player_not_worn" );
    const auto &mag_args =
        std::get<persistence::script_map_value>( mag_rt->tasks[0].payload.at( "args" ) ).get().values;
    CHECK( std::get<bool>( mag_args.at( "__ccb_every_tick" ) ) );

    REQUIRE( bp_rt->tasks.size() == 1 );
    CHECK( std::get<std::string>( bp_rt->tasks[0].payload.at( "hook_id" ) ) ==
           "bombastic_perks:perk_combat.try_configure" );

    CHECK( ccb_rt->tasks.size() == 1 );
    CHECK( std::get<std::string>( ccb_rt->tasks[0].payload.at( "hook_id" ) ) ==
           "dda:character_needs.reset_dream_counter" );

    CHECK( mom_rt->tasks.empty() );
    REQUIRE( def_rt->tasks.size() == 1 );
    CHECK( def_rt->tasks[0].owner_mod_id == "defense_mode" );
    CHECK( std::get<std::string>( def_rt->tasks[0].payload.at( "hook_id" ) ) ==
           "defense_mode:defense_waves.wave_control" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
