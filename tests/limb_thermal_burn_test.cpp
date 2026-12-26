#include <initializer_list>
#include <sstream>
#include <string>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/items/item_armor_ops.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/character/char_health_ops.h"

static const bodypart_str_id body_part_test_alt_arm_l( "test_alt_arm_l" );
static const damage_type_id damage_cold( "cold" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hot_speed( "hot_speed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_onfire( "onfire" );
static const enchantment_id enchantment_ENCH_TEST_ALT_ARMS( "ENCH_TEST_ALT_ARMS" );
static const enchantment_id enchantment_ENCH_TEST_BIRD_PARTS( "ENCH_TEST_BIRD_PARTS" );
static const itype_id itype_test_protective_clothing( "test_protective_clothing" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

static void create_bird_char( Character &dude )
{
    clear_character( dude, true );
    dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, dude );
    dude.recalculate_bodyparts();
    REQUIRE( !dude.has_part( body_part_hand_l ) );
    REQUIRE( !dude.has_part( body_part_hand_r ) );
    REQUIRE( !dude.has_part( body_part_foot_l ) );
    REQUIRE( !dude.has_part( body_part_foot_r ) );
}

TEST_CASE( "replacement_hands_match_the_struck_side", "[limb][thermal_burn]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    create_bird_char( dude );
    CHECK( dude.get_part_id( body_part_hand_l )->part_side == body_part_hand_l->part_side );
    CHECK( dude.get_part_id( body_part_hand_r )->part_side == body_part_hand_r->part_side );
}

TEST_CASE( "zero_weight_stub_does_not_replace_a_missing_foot", "[limb][thermal_burn]" )
{
    standard_npc dude( &g->runtime(), "Test NPC" );
    clear_character( dude, true );
    enchantment stubs;
    stubs.load( json_loader::from_string( R"({
        "modified_bodyparts": [
            { "lose": "foot_l" }, { "lose": "foot_r" }, { "gain": "leg_stub_l" }
        ]
    })" ).get_object() );
    dude.enchantment_cache->force_add( stubs, dude );
    dude.recalculate_bodyparts();

    REQUIRE( dude.has_part( bodypart_id( "leg_stub_l" ) ) );
    REQUIRE_FALSE( dude.has_part( body_part_foot_l ) );
    CHECK_FALSE( dude.has_part( body_part_foot_l, body_part_filter::next_best ) );
}

TEST_CASE( "alias_fracture_preserves_its_payload_and_nested_damage_record",
           "[limb][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    u.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, u );
    u.recalculate_bodyparts();

    const bodypart_id outer_main = body_part_test_alt_arm_l.id();
    const bodypart_id nested_main( "test_alt_arm_r" );
    REQUIRE_FALSE( u.has_part( body_part_arm_l ) );
    REQUIRE( u.get_part_id( body_part_arm_l ) == outer_main );
    REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == outer_main );
    REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_r ) == nested_main );
    u.set_part_hp_cur( outer_main, 1 );
    const int nested_hp = u.get_part_hp_cur( nested_main );
    REQUIRE( nested_hp > 5 );
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    // Extending an existing fire cannot introduce another HP hit.
    u.add_effect( effect_onfire, 1_turns, body_part_hand_l, false, 1, false, true );
    u.add_effect( effect_onfire, 1_turns, body_part_hand_r, false, 1, false, true );

    struct fracture_observer : event_subscriber {
        explicit fracture_observer( avatar &who ) : who( who ) {}
        using event_subscriber::notify;
        void notify( const cata::event &event ) override {
            if( event.type() != event_type::broken_bone ||
                event.get<character_id>( "character" ) != who.getID() ) {
                return;
            }
            if( ++fractures == 1 ) {
                part = event.get<bodypart_id>( "part" );
                who.deal_damage( nullptr, body_part_hand_r, damage_instance( damage_heat, 5 ) );
            }
        }
        avatar &who;
        bodypart_id part;
        int fractures = 0;
    } observer( u );
    get_event_bus().subscribe( &observer );

    const auto dealt = u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 8 ) );
    CHECK( dealt.type_damage( damage_heat ) == 8 );
    CHECK( observer.fractures == 1 );
    CHECK( observer.part == body_part_arm_l );
    CHECK( u.get_part_hp_cur( outer_main ) == 0 );
    CHECK( u.get_part_hp_cur( nested_main ) == nested_hp - 5 );
    CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM + 2_C_delta );
    CHECK( u.get_part_temp_cur( body_part_hand_r ) == BODYTEMP_NORM + 1.25_C_delta );
    REQUIRE( u.get_part( outer_main )->has_wound( wound_thermal_blister ) );
    REQUIRE( u.get_part( nested_main )->has_wound( wound_thermal_blister ) );

    const auto recent = ccb::domains::character::take_recent_damage( u );
    REQUIRE( recent );
    CHECK( recent->part == nested_main.id() );
    CHECK( recent->amount == 5 );
    CHECK( recent->burn_reverted );
    CHECK( u.get_part( outer_main )->has_wound( wound_thermal_blister ) );
    CHECK_FALSE( u.get_part( nested_main )->has_wound( wound_thermal_blister ) );
}

TEST_CASE( "temperature_refresh_clears_penalties_from_the_opposite_zone",
           "[character][thermal_burn]" )
{
    clear_map_without_vision();
    const override_option no_contact_wounds( "WOUND_CHANCE", "0" );
    const restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = 19_C;
    standard_npc dude( &g->runtime(), "Temperature test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( dude, true );
    const bodypart_id torso = body_part_torso;

    SECTION( "cold to hot" ) {
        dude.set_part_temp_cur( torso, BODYTEMP_COLD - 0.25_C_delta );
        ccb::domains::character::update_bodytemp( dude );
        REQUIRE( dude.has_effect( effect_cold, torso ) );

        dude.deal_damage( nullptr, torso, damage_instance( damage_heat, 16 ) );
        dude.deal_damage( nullptr, torso, damage_instance( damage_heat, 16 ) );
        REQUIRE( dude.get_part_temp_cur( torso ) > BODYTEMP_HOT + BODYTEMP_THRESHOLD );
        CHECK( dude.has_effect( effect_cold, torso ) );
        CHECK_FALSE( dude.has_effect( effect_hot, torso ) );

        ccb::domains::character::update_bodytemp( dude );
        CHECK_FALSE( dude.has_effect( effect_cold, torso ) );
        CHECK( dude.has_effect( effect_hot, torso ) );
        CHECK( dude.has_effect( effect_hot_speed, torso ) );
    }

    SECTION( "hot to cold" ) {
        dude.set_part_temp_cur( torso, BODYTEMP_HOT + 1.5_C_delta );
        ccb::domains::character::update_bodytemp( dude );
        REQUIRE( dude.has_effect( effect_hot, torso ) );
        REQUIRE( dude.has_effect( effect_hot_speed, torso ) );

        dude.deal_damage( nullptr, torso, damage_instance( damage_cold, 16 ) );
        dude.deal_damage( nullptr, torso, damage_instance( damage_cold, 16 ) );
        REQUIRE( dude.get_part_temp_cur( torso ) < BODYTEMP_COLD );
        CHECK( dude.has_effect( effect_hot, torso ) );
        CHECK( dude.has_effect( effect_hot_speed, torso ) );
        CHECK_FALSE( dude.has_effect( effect_cold, torso ) );

        ccb::domains::character::update_bodytemp( dude );
        CHECK_FALSE( dude.has_effect( effect_hot, torso ) );
        CHECK_FALSE( dude.has_effect( effect_hot_speed, torso ) );
        CHECK( dude.has_effect( effect_cold, torso ) );
    }
}

static void sample_heat( Character &dude, int seconds,
                         std::initializer_list<bodypart_id> contacts )
{
    for( int i = 0; i < seconds; ++i ) {
        calendar::turn += 1_turns;
        dude.set_all_parts_temp_cur( BODYTEMP_NORM );
        for( const bodypart_id &contact : contacts ) {
            dude.set_part_temp_cur( contact, BODYTEMP_SCORCHING + 2_C_delta );
        }
        ccb::domains::character::update_bodytemp( dude, true );
    }
}

static void reload_bodypart( bodypart &part )
{
    std::ostringstream save;
    JsonOut out( save );
    part.serialize( out );
    part.deserialize( json_loader::from_string( save.str() ).get_object() );
}

TEST_CASE( "thermal_exposure_restarts_after_cure_on_an_actual_main_part",
           "[character][limb][thermal_burn]" )
{
    clear_map_without_vision();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    calendar::turn = calendar::turn_zero;
    get_weather().forced_temperature = 19_C;
    standard_npc dude( &g->runtime(), "Thermal exposure test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( dude, true );

    SECTION( "curing a replacement arm's blister discards dose at every contact" ) {
        dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, dude );
        dude.recalculate_bodyparts();
        REQUIRE( dude.has_part( body_part_hand_l, body_part_filter::strict ) );
        REQUIRE_FALSE( dude.has_part( body_part_arm_l, body_part_filter::strict ) );
        REQUIRE( dude.has_part( body_part_test_alt_arm_l, body_part_filter::strict ) );
        bodypart &hand = *dude.get_part( body_part_hand_l );
        bodypart &arm = *dude.get_part( body_part_test_alt_arm_l );
        // The hand's own dose crosses first; the replacement arm has 29 seconds banked.
        sample_heat( dude, 1, { body_part_hand_l } );
        sample_heat( dude, 28, { body_part_hand_l, body_part_test_alt_arm_l } );
        REQUIRE_FALSE( arm.has_wounds() );
        sample_heat( dude, 1, { body_part_hand_l, body_part_test_alt_arm_l } );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( hand.has_wounds() );

        const bool cool_before_cure = GENERATE( false, true );
        CAPTURE( cool_before_cure );
        if( cool_before_cure ) {
            sample_heat( dude, 30, {} );
        }

        arm.remove_all_wounds_of_type( wound_thermal_blister );
        reload_bodypart( arm );
        reload_bodypart( hand );
        ccb::domains::character::update_bodytemp( dude, true );
        sample_heat( dude, 29, { body_part_hand_l, body_part_test_alt_arm_l } );
        REQUIRE_FALSE( arm.has_wounds() );
        sample_heat( dude, 1, { body_part_hand_l, body_part_test_alt_arm_l } );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        CHECK( arm.get_wounds().size() == 1 );
        CHECK( arm.get_wounds().front().get_healing_progress() == 0_turns );
        CHECK_FALSE( hand.has_wounds() );
    }

    SECTION( "reinjury between samples does not inherit dose from the cured wound" ) {
        bodypart &arm = *dude.get_part( body_part_arm_l );
        bodypart &other_arm = *dude.get_part( body_part_arm_r );
        sample_heat( dude, 119, { body_part_hand_l, body_part_hand_r } );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        REQUIRE( other_arm.has_wound( wound_thermal_blister ) );

        const bool natural_healing = GENERATE( false, true );
        if( natural_healing ) {
            arm.update_wounds( arm.get_wounds().front().get_healing_time() );
        } else {
            arm.remove_all_wounds_of_type( wound_thermal_blister );
        }
        REQUIRE_FALSE( arm.has_wounds() );
        ccb::domains::character::apply_thermal_burn( dude, body_part_hand_l, false );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );

        const bool save_before_next_sample = GENERATE( false, true );
        CAPTURE( natural_healing, save_before_next_sample );
        if( save_before_next_sample ) {
            reload_bodypart( arm );
            reload_bodypart( *dude.get_part( body_part_hand_l ) );
        }
        sample_heat( dude, 1, { body_part_hand_l, body_part_hand_r } );
        CHECK( other_arm.has_wound( wound_thermal_burn ) );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        REQUIRE_FALSE( arm.has_wound( wound_thermal_burn ) );

        sample_heat( dude, 118, { body_part_hand_l } );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        sample_heat( dude, 1, { body_part_hand_l } );
        CHECK( arm.has_wound( wound_thermal_burn ) );
        CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
    }

    SECTION( "replacing the main part before the next sample clears a retained contact's dose" ) {
        sample_heat( dude, 119, { body_part_hand_l, body_part_foot_r } );
        bodypart &old_arm = *dude.get_part( body_part_arm_l );
        const bodypart &right_leg = *dude.get_part( body_part_leg_r );
        REQUIRE( old_arm.has_wound( wound_thermal_blister ) );
        REQUIRE( right_leg.has_wound( wound_thermal_blister ) );

        const bool cure_before_replacement = GENERATE( true, false );
        CAPTURE( cure_before_replacement );
        if( cure_before_replacement ) {
            old_arm.remove_all_wounds_of_type( wound_thermal_blister );
            REQUIRE_FALSE( old_arm.has_wounds() );
        }
        dude.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, dude );
        dude.recalculate_bodyparts();
        REQUIRE( dude.has_part( body_part_hand_l, body_part_filter::strict ) );
        REQUIRE_FALSE( dude.has_part( body_part_arm_l, body_part_filter::strict ) );
        REQUIRE( ccb::domains::character::thermal_wound_part( dude,
                 body_part_hand_l ) == body_part_test_alt_arm_l );
        const bodypart &new_arm = *dude.get_part( body_part_test_alt_arm_l );

        ccb::domains::character::update_bodytemp( dude, true );
        sample_heat( dude, 1, { body_part_hand_l, body_part_foot_r } );
        CHECK( right_leg.has_wound( wound_thermal_burn ) );
        REQUIRE_FALSE( new_arm.has_wounds() );
        sample_heat( dude, 28, { body_part_hand_l } );
        REQUIRE_FALSE( new_arm.has_wounds() );
        sample_heat( dude, 1, { body_part_hand_l } );
        CHECK( new_arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( new_arm.has_wound( wound_thermal_burn ) );
    }

    SECTION( "a saturated burn can heal and be followed by a fresh blister" ) {
        bodypart &hand = *dude.get_part( body_part_hand_l );
        bodypart &arm = *dude.get_part( body_part_arm_l );
        sample_heat( dude, 30, { body_part_hand_l } );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        dude.update_wounds( 1_minutes );
        sample_heat( dude, 1, {} );
        sample_heat( dude, 1, { body_part_hand_l } ); // Cross the blister threshold again.
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.get_wounds().front().get_healing_progress() == 1_minutes );

        sample_heat( dude, 89, { body_part_hand_l } );
        reload_bodypart( arm );
        reload_bodypart( hand );
        ccb::domains::character::update_bodytemp( dude, true );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        sample_heat( dude, 1, { body_part_hand_l } );
        REQUIRE( arm.has_wound( wound_thermal_burn ) );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK_FALSE( arm.needs_heat_exposure_reset() );
        const time_duration healing_time = arm.get_wounds().front().get_healing_time();
        dude.update_wounds( healing_time );
        REQUIRE_FALSE( arm.has_wounds() );

        sample_heat( dude, 29, { body_part_hand_l } );
        REQUIRE_FALSE( arm.has_wounds() );
        sample_heat( dude, 1, { body_part_hand_l } );
        CHECK( arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( arm.has_wound( wound_thermal_burn ) );
    }
}

TEST_CASE( "data_driven_wound_writes_use_thermal_policy", "[character][limb][thermal_burn]" )
{
    const wound_type_id ordinary( "test_thermal_progression_source" );
    wound_type::load_wounds( json_loader::from_string( R"({
        "id": "test_thermal_progression_source",
        "name": "test ordinary wound",
        "description": "An ordinary wound with a thermal progression.",
        "damage_types": [],
        "damage_required": [ 0, 0 ],
        "healing_time": [ "10 minutes", "10 minutes" ],
        "weight": 0,
        "wound_progression": [ { "id": "thermal_burn", "chance": 100 } ]
    })" ).get_object(), "limb_test" );
    const on_out_of_scope remove_wound_type( [&ordinary]() {
        cata::lua_platform::detail::wound_type_registry().erase( ordinary );
    } );
    REQUIRE( ordinary.is_valid() );

    clear_map_without_vision();
    standard_npc dude( &g->runtime(), "Thermal policy test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( dude, true );
    bodypart &hand = *dude.get_part( body_part_hand_l );
    const bodypart &arm = *dude.get_part( body_part_arm_l );
    hand.add_wound( ordinary );

    const bool block_thermal = GENERATE( false, true );
    CAPTURE( block_thermal );
    if( block_thermal ) {
        dude.add_effect( effect_incorporeal, 1_minutes );
        REQUIRE( dude.has_effect( effect_incorporeal ) );
    } else {
        REQUIRE( ccb::domains::character::apply_thermal_burn( dude, body_part_hand_l, false ) );
    }

    SECTION( "treatment appends ordinary wounds and applies thermal additions to the main part" ) {
        const wound_fix_id fix( "test_thermal_addition" );
        wound_fix::load_wound_fixes( json_loader::from_string( R"({
            "id": "test_thermal_addition",
            "name": "test treatment",
            "description": "A treatment with ordinary and thermal side effects.",
            "success_msg": "Test treatment finished.",
            "wounds_added": [ "test_thermal_progression_source", "thermal_burn" ]
        })" ).get_object(), "limb_test" );
        const on_out_of_scope remove_fix( [&fix]() {
            cata::lua_platform::detail::wound_fix_registry().erase( fix );
        } );
        REQUIRE( fix.is_valid() );
        const_cast<wound_fix &>( *fix ).finalize();
        fix_wound_activity_actor treatment( 1_turns, body_part_hand_l, ordinary, fix );
        player_activity activity( treatment );
        treatment.finish( activity, dude );
        REQUIRE( hand.get_wounds().size() == 2 );
        CHECK( hand.get_wounds()[0].type == ordinary );
        CHECK( hand.get_wounds()[1].type == ordinary );
    }

    SECTION( "progression only consumes the ordinary wound if a thermal injury occurs" ) {
        const bool direct_part_write = GENERATE( false, true );
        constexpr unsigned int seed = 409971;
        CAPTURE( seed, direct_part_write );
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        rng_set_engine_seed( seed );
        for( int attempt = 0; attempt < 32 && !arm.has_wound( wound_thermal_burn ); ++attempt ) {
            if( direct_part_write ) {
                hand.add_or_worsen_wound( dude, ordinary );
            } else {
                ccb::domains::character::apply_wound( dude,  body_part_hand_l, ordinary );
            }
        }
        CHECK_FALSE( hand.has_wound( wound_thermal_burn ) );
        CHECK( hand.has_wound( ordinary ) == block_thermal );
    }

    CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
    CHECK( arm.has_wound( wound_thermal_burn ) == !block_thermal );
    CHECK( arm.get_wounds().size() == ( block_thermal ? 0 : 1 ) );
}

TEST_CASE( "random_wound_progression_cannot_bypass_heat_mitigation",
           "[character][limb][thermal_burn]" )
{
    const wound_type_id ordinary( "test_raw_heat_wound" );
    const wound_type_id alternate( "test_raw_heat_wound_progressed" );
    wound_type::load_wounds( json_loader::from_string( R"({
        "id": "test_raw_heat_wound_progressed",
        "name": "progressed test wound",
        "description": "An ordinary progression of the test wound.",
        "damage_types": [],
        "damage_required": [ 0, 0 ],
        "healing_time": [ "20 minutes", "20 minutes" ],
        "weight": 0
    })" ).get_object(), "limb_test" );
    wound_type::load_wounds( json_loader::from_string( R"({
        "id": "test_raw_heat_wound",
        "name": "ordinary test wound",
        "description": "A raw-damage candidate with thermal and ordinary progressions.",
        "damage_types": [ "heat" ],
        "damage_required": [ 12, 12 ],
        "healing_time": [ "10 minutes", "10 minutes" ],
        "wound_progression": [
            { "id": "thermal_burn", "chance": 100 },
            { "id": "test_raw_heat_wound_progressed", "chance": 100 }
        ]
    })" ).get_object(), "limb_test" );
    const on_out_of_scope remove_wound_types( [&ordinary, &alternate]() {
        cata::lua_platform::detail::wound_type_registry().erase( ordinary );
        cata::lua_platform::detail::wound_type_registry().erase( alternate );
        cata::lua_platform::detail::refresh_body_part_wound_cache();
    } );
    cata::lua_platform::detail::refresh_body_part_wound_cache();
    REQUIRE( ordinary.is_valid() );
    REQUIRE( alternate.is_valid() );

    clear_map_without_vision();
    standard_npc dude( &g->runtime(), "Wound progression test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( dude, true );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const bodypart_id bp = body_part_torso;
    bodypart &part = *dude.get_part( bp );
    const item armor( itype_test_protective_clothing );
    constexpr int raw_heat = 12;
    const int penetrating_heat = GENERATE( 0, 2, 6 );
    const float heat_resist = ccb::domains::items::resist( armor, damage_heat, false, bp );
    REQUIRE( heat_resist >= raw_heat );
    const float penetration = penetrating_heat == 0 ? 0.0f :
                              heat_resist - ( raw_heat - penetrating_heat );
    const damage_instance hit( damage_heat, raw_heat, penetration );

    constexpr unsigned int seed = 465891;
    CAPTURE( seed, penetrating_heat );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    rng_set_engine_seed( seed );
    // Avoid a nested ignition tick and retry the ordinary progression's one-in-two roll.
    dude.add_effect( effect_onfire, 1_turns, bp, false, 0, false, true );
    for( int attempt = 0; attempt < 32 && !part.has_wound( alternate ); ++attempt ) {
        CAPTURE( attempt );
        ccb::domains::character::clear_worn( dude );
        REQUIRE( dude.wear_item( armor, false ).has_value() );
        part.set_hp_to_max();
        part.remove_all_wounds_of_type( ordinary );
        part.add_wound( ordinary );

        const dealt_damage_instance dealt = dude.deal_damage( nullptr, bp, hit );
        REQUIRE( dealt.type_damage( damage_heat ) == penetrating_heat );
        REQUIRE_FALSE( part.has_wound( wound_thermal_burn ) );
        CHECK( part.has_wound( wound_thermal_blister ) == ( penetrating_heat >= 4 ) );
    }
    REQUIRE( part.has_wound( alternate ) );
    CHECK_FALSE( part.has_wound( ordinary ) );
    CHECK( part.get_wound( alternate )->get_healing_time() == 30_minutes );
}
