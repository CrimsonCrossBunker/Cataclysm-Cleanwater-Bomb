#include <memory>
#include <string>
#include <string_view>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/creatures/monster.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/dialogue/talker.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/debug.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_native_hook_test_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_bindings_values.h"
#endif
#include "player_helpers.h"

static const bionic_id bio_test_bio_limb_leg_l( "test_bio_limb_leg_l" );
static const bodypart_str_id body_part_test_bionic_basic_leg_l( "test_bionic_basic_leg_l" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const mtype_id mon_zombie( "mon_zombie" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
namespace
{

template<typename Fn>
void with_dda_services( Fn &&fn )
{
    cata::lua_platform::runtime_world_ready( true );
    auto owner = cata::lua_platform::detail::find_active_runtime( "ccb" );
    if( !owner ) {
        owner = cata::lua_platform::detail::find_active_runtime( "dda" );
    }
    REQUIRE( owner );
    const cata::lua_platform::detail::callback_scope scope( *owner );
    sol::table loaded = ( *owner->lua )["package"]["loaded"];
    sol::table ccb = loaded["ccb"];
    sol::table services = ccb["services"];
    fn( *owner, services );
}

int lua_base_pain( Creature &target )
{
    int pain = 0;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        const sol::table result = services["needs"]["get_base_pain"]( handle );
        REQUIRE( result["ok"].get<bool>() );
        pain = result["value"].get<int>();
    } );
    return pain;
}

int lua_set_base_pain( Creature &target, int amount )
{
    int pain = 0;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        const sol::table result = services["needs"]["set_base_pain"]( handle, amount );
        REQUIRE( result["ok"].get<bool>() );
        pain = result["value"].get<int>();
    } );
    return pain;
}

int lua_modify_base_pain( Creature &target, int delta )
{
    int pain = 0;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        const sol::table result = services["needs"]["modify_base_pain"]( handle, delta );
        REQUIRE( result["ok"].get<bool>() );
        pain = result["value"].get<int>();
    } );
    return pain;
}

int lua_wound_count( Character &target, const std::string &wound_id,
                     const std::optional<std::string> &body_part_id = std::nullopt )
{
    int count = 0;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        const cata::lua_platform::script_game_id w_id( "wound", wound_id );
        const sol::table result = body_part_id ?
                                  services["wounds"]["count"](
                                      handle, w_id,
                                      cata::lua_platform::script_game_id(
                                          "body_part", *body_part_id ) ) :
                                  services["wounds"]["count"]( handle, w_id );
        REQUIRE( result["ok"].get<bool>() );
        count = result["value"].get<int>();
    } );
    return count;
}

bool lua_add_wound( Character &target, const std::string &body_part_id,
                    const std::string &wound_id )
{
    bool changed = false;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        const sol::table result = services["wounds"]["add"](
                                      handle,
                                      cata::lua_platform::script_game_id(
                                          "body_part", body_part_id ),
                                      cata::lua_platform::script_game_id( "wound", wound_id ) );
        REQUIRE( result["ok"].get<bool>() );
        changed = result["value"]["changed"].get<bool>();
    } );
    return changed;
}

bool lua_remove_wounds( Character &target, const std::vector<std::string> &wound_ids,
                        const std::optional<std::string> &body_part_id = std::nullopt )
{
    bool removed = false;
    with_dda_services( [&]( cata::lua_platform::runtime & owner, sol::table & services ) {
        const auto handle = cata::lua_platform::detail::platform_creature_handle( owner, target );
        for( const std::string &wound_id : wound_ids ) {
            const cata::lua_platform::script_game_id w_id( "wound", wound_id );
            const sol::table result = body_part_id ?
                                      services["wounds"]["remove_all_parts"](
                                          handle, w_id,
                                          cata::lua_platform::script_game_id(
                                              "body_part", *body_part_id ) ) :
                                      services["wounds"]["remove_all_parts"]( handle, w_id );
            REQUIRE( result["ok"].get<bool>() );
            removed = removed || result["value"].get<bool>();
        }
    } );
    return removed;
}

} // namespace

TEST_CASE( "pain_recovery_does_not_store_wound_pain", "[lua_platform][pain]" )
{
    cata::lua_platform::runtime_world_ready( true );
    const int tier = GENERATE( 1, 2, 3 );
    CAPTURE( tier );
    const std::string trait = "PAINREC" + std::to_string( tier );
    const std::string recovery_id =
        "dda:character_needs.painrec" + std::to_string( tier ) + "_eoc";
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( recovery_id ) );

    avatar patient;
    patient.set_body();
    ccb::domains::character::setID( patient, character_id( 17100 + tier ), true );
    patient.toggle_trait( trait_id( trait ) );
    bodypart &arm = *patient.get_part( body_part_arm_l );
    arm.add_wound( wound_thermal_burn );
    const int wound_pain = patient.get_pain();
    REQUIRE( wound_pain > 0 );

    const int recovered_per_tick = tier + 2;
    patient.set_pain( recovered_per_tick + 1 );
    patient.set_painkiller( 1 );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook( recovery_id, patient ) );
    CHECK( lua_base_pain( patient ) == 1 );
    CHECK( patient.get_pain() == wound_pain + 1 );
    CHECK( patient.get_perceived_pain() == wound_pain );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook( recovery_id, patient ) );
    CHECK( lua_base_pain( patient ) == 0 );
    CHECK( patient.get_pain() == wound_pain );
    CHECK( patient.get_perceived_pain() == wound_pain - 1 );
    CHECK_FALSE( lua_native_hook_test_helpers::call_native_hook( recovery_id, patient ) );
    CHECK( arm.has_wound( wound_thermal_burn ) );
}
#endif

TEST_CASE( "base_pain_writes_monster_talker", "[pain]" )
{
    monster zombie( mon_zombie );
    std::unique_ptr<talker> zombie_talker = get_talker_for( zombie );
    REQUIRE( zombie_talker != nullptr );

    zombie_talker->set_pain( 7 );
    CHECK( zombie.get_pain() == 7 );
    CHECK( zombie_talker->pain_cur() == 7 );

    zombie_talker->mod_pain( 1 );
    CHECK( zombie.get_pain() == 8 );

    zombie_talker->mod_pain( -3 );
    CHECK( zombie.get_pain() == 5 );

    zombie_talker->set_pain( -1 );
    CHECK( zombie.get_pain() == 0 );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    CHECK( lua_set_base_pain( zombie, 7 ) == 7 );
    CHECK( lua_base_pain( zombie ) == 7 );
    CHECK( lua_modify_base_pain( zombie, 1 ) == 8 );
    CHECK( lua_modify_base_pain( zombie, -3 ) == 5 );
    CHECK( lua_set_base_pain( zombie, -1 ) == 0 );
    CHECK( zombie.get_pain() == 0 );
#endif
}

TEST_CASE( "base_pain_ignores_missing_talker", "[pain]" )
{
    monster zombie( mon_zombie );
    zombie.set_pain( 7 );
    const talker missing_const;
    CHECK( missing_const.pain_cur() == 0 );
    std::unique_ptr<talker> missing = std::make_unique<talker>();
    CHECK( missing->pain_cur() == 0 );
    missing->set_pain( 12 );
    missing->mod_pain( 1 );
    CHECK( zombie.get_pain() == 7 );
}

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "thermal_wound_query_and_cure", "[lua_platform][thermal_burn]" )
{
    REQUIRE( wound_thermal_blister.is_valid() );
    REQUIRE( wound_thermal_burn.is_valid() );

    avatar patient;
    patient.set_body();
    npc other;
    other.set_body();

    bodypart &arm = *patient.get_part( body_part_arm_l );
    bodypart &hand = *patient.get_part( body_part_hand_r );
    arm.add_wound( wound_thermal_blister );
    hand.add_wound( wound_thermal_burn );
    other.get_part( body_part_arm_l )->add_wound( wound_thermal_burn );

    CHECK( lua_wound_count( patient, "thermal_blister" ) +
           lua_wound_count( patient, "thermal_burn" ) == 2 );
    CHECK( lua_wound_count( patient, "thermal_blister", body_part_arm_l.str() ) == 1 );
    CHECK( lua_wound_count( patient, "thermal_burn", body_part_arm_l.str() ) == 0 );
    CHECK( lua_wound_count( patient, "thermal_burn", "head_dragonfly" ) == 0 );
    CHECK( lua_wound_count( other, "thermal_burn", body_part_arm_l.str() ) == 1 );

    CHECK( lua_remove_wounds( patient, { "thermal_blister" } ) );
    CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
    CHECK( hand.has_wound( wound_thermal_burn ) );
    CHECK( other.get_part( body_part_arm_l )->has_wound( wound_thermal_burn ) );

    arm.add_wound( wound_thermal_blister );
    CHECK( lua_remove_wounds( patient, { "thermal_blister", "thermal_burn" } ) );
    CHECK( lua_wound_count( patient, "thermal_blister" ) +
           lua_wound_count( patient, "thermal_burn" ) == 0 );
    CHECK( lua_wound_count( other, "thermal_burn" ) == 1 );
}

TEST_CASE( "thermal_wound_add_uses_character_policy", "[lua_platform][thermal_burn]" )
{
    avatar patient;
    patient.normalize();
    npc other;
    other.normalize();
    bodypart &arm = *patient.get_part( body_part_arm_l );
    Messages::clear_messages();

    SECTION( "a hand maps to its arm and only actual writes give feedback" ) {
        REQUIRE( lua_add_wound( patient, "hand_l", "thermal_blister" ) );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( patient.get_part( body_part_hand_l )->has_wounds() );
        REQUIRE( Messages::size() == 1 );
        CHECK( Messages::recent_messages( 1 ).back().second.find(
                   body_part_name( body_part_arm_l ) ) != std::string::npos );

        patient.update_wounds( 1_minutes );
        CHECK_FALSE( lua_add_wound( patient, "hand_l", "thermal_blister" ) );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.get_wounds().front().get_healing_progress() == 1_minutes );
        CHECK( Messages::size() == 1 );

        REQUIRE( lua_add_wound( patient, "hand_l", "thermal_burn" ) );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.has_wound( wound_thermal_burn ) );
        CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
        CHECK( Messages::size() == 2 );
        CHECK_FALSE( lua_add_wound( patient, "hand_l", "thermal_burn" ) );
        CHECK_FALSE( lua_add_wound( patient, "hand_l", "thermal_blister" ) );
        CHECK( arm.get_wounds().size() == 1 );
        CHECK( Messages::size() == 2 );

        REQUIRE( lua_add_wound( other, "hand_l", "thermal_blister" ) );
        CHECK( other.get_part( body_part_arm_l )->has_wound( wound_thermal_blister ) );
        CHECK( Messages::size() == 2 );
    }

    SECTION( "protected characters do not gain a thermal wound" ) {
        patient.add_effect( effect_incorporeal, 1_minutes );
        REQUIRE( patient.has_effect( effect_incorporeal ) );
        Messages::clear_messages();
        CHECK_FALSE( lua_add_wound( patient, "hand_l", "thermal_burn" ) );
        CHECK_FALSE( arm.has_wounds() );
        CHECK_FALSE( patient.get_part( body_part_hand_l )->has_wounds() );
        CHECK( Messages::size() == 0 );
    }

    SECTION( "an actual bionic limb is not eligible tissue" ) {
        patient.add_bionic( bio_test_bio_limb_leg_l );
        REQUIRE( patient.has_part( body_part_test_bionic_basic_leg_l, body_part_filter::strict ) );
        Messages::clear_messages();
        CHECK_FALSE( lua_add_wound( patient, "test_bionic_basic_leg_l", "thermal_burn" ) );
        CHECK_FALSE( patient.get_part( body_part_test_bionic_basic_leg_l )->has_wounds() );
        CHECK( Messages::size() == 0 );
    }
}

TEST_CASE( "thermal_wound_cure_updates_pain_morale", "[lua_platform][thermal_burn]" )
{
    static const trait_id trait_MASOCHIST( "MASOCHIST" );
    avatar patient;
    patient.normalize();
    patient.set_mutation( trait_MASOCHIST );
    const int baseline_morale = patient.get_morale_level();

    bodypart &left = *patient.get_part( body_part_arm_l );
    bodypart &right = *patient.get_part( body_part_arm_r );
    left.add_wound( wound_thermal_burn );
    right.add_wound( wound_thermal_blister );
    patient.on_stat_change( "perceived_pain", patient.get_perceived_pain() );
    const int injured_morale = patient.get_morale_level();
    REQUIRE( injured_morale > baseline_morale );

    REQUIRE( lua_remove_wounds( patient, { "thermal_burn" }, "arm_l" ) );
    CHECK_FALSE( left.has_wounds() );
    CHECK( right.has_wound( wound_thermal_blister ) );
    CHECK( patient.get_morale_level() < injured_morale );
    CHECK( patient.get_morale_level() > baseline_morale );

    REQUIRE( lua_remove_wounds( patient, { "thermal_blister", "thermal_burn" } ) );
    CHECK_FALSE( right.has_wounds() );
    CHECK( patient.get_morale_level() == baseline_morale );
}
#endif

TEST_CASE( "legacy_blisters_are_discarded_on_load", "[save][thermal_burn]" )
{
    struct save_test_avatar : avatar {
        using Creature::load;
    };

    const restore_on_out_of_scope restore_version( savegame_loading_version );
    savegame_loading_version = GENERATE( 30, savegame_version );
    const std::string part = savegame_loading_version < 31 ? std::to_string( bp_arm_l ) : "arm_l";
    const std::string fields = R"(","duration":1800,"bp":"arm_l","permanent":false,"intensity":1}})";
    const std::string snapshot = "{\"effects\":{\"blisters\":{\"" + part +
                                 R"(":{"eff_type":"blisters)" + fields + ",\"wet\":{\"" + part +
                                 R"(":{"eff_type":"wet)" + fields + "}}";

    const efftype_id retired( "blisters" );
    const efftype_id preserved( "wet" );
    REQUIRE_FALSE( retired.is_valid() );
    save_test_avatar patient;
    patient.set_body();
    const int hp_before = patient.get_part_hp_cur( body_part_arm_l );
    CHECK( capture_debugmsg_during( [&]() {
        patient.load( json_loader::from_string( snapshot ).get_object() );
    } ).empty() );
    CHECK_FALSE( patient.has_effect( retired ) );
    CHECK( patient.has_effect( preserved, body_part_arm_l ) );
    CHECK( patient.get_part_hp_cur( body_part_arm_l ) == hp_before );
    CHECK( patient.get_part( body_part_arm_l )->get_wounds().empty() );
}
