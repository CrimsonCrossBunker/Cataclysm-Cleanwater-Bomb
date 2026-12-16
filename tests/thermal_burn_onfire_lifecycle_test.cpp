#include <vector>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/player_control.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "sim/world/world_runtime.h"
#include "player_helpers.h"

static const efftype_id effect_onfire( "onfire" );

TEST_CASE( "incendiary_field_refreshes_fire_on_the_actual_torso", "[character][thermal_burn]" )
{
    clear_map();
    avatar &u = get_avatar();
    clear_character( u );
    enchantment replacement;
    replacement.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "lose": "torso" }, { "gain": "torso_slime" } ]
    })" ).get_object() );
    const bodypart_id actual_torso( "torso_slime" );
    u.enchantment_cache->force_add( replacement, u );
    u.recalculate_bodyparts();
    REQUIRE_FALSE( u.has_part( body_part_torso ) );
    REQUIRE( u.get_part_id( body_part_torso ) == actual_torso );
    u.add_effect( effect_onfire, 5_turns, actual_torso, false, 0, false, true );
    const int hp_before = u.get_part_hp_cur( actual_torso );
    const int arm_hp_before = u.get_part_hp_cur( body_part_arm_l );

    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();
    const field_type_id incendiary( "fd_incendiary" );
    REQUIRE( here.add_field( pos, incendiary, 2, 0_turns, false ) );
    const on_out_of_scope remove_field( [&]() {
        here.remove_field( pos, incendiary );
    } );
    ccb::domains::maps::creature_in_field( here, u );

    REQUIRE( u.get_effects().size() == 1 );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_torso ) );
    CHECK( u.get_effect( effect_onfire, body_part_torso ).is_null() );
    CHECK( u.get_effect( effect_onfire ).is_null() );
    CHECK( u.get_effect( effect_onfire, actual_torso ).get_bp() == actual_torso );
    CHECK( u.get_effect_dur( effect_onfire, actual_torso ) == 13_turns );
    const int lost_hp = hp_before - u.get_part_hp_cur( actual_torso );
    CHECK( lost_hp >= 2 );
    CHECK( lost_hp <= 6 );
    CHECK( lost_hp == arm_hp_before - u.get_part_hp_cur( body_part_arm_l ) );
    CHECK_FALSE( u.remove_effect( effect_onfire, body_part_torso ) );
    CHECK( u.remove_effect( effect_onfire, actual_torso ) );
    CHECK_FALSE( u.has_effect( effect_onfire ) );
}

TEST_CASE( "onfire_follows_character_anatomy_without_reapplying_damage",
           "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const enchantment_id alt_arms( "ENCH_TEST_ALT_ARMS" );
    const bodypart_id alt_arm( "test_alt_arm_l" );
    u.add_effect( effect_onfire, 12_turns, body_part_arm_l, false, 0, false, true );
    u.add_effect( effect_onfire, 4_turns, body_part_hand_l, false, 0, false, true );
    u.enchantment_cache->force_add( *alt_arms, u );
    u.recalculate_bodyparts();

    REQUIRE_FALSE( u.has_part( body_part_arm_l ) );
    REQUIRE( u.has_part( alt_arm ) );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_l ) );
    CHECK( u.get_effect( effect_onfire, alt_arm ).get_bp() == alt_arm );
    CHECK( u.get_effect_dur( effect_onfire, alt_arm ) == 12_turns );
    CHECK( u.get_part_hp_cur( alt_arm ) == u.get_part_hp_max( alt_arm ) );
    CHECK( u.get_effect_dur( effect_onfire, body_part_hand_l ) == 4_turns );

    u.enchantment_cache->clear();
    u.recalculate_bodyparts();
    REQUIRE_FALSE( u.has_part( alt_arm ) );
    CHECK_FALSE( u.has_effect( effect_onfire, alt_arm ) );
    CHECK( u.get_effect( effect_onfire, body_part_arm_l ).get_bp() == body_part_arm_l );
    CHECK( u.get_effect_dur( effect_onfire, body_part_arm_l ) == 12_turns );
    CHECK( u.get_part_hp_cur( body_part_arm_l ) == u.get_part_hp_max( body_part_arm_l ) );
    CHECK( u.get_effect_dur( effect_onfire, body_part_hand_l ) == 4_turns );
    CHECK( u.remove_effect( effect_onfire, body_part_arm_l ) );
    CHECK( u.has_effect( effect_onfire, body_part_hand_l ) );
    CHECK( u.remove_effect( effect_onfire ) );
    CHECK_FALSE( u.has_effect( effect_onfire ) );

    const bodypart_id wing( "test_bird_wing_l" );
    u.enchantment_cache->force_add( *enchantment_id( "ENCH_TEST_BIRD_PARTS" ), u );
    u.recalculate_bodyparts();
    REQUIRE( u.has_part( wing ) );
    u.add_effect( effect_onfire, 4_turns, wing, false, 0, false, true );
    REQUIRE( u.has_effect( effect_onfire, wing ) );
    u.enchantment_cache->clear();
    u.recalculate_bodyparts();
    REQUIRE_FALSE( u.has_part( wing, body_part_filter::next_best ) );
    CHECK_FALSE( u.has_effect( effect_onfire ) );
}

TEST_CASE( "onfire_rekeys_after_base_decay_and_removal_callbacks",
           "[character][thermal_burn]" )
{
    struct changing_avatar : avatar {
        int change_at_intensity = -1;
        void on_effect_int_change( const efftype_id &id, int intensity,
                                   const bodypart_id &bp ) override {
            avatar::on_effect_int_change( id, intensity, bp );
            if( id == effect_onfire && intensity == change_at_intensity ) {
                change_at_intensity = -1;
                enchantment_cache->force_add( *enchantment_id( "ENCH_TEST_ALT_ARMS" ), *this );
                recalculate_bodyparts();
                const bodypart_id pending = intensity == 0 && bp == body_part_arm_r ?
                                            body_part_arm_l : body_part_arm_r;
                REQUIRE( has_effect( effect_onfire, pending ) );
            }
        }
    } u;
    u.set_body();
    u.add_effect( effect_onfire, 0_turns, body_part_arm_l, false, 1, false, true );
    u.add_effect( effect_onfire, 10_turns, body_part_hand_l, false, 1, false, true );
    const bodypart_id alt_arm_l( "test_alt_arm_l" );
    const bodypart_id alt_arm_r( "test_alt_arm_r" );

    SECTION( "an intensity change during decay keeps the pending expiry key stable" ) {
        u.add_effect( effect_onfire, 6_turns, body_part_arm_r, false, 1, false, true );
        REQUIRE( u.get_effect_int( effect_onfire, body_part_arm_r ) == 2 );
        u.change_at_intensity = 1;
        u.Creature::process_effects();
        CHECK( u.get_effect_dur( effect_onfire, alt_arm_r ) == 5_turns );
        CHECK( u.get_effect_int( effect_onfire, alt_arm_r ) == 1 );
    }
    SECTION( "an expiry callback cannot rekey the next queued expiry" ) {
        u.add_effect( effect_onfire, 0_turns, body_part_arm_r, false, 1, false, true );
        u.change_at_intensity = 0;
        u.Creature::process_effects();
        CHECK_FALSE( u.has_effect( effect_onfire, alt_arm_r ) );
    }
    CHECK( u.change_at_intensity == -1 );
    CHECK( u.has_part( alt_arm_l ) );
    CHECK_FALSE( u.has_effect( effect_onfire, alt_arm_l ) );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_l ) );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_r ) );
    CHECK( u.get_effect_dur( effect_onfire, body_part_hand_l ) == 9_turns );
}

TEST_CASE( "queued_onfire_expiration_ignores_refreshed_or_replaced_records",
           "[character][thermal_burn]" )
{
    avatar u;
    u.bind_world( &g->runtime() );
    ccb::domains::character::setID( u, character_id( 941803 ), true );
    u.set_body();
    const bodypart_id first = body_part_arm_l.id();
    const bodypart_id second = body_part_arm_r.id();
    REQUIRE( first < second );
    for( bodypart_id part : {
             first, second
         } ) {
        u.add_effect( effect_onfire, 0_turns, part, false, 1, false, true );
        REQUIRE( u.has_effect( effect_onfire, part ) );
    }

    const bool replace = GENERATE( false, true );
    struct expiry_observer : event_subscriber {
        avatar &who;
        bodypart_id first;
        bodypart_id second;
        bool replace;
        int losses = 0;

        expiry_observer( avatar &who, bodypart_id first, bodypart_id second, bool replace ) :
            who( who ), first( first ), second( second ), replace( replace ) {}

        using event_subscriber::notify;
        void notify( const cata::event &event ) override {
            if( event.type() != event_type::character_loses_effect ||
                event.get<character_id>( "character" ) != who.getID() ||
                event.get<efftype_id>( "effect" ) != effect_onfire ) {
                return;
            }
            if( ++losses == 1 ) {
                REQUIRE( event.get<bodypart_id>( "bodypart" ) == first );
                who.get_effect( effect_onfire, first ).set_duration( 15_turns );
                if( replace ) {
                    REQUIRE( who.remove_effect( effect_onfire, second ) );
                    who.add_effect( effect_onfire, 0_turns, second, false, 1, false, true );
                } else {
                    who.add_effect( effect_onfire, 12_turns, second, false, 1, false, true );
                }
            }
        }
    } observer( u, first, second, replace );
    get_event_bus().subscribe( &observer );

    u.Creature::process_effects();
    CHECK_FALSE( u.has_effect( effect_onfire, first ) );
    REQUIRE( u.has_effect( effect_onfire, second ) );
    CHECK( u.get_effect_dur( effect_onfire, second ) == ( replace ? 0_turns : 12_turns ) );
    CHECK( observer.losses == ( replace ? 2 : 1 ) );
}

TEST_CASE( "onfire_loss_callback_can_reapply_an_erased_key", "[character][thermal_burn]" )
{
    avatar u;
    u.bind_world( &g->runtime() );
    ccb::domains::character::setID( u, character_id( 941804 ), true );
    u.set_body();
    const bodypart_id part = body_part_arm_l.id();
    u.add_effect( effect_onfire, 12_turns, part, false, 1, false, true );

    struct loss_observer : event_subscriber {
        avatar &who;
        bodypart_id part;
        int losses = 0;

        loss_observer( avatar &who, bodypart_id part ) : who( who ), part( part ) {}

        using event_subscriber::notify;
        void notify( const cata::event &event ) override {
            if( event.type() != event_type::character_loses_effect ||
                event.get<character_id>( "character" ) != who.getID() ||
                event.get<efftype_id>( "effect" ) != effect_onfire ) {
                return;
            }
            ++losses;
            who.clear_effects();
            who.add_effect( effect_onfire, 7_turns, part, false, 1, false, true );
        }
    } observer( u, part );
    get_event_bus().subscribe( &observer );

    SECTION( "remove one part" ) {
        CHECK( u.remove_effect( effect_onfire, part ) );
    }
    SECTION( "remove all parts" ) {
        CHECK( u.remove_effect( effect_onfire ) );
    }
    CHECK( observer.losses == 1 );
    CHECK( u.get_effect_dur( effect_onfire, part ) == 7_turns );
}

TEST_CASE( "onfire_survives_anatomy_or_record_removal_in_its_death_event",
           "[character][thermal_burn]" )
{
    struct lethal_fire_type : effect_type {
        lethal_fire_type() : effect_type( effect_onfire.obj() ) {
            kill_chance = { { 1, 1 } };
            death_event = event_type::dies_of_infection;
        }
    } lethal_fire;
    struct death_test_avatar : avatar {
        bool died = false;
        void die( map *, Creature * ) override {
            died = true;
        }
    } u;
    u.bind_world( &g->runtime() );
    ccb::domains::character::setID( u, character_id( 941801 ), true );
    u.set_body();
    u.enchantment_cache->force_add( *enchantment_id( "ENCH_TEST_BIRD_PARTS" ), u );
    u.recalculate_bodyparts();
    const player_control control = g->runtime().controls()->claim( create_player_id(), u );
    const bodypart_id wing( "test_bird_wing_l" );
    REQUIRE( u.has_part( wing ) );
    u.restore_effects_snapshot( { effect( effect_source::empty(), &lethal_fire, 10_turns,
                                          wing.id(), false, 1, calendar::turn ) } );
    const bool erase_during_event = GENERATE( false, true );

    struct death_observer : event_subscriber {
        avatar &actor;
        const bodypart_id part;
        bool erase_during_event;
        death_observer( avatar &actor, bodypart_id part, bool erase_during_event ) :
            actor( actor ), part( part ), erase_during_event( erase_during_event ) {}
        using event_subscriber::notify;
        void notify( const cata::event &event ) override {
            if( event.type() == event_type::dies_of_infection &&
                event.get<character_id>( "character" ) == actor.getID() ) {
                actor.enchantment_cache->clear();
                actor.recalculate_bodyparts();
                REQUIRE_FALSE( actor.has_part( part, body_part_filter::next_best ) );
                REQUIRE( actor.has_effect( effect_onfire, part ) );
                if( erase_during_event ) {
                    actor.clear_effects();
                }
            }
        }
    } observer( u, wing, erase_during_event );
    get_event_bus().subscribe( &observer );
    u.Creature::process_effects();
    CHECK( u.died );
    CHECK_FALSE( u.has_effect( effect_onfire ) );
}
