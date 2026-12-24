#include <algorithm>
#include <optional>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "item.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/uistate.h"
#include "lua_native_hook_test_helpers.h"
#include "player_helpers.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_electrokinetic_pain_immune( "effect_electrokinetic_pain_immune" );
static const efftype_id effect_electrokinetic_speed_boost( "effect_electrokinetic_speed_boost" );
static const efftype_id effect_pain_relief( "pain_relief" );
static const efftype_id effect_sleep( "sleep" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

TEST_CASE( "isolation_protocol_caps_felt_pain_without_removing_burns",
           "[.][mods][mod_pain][Isolation_Protocol]" )
{
    INFO( "Requires --mods Isolation_Protocol" );
    constexpr const char *iso_maintain = "isolation_protocol:isolation.iso_maintain_pain_ceiling";
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( iso_maintain ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_leg_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_leg_r, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_torso, true ) );
    REQUIRE( u.get_perceived_pain() == 50 );
    u.set_pain( 20 );

    SECTION( "a hit applies the ceiling immediately" ) {
        u.apply_damage( nullptr, body_part_torso, 1 );
    }
    SECTION( "maintenance applies the ceiling without a hit" ) {
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "isolation_protocol:isolation.iso_maintain_pain_ceiling", u ) );
    }
    CHECK( u.get_perceived_pain() == 40 );
    CHECK( u.get_pain() == 70 );
    CHECK( u.Creature::get_pain() == 20 );
    CHECK( u.get_painkiller() == 0 );
    CHECK( u.get_part( body_part_torso )->has_wound( wound_thermal_burn ) );
    u.set_pain( 60 );
    CHECK( u.get_perceived_pain() == 60 );
    u.set_pain( 0 );
    u.update_wounds( 1_days );
    CHECK( u.get_perceived_pain() == 25 );
}

TEST_CASE( "isolation_protocol_nonthermal_ceiling_still_only_applies_on_a_hit",
           "[.][mods][mod_pain][Isolation_Protocol]" )
{
    REQUIRE( lua_native_hook_test_helpers::has_native_hook(
                 "isolation_protocol:isolation.iso_maintain_pain_ceiling" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    u.set_pain( 65 );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "isolation_protocol:isolation.iso_maintain_pain_ceiling", u ) );
    CHECK( u.get_perceived_pain() == 65 );

    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18004 ), true );
    target.set_pain( 60 );
    target.apply_damage( nullptr, body_part_torso, 1 );
    CHECK( target.Creature::get_pain() == 40 );
    CHECK( u.Creature::get_pain() == 65 );
    CHECK( u.get_perceived_pain() == 65 );

    u.apply_damage( nullptr, body_part_torso, 1 );
    CHECK( u.Creature::get_pain() == 40 );
    CHECK( u.get_perceived_pain() == 40 );
    u.set_pain( 55 );
    CHECK( u.get_perceived_pain() == 55 );
}

TEST_CASE( "mom_analgesic_block_rebounds_only_base_and_ten_percent_of_suppressed_pain",
           "[.][mods][mod_pain][mindovermatter]" )
{
    INFO( "Requires --mods mindovermatter" );
    constexpr const char *pain_on = "mom:electrokinesis.electrokin_pain_immune_on";
    constexpr const char *pain_off = "mom:electrokinesis.electrokin_pain_immune_off";
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( pain_on ) );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( pain_off ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] {
        clear_avatar();
        cata::lua_platform::runtime_world_ready( true );
    } );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_r, true ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_leg_l, true ) );
    const int initial_base = GENERATE( 0, 20 );
    u.set_pain( initial_base );
    REQUIRE( u.get_pain() == initial_base + 30 );
    const int expected_base = initial_base + ( initial_base + 30 ) / 10;

    u.set_value( "nether_attunement_power_scaling", diag_value( 1 ) );

    SECTION( "an incompatible effect blocks the cast without taking away pain" ) {
        u.add_effect( effect_electrokinetic_speed_boost, 5_minutes );
        lua_native_hook_test_helpers::call_native_hook( pain_on, u );
        CHECK_FALSE( u.has_effect( effect_electrokinetic_pain_immune ) );
        CHECK( u.get_pain() == initial_base + 30 );
        return;
    }

    REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_on, u ) );
    REQUIRE( u.get_effect( effect_electrokinetic_pain_immune ).get_duration() > 0_turns );
    CHECK( u.get_perceived_pain() == 0 );

    SECTION( "the scheduled rebound unmasks burns without adding their pain to base" ) {
        REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_off, u ) );
        CHECK( u.get_pain() == expected_base + 30 );
    }
    SECTION( "the scheduled rebound does not bring back wound pain removed by treatment" ) {
        u.get_part( body_part_arm_l )->remove_wound( wound_thermal_burn );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_off, u ) );
        CHECK( u.get_pain() == expected_base + 20 );
    }
    CHECK_FALSE( u.has_effect( effect_electrokinetic_pain_immune ) );
    CHECK( u.Creature::get_pain() == expected_base );
    CHECK( u.get_painkiller() == 0 );
    CHECK( u.get_part( body_part_leg_l )->has_wound( wound_thermal_burn ) );
}

TEST_CASE( "aftershock_combat_stim_spends_only_its_remaining_budget_on_burns",
           "[.][mods][mod_pain][aftershock_exoplanet]" )
{
    INFO( "Requires --mods aftershock_exoplanet" );
    const itype_id stimpack( "afs_stimpack" );
    const efftype_id relief( "afs_stimpack_thermal_relief" );
    const efftype_id pkill3( "pkill3" );
    const efftype_id combat_stims( "afs_combat_stims" );
    REQUIRE( stimpack.is_valid() );
    REQUIRE( relief.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    u.update_wounds( 2_minutes );
    const int wound_pain = u.get_pain();
    u.set_pain( 75 );
    u.set_stamina( 0 );

    item dose( stimpack, calendar::turn, 1 );
    REQUIRE( ccb::domains::character::consume( u, dose, true, true ) != trinary::NONE );
    CHECK( u.Creature::get_pain() == 0 );
    CHECK( u.get_pain() == wound_pain );
    CHECK( u.get_effect_int( relief ) == 5 );
    CHECK( u.get_effect_dur( relief ) == 40_minutes );
    CHECK( u.get_effect_dur( pkill3 ) == 40_minutes );
    CHECK( u.get_effect_dur( combat_stims ) == 40_minutes );
    CHECK( u.get_stamina() == 2500 );
    CHECK( u.get_perceived_pain() == std::max( 0, wound_pain - 5 - u.get_painkiller() ) );
    const auto &wounds = u.get_part( body_part_arm_l )->get_wounds();
    REQUIRE( wounds.size() == 1 );
    CHECK( wounds.front().type == wound_thermal_burn );
    CHECK( wounds.front().get_healing_progress() == 2_minutes );
}

TEST_CASE( "aftershock_pain_suppression_injector_only_masks_burns_while_powered",
           "[.][mods][mod_pain][aftershock_exoplanet]" )
{
    INFO( "Requires --mods aftershock_exoplanet" );
    const bionic_id injector( "afs_healing_injection" );
    const efftype_id relief( "afs_chemhealing_thermal_relief" );
    REQUIRE( injector.is_valid() );
    REQUIRE( relief.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    const restore_on_out_of_scope restore_pain_distraction( uistate.distraction_pain );
    uistate.distraction_pain = false;
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    avatar &u = get_avatar();
    u.add_bionic( injector );
    ccb::domains::character::set_max_power_level( u, 10_kJ );
    u.set_power_level( 10_kJ );
    const std::optional<bionic *> installed = u.find_bionic_by_type( injector );
    REQUIRE( installed );
    bionic &bio = **installed;
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    u.set_pain( 1 );

    rng_get_engine().seed( 1 );
    auto triggering_draw = rng_get_engine();
    while( !one_in( 40 ) ) {
        triggering_draw = rng_get_engine();
    }
    const auto process_with_relief_roll = [&u, &bio, &triggering_draw] {
        rng_get_engine() = triggering_draw;
        ccb::domains::character::process_bionic( u,  bio );
    };
    process_with_relief_roll();
    CHECK( u.get_perceived_pain() == 11 );
    REQUIRE( u.activate_bionic( bio ) );
    process_with_relief_roll();
    CHECK( u.Creature::get_pain() == 0 );
    CHECK_FALSE( u.has_effect( relief ) );
    CHECK( u.get_perceived_pain() == 10 );
    process_with_relief_roll();
    CHECK( u.get_perceived_pain() == 9 );
    for( int i = 0; i < 6; ++i ) {
        process_with_relief_roll();
    }
    CHECK( u.get_effect_int( relief ) == 5 );
    CHECK( u.get_effect_dur( relief ) == 2_minutes );
    CHECK( u.get_perceived_pain() == 5 );
    bio.incapacitated_time = 1_turns;
    CHECK( u.get_perceived_pain() == 10 );
    u.set_pain( 1 );
    process_with_relief_roll();
    CHECK( u.Creature::get_pain() == 1 );
    u.set_pain( 0 );
    bio.incapacitated_time = 0_turns;
    SECTION( "switching off removes relief immediately" ) {
        u.add_effect( effect_sleep, 1_hours );
        REQUIRE( u.get_effect_dur( effect_sleep ) == 1_hours );
        REQUIRE( u.deactivate_bionic( bio ) );
        CHECK( u.get_effect_dur( effect_sleep ) == 0_turns );
    }
    SECTION( "running out of power removes relief immediately" ) {
        u.add_effect( effect_sleep, 1_hours );
        REQUIRE( u.get_effect_dur( effect_sleep ) == 1_hours );
        u.set_power_level( 0_kJ );
        bio.charge_timer = 1_turns;
        ccb::domains::character::process_bionic( u,  bio );
        CHECK_FALSE( ccb::domains::character::has_active_bionic( u, injector ) );
        CHECK( u.get_effect_dur( effect_sleep ) == 0_turns );
    }
    SECTION( "reactivation discards stale relief from a shutdown that skipped its callback" ) {
        bio.powered = false;
        CHECK( u.has_effect( relief ) );
        CHECK( u.get_perceived_pain() == 10 );
        REQUIRE( u.activate_bionic( bio ) );
    }
    CHECK_FALSE( u.has_effect( relief ) );
    CHECK( u.get_perceived_pain() == 10 );
    CHECK( u.get_pain() == 10 );
    CHECK( u.get_part( body_part_arm_l )->has_wound( wound_thermal_burn ) );
}

TEST_CASE( "aftershock_injector_removal_and_recharge_settle_pain_on_the_live_character",
           "[.][mods][mod_pain][aftershock_exoplanet]" )
{
    const bionic_id rig( "afs_bio_chemical_enhancement_rig" );
    const bionic_id injector( "afs_healing_injection" );
    const efftype_id relief( "afs_chemhealing_thermal_relief" );
    REQUIRE( rig.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    const restore_on_out_of_scope distraction( uistate.distraction_pain );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_turns;
    uistate.distraction_pain = false;
    avatar &u = get_avatar();
    ccb::domains::character::set_sensitive( u, 100 );
    u.toggle_trait( trait_id( "MASOCHIST" ) );
    const morale_type pain_morale( "morale_perm_masochist" );
    ccb::domains::character::set_max_power_level( u, 10_kJ );
    u.set_power_level( 10_kJ );
    const bionic_uid rig_uid = u.add_bionic( rig );
    REQUIRE( rig_uid != 0 );
    const auto installed = u.find_bionic_by_type( injector );
    REQUIRE( installed );
    REQUIRE( ( *installed )->get_parent_uid() == rig_uid );
    REQUIRE( u.activate_bionic( **installed ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    u.add_effect( relief, 2_minutes, false, 5 );
    REQUIRE( u.get_perceived_pain() == 5 );
    u.add_effect( effect_sleep, 1_hours );

    SECTION( "removing the rig also removes the running injector" ) {
        REQUIRE( u.get_effect_dur( effect_sleep ) > 0_turns );
        if( const auto bio = u.find_bionic_by_type( rig ); bio ) {
            u.remove_bionic( **bio );
        }
        CHECK_FALSE( u.has_bionic( rig ) );
        CHECK_FALSE( u.has_bionic( injector ) );
        CHECK( u.get_effect_dur( effect_sleep ) == 0_turns );
        CHECK( u.get_perceived_pain() == 10 );
        CHECK( u.has_morale( pain_morale ) == 10 );
    }
    SECTION( "a recharge wake can replace the bionic collection in the middle of the turn" ) {
        ( **u.find_bionic_by_uid( rig_uid ) ).charge_timer = 10_turns;
        ( *installed )->charge_timer = 1_turns;
        const bionic_uid survivor = u.add_bionic( bionic_id( "bio_night_vision" ) );
        REQUIRE( survivor != 0 );
        REQUIRE( u.activate_bionic( **u.find_bionic_by_uid( survivor ) ) );
        ( **u.find_bionic_by_uid( survivor ) ).charge_timer = 3_turns;
        u.set_power_level( 0_kJ );

        struct replace_on_wake : event_subscriber {
            using event_subscriber::notify;
            avatar &target;
            bionic_uid replacement = 0;
            explicit replace_on_wake( avatar &target ) : target( target ) {}
            void notify( const cata::event &e ) override {
                if( e.type() == event_type::character_wakes_up &&
                    e.get<character_id>( "character" ) == target.getID() ) {
                    if( const auto bio = target.find_bionic_by_type(
                                             bionic_id( "afs_bio_chemical_enhancement_rig" ) ); bio ) {
                        target.remove_bionic( **bio );
                    }
                    replacement = target.add_bionic( bionic_id( "afs_healing_injection" ) );
                    REQUIRE( replacement != 0 );
                    bionic &new_injector = **target.find_bionic_by_uid( replacement );
                    new_injector.powered = true;
                    new_injector.charge_timer = 4_turns;
                }
            }
        } observer( u );
        get_event_bus().subscribe( &observer );
        REQUIRE( u.get_effect_dur( effect_sleep ) > 0_turns );
        REQUIRE( ccb::domains::character::suffer( u ) );
        REQUIRE_FALSE( u.find_bionic_by_uid( rig_uid ) );
        REQUIRE( u.find_bionic_by_uid( survivor ) );
        REQUIRE( u.find_bionic_by_uid( observer.replacement ) );
        CHECK( ( **u.find_bionic_by_uid( survivor ) ).charge_timer == 2_turns );
        CHECK( ( **u.find_bionic_by_uid( observer.replacement ) ).charge_timer == 4_turns );
    }
}

TEST_CASE( "magiclysm_raspberry_relief_stacks_to_its_own_cap_and_expires",
           "[.][mods][mod_pain][magiclysm]" )
{
    INFO( "Requires --mods magiclysm" );
    const efftype_id relief( "effect_pfruit_raspberry_relief" );
    REQUIRE( lua_native_hook_test_helpers::has_mod_handler(
                 "magiclysm", "consume_potion_fruit_raspberries" ) );
    REQUIRE( relief.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    const on_out_of_scope cleanup( [] { clear_avatar(); } );
    avatar &u = get_avatar();
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    u.set_pain( 2 );

    lua_native_hook_test_helpers::invoke_character_handler(
        "magiclysm", "consume_potion_fruit_raspberries", u );
    CHECK( u.Creature::get_pain() == 0 );
    CHECK( u.get_pain() == 10 );
    CHECK( u.get_perceived_pain() == 9 );
    CHECK( u.get_effect_dur( relief ) == 5_minutes );
    for( int i = 0; i < 4; ++i ) {
        lua_native_hook_test_helpers::invoke_character_handler(
            "magiclysm", "consume_potion_fruit_raspberries", u );
    }
    CHECK( u.get_effect_int( relief ) == 9 );
    CHECK( u.get_perceived_pain() == 1 );

    SECTION( "expiration restores only current burn pain" ) {
        u.update_wounds( 1_days );
        CHECK( u.get_perceived_pain() == 0 );
        u.get_effect( relief ).set_duration( 0_turns );
        u.Creature::process_effects();
        CHECK( u.get_perceived_pain() == 5 );
        CHECK( u.Creature::get_pain() == 0 );
    }
    SECTION( "excess relief does not mask new base pain" ) {
        u.get_part( body_part_arm_l )->remove_wound( wound_thermal_burn );
        u.set_pain( 6 );
        CHECK( u.get_perceived_pain() == 6 );
    }
    SECTION( "other analgesia still applies to the remaining pain" ) {
        u.set_pain( 6 );
        u.set_painkiller( 3 );
        u.add_effect( effect_pain_relief, 3_minutes, bodypart_id(), false, 2 );
        CHECK( u.get_perceived_pain() == 2 );
        CHECK( u.Creature::get_pain() == 6 );
        CHECK( u.get_pain() == 16 );
    }
}

TEST_CASE( "mom_neutralized_reveals_thermal_pain_without_explicit_rebound",
           "[.][mods][mod_pain][mindovermatter]" )
{
    INFO( "Requires --mods mindovermatter" );
    const efftype_id neutralized( "effect_psi_neutralized" );
    REQUIRE( neutralized.is_valid() );
    REQUIRE( effect_electrokinetic_pain_immune.is_valid() );
    standard_npc target( &g->runtime(), "Analgesic Block test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( target, true );
    ccb::domains::character::set_sensitive( target, 100 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( target, body_part_arm_l, true ) );
    target.add_effect( effect_electrokinetic_pain_immune, 20_minutes );
    target.add_effect( effect_sleep, 1_hours );
    REQUIRE( target.get_perceived_pain() == 0 );
    target.add_effect( neutralized, 5_turns );
    REQUIRE( target.has_effect( effect_electrokinetic_pain_immune ) );

    REQUIRE( target.Creature::process_effects() );
    CHECK_FALSE( target.has_effect( effect_electrokinetic_pain_immune ) );
    CHECK( target.Creature::get_pain() == 0 );
    CHECK( target.get_perceived_pain() == 10 );
    CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
}

TEST_CASE( "mom_analgesic_unblock_reacts_to_the_combined_felt_pain_once",
           "[.][mods][mod_pain][mindovermatter]" )
{
    INFO( "Requires --mods mindovermatter" );
    constexpr const char *pain_on = "mom:electrokinesis.electrokin_pain_immune_on";
    constexpr const char *pain_off = "mom:electrokinesis.electrokin_pain_immune_off";
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( pain_on ) );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( pain_off ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [] {
        clear_avatar();
        cata::lua_platform::runtime_world_ready( true );
    } );
    const restore_on_out_of_scope restore_pain_distraction( uistate.distraction_pain );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    uistate.distraction_pain = false;
    REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, true ) );
    REQUIRE( u.get_pain() == 10 );
    u.set_value( "nether_attunement_power_scaling", diag_value( 1 ) );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_on, u ) );
    REQUIRE( u.get_pain() == 0 );
    u.add_effect( effect_sleep, 1_hours );

    SECTION( "combined rise of five wakes despite a one-point base rebound" ) {
        u.set_painkiller( 6 );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_off, u ) );
        CHECK( u.get_effect_dur( effect_sleep ) == 0_turns );
        CHECK( u.get_perceived_pain() == 5 );
    }
    SECTION( "a sub-threshold rise makes exactly one wake check" ) {
        u.set_painkiller( 9 );
        const auto before = rng_get_engine();
        rng( 3, 5 );
        const auto after_one_wake_check = rng_get_engine();
        rng_get_engine() = before;
        REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_off, u ) );
        CHECK( rng_get_engine() == after_one_wake_check );
        CHECK( u.get_effect_dur( effect_sleep ) == 1_hours );
        CHECK( u.get_perceived_pain() == 2 );
    }
    SECTION( "a fully masked rise makes no wake check" ) {
        u.set_painkiller( 11 );
        const auto before = rng_get_engine();
        REQUIRE( lua_native_hook_test_helpers::call_native_hook( pain_off, u ) );
        CHECK( rng_get_engine() == before );
        CHECK( u.get_effect_dur( effect_sleep ) == 1_hours );
        CHECK( u.get_perceived_pain() == 0 );
    }
    CHECK( u.Creature::get_pain() == 1 );
    CHECK( u.get_pain() == 11 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
