#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/pimpl.h"
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_effects.h"
#include "domains/systems/mod_manager.h"
#include "domains/npc/npc.h"
#include "domains/systems/type_id.h"

static const spell_id spell_test_spell_pew( "test_spell_pew" );
static const mod_id mod_test_data( "test_data" );

TEST_CASE( "lua_platform_spell_level_query_matches_native_math_scope",
           "[lua][platform][spells][math][semantic]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();

    avatar alpha;
    npc beta;
    alpha.normalize();
    beta.normalize();
    ccb::domains::character::setID( alpha,  character_id( 6411 ), true );
    ccb::domains::character::setID( beta,  character_id( 6412 ), true );
    platform::register_npc_handle_identity( beta );
    const on_out_of_scope retire_beta( [&]() {
        platform::retire_npc_handle_identity( beta );
    } );

    REQUIRE( spell_test_spell_pew.is_valid() );
    alpha.progression().magic->learn_spell( spell_test_spell_pew, alpha, true );
    alpha.progression().magic->set_spell_level( spell_test_spell_pew, 4, &alpha );
    beta.progression().magic->learn_spell( spell_test_spell_pew, beta, true );
    beta.progression().magic->set_spell_level( spell_test_spell_pew, 2, &beta );

    const std::string empty_id;
    const std::string nul_id( "delay\0spell", 11 );
    const std::string long_id( 8193, 'x' );
    CHECK( alpha.progression().magic->get_spell( spell_test_spell_pew ).get_effective_level(
               alpha.world() ) == 4 );
    CHECK( beta.progression().magic->get_spell( spell_test_spell_pew ).get_effective_level(
               beta.world() ) == 2 );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
                "spell_level_query_semantics", 6413, lua );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    const on_out_of_scope clear_runtimes( []() {
        platform::clear_active_runtimes();
    } );
    owner->world_is_ready = true;

    const std::size_t world_generation = platform::detail::runtime_world_generation_storage();
    lua["ccb"] = ccb;
    lua["empty_id"] = empty_id;
    lua["nul_id"] = nul_id;
    lua["long_id"] = long_id;
    lua["alpha_owner"] = platform::game_handle::from_creature(
                             alpha, { "avatar", 6411, 0, 0, 0, {} },
                             owner->handle_runtime(), world_generation );
    lua["beta_owner"] = platform::game_handle::from_creature(
                            beta, { "npc", 6412, 0, 0, 0, {} },
                            owner->handle_runtime(), world_generation );

    platform::detail::callback_scope active_callback( *owner );
    const sol::protected_function_result result = lua.safe_script( R"(
        local alpha_known = ccb.services.spells.effective_level(
            alpha_owner, "test_spell_pew")
        local beta_known = ccb.services.spells.effective_level(
            beta_owner, "test_spell_pew")
        local alpha_unregistered = ccb.services.spells.effective_level(
            alpha_owner, "delay_spell")
        local alpha_highest = ccb.services.spells.effective_level(
            alpha_owner, "null")
        local alpha_empty = ccb.services.spells.effective_level(alpha_owner, empty_id)
        local alpha_nul = ccb.services.spells.effective_level(alpha_owner, nul_id)
        local alpha_long = ccb.services.spells.effective_level(alpha_owner, long_id)
        assert(alpha_known.ok and alpha_known.value == 4)
        assert(beta_known.ok and beta_known.value == 2)
        assert(alpha_unregistered.ok and alpha_unregistered.value == -1)
        assert(alpha_highest.ok and alpha_highest.value == 4)
        assert(alpha_empty.ok and alpha_empty.value == -1)
        assert(alpha_nul.ok and alpha_nul.value == -1)
        assert(alpha_long.ok and alpha_long.value == -1)
    )", sol::script_pass_on_error );
    if( !result.valid() ) {
        const sol::error error = result;
        INFO( error.what() );
    }
    REQUIRE( result.valid() );
}

TEST_CASE( "lua_platform_adjust_casting_validates_and_filters_source_mod_id",
           "[lua][platform][spells][mod]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();

    avatar alpha;
    alpha.normalize();
    ccb::domains::character::setID( alpha, character_id( 6414 ), true );
    REQUIRE( alpha.world() == nullptr );
    REQUIRE( spell_test_spell_pew.is_valid() );
    alpha.progression().magic->learn_spell( spell_test_spell_pew, alpha, true );
    alpha.progression().magic->set_spell_level( spell_test_spell_pew, 4, &alpha );
    REQUIRE( get_mod_base_id_from_src(
                 alpha.progression().magic->get_spell( spell_test_spell_pew ).get_src() ) ==
             mod_test_data );

    {
        sol::state lua;
        lua.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string );
        sol::table ccb = lua.create_table();
        const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
                    "spell_adjust_casting_mod_filter", 6414, lua, {}, &g->runtime() );
        platform::install_runtime_api( owner, lua, ccb );
        platform::set_active_runtimes( { owner }, &g->runtime() );
        const on_out_of_scope clear_runtimes( []() {
            platform::clear_active_runtimes();
        } );
        owner->world_is_ready = true;

        const std::size_t world_generation = platform::detail::runtime_world_generation_storage();
        lua["ccb"] = ccb;
        lua["alpha_owner"] = platform::game_handle::from_creature(
                                 alpha, { "avatar", 6414, 0, 0, 0, {} },
                                 owner->handle_runtime(), world_generation );

        platform::detail::callback_scope active_callback( *owner );
        const sol::protected_function_result result = lua.safe_script( R"(
            local spells = ccb.services.spells
            local id = ccb.services.types.id

            local applied = spells.adjust_casting(
                alpha_owner, "caster_level", 3, { mod = id("mod", "test_data") })
            assert(applied.ok)
            assert(applied.value.property == "caster_level")
            assert(applied.value.amount == 3)
            assert(applied.value.matched == 1)

            local level_after = spells.effective_level(alpha_owner, "test_spell_pew")
            assert(level_after.ok and level_after.value == 7)

            local magiclysm = spells.adjust_casting(
                alpha_owner, "caster_level", 5, { mod = id("mod", "magiclysm") })
            assert(magiclysm.ok and magiclysm.value.matched == 0)

            local sorcerer = spells.adjust_casting(
                alpha_owner, "caster_level", 5, { mod = id("mod", "sorcerer") })
            assert(sorcerer.ok and sorcerer.value.matched == 0)

            local dda = spells.adjust_casting(
                alpha_owner, "caster_level", 5, { mod = id("mod", "dda") })
            assert(dda.ok and dda.value.matched == 0)

            local unchanged = spells.effective_level(alpha_owner, "test_spell_pew")
            assert(unchanged.ok and unchanged.value == 7)

            local ok_unknown, err_unknown = pcall(
                spells.adjust_casting,
                alpha_owner, "caster_level", 5, { mod = id("mod", "definitely_unknown_mod_id") })
            assert(not ok_unknown)
            assert(tostring(err_unknown):find(
                "services.spells.adjust_casting requires a valid source mod id", 1, true) ~= nil)

            local ok_kind, err_kind = pcall(
                spells.adjust_casting,
                alpha_owner, "caster_level", 5, { mod = id("spell", "test_spell_pew") })
            assert(not ok_kind)
            assert(tostring(err_kind):find(
                "services.spells.adjust_casting requires GameId<mod> for the source mod", 1, true) ~= nil)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
        CHECK( alpha.progression().magic->get_spell( spell_test_spell_pew ).get_temp_level_adjustment() ==
               3 );
        CHECK( alpha.progression().magic->get_spell( spell_test_spell_pew ).get_effective_level(
                   alpha.world() ) == 7 );

        alpha.progression().magic->clear_opens_spellbook_data();
        CHECK( alpha.progression().magic->get_spell( spell_test_spell_pew ).get_temp_level_adjustment() ==
               0 );
        const sol::protected_function_result reapply = lua.safe_script( R"(
            local applied = ccb.services.spells.adjust_casting(
                alpha_owner, "caster_level", 3, { mod = ccb.services.types.id("mod", "test_data") })
            assert(applied.ok and applied.value.matched == 1)
        )", sol::script_pass_on_error );
        if( !reapply.valid() ) {
            const sol::error error = reapply;
            INFO( error.what() );
        }
        REQUIRE( reapply.valid() );
        alpha.progression().magic->evaluate_opens_spellbook_data( alpha );
        CHECK( alpha.progression().magic->get_spell( spell_test_spell_pew ).get_effective_level(
                   alpha.world() ) == 7 );
    }

    {
        npc beta;
        beta.normalize();
        beta.bind_world( &g->runtime() );
        ccb::domains::character::setID( beta, character_id( 6415 ), true );
        platform::register_npc_handle_identity( beta );
        const on_out_of_scope retire_beta( [&]() {
            platform::retire_npc_handle_identity( beta );
        } );
        beta.progression().magic->learn_spell( spell_test_spell_pew, beta, true );
        beta.progression().magic->set_spell_level( spell_test_spell_pew, 2, &beta );

        sol::state lua_fallback;
        lua_fallback.open_libraries( sol::lib::base, sol::lib::table, sol::lib::string );
        sol::table ccb_fallback = lua_fallback.create_table();
        const std::shared_ptr<platform::runtime> owner_no_world = platform::make_runtime(
                    "spell_adjust_casting_char_world_fallback", 6415, lua_fallback, {}, nullptr );
        REQUIRE( owner_no_world->handle_runtime().world_runtime() == nullptr );
        platform::install_runtime_api( owner_no_world, lua_fallback, ccb_fallback );
        platform::set_active_runtimes( { owner_no_world }, nullptr );
        const on_out_of_scope clear_runtimes( []() {
            platform::clear_active_runtimes();
        } );
        owner_no_world->world_is_ready = true;

        const std::size_t world_generation = platform::detail::runtime_world_generation_storage();
        lua_fallback["ccb"] = ccb_fallback;
        lua_fallback["beta_owner"] = platform::game_handle::from_creature(
                                         beta, { "npc", 6415, 0, 0, 0, {} },
                                         owner_no_world->handle_runtime(), world_generation );

        platform::detail::callback_scope active_callback( *owner_no_world );
        const sol::protected_function_result result = lua_fallback.safe_script( R"(
            local applied = ccb.services.spells.adjust_casting(
                beta_owner, "caster_level", 2, { mod = ccb.services.types.id("mod", "test_data") })
            assert(applied.ok and applied.value.matched == 1)
            local level_after = ccb.services.spells.effective_level(beta_owner, "test_spell_pew")
            assert(level_after.ok and level_after.value == 4)
        )", sol::script_pass_on_error );
        if( !result.valid() ) {
            const sol::error error = result;
            INFO( error.what() );
        }
        REQUIRE( result.valid() );
        CHECK( beta.progression().magic->get_spell( spell_test_spell_pew ).get_effective_level(
                   beta.world() ) == 4 );
    }
}

TEST_CASE( "magiclysm_spell_level_helper_passes_string_id_to_effective_level",
           "[lua][platform][spells][magiclysm][regression]" )
{
    namespace platform = cata::lua_platform;
    platform::clear_active_runtimes();

    avatar alpha;
    alpha.normalize();
    ccb::domains::character::setID( alpha, character_id( 6421 ), true );
    REQUIRE( spell_test_spell_pew.is_valid() );
    alpha.progression().magic->learn_spell( spell_test_spell_pew, alpha, true );
    alpha.progression().magic->set_spell_level( spell_test_spell_pew, 5, &alpha );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::package, sol::lib::table,
                        sol::lib::string, sol::lib::math );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<platform::runtime> owner = platform::make_runtime(
            "magiclysm_spell_level_helper_regression", 6421, lua );
    platform::install_runtime_api( owner, lua, ccb );
    platform::set_active_runtimes( { owner } );
    const on_out_of_scope clear_runtimes( []() {
        platform::clear_active_runtimes();
    } );
    owner->world_is_ready = true;

    const std::size_t world_generation = platform::detail::runtime_world_generation_storage();
    lua["ccb"] = ccb;
    lua["package"]["loaded"]["ccb"] = ccb;
    lua["alpha_owner"] = platform::game_handle::from_creature(
                             alpha, { "avatar", 6421, 0, 0, 0, {} },
                             owner->handle_runtime(), world_generation );

    platform::detail::callback_scope active_callback( *owner );
    const sol::protected_function_result result = lua.safe_script( R"(
        package.loaded["logic.shared.magic_world"] = { attach = function() end }
        local chunk, err = loadfile("data/mods/Magiclysm/logic/shared/magic_helpers.lua")
        assert(chunk, err)
        local MH = chunk()
        assert(MH.spell_level(alpha_owner, "test_spell_pew") == 5)
        assert(MH.spell_level(alpha_owner, "nonexistent_spell_id") == 0)
        assert(MH.spell_level(alpha_owner, ccb.services.types.id("spell", "test_spell_pew")) == 0)
    )", sol::script_pass_on_error );
    if( !result.valid() ) {
        const sol::error error = result;
        FAIL( error.what() );
    }
    REQUIRE( result.valid() );
}

#endif // CATA_ENABLE_LUA_PLATFORM
