#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "item.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "domains/npc/npc.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace platform = cata::lua_platform;

std::string lua_quote( const std::string &value )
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

struct stage3_runtime_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    WORLD isolated_world;

    explicit stage3_runtime_session( const std::string &suffix ) :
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
        clear_npcs();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 5801 ), true );
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~stage3_runtime_session() {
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
        clear_npcs();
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

platform::mod_source make_stage3_mod(
    const platform_lua_test_directory &dir, const std::string &mod_id,
    const std::string &main_lua, const std::string &deps_lua = "" )
{
    if( !deps_lua.empty() ) {
        dir.write( std::filesystem::u8path( "mod.lua" ),
                   "local ccb = require(\"ccb\")\nreturn ccb.ModDefinition {\n"
                   "    id = " + lua_quote( mod_id ) + ", name = " + lua_quote( mod_id ) +
                   ", version = '0.1.0',\n    dependencies = { " + deps_lua + " },\n}\n" );
    }
    dir.write( std::filesystem::u8path( "main.lua" ), main_lua );
    return platform::mod_source {
        mod_id,
        dir.root,
        dir.root / "main.lua",
        platform::mod_source_type::mod
    };
}

void exec_lua( platform::runtime &rt, const std::string &code )
{
    REQUIRE( rt.lua != nullptr );
    platform::detail::callback_scope scope( rt, &get_avatar() );
    const sol::protected_function_result result = rt.lua->safe_script( code );
    if( !result.valid() ) {
        const sol::error err = result;
        FAIL( err.what() );
    }
}

} // namespace

TEST_CASE( "lua_platform_hooks_stage3_audited_helpers_and_npc_loops",
           "[lua][platform][hooks][stage3]" )
{
    stage3_runtime_session session( "audited_helpers" );
    avatar &player = get_avatar();
    player.setpos( get_map(), tripoint_bub_ms( 25, 25, 0 ) );
    player.i_add( item( itype_id( "rock" ) ) );
    const character_id npc_id =
        get_map().place_npc( point_bub_ms( 26, 25 ), npc_template_id( "test_talker" ) );
    g->load_npcs();
    REQUIRE( g->find_npc( npc_id ) != nullptr );

    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory mag_dir;
    const platform_lua_test_directory mom_dir;
    const platform_lua_test_directory afs_dir;
    const platform_lua_test_directory xed_dir;
    const platform_lua_test_directory probe_dir;

    const std::string dda_path = stage3_mod_dir( "dda" ).generic_u8string();
    const std::string mag_path = stage3_mod_dir( "Magiclysm" ).generic_u8string();
    const std::string mom_path = stage3_mod_dir( "MindOverMatter" ).generic_u8string();
    const std::string afs_path = stage3_mod_dir( "aftershock_exoplanet" ).generic_u8string();
    const std::string xed_path = stage3_mod_dir( "Xedra_Evolved" ).generic_u8string();

    session.boot( {
        make_stage3_mod( ccb_dir, "ccb",
                         "package.path = package.path .. ';' .. " + lua_quote( dda_path + "/?.lua" ) +
                         "\nrequire('logic.character_needs_sleep_dreams')\n" ),
        make_stage3_mod( mag_dir, "magiclysm",
                         "package.path = package.path .. ';' .. " + lua_quote( mag_path + "/?.lua" ) +
                         "\nMH = require('logic.shared.magic_helpers')\nrequire('dialogue.handlers')\n" ),
        make_stage3_mod( mom_dir, "mindovermatter",
                         "package.path = package.path .. ';' .. " + lua_quote( mom_path + "/?.lua" ) +
                         "\nH = require('logic.shared.helpers')\nrequire('logic.teleportation_gateways_core')\n" ),
        make_stage3_mod( afs_dir, "aftershock_exoplanet",
                         "package.path = package.path .. ';' .. " + lua_quote( afs_path + "/?.lua" ) +
                         "\nH = require('logic.shared.helpers')\nrequire('logic.spaceship_navigation')\n" ),
        make_stage3_mod( xed_dir, "xedra_evolved",
                         "package.path = package.path .. ';' .. " + lua_quote( xed_path + "/?.lua" ) +
                         "\nC = require('logic.shared.core')\nrequire('logic.conditions')\n"
                         "require('logic.changeling_courts_spring_summer')\nrequire('logic.lilin')\n",
                         "'ccb'" ),
        make_stage3_mod( probe_dir, "stage3_probe", R"lua(
local hooks = require("ccb_hooks")
_G.__hits = { afs = 0, mom = 0, xed = 0 }
hooks.override("aftershock_exoplanet:spaceship_navigation.ship_tp", {
    run = function(p) if p and p.actor then _G.__hits.afs = _G.__hits.afs + 1 end return true end,
})
hooks.override("mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_3", {
    run = function(p) if p and p.actor then _G.__hits.mom = _G.__hits.mom + 1 end return true end,
})
hooks.override("xedra:lilin_werewolf.lilin_plague_demon_proximity_plague_npc", {
    run = function(p) if p and p.actor then _G.__hits.xed = _G.__hits.xed + 1 end return true end,
})
)lua" ),
    } );

    const std::shared_ptr<platform::runtime> mag_rt =
        platform::detail::find_active_runtime( "magiclysm" );
    const std::shared_ptr<platform::runtime> mom_rt =
        platform::detail::find_active_runtime( "mindovermatter" );
    const std::shared_ptr<platform::runtime> afs_rt =
        platform::detail::find_active_runtime( "aftershock_exoplanet" );
    const std::shared_ptr<platform::runtime> xed_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    const std::shared_ptr<platform::runtime> probe_rt =
        platform::detail::find_active_runtime( "stage3_probe" );
    REQUIRE( mag_rt );
    REQUIRE( mom_rt );
    REQUIRE( afs_rt );
    REQUIRE( xed_rt );
    REQUIRE( probe_rt );

    exec_lua( *mag_rt, R"lua(
local services = require("ccb").services
local av = services.characters.avatar()
assert(type(services.npcs.missions.add_assigned) == "function")
assert(services.npcs.missions.assign == nil)
assert(MH.has_trait(av, "SPIRITUAL") == false)
services.mutations.grant(av, services.types.id("mutation", "SPIRITUAL"))
assert(MH.has_trait(av, "SPIRITUAL") == true)
local items = services.inventory.carried_items(av).value
assert(#items >= 1)
local rock = items[1]
local expected_mg = services.items.snapshot(rock).value.weight:value("milligram")
assert(expected_mg > 0)
assert(MH.creature_weight_mg(rock) == expected_mg)
assert(MH.creature_weight_mg(av) > 0)
)lua" );

    exec_lua( *afs_rt, R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local av = ccb.services.characters.avatar()
local rock = ccb.services.inventory.carried_items(av).value[1]
local expected_mg = ccb.services.items.snapshot(rock).value.weight:value("milligram")
assert(H.creature_weight(rock) == expected_mg)
assert(H.creature_weight(av) > 0)
local nr = ccb.services.npcs.loaded()
assert(nr.ok == true and nr.items == nil and type(nr.value) == "table" and #nr.value >= 1)
hooks.call("aftershock_exoplanet:spaceship_navigation.ship_npc", { actor = av })
)lua" );

    exec_lua( *mom_rt, R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local av = ccb.services.characters.avatar()
assert(H.has_trait(av, "SPIRITUAL") == true)
H.lose_trait(av, "SPIRITUAL")
assert(H.has_trait(av, "SPIRITUAL") == false)
local nr = ccb.services.npcs.loaded()
assert(#nr.value >= 1)
local nsnap = H.npc_snap(nr.value[1].handle)
assert(nsnap ~= nil and nsnap.handle ~= nil)
local rock = ccb.services.inventory.carried_items(av).value[1]
local is = ccb.services.items.snapshot(rock).value
assert(H.creature_weight(rock) == is.weight:value("milligram"))
assert(H.creature_volume(rock) == is.volume:value("milliliter"))
assert(H.creature_weight(av) > 0)
hooks.call("mom:teleportation_gateways.teleporter_the_hounds_follow_gateway_2", { actor = av })
)lua" );

    Messages::clear_messages();
    exec_lua( *xed_rt, R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local av = ccb.services.characters.avatar()
local rock = ccb.services.inventory.carried_items(av).value[1]
assert(C.creature_volume(rock) == ccb.services.items.snapshot(rock).value.volume:value("milliliter"))
assert(hooks.provider_info("dda:character_needs.sunrise_morale_overrides").run_owner_mod_id == "xedra_evolved")
assert(hooks.provider_info("dda:character_needs.sunset_morale_overrides").run_owner_mod_id == "xedra_evolved")
assert(hooks.query("dda:character_needs.sunrise_morale_overrides", { actor = av }) == true)
assert(hooks.query("dda:character_needs.sunset_morale_overrides", { actor = av }) == true)
assert(hooks.query("dda:character_needs.you_are_fair_folk", { actor = av }) == false)
hooks.call("xedra:lilin_werewolf.lilin_plague_demon_proximity_plague", { actor = av })
)lua" );
    CHECK( Messages::recent_messages_with_formatting( 10 ).empty() );

    exec_lua( *probe_rt, R"lua(
assert(_G.__hits.afs >= 1, "expected spaceship_navigation.ship_npc to dispatch loaded NPC")
assert(_G.__hits.mom >= 1, "expected teleporter_the_hounds_follow_gateway_2 to dispatch loaded NPC")
assert(_G.__hits.xed >= 2, "expected lilin plague proximity to dispatch loaded NPC twice")
)lua" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
