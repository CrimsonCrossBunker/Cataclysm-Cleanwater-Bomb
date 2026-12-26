#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_components.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/creatures/monster.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace platform = cata::lua_platform;

const activity_id ACT_CRAFT( "ACT_CRAFT" );
const activity_id ACT_TEST_CRAFT_MEDITATION( "ACT_TEST_CRAFT_MEDITATION" );
const efftype_id effect_shocker_charge( "effect_shocker_zombie_charge_up" );
const efftype_id effect_shocker_removal( "effect_shocker_zombie_charge_up_removal" );
const efftype_id effect_test_meditation( "effect_test_craft_meditation" );
const itype_id itype_craft( "craft" );
const recipe_id recipe_test_meditation( "test_zero_move_meditation" );

std::filesystem::path repo_mod_dir( const std::string &mod_folder )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "data" / "mods" / mod_folder;
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path().parent_path() /
           "data" / "mods" / mod_folder;
}

std::string read_file_text( const std::filesystem::path &path )
{
    std::ifstream in( path );
    REQUIRE( in.is_open() );
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void prepare_open_arena( avatar &you, map &here, const tripoint_bub_ms &center )
{
    clear_map_without_vision();
    clear_avatar();
    set_time_to_day();
    for( int dx = -2; dx <= 2; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            const tripoint_bub_ms pt = center + tripoint( dx, dy, 0 );
            here.ter_set( pt, ter_id( "t_dirt" ) );
            here.furn_set( pt, furn_id( "f_null" ) );
            here.i_clear( pt );
        }
    }
    you.setpos( here, center );
    you.remove_weapon();
    you.set_moves( 100 );
    ccb::domains::maps::build_map_cache( here, center.z(), false );
    here.update_visibility_cache( center.z() );
}

bool has_craft_item_on_tile( map &here, const tripoint_bub_ms &pos )
{
    for( const item &it : here.i_at( pos ) ) {
        if( it.typeId() == itype_craft ) {
            return true;
        }
    }
    return false;
}

struct isolated_lua_world {
    platform_lua_test_directory temp;
    platform_lua_test_directory mod_dir;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    global_variables::impl_t old_globals;
    WORLD isolated_world;

    explicit isolated_lua_world( const std::string &suffix ) :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        old_globals( get_globals().get_global_values() ),
        isolated_world( temp.root.filename().u8string() + "_" + suffix ) {
        REQUIRE( ( g != nullptr && world_generator != nullptr ) );
        platform::shutdown();
        clear_npcs();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 7101 ), true );
        calendar::turn = calendar::turn_zero + 1_days;
        Messages::clear_messages();
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~isolated_lua_world() {
        platform::shutdown();
        if( g != nullptr ) {
            g->runtime().set_domain_slot(
                ccb::sim::WorldDomainSlot::lua_hook_registry, old_domain_slot );
            g->runtime().set_current_world( old_world );
        }
        if( world_generator != nullptr ) {
            world_generator->current_world = old_world;
        }
        PATH_INFO::set_savedir( old_savedir );
        calendar::turn = old_turn;
        get_globals().set_global_values( std::move( old_globals ) );
        clear_npcs();
        Messages::clear_messages();
        clear_avatar();
    }

    platform::runtime &boot_single( const std::string &mod_id, const std::string &main_lua ) {
        mod_dir.write( std::filesystem::u8path( "main.lua" ), main_lua );
        const platform::mod_source src = {
            mod_id, mod_dir.root, mod_dir.root / "main.lua", platform::mod_source_type::mod
        };
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
        std::string error;
        CAPTURE( error );
        REQUIRE( platform::prepare_mods( { src }, error ) );
        REQUIRE( platform::apply_prepared_content( error ) );
        REQUIRE( platform::validate_finalized_prepared_content( error ) );
        platform::commit_prepared_mods();
        platform::runtime_world_ready( true, &g->runtime() );
        const std::shared_ptr<platform::runtime> rt =
            platform::detail::find_active_runtime( mod_id );
        REQUIRE( rt != nullptr );
        return *rt;
    }
};

sol::protected_function_result call_attack_handler(
    platform::runtime &rt, const std::string &handler_id, Creature &attacker )
{
    const auto it = rt.handlers.find( handler_id );
    REQUIRE( it != rt.handlers.end() );
    const platform::detail::callback_scope scope( rt );
    sol::table payload = rt.lua->create_table();
    payload["attacker"] = platform::detail::platform_creature_handle( rt, attacker );
    return it->second.callback( payload );
}

void do_avatar_activity_turn()
{
    avatar &you = get_avatar();
    you.set_moves( 100 );
    you.mind().activity.do_turn( you );
}

} // namespace

TEST_CASE( "craft_completion_lua_assign_timed_keeps_new_activity_without_uaf",
           "[craft_lua_uaf]" )
{
    isolated_lua_world session( "craft_lua_uaf" );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    prepare_open_arena( you, here, center );

    const std::string lua = R"lua(
local ccb = require("ccb")
local content = ccb.content
local services = ccb.services
local id = services.types.id

content.add(content.EffectType { id = "effect_test_craft_meditation", rating = "good" })
content.add(content.ActivityType {
    id = "ACT_TEST_CRAFT_MEDITATION",
    verb = content.text("meditating"),
    based_on = "time",
    rooted = true,
})

ccb.runtime.handler("test_start_meditation", function(payload)
    local ch = payload.character
    local dur = services.time.duration(1, "hour")
    local rec = services.inventory.receive_item(ch, id("item", "rock"), 1)
    assert(rec.ok, rec.error and rec.error.message or "receive_item failed")
    local eff = services.effects.add(ch, id("effect", "effect_test_craft_meditation"), dur)
    assert(eff.ok, eff.error and eff.error.message or "effects.add failed")
    local act = services.activities.assign_timed(
        ch, id("activity", "ACT_TEST_CRAFT_MEDITATION"), dur)
    assert(act.ok, act.error and act.error.message or "assign_timed failed")
end)

local rec = content.Recipe {
    id = "test_zero_move_meditation",
    name = content.text("test meditation"),
    description = content.text("test"),
    category = "CC_OTHER",
    subcategory = "CSC_OTHER_OTHER",
    skill = "survival",
    difficulty = 0,
    duration_moves = 0,
    activity_level = 2,
    autolearn = false,
    flags = { "BLIND_EASY" },
    scripted_output = true,
}
content.add(rec:on_complete("test_start_meditation"))
)lua";
    session.boot_single( "test_craft_handoff", lua );

    const recipe &rec = recipe_test_meditation.obj();
    const_cast<recipe &>( rec ).finalize();
    you.invalidate_crafting_inventory();
    you.learn_recipe( &rec );
    REQUIRE( you.has_recipe( &rec ) );
    ccb::domains::character::make_craft( you, recipe_test_meditation, 1 );
    REQUIRE( you.mind().activity );
    REQUIRE( you.mind().activity.id() == ACT_CRAFT );

    const std::function<void()> step_turn = do_avatar_activity_turn;
    const std::string debug_errors = capture_debugmsg_during( step_turn );
    INFO( debug_errors );
    CHECK( debug_errors.empty() );
    REQUIRE( you.mind().activity );
    CHECK( you.mind().activity.id() == ACT_TEST_CRAFT_MEDITATION );
    CHECK( you.mind().backlog.empty() );
    CHECK( you.has_effect( effect_test_meditation ) );
    const item_location wielded = you.get_wielded_item();
    CHECK_FALSE( ( wielded && wielded->typeId() == itype_craft ) );
    CHECK( you.amount_of( itype_craft ) == 0 );
    CHECK_FALSE( has_craft_item_on_tile( here, you.pos_bub() ) );
}

TEST_CASE( "shocker_charge_handles_removal_cooldown_and_rejected_effect_without_lua_error",
           "[shocker_charge]" )
{
    isolated_lua_world session( "shocker_charge" );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    prepare_open_arena( you, here, center );

    const std::string script = read_file_text( repo_mod_dir( "dda" ) / "attack_conditions.lua" );
    platform::runtime &rt = session.boot_single( "test_shocker_charge", script );
    monster &shocker = spawn_test_monster( "mon_zombie_electric", center + tripoint( 2, 0, 0 ),
                                           false );

    const sol::protected_function_result can_first =
        call_attack_handler( rt, "shocker_can_charge", shocker );
    REQUIRE( can_first.valid() );
    CHECK( can_first.get<bool>() );

    const sol::protected_function_result charge_first =
        call_attack_handler( rt, "shocker_charge", shocker );
    REQUIRE( charge_first.valid() );
    CHECK( shocker.get_effect_int( effect_shocker_charge ) == 1 );

    shocker.remove_effect( effect_shocker_charge );
    shocker.add_effect( effect_shocker_removal, 12_turns );

    const sol::protected_function_result can_blocked =
        call_attack_handler( rt, "shocker_can_charge", shocker );
    REQUIRE( can_blocked.valid() );
    CHECK_FALSE( can_blocked.get<bool>() );

    const sol::protected_function_result charge_blocked =
        call_attack_handler( rt, "shocker_charge", shocker );
    CHECK( charge_blocked.valid() );
    CHECK_FALSE( shocker.has_effect( effect_shocker_charge ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
