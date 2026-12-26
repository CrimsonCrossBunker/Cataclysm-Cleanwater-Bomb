#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_attire.h"
#include "domains/character/player_session_state.h"
#include "domains/computer/computer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/creatures/monster.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_furniture.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "lua_platform_test_support.h"
    #include "scripting/lua_platform/lua_platform_loader.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_runtime_internal.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
#endif

namespace
{

const activity_id ACT_CRAFT( "ACT_CRAFT" );
const itype_id itype_backpack( "backpack" );
const itype_id itype_bottle_plastic( "bottle_plastic" );
const itype_id itype_crowbar( "crowbar" );
const itype_id itype_debug_backpack( "debug_backpack" );
const itype_id itype_rock( "rock" );
const itype_id itype_water_clean( "water_clean" );
const recipe_id recipe_test_tallow( "test_tallow" );

void prepare_open_craft_arena( avatar &you, map &here, const tripoint_bub_ms &center )
{
    clear_map_without_vision();
    clear_avatar();
    set_time_to_day();
    for( int dx = -2; dx <= 8; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            const tripoint_bub_ms pt = center + tripoint( dx, dy, 0 );
            here.ter_set( pt, ter_id( "t_floor" ) );
            here.furn_set( pt, furn_id( "f_null" ) );
            here.i_clear( pt );
        }
    }
    you.setpos( here, center );
    you.set_moves( 100 );
    ccb::domains::maps::build_map_cache( here, center.z(), false );
    here.update_visibility_cache( center.z() );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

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

std::filesystem::path repo_mod_dir( const std::string &mod_folder )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "data" / "mods" / mod_folder;
    return std::filesystem::exists( candidate ) ? candidate
           : std::filesystem::path( __FILE__ ).parent_path().parent_path() / "data" / "mods" / mod_folder;
}

struct stage_e_lua_world {
    platform_lua_test_directory temp;
    platform_lua_test_directory mod_dir;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    global_variables::impl_t old_globals;
    WORLD isolated_world;

    explicit stage_e_lua_world( const std::string &suffix ) :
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
        ccb::domains::character::setID( get_avatar(), character_id( 6901 ), true );
        calendar::turn = calendar::turn_zero + 1_days;
        Messages::clear_messages();
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~stage_e_lua_world() {
        platform::shutdown();
        if( g != nullptr ) {
            g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, old_domain_slot );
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

    platform::mod_source write_mod( const std::string &mod_id, const std::string &main_lua ) const {
        mod_dir.write( std::filesystem::u8path( "main.lua" ), main_lua );
        return { mod_id, mod_dir.root, mod_dir.root / "main.lua", platform::mod_source_type::mod };
    }

    void prepare_only( const std::vector<platform::mod_source> &sources ) {
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
        std::string error;
        CAPTURE( error );
        REQUIRE( platform::prepare_mods( sources, error ) );
        REQUIRE( platform::apply_prepared_content( error ) );
        REQUIRE( platform::validate_finalized_prepared_content( error ) );
        platform::commit_prepared_mods();
    }

    platform::runtime &boot_single( const std::string &mod_id, const std::string &main_lua ) {
        prepare_only( { write_mod( mod_id, main_lua ) } );
        platform::runtime_world_ready( true, &g->runtime() );
        const std::shared_ptr<platform::runtime> rt = platform::detail::find_active_runtime( mod_id );
        REQUIRE( rt != nullptr );
        return *rt;
    }
};

sol::protected_function_result run_lua_checked( platform::runtime &rt, const std::string &code )
{
    REQUIRE( rt.lua != nullptr );
    const platform::detail::callback_scope scope( rt, &get_avatar() );
    sol::protected_function_result res = rt.lua->safe_script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
    return res;
}

int world_state_int( platform::runtime &rt, const std::string &key )
{
    return run_lua_checked(
               rt, "return require('ccb').state.world.get(" + lua_quote( key ) + ", 0)" ).get<int>();
}

#endif // CATA_ENABLE_LUA_PLATFORM

} // namespace

TEST_CASE( "stage_e_p0_07_p0_08_clean_water_craft_and_unload_container",
           "[gameplay_regression][stage_e][crafting][liquid][unload]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );

    SECTION( "P0-07 clean water craft pours into empty bottle instead of evaporating" ) {
        prepare_open_craft_arena( you, here, center );
        you.wear_item( item( itype_debug_backpack ), false );
        you.set_skill_level( skill_id( "survival" ), 3 );
        item purifier( itype_id( "char_purifier" ) );
        purifier.ammo_set( itype_id( "charcoal" ), 60 );
        REQUIRE( purifier.ammo_remaining() >= 12 );
        you.i_add( purifier );
        item dirty_bottle( itype_bottle_plastic );
        item dirty_water( itype_id( "water" ), calendar::turn, 2 );
        REQUIRE( ccb::domains::items::fill_with( dirty_bottle, dirty_water, 2 ) == 2 );
        you.i_add( dirty_bottle );
        you.i_add( item( itype_bottle_plastic ) );
        you.invalidate_crafting_inventory();
        REQUIRE( you.charges_of( itype_water_clean ) == 0 );

        ccb::domains::character::make_craft( you,  recipe_id( "water_clean_using_water_purifier" ), 1 );
        REQUIRE( you.mind().activity.id() == ACT_CRAFT );

        int liquid_prompts = 0;
        int container_prompts = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "handle_liquid::handle_liquid" ) {
                ++liquid_prompts;
                for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                    if( spec.options[i].id == "container" ) {
                        ans.selected_index = static_cast<int>( i );
                        ans.selected_id = "container";
                        break;
                    }
                }
            } else if( spec.choice_id == "handle_liquid::select_container" ) {
                ++container_prompts;
                ans.selected_index = 0;
            } else {
                ans.selected_index = 0;
                ans.confirmed = true;
            }
            return ans;
        } );

        REQUIRE( process_activity_bounded( you, 50, 200 ) );
        CHECK( ( liquid_prompts >= 1 && container_prompts >= 1 ) );
        CHECK( you.charges_of( itype_water_clean ) > 0 );
    }

    SECTION( "P0-08 unload_container drops child items while keeping worn backpack" ) {
        prepare_open_craft_arena( you, here, center );
        const auto worn_it = you.wear_item( item( itype_backpack ), false );
        REQUIRE( worn_it.has_value() );
        REQUIRE( ( *worn_it )->put_in( item( itype_rock ), pocket_type::CONTAINER ).success() );
        REQUIRE( ( *worn_it )->put_in( item( itype_crowbar ), pocket_type::CONTAINER ).success() );

        int unload_prompts = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
        g->runtime(), [&]( const ccb::protocol::ChoiceSpec & spec ) {
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "game::unload_container" ) {
                ++unload_prompts;
                ans.selected_indices = { 0 };
            }
            return ans;
        } );

        ccb::domains::game::unload_container( g->runtime(), center );
        REQUIRE( process_activity_bounded( you, 20, 50 ) );
        CHECK( unload_prompts == 1 );
        bool backpack_worn = false;
        for( const item_location &loc : you.all_items_loc() ) {
            backpack_worn |= ( loc && loc->typeId() == itype_backpack && you.is_worn( *loc ) );
        }
        CHECK( backpack_worn );
        bool has_rock = false;
        bool has_crowbar = false;
        bool has_backpack = false;
        for( const item &it : here.i_at( center ) ) {
            has_rock |= it.typeId() == itype_rock;
            has_crowbar |= it.typeId() == itype_crowbar;
            has_backpack |= it.typeId() == itype_backpack;
        }
        CHECK( ( has_rock && has_crowbar && !has_backpack ) );
    }
}

TEST_CASE( "stage_e_p0_06_nearby_book_recipe_and_batch_crafting",
           "[gameplay_regression][stage_e][crafting][book]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    prepare_open_craft_arena( you, here, center );
    you.wear_item( item( itype_debug_backpack ), false );
    you.set_skill_level( skill_id( "cooking" ), 3 );
    you.i_add( item( itype_id( "knife_hunting" ) ) );
    for( int i = 0; i < 4; ++i ) {
        you.i_add( item( itype_id( "fat" ) ) );
    }
    item cookbook( itype_id( "family_cookbook" ) );
    you.identify( cookbook );
    here.add_item( center, cookbook );
    you.invalidate_crafting_inventory();
    REQUIRE_FALSE( ccb::domains::character::get_learned_recipes( you ).contains(
                       &recipe_test_tallow.obj() ) );

    bool saw_book_recipe = false;
    const ccb::sim::ScopedInteractiveChoiceHandler handler(
        g->runtime(),
    [&]( const ccb::protocol::ChoiceSpec & spec ) {
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        if( spec.choice_id == "crafting::select_recipe" ) {
            for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
                saw_book_recipe |= ( opt.id == recipe_test_tallow.str() );
            }
            ans.selected_id = recipe_test_tallow.str();
            ans.int_value = 2;
        }
        return ans;
    } );

    ccb::domains::character::craft( you );
    CHECK( saw_book_recipe );
    REQUIRE( you.mind().activity.id() == ACT_CRAFT );
    const auto *craft_actor =
        dynamic_cast<const craft_activity_actor *>( you.mind().activity.actor.get() );
    REQUIRE( craft_actor != nullptr );
    REQUIRE( craft_actor->target() );
    CHECK( ccb::domains::items::get_making_batch_size( *craft_actor->target() ) == 2 );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

TEST_CASE( "stage_e_p0_12_multi_turn_npc_dialogue_no_bounce_or_duplicate_reward",
           "[gameplay_regression][stage_e][dialogue][npc]" )
{
    stage_e_lua_world session( "p0_12_dialogue" );
    avatar &you = get_avatar();
    const tripoint_bub_ms center( 60, 60, 0 );
    you.setpos( get_map(), center );
    you.wear_item( item( itype_debug_backpack ), false );
    const int rocks_before = you.amount_of( itype_rock );
    npc &partner = spawn_npc( center.xy() + point::east, "test_talker" );
    platform::runtime &rt = session.boot_single( "stage_e_dialogue_mod", R"lua(
local ccb = require("ccb")
ccb.dialogue.register_topic({ id = "TALK_STAGE_E_STEP_0", dynamic_line = "Step 0.",
    responses = {{ text = "Next 1", topic = "TALK_STAGE_E_STEP_1", on_action = function(ctx)
        ccb.state.world.set("reward_grants", ccb.state.world.get("reward_grants", 0) + 1)
        ctx:grant_item_to_speaker(ccb.services.types.id("item", "rock"))
    end }} })
ccb.dialogue.register_topic({ id = "TALK_STAGE_E_STEP_1", dynamic_line = "Step 1.",
    responses = {{ text = "Next 2", topic = "TALK_STAGE_E_STEP_2" }} })
ccb.dialogue.register_topic({ id = "TALK_STAGE_E_STEP_2", dynamic_line = "Step 2.",
    responses = {{ text = "Done", topic = "TALK_DONE" }} })
)lua" );

    std::vector<std::string> visited;
    const ccb::sim::ScopedInteractiveChoiceHandler handler(
        g->runtime(), [&]( const ccb::protocol::ChoiceSpec & spec ) {
        visited.push_back( spec.choice_id );
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        ans.selected_index = 0;
        return ans;
    } );

    const avatar_talk_to_result res =
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return ccb::domains::character::talk_to(
                   you, talker::create( partner ), false, false, false,
                   "TALK_STAGE_E_STEP_0", "", true );
    } );
    CHECK( res == avatar_talk_to_result::completed );
    CHECK( visited == std::vector<std::string> {
        "dialogue::topic::TALK_STAGE_E_STEP_0::0",
        "dialogue::topic::TALK_STAGE_E_STEP_1::1",
        "dialogue::topic::TALK_STAGE_E_STEP_2::2"
    } );
    CHECK( world_state_int( rt, "reward_grants" ) == 1 );
    CHECK( you.amount_of( itype_rock ) == rocks_before + 1 );
}

TEST_CASE( "stage_e_p0_16_hooks_every_eoc_deact_wakeup_on_condition_change",
           "[gameplay_regression][stage_e][lua][hooks]" )
{
    stage_e_lua_world session( "p0_16_deact" );
    avatar &you = get_avatar();
    platform::runtime &rt = session.boot_single( "stage_e_deact_mod", R"lua(
local ccb, hooks = require("ccb"), require("ccb_hooks")
hooks.define { id = "stage_e_deact_mod:p0_16.wakeup_loop", kind = "action", params = { actor = "character" },
    run = function(p)
        local has = ccb.services.effects.has(p.actor, ccb.services.types.id("effect", "bleed"))
        if not (has.ok and has.value == true) then
            ccb.services.variables.set(p.actor, "eoc_deact:STAGE_E_WAKEUP", 1)
            return false
        end
        ccb.state.world.set("wakeup_hits", ccb.state.world.get("wakeup_hits", 0) + 1)
        return true
    end }
hooks.every { id = "stage_e_deact_mod:p0_16.wakeup_loop", scope = "character",
    interval = 2, deact_key = "eoc_deact:STAGE_E_WAKEUP" }
)lua" );

    platform::runtime_process_character_recurring( you );
    calendar::turn += 2_turns;
    platform::runtime_process_character_recurring( you );
    REQUIRE( you.maybe_get_value( "eoc_deact:STAGE_E_WAKEUP" ) != nullptr );
    CHECK( world_state_int( rt, "wakeup_hits" ) == 0 );

    calendar::turn += 4_turns;
    platform::runtime_process_character_recurring( you );
    CHECK( world_state_int( rt, "wakeup_hits" ) == 0 );

    you.add_effect( efftype_id( "bleed" ), 10_minutes );
    CHECK( you.maybe_get_value( "eoc_deact:STAGE_E_WAKEUP" ) == nullptr );
    calendar::turn += 2_turns;
    platform::runtime_process_character_recurring( you );
    CHECK( world_state_int( rt, "wakeup_hits" ) >= 1 );

    you.set_value( "eoc_deact:STAGE_E_WAKEUP", "1" );
    you.toggle_trait( trait_id( "SPIRITUAL" ) );
    CHECK( you.maybe_get_value( "eoc_deact:STAGE_E_WAKEUP" ) == nullptr );
}

TEST_CASE( "stage_e_p0_17_intermittent_every_enchantment_save_load_roundtrip",
           "[gameplay_regression][stage_e][lua][save][enchantments]" )
{
    stage_e_lua_world session( "p0_17_ench" );
    avatar &you = get_avatar();
    const std::string ench_lua = R"lua(
local ccb, hooks = require("ccb"), require("ccb_hooks")
hooks.define { id = "stage_e_ench_mod:p0_17.pulse", kind = "action", params = { actor = "creature?" },
    run = function()
        ccb.state.world.set("pulse_hits", ccb.state.world.get("pulse_hits", 0) + 1)
        return true
    end }
ccb.runtime.handler("stage_e_pulse_handler", function(impact)
    hooks.call("stage_e_ench_mod:p0_17.pulse", { actor = impact and impact.target_creature or nil })
end)
ccb.content.upsert_spell(ccb.content.Spell { id = "stage_e_pulse_spell", shape = "blast",
    name = "Stage E Pulse", description = "Stage E intermittent pulse", message = "",
    flags = { "SILENT", "NO_EXPLOSION_SFX" }, valid_targets = { "self" },
    base_casting_time = 100 }:lua_impact("stage_e_pulse_handler"))
ccb.content.upsert_enchantment(ccb.content.Enchantment { id = "stage_e_intermittent_ench",
    condition = "ALWAYS" }:every(1, { id = "stage_e_pulse_spell", self = true }))
ccb.content.upsert_effect_type(ccb.content.EffectType { id = "stage_e_intermittent_effect",
    name = "Stage E Pulse", description = "Probe"
}:enchantment("stage_e_intermittent_ench"))
)lua";
    const platform::mod_source src = session.write_mod( "stage_e_ench_mod", ench_lua );
    session.prepare_only( { src } );
    platform::runtime_world_ready( true, &g->runtime() );

    you.add_effect( efftype_id( "stage_e_intermittent_effect" ), 10_minutes );
    std::ostringstream saved_char;
    {
        JsonOut jsout( saved_char );
        you.serialize( jsout );
    }
    std::string save_err;
    REQUIRE( platform::save_persistent_state( &g->runtime(), save_err ) );

    platform::runtime_world_load_started();
    session.prepare_only( { src } );
    you.clear_effects();
    const JsonValue restored_char = json_loader::from_string( saved_char.str() );
    you.deserialize( restored_char.get_object() );
    REQUIRE( you.has_effect( efftype_id( "stage_e_intermittent_effect" ) ) );
    Messages::clear_messages();

    const std::string debug_errors = capture_debugmsg_during( [&]() {
        platform::on_world_ready( false, &g->runtime(), [&]() {
            you.recalculate_enchantment_cache();
            you.enchantment_cache->activate_passive( you );
        } );
    } );
    INFO( debug_errors );
    CHECK( ( debug_errors.empty() && debug_errors.find( "before hooks_frozen" ) == std::string::npos ) );
    for( const auto &msg : Messages::recent_messages( 20 ) ) {
        CHECK( msg.second.find( "before hooks_frozen" ) == std::string::npos );
    }
    const std::shared_ptr<platform::runtime> rt =
        platform::detail::find_active_runtime( "stage_e_ench_mod" );
    REQUIRE( rt != nullptr );
    CHECK( world_state_int( *rt, "pulse_hits" ) >= 1 );
}

TEST_CASE( "stage_e_p0_18_p1_15_knockback_monster_furniture_dialogue_and_randenc",
           "[gameplay_regression][stage_e][lua][combat][dialogue]" )
{
    stage_e_lua_world session( "p0_18_p1_15" );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    prepare_open_craft_arena( you, here, center );
    const tripoint_bub_ms mon_start = center + tripoint( 2, 0, 0 );
    monster &zombie = spawn_test_monster( "mon_zombie", mon_start, false );
    const tripoint_abs_ms mon_abs = here.get_abs( mon_start );
    const tripoint_abs_ms player_abs = here.get_abs( center );

    const std::string dda_path = repo_mod_dir( "dda" ).generic_u8string();
    platform::runtime &rt = session.boot_single(
        "ccb", "package.path = package.path .. ';' .. " + lua_quote( dda_path + "/?.lua" ) +
        "\n" + R"lua(
local ccb = require("ccb")
WPH = require("logic.shared.world_portal_helpers")
require("logic.labs_dungeons")
ccb.dialogue.register_topic({ id = "TALK_STAGE_E_COMPUTER", dynamic_line = "Terminal online.",
    responses = {{ text = "Write terminal state.", topic = "TALK_DONE", on_action = function(ctx)
        local term = ctx:interlocutor()
        local set_res = ccb.services.variables.set(term, "stage_e_door", "open")
        assert(set_res.ok, "variables.set on talker_furniture must succeed")
        local get_res = ccb.services.variables.get(term, "stage_e_door")
        assert(get_res.ok and get_res.value.exists and get_res.value.value == "open")
        ctx:set_interlocutor_variable_string("stage_e_code", "4242")
        assert(ctx:interlocutor_variable_string("stage_e_code") == "4242")
    end }} })
)lua" );

    // P0-18a: services.characters.knockback accepts monster handle and pushes it.
    run_lua_checked( rt,
                     "local s = require('ccb').services\n"
                     "local mpos = s.coords.tripoint_abs_ms(" + std::to_string( mon_abs.x() ) + "," +
                     std::to_string( mon_abs.y() ) + "," + std::to_string( mon_abs.z() ) + ")\n"
                     "local ppos = s.coords.tripoint_abs_ms(" + std::to_string( player_abs.x() ) + "," +
                     std::to_string( player_abs.y() ) + "," + std::to_string( player_abs.z() ) + ")\n"
                     "local found = s.creatures.at(mpos); assert(found.ok and found.value)\n"
                     "local res = s.characters.knockback(found.value, { direction = ppos, force = 3 })\n"
                     "assert(res.ok, res.error and res.error.message or 'knockback failed')\n" );
    CHECK( zombie.pos_bub( here ).x() > mon_start.x() );

    // P0-18b: talker_furniture computer dialogue reads/writes variables cleanly.
    computer terminal( "Maze Terminal", 0, here.get_abs( center + tripoint::east ) );
    dialogue comp_dlg( talker::create( you ), talker::create( terminal ) );
    REQUIRE( comp_dlg.begin_conversation( false, "TALK_STAGE_E_COMPUTER", true ) ==
             dialogue_start_result::started );
    REQUIRE( comp_dlg.prepare_topic() );
    const std::string comp_errors = capture_debugmsg_during( [&]() {
        const std::optional<talk_topic> next =
            comp_dlg.select_response( 0, comp_dlg.response_revision(), false );
        REQUIRE( ( next.has_value() && next->id == "TALK_DONE" ) );
    } );
    comp_dlg.finish_conversation();
    INFO( comp_errors );
    CHECK( comp_errors.empty() );
    REQUIRE( ( terminal.maybe_get_value( "stage_e_door" ) != nullptr &&
               terminal.maybe_get_value( "stage_e_code" ) != nullptr ) );
    CHECK( terminal.maybe_get_value( "stage_e_door" )->str() == "open" );
    CHECK( terminal.maybe_get_value( "stage_e_code" )->str() == "4242" );

    // P1-15: near_om_loc / can_randenc_remove with empty "" global returns false cleanly.
    get_globals().set_global_value( "random_encounter_omt", "" );
    get_globals().set_global_value( "RandEnc", 1 );
    run_lua_checked( rt, R"lua(
local ccb, hooks = require("ccb"), require("ccb_hooks")
local av = ccb.services.characters.avatar()
assert(WPH.near_om_loc(av, "", 2) == false)
assert(WPH.at_om_location(av, "") == false)
assert(hooks.call("dda:labs_dungeons.randenc_remove", { actor = av }) == false)
)lua" );
}

#endif // CATA_ENABLE_LUA_PLATFORM
