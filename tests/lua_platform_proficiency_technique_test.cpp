#include "lua_platform_proficiency_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character_martial_arts.h"
#include "domains/character/skill.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/systems/rng.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

static const matype_id style_karate( "style_karate" );
static const proficiency_id proficiency_prof_carving( "prof_carving" );
static const skill_id skill_unarmed( "unarmed" );

TEST_CASE( "lua_platform_proficiency_technique_sampling_matches_native_rng",
           "[lua][platform][proficiencies][semantic]" )
{
    lua_proficiency_semantic_fixture fx( "proficiency_technique_sampling", 4324,
                                         proficiency_prof_carving );
    const std::vector<std::string> selectors = { "u", "npc" };

    fx.run_world_ready( [&]() {
        const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
        const on_out_of_scope restore_rng( [&saved_rng]() {
            rng_get_engine() = saved_rng;
        } );
        const cata::lua_platform::game_handle_runtime runtime_identity =
            cata::lua_platform::detail::runtime_handle_identity( fx.runtime );
        const std::size_t world_generation = cata::lua_platform::runtime_world_generation();
        cata::lua_platform::dialogue::begin_session(
            fx.conversation, runtime_identity, world_generation );
        const on_out_of_scope retire_selection( [&]() {
            cata::lua_platform::dialogue::end_session( fx.conversation );
        } );
        const cata::lua_platform::dialogue::dialogue_session_ptr selection_session =
            cata::lua_platform::dialogue::session_for(
                fx.conversation, "TALK_PROFICIENCY_SELECTION", runtime_identity, world_generation );
        cata::lua_platform::dialogue::context selection_context(
            fx.lua.lua_state(), fx.conversation, "TALK_PROFICIENCY_SELECTION", false,
            "proficiency selection context is stale", {}, selection_session,
            runtime_identity, world_generation );
        REQUIRE( selection_context.valid() );
        const sol::protected_function_result sampler_loaded = fx.lua.safe_script(
                "return function(ctx, c, d, b, blacklist) "
                "return ctx:sample_technique(c, d, b, blacklist) end", sol::script_pass_on_error );
        REQUIRE( sampler_loaded.valid() );
        const sol::protected_function sample_technique = sampler_loaded.get<sol::protected_function>();
        fx.player.set_skill_level( skill_unarmed, 10 );
        fx.player.progression().martial_arts_data->add_martialart( style_karate );
        fx.player.progression().martial_arts_data->set_style( style_karate );
        const std::string nul_blacklist_id( "tec_karate_rapid\0missing",
                                            sizeof( "tec_karate_rapid\0missing" ) - 1 );
        const std::vector<std::vector<std::string>> blacklists = {
            {}, { "", "tec_unknown_raw", nul_blacklist_id, "无此招式", std::string( 10000, 'x' ) },
            {
                "tec_karate_rapid", "tec_karate_precise", "tec_karate_roundhouse",
                "tec_karate_staff", "tec_karate_staff_crit"
            },
            std::vector<std::string>( 300, nul_blacklist_id )
        };
        bool saw_selected_technique = false;
        for( const auto &blacklist : blacklists ) {
            std::vector<matec_id> native_blacklist;
            sol::table raw_blacklist = fx.lua.create_table();
            for( std::size_t index = 0; index < blacklist.size(); ++index ) {
                native_blacklist.emplace_back( blacklist[index] );
                raw_blacklist[index + 1] = blacklist[index];
            }
            for( int flags = 0; flags < 8; ++flags ) {
                const bool critical = flags & 1;
                const bool dodge_counter = flags & 2;
                const bool block_counter = flags & 4;
                sol::table options = fx.lua.create_table();
                options["critical"] = critical;
                options["dodge_counter"] = dodge_counter;
                options["block_counter"] = block_counter;
                options["blacklist"] = raw_blacklist;
                for( const unsigned int seed : {
                         4911U, 4912U
                     } ) {
                    rng_set_engine_seed( seed );
                    const std::string native_id =
                        fx.conversation.const_actor( false )->get_random_technique(
                            fx.partner, critical, dodge_counter, block_counter,
                            native_blacklist ).str();
                    const cata_default_random_engine native_rng_after = rng_get_engine(); // NOLINT(cata-determinism)
                    rng_set_engine_seed( seed );
                    const sol::table selected = fx.value_of( fx.services["characters"]["choose_technique"],
                                                fx.alpha_handle, fx.beta_handle, options ).as<sol::table>();
                    const std::string platform_id =
                        selected["technique"].get<cata::lua_platform::script_game_id>().value();
                    CAPTURE( flags, seed, blacklist.size(), native_id, platform_id );
                    CHECK( platform_id == native_id );
                    CHECK( selected["found"].get<bool>() == ( native_id != tec_none.str() ) );
                    CHECK( selected["accepted"].get<bool>() == ( native_id != tec_none.str() ) );
                    CHECK( rng_get_engine() == native_rng_after );
                    // Actual read-phase Lua binding uses the live native
                    // pair and consumes exactly the same shared RNG state.
                    rng_set_engine_seed( seed );
                    const sol::protected_function_result sampled = sample_technique(
                            selection_context, critical, dodge_counter, block_counter, raw_blacklist );
                    REQUIRE( sampled.valid() );
                    CHECK( sampled.get<std::string>() == native_id );
                    CHECK( rng_get_engine() == native_rng_after );
                    saw_selected_technique = saw_selected_technique || native_id != tec_none.str();
                    for( const std::string &selector : selectors ) {
                        CHECK( fx.knows_proficiency( selector, platform_id ) ==
                               fx.value_of( fx.services["proficiencies"]["has_id_text"],
                                            fx.handle_for_selector( selector ), platform_id ).as<bool>() );
                    }
                }
            }
        }
        CHECK( saw_selected_technique );

        rng_set_engine_seed( 4911 );
        const sol::table selected = fx.value_of( fx.services["characters"]["choose_technique"],
                                    fx.alpha_handle, fx.beta_handle ).as<sol::table>();
        const std::string platform_id =
            selected["technique"].get<cata::lua_platform::script_game_id>().value();
        for( const std::string &selector : selectors ) {
            CHECK( fx.knows_proficiency( selector, platform_id ) ==
                   fx.value_of( fx.services["proficiencies"]["has_id_text"],
                                fx.handle_for_selector( selector ), platform_id ).as<bool>() );
        }

        cata::lua_platform::dialogue::end_session( fx.conversation );
        CHECK_FALSE( selection_context.valid() );
        const cata_default_random_engine rng_before_stale = rng_get_engine(); // NOLINT(cata-determinism)
        const sol::protected_function_result stale_sample = sample_technique(
                selection_context, false, false, false, sol::nil );
        CHECK_FALSE( stale_sample.valid() );
        CHECK( rng_get_engine() == rng_before_stale );

        // A non-Character speaker inherits the native empty-ID fallback,
        // rather than being converted into a fictitious Character handle.
        dialogue topic_speaker( std::make_unique<talker_topic>(), get_talker_for( fx.partner ) );
        if( g != nullptr ) {
            topic_speaker.bind_world( &g->runtime() );
        }
        cata::lua_platform::dialogue::begin_session(
            topic_speaker, runtime_identity, world_generation );
        const on_out_of_scope retire_topic_speaker( [&]() {
            cata::lua_platform::dialogue::end_session( topic_speaker );
        } );
        const cata::lua_platform::dialogue::dialogue_session_ptr fallback_session =
            cata::lua_platform::dialogue::session_for(
                topic_speaker, "TALK_PROFICIENCY_FALLBACK", runtime_identity, world_generation );
        cata::lua_platform::dialogue::context fallback_context(
            fx.lua.lua_state(), topic_speaker, "TALK_PROFICIENCY_FALLBACK", false,
            "proficiency fallback context is stale", {}, fallback_session,
            runtime_identity, world_generation );
        const cata_default_random_engine rng_before_fallback = rng_get_engine(); // NOLINT(cata-determinism)
        const std::string native_fallback = topic_speaker.const_actor( false )->get_random_technique(
                                                fx.partner, false, false, false ).str();
        REQUIRE( native_fallback.empty() );
        const sol::protected_function_result sampled_fallback = sample_technique(
                fallback_context, false, false, false, sol::nil );
        REQUIRE( sampled_fallback.valid() );
        CHECK( sampled_fallback.get<std::string>() == native_fallback );
        CHECK( rng_get_engine() == rng_before_fallback );

        // Native callers must supply a Creature target. An invalid pair
        // fails before selection instead of dereferencing a null target.
        dialogue topic_target( get_talker_for( fx.player ), std::make_unique<talker_topic>() );
        if( g != nullptr ) {
            topic_target.bind_world( &g->runtime() );
        }
        cata::lua_platform::dialogue::begin_session(
            topic_target, runtime_identity, world_generation );
        const on_out_of_scope retire_topic_target( [&]() {
            cata::lua_platform::dialogue::end_session( topic_target );
        } );
        const cata::lua_platform::dialogue::dialogue_session_ptr invalid_session =
            cata::lua_platform::dialogue::session_for(
                topic_target, "TALK_PROFICIENCY_INVALID_TARGET", runtime_identity, world_generation );
        cata::lua_platform::dialogue::context invalid_context(
            fx.lua.lua_state(), topic_target, "TALK_PROFICIENCY_INVALID_TARGET", false,
            "proficiency invalid target context is stale", {}, invalid_session,
            runtime_identity, world_generation );
        const sol::protected_function_result invalid_target = sample_technique(
                invalid_context, false, false, false, sol::nil );
        CHECK_FALSE( invalid_target.valid() );
        CHECK( rng_get_engine() == rng_before_fallback );
    } );
}

TEST_CASE( "lua_platform_roll_contested_matches_native_rng_semantics",
           "[lua][platform][random][semantic]" )
{
    cata::lua_platform::clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math );
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime( "roll_contested_semantics", 4304, lua );
    const on_out_of_scope cleanup( []() {
        cata::lua_platform::clear_active_runtimes();
    } );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    cata::lua_platform::set_active_runtimes( { runtime } );
    lua["ccb"] = ccb;

    struct native_roll_case {
        int die_min;
        int die_max;
        double roll;
        double difficulty;
    };
    const std::vector<native_roll_case> native_cases = {
        { 1, 10, 2.0, 5.0 },
        { 1, 8, 2.5, 5.5 },
        { 0, 1, 2.0, 5.0 },
        { -3, 1, 2.0, 5.0 },
    };
    // NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp,cata-determinism)
    cata_default_random_engine expected_native_engine;
    lua.set_function( "native_roll_contested", [&native_cases, &expected_native_engine](
    const int index, const unsigned int seed ) {
        rng_set_engine_seed( seed );
        const native_roll_case &rc = native_cases.at( index - 1 );
        const bool result = ( rng( rc.die_min, rc.die_max ) + rc.roll ) > rc.difficulty;
        expected_native_engine = rng_get_engine();
        // Let the following Platform native_int call draw from the same seed.
        rng_set_engine_seed( seed );
        return result;
    } );
    lua.set_function( "check_roll_contested", [&expected_native_engine]( const bool same ) {
        CHECK( same );
        CHECK( rng_get_engine() == expected_native_engine );
    } );
    const sol::protected_function_result installed = lua.safe_script( R"(
local cases = {
    { 1, 10, 2.0, 5.0 },
    { 1, 8, 2.5, 5.5 },
    { 0, 1, 2.0, 5.0 },
    { -3, 1, 2.0, 5.0 },
}
ccb.runtime.handler("compare_rolls", function()
    local random = ccb.services.random
    for index, case in ipairs(cases) do
        for _, seed in ipairs({ 4911, 4912, 4913, 4914 }) do
            local native_result = native_roll_contested(index, seed)
            local migrated_result = random.native_int(case[1], case[2]) +
                (0.0 + case[3]) > (0.0 + case[4])
            check_roll_contested(native_result == migrated_result)
        end
    end
    done = true
end)
ccb.runtime.on("world_ready", "compare_rolls")
)" );
    REQUIRE( installed.valid() );
    cata::lua_platform::runtime_world_ready( true );
    CHECK( lua["done"].get_or( false ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
