#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/creatures/creature.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/bionics.h"
#include "cata_catch.h"
#include "game.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/systems/magic.h"
#include "domains/character/mutation.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/rng.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

static const bionic_id bio_batteries( "bio_batteries" );
static const itype_id itype_brewing_cookbook( "brewing_cookbook" );
static const recipe_id recipe_brew_mead( "brew_mead" );
static const skill_id skill_cooking( "cooking" );
static const spell_id spell_test_spell_pew( "test_spell_pew" );
static const trait_id trait_FELINE_EARS( "FELINE_EARS" );
static const trait_id trait_QUICK( "QUICK" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );

namespace cata::lua_platform
{
class runtime;
} // namespace cata::lua_platform

namespace
{

std::string roll_remainder_effect_json( const std::string &kind,
                                        const std::vector<std::string> &ids )
{
    std::ostringstream json;
    json << R"({"u_roll_remainder":[)";
    for( std::size_t index = 0; index < ids.size(); ++index ) {
        if( index > 0 ) {
            json << ',';
        }
        json << '"' << ids[index] << '"';
    }
    json << R"(],"type":")" << kind << R"("})";
    return json.str();
}

void run_native_roll_remainder( Character &character, const std::string &kind,
                                const std::vector<std::string> &ids )
{
    talk_effect_t effect;
    effect.parse_sub_effect( json_loader::from_string(
                                 roll_remainder_effect_json( kind, ids ) ).get_object(),
                             "lua_platform_progression_semantics" );
    dialogue context( get_talker_for( character ), nullptr );
    if( g != nullptr ) {
        context.bind_world( &g->runtime() );
    }
    for( const talk_effect_fun_t &operation : effect.effects ) {
        operation( context );
    }
}

void prepare_book_recipe_availability( Character &character )
{
    const item_location book = character.i_add( item( itype_brewing_cookbook ) );
    character.identify( *book );
    character.set_skill_level( skill_cooking, 3 );
    character.set_knowledge_level( skill_cooking, 3 );
    character.invalidate_crafting_inventory();
}

} // namespace

TEST_CASE( "lua_platform_progression_grant_random_missing_matches_native_roll_remainder",
           "[lua][platform][progression][semantic]" )
{
    using namespace cata::lua_platform;
    clear_active_runtimes();
    const cata_default_random_engine saved_rng = rng_get_engine(); // NOLINT(cata-determinism)
    const on_out_of_scope restore_rng( [&saved_rng]() {
        rng_get_engine() = saved_rng;
    } );

    avatar native_actor;
    if( g != nullptr ) {
        native_actor.bind_world( &g->runtime() );
    }
    avatar platform_actor;
    if( g != nullptr ) {
        platform_actor.bind_world( &g->runtime() );
    }
    native_actor.normalize();
    platform_actor.normalize();
    ccb::domains::character::setID( native_actor,  character_id( 6401 ), true );
    ccb::domains::character::setID( platform_actor,  character_id( 6402 ), true );
    native_actor.set_mutation( trait_QUICK );
    platform_actor.set_mutation( trait_QUICK );
    ccb::domains::character::set_max_power_level( native_actor,  10_kJ );
    ccb::domains::character::set_max_power_level( platform_actor,  10_kJ );
    prepare_book_recipe_availability( native_actor );
    prepare_book_recipe_availability( platform_actor );

    REQUIRE( recipe_brew_mead.is_valid() );
    // A book makes the recipe available for crafting, but the talker method
    // used by f_roll_remainder reports only recipes already learned.
    REQUIRE_FALSE( native_actor.knows_recipe( &recipe_brew_mead.obj() ) );
    REQUIRE( ccb::domains::character::get_recipes_from_books( native_actor,  native_actor.crafting_inventory() ).contains(
                 &recipe_brew_mead.obj() ) );
    REQUIRE_FALSE( get_talker_for( native_actor )->has_recipe( recipe_brew_mead ) );
    REQUIRE_FALSE( platform_actor.knows_recipe( &recipe_brew_mead.obj() ) );
    REQUIRE( ccb::domains::character::get_recipes_from_books( platform_actor,  platform_actor.crafting_inventory() ).contains(
                 &recipe_brew_mead.obj() ) );
    REQUIRE_FALSE( get_talker_for( platform_actor )->has_recipe( recipe_brew_mead ) );

    std::vector<std::string> weighted_mutation_ids = { "QUICK" };
    weighted_mutation_ids.insert( weighted_mutation_ids.end(), 31, "FELINE_EARS" );
    weighted_mutation_ids.insert( weighted_mutation_ids.end(), 32, "SNAIL_TRAIL" );
    REQUIRE( weighted_mutation_ids.size() == 64 );

    constexpr unsigned int seed = 84621;
    rng_set_engine_seed( seed );
    run_native_roll_remainder( native_actor, "mutation", weighted_mutation_ids );
    const bool native_has_feline_ears = native_actor.has_trait( trait_FELINE_EARS );
    const bool native_has_snail_trail = native_actor.has_trait( trait_SNAIL_TRAIL );
    REQUIRE( native_has_feline_ears != native_has_snail_trail );
    const std::string native_mutation_id = native_has_feline_ears ? "FELINE_EARS" : "SNAIL_TRAIL";
    const int native_mutation_following_draw = rng( -100, 100 );

    rng_set_engine_seed( seed );
    run_native_roll_remainder( native_actor, "mutation", { "QUICK" } );
    const int native_no_missing_following_draw = rng( -100, 100 );

    rng_set_engine_seed( seed );
    run_native_roll_remainder( native_actor, "spell", { "test_spell_pew" } );
    REQUIRE( get_talker_for( native_actor )->get_spell_level( spell_test_spell_pew ) == 1 );
    const int native_spell_following_draw = rng( -100, 100 );

    rng_set_engine_seed( seed );
    run_native_roll_remainder( native_actor, "bionic", { "bio_batteries" } );
    REQUIRE( native_actor.has_bionic( bio_batteries ) );
    const int native_bionic_following_draw = rng( -100, 100 );

    rng_set_engine_seed( seed );
    run_native_roll_remainder( native_actor, "recipe", { "brew_mead" } );
    REQUIRE( native_actor.knows_recipe( &recipe_brew_mead.obj() ) );
    REQUIRE( get_talker_for( native_actor )->has_recipe( recipe_brew_mead ) );
    const int native_book_recipe_following_draw = rng( -100, 100 );

    sol::state lua;
    lua.open_libraries( sol::lib::base, sol::lib::math, sol::lib::table );
    sol::table ccb = lua.create_table();
    const std::shared_ptr<runtime> owner = make_runtime( "progression_semantics", 6403, lua );
    const on_out_of_scope cleanup( []() {
        clear_active_runtimes();
    } );
    install_runtime_api( owner, lua, ccb );
    set_active_runtimes( { owner } );
    lua["ccb"] = ccb;
    lua["native_seed"] = seed;
    lua["mutation_candidates"] = lua.create_table( weighted_mutation_ids.size(), 0 );
    sol::table mutation_candidates = lua["mutation_candidates"];
    for( std::size_t index = 0; index < weighted_mutation_ids.size(); ++index ) {
        mutation_candidates[index + 1] = weighted_mutation_ids[index];
    }
    lua.set_function( "seed_native_rng", []( const unsigned int selected_seed ) {
        rng_set_engine_seed( selected_seed );
    } );
    lua.set_function( "make_actor_handle", [&]() {
        return game_handle::from_creature(
                   platform_actor,
        { "avatar", platform_actor.getID().get_value(), 0, 0, 0, {} },
        cata::lua_platform::detail::runtime_handle_identity( owner ), runtime_world_generation() );
    } );

    const sol::protected_function_result installed = lua.safe_script( R"(
local progression = ccb.services.progression
local random = ccb.services.random
local function typed_ids(kind, values)
    local result = {}
    for index, value in ipairs(values) do
        result[index] = ccb.services.types.id(kind, value)
    end
    return result
end
ccb.runtime.handler("check_progression", function()
local actor = make_actor_handle()
local function grant(kind, values)
    local result = progression.grant_random_missing(actor, kind, typed_ids(kind, values))
    assert(result.ok, result.error and result.error.message or "progression grant failed")
    return result
end
local too_many_ids = {}
for index = 1, 65 do
    too_many_ids[index] = ccb.services.types.id("mutation", "QUICK")
end
untyped_ids_rejected = not pcall(progression.grant_random_missing, actor, "mutation", { "QUICK" })
wrong_kind_ids_rejected = not pcall(progression.grant_random_missing, actor, "mutation",
    { ccb.services.types.id("spell", "test_spell_pew") })
empty_ids_rejected = not pcall(progression.grant_random_missing, actor, "mutation", {})
oversized_list_rejected = not pcall(progression.grant_random_missing, actor, "mutation", too_many_ids)
seed_native_rng(native_seed)
mutation_result = grant("mutation", mutation_candidates)
mutation_following_draw = random.native_int(-100, 100)
seed_native_rng(native_seed)
no_missing_result = grant("mutation", { "QUICK" })
no_missing_following_draw = random.native_int(-100, 100)
seed_native_rng(native_seed)
spell_result = grant("spell", { "test_spell_pew" })
spell_following_draw = random.native_int(-100, 100)
seed_native_rng(native_seed)
bionic_result = grant("bionic", { "bio_batteries" })
bionic_following_draw = random.native_int(-100, 100)
seed_native_rng(native_seed)
book_recipe_result = grant("recipe", { "brew_mead" })
book_recipe_following_draw = random.native_int(-100, 100)
done = true
end)
ccb.runtime.on("world_ready", "check_progression")
)" );
    REQUIRE( installed.valid() );
    runtime_world_ready( true );
    REQUIRE( lua["done"].get_or( false ) );
    CHECK( lua["untyped_ids_rejected"].get_or( false ) );
    CHECK( lua["wrong_kind_ids_rejected"].get_or( false ) );
    CHECK( lua["empty_ids_rejected"].get_or( false ) );
    CHECK( lua["oversized_list_rejected"].get_or( false ) );

    const auto value_for = [&]( const char *name ) {
        const sol::table envelope = lua[name];
        REQUIRE( envelope["ok"].get<bool>() );
        return envelope;
    };
    const sol::table mutation_result = value_for( "mutation_result" );
    const sol::table mutation_value = mutation_result["value"];
    REQUIRE( mutation_value["granted"].get<bool>() );
    const script_game_id selected_mutation = mutation_value["id"].get<script_game_id>();
    CHECK( selected_mutation.kind() == "mutation" );
    CHECK( selected_mutation.value() == native_mutation_id );
    CHECK( mutation_value["name"].get<std::string>() == trait_id( native_mutation_id )->name() );
    CHECK( platform_actor.has_trait( trait_id( native_mutation_id ) ) );
    CHECK( lua["mutation_following_draw"].get<int>() == native_mutation_following_draw );

    const sol::table no_missing_result = value_for( "no_missing_result" );
    CHECK_FALSE( no_missing_result["value"]["granted"].get<bool>() );
    const sol::table no_missing_value = no_missing_result["value"];
    CHECK( no_missing_value.get<sol::object>( "id" ).get_type() == sol::type::nil );
    CHECK( no_missing_value.get<sol::object>( "name" ).get_type() == sol::type::nil );
    CHECK( lua["no_missing_following_draw"].get<int>() == native_no_missing_following_draw );

    const sol::table spell_result = value_for( "spell_result" );
    CHECK( spell_result["value"]["granted"].get<bool>() );
    CHECK( spell_result["value"]["id"].get<script_game_id>().value() == "test_spell_pew" );
    CHECK( spell_result["value"]["name"].get<std::string>() ==
           spell_test_spell_pew->name.translated() );
    CHECK( get_talker_for( platform_actor )->get_spell_level( spell_test_spell_pew ) == 1 );
    CHECK( lua["spell_following_draw"].get<int>() == native_spell_following_draw );

    const sol::table bionic_result = value_for( "bionic_result" );
    CHECK( bionic_result["value"]["granted"].get<bool>() );
    CHECK( bionic_result["value"]["id"].get<script_game_id>().value() == "bio_batteries" );
    CHECK( bionic_result["value"]["name"].get<std::string>() ==
           bio_batteries->name.translated() );
    CHECK( platform_actor.has_bionic( bio_batteries ) );
    CHECK( lua["bionic_following_draw"].get<int>() == native_bionic_following_draw );

    const sol::table book_recipe_result = value_for( "book_recipe_result" );
    CHECK( book_recipe_result["value"]["granted"].get<bool>() );
    CHECK( book_recipe_result["value"]["id"].get<script_game_id>().value() == "brew_mead" );
    CHECK( book_recipe_result["value"]["name"].get<std::string>() ==
           recipe_brew_mead->result_name() );
    CHECK( lua["book_recipe_following_draw"].get<int>() == native_book_recipe_following_draw );
    CHECK( platform_actor.knows_recipe( &recipe_brew_mead.obj() ) );
    CHECK( platform_actor.has_recipe( &recipe_brew_mead.obj() ) );
    CHECK( get_talker_for( platform_actor )->has_recipe( recipe_brew_mead ) );
}
#endif
