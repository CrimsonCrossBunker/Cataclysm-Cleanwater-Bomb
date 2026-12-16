#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/effect.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_native_hook_test_helpers.h"
#include "scripting/lua_platform/lua_platform_runtime.h"

TEST_CASE( "mindovermatter_fire_conditions_handle_local_and_global_effects",
           "[.][mods][mindovermatter][fire_conditions]" )
{
    INFO( "Requires --mods mindovermatter" );
    cata::lua_platform::runtime_world_ready( true );
    const spell_id intensify_id( "pyrokinetic_intensify_flames_target_creature" );
    const std::string blocked_id =
        "mom:psionic_maintenance.banned_effects_to_practice_concentration";
    REQUIRE( intensify_id.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( blocked_id ) );
    const spell intensify( intensify_id );
    const efftype_id onfire( "onfire" );
    avatar u;
    u.bind_world( &g->runtime() );
    u.set_body();
    ccb::domains::character::setID( u, character_id( 17301 ), true );
    npc caster;
    caster.bind_world( &g->runtime() );
    caster.set_body();
    ccb::domains::character::setID( caster, character_id( 17302 ), true );
    CHECK_FALSE( lua_native_hook_test_helpers::query_native_hook( blocked_id, u ) );
    CHECK_FALSE( intensify.valid_target_condition( caster, u ) );

    SECTION( "fire on a replacement torso satisfies both conditions" ) {
        enchantment replacement;
        replacement.load( json_loader::from_string( R"({
            "modified_bodyparts": [ { "lose": "torso" }, { "gain": "torso_slime" } ]
        })" ).get_object() );
        u.enchantment_cache->force_add( replacement, u );
        u.recalculate_bodyparts();
        const bodypart_id actual_torso( "torso_slime" );
        u.add_effect( onfire, 5_turns, actual_torso, false, 1, false, true );
        REQUIRE_FALSE( u.get_effect( onfire, actual_torso ).is_null() );
        CHECK( u.get_effect( onfire, body_part_torso ).is_null() );
        CHECK( u.get_effect( onfire ).is_null() );
        CHECK( lua_native_hook_test_helpers::query_native_hook( blocked_id, u ) );
        CHECK( intensify.valid_target_condition( caster, u ) );
    }

    SECTION( "global character fire also satisfies both conditions" ) {
        u.add_effect( onfire, 5_turns, false, 1, false, true );
        REQUIRE_FALSE( u.get_effect( onfire ).is_null() );
        CHECK( lua_native_hook_test_helpers::query_native_hook( blocked_id, u ) );
        CHECK( intensify.valid_target_condition( caster, u ) );
    }

    SECTION( "Intensify Flames accepts either kind of monster fire record" ) {
        const bodypart_id part = GENERATE( body_part_hand_l.id(), bodypart_str_id::NULL_ID().id() );
        CAPTURE( part );
        monster target( mtype_id( "mon_zombie" ) );
        target.bind_world( &g->runtime() );
        CHECK_FALSE( intensify.valid_target_condition( u, target ) );
        target.add_effect( onfire, 5_turns, part, false, 1, false, true );
        REQUIRE_FALSE( target.get_effect( onfire, part ).is_null() );
        CHECK( intensify.valid_target_condition( u, target ) );
    }
}

#endif // CATA_ENABLE_LUA_PLATFORM
