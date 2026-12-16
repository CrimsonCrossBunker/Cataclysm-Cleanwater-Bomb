#include <algorithm>
#include <sstream>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/talker.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/uistate.h"
#include "lua_native_hook_test_helpers.h"
#include "player_helpers.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_lucid_dream( "effect_lucid_dream" );
static const efftype_id effect_pain_relief( "pain_relief" );
static const efftype_id effect_sleep( "sleep" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

TEST_CASE( "xedra_lucid_dream_restores_base_pain_and_thermal_injuries",
           "[.][mods][mod_pain][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( effect_lucid_dream.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const on_out_of_scope cleanup( [] {
        clear_avatar();
        cata::lua_platform::runtime_world_ready( true );
    } );
    avatar &u = get_avatar();
    u.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    u.update_wounds( 2_minutes );
    u.set_pain( 17 );
    const bodypart &left = *u.get_part( body_part_arm_l );
    REQUIRE( left.has_wound( wound_thermal_burn ) );
    const int original_pain = u.get_pain();
    REQUIRE( original_pain > 17 );

    u.add_effect( effect_lucid_dream, 5_minutes );
    REQUIRE( u.has_effect( effect_lucid_dream ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_r, true ) );
    u.set_pain( 57 );
    u.update_wounds( 1_days );
    const bodypart &right = *u.get_part( body_part_arm_r );

    SECTION( "waking reverses both the dream injury and dream healing" ) {
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        CHECK( u.get_pain() == original_pain );
        REQUIRE( left.has_wound( wound_thermal_burn ) );
        CHECK( left.get_wounds().front().get_healing_progress() == 2_minutes );
        CHECK_FALSE( right.has_wounds() );
    }
    SECTION( "old saves lack a thermal baseline" ) {
        u.remove_value( "thermal_snapshot:xedra_lucid_dream" );
        REQUIRE( u.remove_effect( effect_lucid_dream ) );
        REQUIRE( left.has_wound( wound_thermal_burn ) );
        CHECK( left.get_wounds().front().get_healing_progress() == 1_days + 2_minutes );
        CHECK( right.has_wound( wound_thermal_burn ) );
    }
    CHECK( u.Creature::get_pain() == 17 );
}

TEST_CASE( "xedra_verdant_vitality_spends_leftover_relief_on_burns",
           "[.][mods][mod_pain][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    constexpr const char *spring_hook =
        "xedra:changeling_courts.changeling_spring_minor_restore_stamina_and_pain";
    const efftype_id relief( "effect_changeling_spring_verdant_vitality_relief" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( spring_hook ) );
    REQUIRE( relief.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos( 60, 60, 0 );
    u.setpos( here, pos );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    const int initial_base = GENERATE( 0, 5 );
    u.set_pain( initial_base );
    u.set_stamina( 0 );

    here.ter_set( pos, ter_id( "t_concrete" ) );
    CHECK_FALSE( lua_native_hook_test_helpers::call_native_hook( spring_hook, u ) );
    CHECK_FALSE( u.has_effect( relief ) );
    CHECK( u.get_pain() == initial_base + 10 );
    CHECK( u.get_stamina() == 0 );

    here.ter_set( pos, ter_id( "t_forestfloor" ) );
    rng_get_engine().seed( 1 );
    const auto before_roll = rng_get_engine();
    const int budget = rng( 0, 2 ) + 1;
    rng_get_engine() = before_roll;
    REQUIRE( lua_native_hook_test_helpers::call_native_hook( spring_hook, u ) );
    CHECK( u.get_perceived_pain() == initial_base + 10 - budget );
    CHECK( u.Creature::get_pain() == std::max( 0, initial_base - budget ) );
    CHECK( u.get_pain() == u.Creature::get_pain() + 10 );
    CHECK( u.get_effect_int( relief ) == std::max( 0, budget - initial_base ) );
    CHECK( u.get_stamina() == 1000 );
    CHECK( here.ter( pos ) != ter_id( "t_forestfloor" ) );
    if( u.has_effect( relief ) ) {
        u.get_effect( relief ).set_duration( 0_turns );
        u.Creature::process_effects();
    }
    CHECK( u.get_perceived_pain() == u.Creature::get_pain() + 10 );
    CHECK( u.get_part( body_part_arm_l )->has_wound( wound_thermal_burn ) );
}

TEST_CASE( "xedra_wildfire_soul_rebounds_base_pain_and_only_a_surcharge_on_suppressed_burns",
           "[.][mods][mod_pain][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    const efftype_id soul( "effect_salamander_berserk_stance" );
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler(
                 "xedra_evolved", "salamander_berserk_stance_on" ) );
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler(
                 "xedra_evolved", "salamander_berserk_stance_off" ) );
    REQUIRE( soul.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true ) );
    u.set_pain( 20 );
    REQUIRE( u.get_pain() == 40 );

    SECTION( "burns are unmasked once when the stance ends" ) {
        lua_native_hook_test_helpers::invoke_character_handler(
            "xedra_evolved", "salamander_berserk_stance_on", u );
        CHECK( u.get_perceived_pain() == 0 );
        lua_native_hook_test_helpers::invoke_character_handler(
            "xedra_evolved", "salamander_berserk_stance_off", u );
        CHECK( u.Creature::get_pain() == 26 );
        CHECK( u.get_pain() == 46 );
    }
    SECTION( "a healed burn adds only its activation-time surcharge" ) {
        lua_native_hook_test_helpers::invoke_character_handler(
            "xedra_evolved", "salamander_berserk_stance_on", u );
        u.get_part( body_part_arm_l )->remove_wound( wound_thermal_burn );
        lua_native_hook_test_helpers::invoke_character_handler(
            "xedra_evolved", "salamander_berserk_stance_off", u );
        CHECK( u.Creature::get_pain() == 26 );
        CHECK( u.get_pain() == 36 );
    }
    SECTION( "old saves restore the stored base pain without assuming a burn snapshot" ) {
        u.set_value( "salamander_pain_value", diag_value( 20 ) );
        u.set_pain( 0 );
        u.add_effect( soul, 24_hours );
        lua_native_hook_test_helpers::invoke_character_handler(
            "xedra_evolved", "salamander_berserk_stance_off", u );
        CHECK( u.Creature::get_pain() == 23 );
        CHECK( u.get_pain() == 43 );
    }
    CHECK_FALSE( u.has_effect( soul ) );
    CHECK( u.get_part( body_part_arm_r )->has_wound( wound_thermal_burn ) );
}

TEST_CASE( "xedra_wildfire_soul_reacts_to_combined_rebound_on_its_target",
           "[.][mods][mod_pain][xedra_evolved]" )
{
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler(
                 "xedra_evolved", "salamander_berserk_stance_on" ) );
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler(
                 "xedra_evolved", "salamander_berserk_stance_off" ) );
    cata::lua_platform::runtime_world_ready( true );
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18005 ), true );
    ccb::domains::character::set_sensitive( target, 0 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( target, body_part_arm_l, true ) );
    target.set_pain( 4 );

    lua_native_hook_test_helpers::invoke_character_handler(
        "xedra_evolved", "salamander_berserk_stance_on", target );
    target.update_wounds( 1_days );
    REQUIRE( target.get_perceived_pain() == 0 );
    target.add_effect( effect_sleep, 1_hours );
    REQUIRE( target.get_effect_dur( effect_sleep ) == 1_hours );

    // At sensitivity zero the wake threshold is 7-9: neither the six stored
    // pain nor the five remaining wound pain would wake the NPC on its own.
    lua_native_hook_test_helpers::invoke_character_handler(
        "xedra_evolved", "salamander_berserk_stance_off", target );
    CHECK( target.Creature::get_pain() == 6 );
    CHECK( target.get_perceived_pain() == 11 );
    CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
}

TEST_CASE( "bombastic_grit_your_teeth_relieves_wound_pain_without_storing_it",
           "[.][mods][mod_pain][bombastic_perks]" )
{
    INFO( "Requires --mods bombastic_perks" );
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler( "bombastic_perks", "perk_grit_your_teeth" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_leg_l, true ) );
    REQUIRE( u.Creature::get_pain() == 0 );
    REQUIRE( u.get_perceived_pain() == 30 );

    lua_native_hook_test_helpers::invoke_character_handler( "bombastic_perks", "perk_grit_your_teeth", u );
    REQUIRE( u.get_effect( effect_pain_relief ).get_duration() == 3_minutes );
    CHECK( u.get_perceived_pain() == 0 );
    CHECK( u.get_pain() == 30 );
    CHECK( u.get_painkiller() == 0 );

    SECTION( "remaining injuries hurt again at expiry" ) {
        u.get_effect( effect_pain_relief ).set_duration( 0_turns );
        u.Creature::process_effects();
        CHECK( u.get_perceived_pain() == 30 );
    }
    SECTION( "treatment during relief does not bring back pain from a healed wound" ) {
        u.get_part( body_part_arm_l )->remove_wound( wound_thermal_burn );
        CHECK( u.get_perceived_pain() == 0 );
        u.get_effect( effect_pain_relief ).set_duration( 0_turns );
        u.Creature::process_effects();
        CHECK( u.get_perceived_pain() == 20 );
    }
    CHECK( u.Creature::get_pain() == 0 );
    CHECK( u.get_painkiller() == 0 );
}

TEST_CASE( "bombastic_grit_expiry_reacts_only_to_current_felt_pain",
           "[.][mods][mod_pain][bombastic_perks][pain_transition]" )
{
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler( "bombastic_perks", "perk_grit_your_teeth" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    const restore_on_out_of_scope restore_pain_distraction( uistate.distraction_pain );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    uistate.distraction_pain = false;
    avatar &u = get_avatar();
    ccb::domains::character::set_sensitive( u, 100 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    lua_native_hook_test_helpers::invoke_character_handler( "bombastic_perks", "perk_grit_your_teeth", u );
    REQUIRE( u.get_perceived_pain() == 0 );
    u.add_effect( effect_sleep, 1_hours );

    SECTION( "ordinary countdown wakes on actual removal, not on the last duration tick" ) {
        u.get_effect( effect_pain_relief ).set_duration( 1_turns );
        u.Creature::process_effects();
        REQUIRE( u.has_effect( effect_pain_relief ) );
        CHECK( u.get_effect_dur( effect_pain_relief ) == 0_turns );
        CHECK( u.get_perceived_pain() == 0 );
        CHECK( u.get_effect_dur( effect_sleep ) == 1_hours - 1_turns );
        u.Creature::process_effects();
        CHECK_FALSE( u.has_effect( effect_pain_relief ) );
        CHECK( u.get_perceived_pain() == 10 );
        CHECK( u.get_effect_dur( effect_sleep ) == 0_turns );
    }
    SECTION( "other analgesia controls whether and how much pain returns" ) {
        const int painkiller = GENERATE( 8, 10 );
        u.set_painkiller( painkiller );
        u.get_effect( effect_pain_relief ).set_duration( 0_turns );
        const auto before = rng_get_engine();
        if( painkiller == 8 ) {
            rng( 3, 5 );
        }
        const auto expected_rng = rng_get_engine();
        rng_get_engine() = before;
        u.Creature::process_effects();
        CHECK( rng_get_engine() == expected_rng );
        CHECK_FALSE( u.has_effect( effect_pain_relief ) );
        CHECK( u.get_perceived_pain() == 10 - painkiller );
        CHECK( u.get_effect_dur( effect_sleep ) == 1_hours - 1_turns );
    }
    SECTION( "reloading a pending expiration needs no stored felt-pain baseline" ) {
        u.set_painkiller( 8 );
        u.get_effect( effect_pain_relief ).set_duration( 0_turns );
        const restore_on_out_of_scope restore_version( savegame_loading_version );
        savegame_loading_version = savegame_version;
        std::ostringstream save;
        JsonOut out( save );
        u.serialize( out );
        avatar restored;
        restored.bind_world( &g->runtime() );
        restored.deserialize( json_loader::from_string( save.str() ).get_object() );
        REQUIRE( restored.has_effect( effect_pain_relief ) );
        REQUIRE( restored.get_effect_dur( effect_pain_relief ) == 0_turns );
        REQUIRE( restored.get_perceived_pain() == 0 );
        REQUIRE( restored.get_effect_dur( effect_sleep ) == 1_hours );
        const auto before = rng_get_engine();
        rng( 3, 5 );
        const auto expected_rng = rng_get_engine();
        rng_get_engine() = before;
        restored.Creature::process_effects();
        CHECK( rng_get_engine() == expected_rng );
        CHECK_FALSE( restored.has_effect( effect_pain_relief ) );
        CHECK( restored.get_perceived_pain() == 2 );
        CHECK( restored.Creature::get_pain() == 0 );
    }
    CHECK( u.Creature::get_pain() == 0 );
}

TEST_CASE( "bombastic_blood_drinking_spends_its_own_analgesia_budget",
           "[.][mods][mod_pain][bombastic_perks]" )
{
    INFO( "Requires --mods bombastic_perks" );
    const trait_id blood_healing( "perk_blood_drinking_heal" );
    const efftype_id relief( "effect_perk_blood_drinking_thermal_relief" );
    REQUIRE( blood_healing.is_valid() );
    REQUIRE( relief.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    for( const bodypart_id &bp : u.get_all_body_parts( get_body_part_flags::only_main ) ) {
        u.set_part_hp_cur( bp, u.get_part_hp_max( bp ) - 2 );
    }
    const int injured_hp = u.get_hp();
    u.set_pain( 1 );
    const auto drink = [&u]( const itype_id & id ) {
        get_event_bus().send<event_type::character_eats_item>( u.getID(), id );
    };
    drink( itype_id( "blood" ) );
    CHECK( u.get_perceived_pain() == 11 );
    u.set_mutation( blood_healing );
    drink( itype_id( "water" ) );
    CHECK( u.get_perceived_pain() == 11 );
    CHECK( u.get_hp() == injured_hp );
    drink( itype_id( "blood" ) );
    CHECK( u.get_hp() == injured_hp + 2 );
    u.set_all_parts_hp_to_max();
    CHECK( u.Creature::get_pain() == 0 );
    CHECK( u.get_pain() == 10 );
    CHECK( u.get_perceived_pain() == 9 );
    CHECK( u.get_effect_dur( relief ) == 2_minutes );
    for( int i = 0; i < 4; ++i ) {
        drink( itype_id( "animal_blood" ) );
    }
    CHECK( u.get_effect_int( relief ) == 6 );
    CHECK( u.get_perceived_pain() == 4 );
    u.get_effect( relief ).set_duration( 0_turns );
    u.Creature::process_effects();
    CHECK( u.get_perceived_pain() == 10 );
    CHECK( u.get_part( body_part_arm_l )->has_wound( wound_thermal_burn ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
