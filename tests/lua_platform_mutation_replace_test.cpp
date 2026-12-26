#include "lua_platform_mutations_helpers.h"
#include "domains/character/char_mutations_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const activity_id ACT_TREE_COMMUNION( "ACT_TREE_COMMUNION" );
static const trait_id trait_QUICK( "QUICK" );
static const trait_id trait_STRONGER_VULNERABLEWARM( "STRONGER_VULNERABLEWARM" );
static const trait_id trait_TREE_COMMUNION( "TREE_COMMUNION" );
static const trait_id trait_VULNERABLECHILL( "VULNERABLECHILL" );
static const trait_id trait_artificial_hair_buzzcut( "artificial_hair_buzzcut" );

using ccb_test_mutations::mutation_fixture;

TEST_CASE( "lua_platform_mutations_legacy_writes_require_semantic_choice",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 1900 );
    mutation_fixture platform( 2000 );
    const bool npc_target = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    dialogue legacy_dialogue = legacy.make_dialogue();
    SECTION( "same_type_conflict_is_not_a_direct_grant" ) {
        old_target.set_mutation( trait_VULNERABLECHILL );
        new_target.set_mutation( trait_VULNERABLECHILL );
        dialogue_action::replace_mutation(
            npc_target, str_or_var( "STRONGER_VULNERABLEWARM" ), str_or_var( "" ) )( legacy_dialogue );
        sol::protected_function grant = platform.services["mutations"]["grant"];
        sol::protected_function_result call = grant( platform.handle( npc_target ),
                                              cata::lua_platform::script_game_id( "mutation", "STRONGER_VULNERABLEWARM" ) );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK_FALSE( old_target.has_trait( trait_VULNERABLECHILL ) );
        CHECK( new_target.has_trait( trait_VULNERABLECHILL ) );
        CHECK( old_target.has_trait( trait_STRONGER_VULNERABLEWARM ) );
        CHECK( new_target.has_trait( trait_STRONGER_VULNERABLEWARM ) );
    }
    SECTION( "base_trait_bookkeeping_differs_on_removal" ) {
        old_target.toggle_trait( trait_QUICK );
        new_target.toggle_trait( trait_QUICK );
        legacy_dialogue.actor( npc_target )->unset_mutation( trait_QUICK );
        sol::protected_function remove = platform.services["mutations"]["remove"];
        sol::protected_function_result call = remove( platform.handle( npc_target ),
                                              cata::lua_platform::script_game_id( "mutation", "QUICK" ) );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK_FALSE( old_target.has_trait( trait_QUICK ) );
        CHECK_FALSE( new_target.has_trait( trait_QUICK ) );
        CHECK( old_target.has_base_trait( trait_QUICK ) );
        CHECK_FALSE( new_target.has_base_trait( trait_QUICK ) );
    }
}

TEST_CASE( "lua_platform_mutation_erase_matches_native_base_trait_and_absence",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 2900 );
    mutation_fixture platform( 3000 );
    const bool npc_target = GENERATE( false, true );
    const bool base = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    if( base ) {
        old_target.toggle_trait( trait_QUICK );
        new_target.toggle_trait( trait_QUICK );
    } else {
        old_target.set_mutation( trait_QUICK );
        new_target.set_mutation( trait_QUICK );
    }
    Character &legacy_untouched = legacy.target( !npc_target );
    Character &platform_untouched = platform.target( !npc_target );
    legacy_untouched.set_mutation( trait_QUICK );
    platform_untouched.set_mutation( trait_QUICK );
    const bool untouched_base = platform_untouched.has_base_trait( trait_QUICK );
    for( int attempt = 0; attempt < 2; ++attempt ) {
        get_talker_for( old_target )->unset_mutation( trait_QUICK );
        const sol::protected_function_result call = platform.services["mutations"]["erase"](
                    platform.handle( npc_target ), cata::lua_platform::script_game_id( "mutation", "QUICK" ) );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK( old_target.has_trait( trait_QUICK ) == new_target.has_trait( trait_QUICK ) );
        CHECK( old_target.has_base_trait( trait_QUICK ) == new_target.has_base_trait( trait_QUICK ) );
        CHECK( new_target.has_base_trait( trait_QUICK ) == base );
        CHECK( legacy_untouched.has_trait( trait_QUICK ) );
        CHECK( platform_untouched.has_trait( trait_QUICK ) );
        CHECK( legacy_untouched.has_trait( trait_QUICK ) == platform_untouched.has_trait( trait_QUICK ) );
        CHECK( legacy_untouched.has_base_trait( trait_QUICK ) == platform_untouched.has_base_trait(
                   trait_QUICK ) );
        CHECK( platform_untouched.has_base_trait( trait_QUICK ) == untouched_base );
    }
}

TEST_CASE( "lua_platform_mutation_erase_matches_dynamic_u_val_effect",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 3500 );
    mutation_fixture platform( 3600 );
    const std::string key = "chronomancer_menu_learn_id";
    legacy.other.set_mutation( trait_QUICK );
    platform.other.set_mutation( trait_QUICK );
    legacy.other.set_value( key, trait_QUICK.str() );
    platform.other.set_value( key, trait_QUICK.str() );
    legacy.player.set_mutation( trait_QUICK );
    platform.player.set_mutation( trait_QUICK );

    // Place the NPC in the alpha position to verify that u_val selects the
    // talker, not a fixed avatar type.
    dialogue context = legacy.make_dialogue( true );
    str_or_var trait_var;
    trait_var.val = var_info( var_type::u, key );
    context.actor( false )->unset_mutation( trait_id( trait_var.evaluate( context ) ) );

    sol::protected_function resolve = platform.services["variables"]["resolve"];
    const sol::table script_context = platform.lua.create_table();
    sol::protected_function_result resolved = resolve( script_context, platform.handle( true ),
            "u", key );
    REQUIRE( resolved.valid() );
    const sol::table resolved_result = resolved;
    REQUIRE( resolved_result["ok"].get<bool>() );
    REQUIRE( resolved_result["value"]["exists"].get<bool>() );
    const std::string id = resolved_result["value"]["value"].get<std::string>();
    const sol::protected_function_result call = platform.services["mutations"]["erase"](
                platform.handle( true ), cata::lua_platform::script_game_id( "mutation", id ) );
    REQUIRE( call.valid() );
    REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    CHECK_FALSE( legacy.other.has_trait( trait_QUICK ) );
    CHECK_FALSE( platform.other.has_trait( trait_QUICK ) );
    CHECK( legacy.player.has_trait( trait_QUICK ) );
    CHECK( platform.player.has_trait( trait_QUICK ) );
}

TEST_CASE( "lua_platform_mutation_replace_matches_native_global_val_effect",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 3700 );
    mutation_fixture platform( 3800 );
    const std::string key = "lua_mutation_acceptance_global_trait";
    struct global_cleanup {
        const std::string &key;
        ~global_cleanup() {
            get_globals().remove_global_value( key );
        }
    } cleanup{ key };
    get_globals().set_global_value( key, trait_QUICK.str() );

    dialogue context = legacy.make_dialogue();
    str_or_var trait_var;
    trait_var.val = var_info( var_type::global, key );
    dialogue_action::replace_mutation( false, std::move( trait_var ), str_or_var( "" ) )( context );

    const sol::table script_context = platform.lua.create_table();
    const sol::protected_function_result resolved = platform.services["variables"]["resolve"](
                script_context, platform.handle( false ), "global", key );
    REQUIRE( resolved.valid() );
    const sol::table resolved_result = resolved;
    REQUIRE( resolved_result["ok"].get<bool>() );
    REQUIRE( resolved_result["value"]["exists"].get<bool>() );
    const std::string id = resolved_result["value"]["value"].get<std::string>();
    const sol::protected_function_result call = platform.services["mutations"]["replace"](
                platform.handle( false ), cata::lua_platform::script_game_id( "mutation", id ) );
    REQUIRE( call.valid() );
    REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    CHECK( ccb::domains::character::has_permanent_trait( legacy.player,  trait_QUICK ) );
    CHECK( ccb::domains::character::has_permanent_trait( platform.player,  trait_QUICK ) );
    CHECK_FALSE( legacy.other.has_trait( trait_QUICK ) );
    CHECK_FALSE( platform.other.has_trait( trait_QUICK ) );
}

TEST_CASE( "lua_platform_mutation_replace_matches_native_u_val_effect_for_alpha_npc",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 4100 );
    mutation_fixture platform( 4200 );
    const std::string key = "xe_werewolf_power_to_gain";
    legacy.other.set_value( key, trait_QUICK.str() );
    platform.other.set_value( key, trait_QUICK.str() );

    dialogue context = legacy.make_dialogue( true );
    str_or_var trait_var;
    trait_var.val = var_info( var_type::u, key );
    dialogue_action::replace_mutation( false, std::move( trait_var ), str_or_var( "" ) )( context );

    const sol::table script_context = platform.lua.create_table();
    const sol::protected_function_result resolved = platform.services["variables"]["resolve"](
                script_context, platform.handle( true ), "u", key );
    REQUIRE( resolved.valid() );
    const sol::table resolved_result = resolved;
    REQUIRE( resolved_result["ok"].get<bool>() );
    REQUIRE( resolved_result["value"]["exists"].get<bool>() );
    const std::string id = resolved_result["value"]["value"].get<std::string>();
    const sol::protected_function_result call = platform.services["mutations"]["replace"](
                platform.handle( true ), cata::lua_platform::script_game_id( "mutation", id ) );
    REQUIRE( call.valid() );
    REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    CHECK( ccb::domains::character::has_permanent_trait( legacy.other,  trait_QUICK ) );
    CHECK( ccb::domains::character::has_permanent_trait( platform.other,  trait_QUICK ) );
    CHECK_FALSE( legacy.player.has_trait( trait_QUICK ) );
    CHECK_FALSE( platform.player.has_trait( trait_QUICK ) );
}

TEST_CASE( "lua_platform_mutation_activation_rejects_non_wooded_tree_communion_like_native",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 3900 );
    mutation_fixture platform( 4000 );
    REQUIRE( trait_TREE_COMMUNION.is_valid() );
    const tripoint_abs_omt omt = legacy.player.pos_abs_omt();
    REQUIRE( platform.player.pos_abs_omt() == omt );
    const oter_id field( "field" );
    REQUIRE( field.is_valid() );
    const oter_id previous_terrain = overmap_buffer.ter( omt );
    on_out_of_scope restore_terrain( [omt, previous_terrain]() {
        overmap_buffer.ter_set( omt, previous_terrain );
    } );
    overmap_buffer.ter_set( omt, field );
    REQUIRE_FALSE( overmap_buffer.ter( omt ).obj().is_wooded() );
    legacy.player.set_mutation( trait_TREE_COMMUNION );
    platform.player.set_mutation( trait_TREE_COMMUNION );
    REQUIRE_FALSE( legacy.player.has_active_mutation( trait_TREE_COMMUNION ) );
    REQUIRE_FALSE( platform.player.has_active_mutation( trait_TREE_COMMUNION ) );

    get_talker_for( legacy.player )->activate_mutation( trait_TREE_COMMUNION );
    const sol::protected_function_result call = platform.services["mutations"]["invoke_activation"](
                platform.handle( false ), cata::lua_platform::script_game_id( "mutation",
                        trait_TREE_COMMUNION.str() ), true );
    REQUIRE( call.valid() );
    REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    CHECK_FALSE( legacy.player.has_active_mutation( trait_TREE_COMMUNION ) );
    CHECK_FALSE( platform.player.has_active_mutation( trait_TREE_COMMUNION ) );
    CHECK( legacy.player.has_active_mutation( trait_TREE_COMMUNION ) ==
           platform.player.has_active_mutation( trait_TREE_COMMUNION ) );
    CHECK( legacy.player.mind().activity.id() != ACT_TREE_COMMUNION );
    CHECK( platform.player.mind().activity.id() != ACT_TREE_COMMUNION );
    CHECK( legacy.player.mind().activity.id() == platform.player.mind().activity.id() );
    CHECK_FALSE( legacy.other.has_trait( trait_TREE_COMMUNION ) );
    CHECK_FALSE( platform.other.has_trait( trait_TREE_COMMUNION ) );
}

TEST_CASE( "lua_platform_mutation_replace_matches_legacy_context_values_for_alpha_npc",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 3300 );
    mutation_fixture platform( 3400 );
    REQUIRE( trait_artificial_hair_buzzcut.is_valid() );
    const mutation_variant *red_variant = trait_artificial_hair_buzzcut->variant( "red" );
    const mutation_variant *black_variant = trait_artificial_hair_buzzcut->variant( "black" );
    const mutation_variant *white_variant = trait_artificial_hair_buzzcut->variant( "white" );
    REQUIRE( red_variant != nullptr );
    REQUIRE( black_variant != nullptr );
    REQUIRE( white_variant != nullptr );
    const cata::lua_platform::game_handle alpha_npc = platform.handle( true );

    SECTION( "dynamic_trait_id_and_static_variant" ) {
        dialogue d = legacy.make_dialogue( true );
        d.set_value( "trait_id", trait_artificial_hair_buzzcut.str() );
        str_or_var trait_var;
        trait_var.val = var_info( var_type::context, "trait_id" );
        dialogue_action::replace_mutation( false, std::move( trait_var ), str_or_var( "red" ) )( d );

        sol::table context = platform.lua.create_table();
        context["trait_id"] = trait_artificial_hair_buzzcut.str();
        sol::protected_function resolve = platform.services["variables"]["resolve"];
        sol::protected_function_result resolved = resolve( context, sol::nil, "context", "trait_id" );
        REQUIRE( resolved.valid() );
        sol::table resolved_result = resolved;
        REQUIRE( resolved_result["ok"].get<bool>() );
        REQUIRE( resolved_result["value"]["exists"].get<bool>() );
        const std::string id = resolved_result["value"]["value"].get<std::string>();
        sol::protected_function replace = platform.services["mutations"]["replace"];
        sol::protected_function_result call = replace( alpha_npc,
                                              cata::lua_platform::script_game_id( "mutation", id ), "red" );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK( legacy.other.has_trait( trait_artificial_hair_buzzcut ) == platform.other.has_trait(
                   trait_artificial_hair_buzzcut ) );
        CHECK( ccb::domains::character::get_mutations_variants( legacy.other ) ==
               ccb::domains::character::get_mutations_variants( platform.other ) );
        CHECK( legacy.other.has_trait( trait_artificial_hair_buzzcut ) );
        REQUIRE( ccb::domains::character::get_mutations_variants( legacy.other ).size() == 1 );
        REQUIRE( ccb::domains::character::get_mutations_variants( platform.other ).size() == 1 );
        CHECK( ccb::domains::character::get_mutations_variants( legacy.other ).front().variant == "red" );
        CHECK( ccb::domains::character::get_mutations_variants( platform.other ).front().variant == "red" );
        CHECK_FALSE( platform.player.has_trait( trait_artificial_hair_buzzcut ) );
    }

    SECTION( "bionic_color_id_context_variant" ) {
        legacy.other.set_mutation( trait_artificial_hair_buzzcut, black_variant );
        platform.other.set_mutation( trait_artificial_hair_buzzcut, black_variant );
        dialogue d = legacy.make_dialogue( true );
        d.set_value( "color_id", "white" );
        str_or_var var_variant;
        var_variant.val = var_info( var_type::context, "color_id" );
        dialogue_action::replace_mutation(
            false, str_or_var( "artificial_hair_buzzcut" ), std::move( var_variant ) )( d );

        sol::table context = platform.lua.create_table();
        context["color_id"] = "white";
        sol::protected_function resolve = platform.services["variables"]["resolve"];
        sol::protected_function_result resolved = resolve( context, sol::nil, "context", "color_id" );
        REQUIRE( resolved.valid() );
        sol::table resolved_result = resolved;
        REQUIRE( resolved_result["ok"].get<bool>() );
        REQUIRE( resolved_result["value"]["exists"].get<bool>() );
        const std::string variant = resolved_result["value"]["value"].get<std::string>();
        CHECK( variant == white_variant->id );
        sol::protected_function replace = platform.services["mutations"]["replace"];
        sol::protected_function_result call = replace( alpha_npc,
                                              cata::lua_platform::script_game_id( "mutation", trait_artificial_hair_buzzcut.str() ), variant );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK( ccb::domains::character::get_mutations_variants( legacy.other ) ==
               ccb::domains::character::get_mutations_variants( platform.other ) );
        REQUIRE( ccb::domains::character::get_mutations_variants( platform.other ).size() == 1 );
        CHECK( ccb::domains::character::get_mutations_variants( platform.other ).front().trait ==
               trait_artificial_hair_buzzcut );
        // Re-granting an existing mutation preserves its variant in the
        // native effect even though the requested context variant is white.
        CHECK( ccb::domains::character::get_mutations_variants( platform.other ).front().variant ==
               black_variant->id );
        CHECK_FALSE( platform.player.has_trait( trait_artificial_hair_buzzcut ) );
    }
}

TEST_CASE( "lua_platform_mutation_replace_matches_empty_eoc_topic_item_variant",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 4300 );
    mutation_fixture platform( 4400 );
    REQUIRE( trait_artificial_hair_buzzcut.is_valid() );
    struct restore_rng {
        cata_default_random_engine saved = rng_get_engine(); // NOLINT(cata-determinism)
        ~restore_rng() {
            rng_get_engine() = saved;
        }
    } restore;

    dialogue d = legacy.make_dialogue();
    rng_set_engine_seed( 4903 );
    dialogue_action::replace_mutation(
        false, str_or_var( "artificial_hair_buzzcut" ), str_or_var( "" ) )( d );
    const auto native_variants = ccb::domains::character::get_mutations_variants( legacy.player );

    rng_set_engine_seed( 4903 );
    const sol::protected_function_result call = platform.services["mutations"]["replace"](
                platform.handle( false ), cata::lua_platform::script_game_id( "mutation",
                        trait_artificial_hair_buzzcut.str() ), "" );
    REQUIRE( call.valid() );
    REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
    CHECK( ccb::domains::character::get_mutations_variants( platform.player ) == native_variants );
    REQUIRE( native_variants.size() == 1 );
    CHECK( native_variants.front().trait == trait_artificial_hair_buzzcut );
}

TEST_CASE( "lua_platform_mutation_replace_matches_native_conflicts_and_repeat",
           "[lua][platform][mutations][semantic]" )
{
    mutation_fixture legacy( 3100 );
    mutation_fixture platform( 3200 );
    const bool npc_target = GENERATE( false, true );
    Character &old_target = legacy.target( npc_target );
    Character &new_target = platform.target( npc_target );
    for( Character *target : {
             &old_target, &new_target
         } ) {
        target->toggle_trait( trait_VULNERABLECHILL );
        target->set_mutation( trait_QUICK );
    }
    platform.target( !npc_target ).set_mutation( trait_VULNERABLECHILL );
    dialogue d = legacy.make_dialogue();
    const talk_effect_fun_t::func action = dialogue_action::replace_mutation(
            npc_target, str_or_var( "STRONGER_VULNERABLEWARM" ), str_or_var( "unknown" ) );
    for( int attempt = 0; attempt < 2; ++attempt ) {
        action( d );
        const sol::protected_function_result call = platform.services["mutations"]["replace"](
                    platform.handle( npc_target ),
                    cata::lua_platform::script_game_id( "mutation", "STRONGER_VULNERABLEWARM" ), "unknown" );
        REQUIRE( call.valid() );
        REQUIRE( call.get<sol::table>()["ok"].get<bool>() );
        CHECK( old_target.get_mutations() == new_target.get_mutations() );
        CHECK( old_target.has_base_trait( trait_VULNERABLECHILL ) ==
               new_target.has_base_trait( trait_VULNERABLECHILL ) );
        CHECK( new_target.has_trait( trait_QUICK ) );
        CHECK_FALSE( new_target.has_trait( trait_VULNERABLECHILL ) );
        CHECK( platform.target( !npc_target ).has_trait( trait_VULNERABLECHILL ) );
    }
}

#endif
