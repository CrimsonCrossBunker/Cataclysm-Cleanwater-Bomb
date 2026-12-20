#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/character/pimpl.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/creatures/creature.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "item.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_content.h"

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_onfire( "onfire" );
static const itype_id itype_test_winglets( "test_winglets" );
static const itype_id itype_test_zentai_immune_test_fire( "test_zentai_immune_test_fire" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const trait_id trait_NOPAIN( "NOPAIN" );
static const wound_type_id wound_test_thermal_contact_bruise( "test_thermal_contact_bruise" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

TEST_CASE( "thermal_contact_does_not_retarget_after_a_limb_break", "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    enum class contact_change { remove, retain, recreate };
    const contact_change change = GENERATE( contact_change::remove, contact_change::retain,
                                            contact_change::recreate );
    CAPTURE( static_cast<int>( change ) );
    const bodypart_id wing( "test_bird_wing_l" );
    enchantment replacement;
    replacement.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "lose": "hand_l" }, { "gain": "test_bird_wing_l" } ]
    })" ).get_object() );
    u.enchantment_cache->force_add( replacement, u );
    u.recalculate_bodyparts();
    REQUIRE_FALSE( u.has_part( body_part_hand_l ) );
    REQUIRE( u.get_part_id( body_part_hand_l ) == wing );
    REQUIRE( u.wear_item( item( itype_test_winglets ), false ).has_value() );
    const int heat_armor = u.get_armor_type( damage_heat, wing );
    REQUIRE( heat_armor > 0 );
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    u.add_effect( effect_onfire, 1_turns, wing, false, 1, false, true );
    u.set_part_hp_cur( body_part_arm_l, 1 );
    const int wing_hp = u.get_part_hp_cur( wing );

    class anatomy_changer : public event_subscriber
    {
        public:
            anatomy_changer( avatar &u, contact_change change ) : u( u ), change( change ) {}
            using event_subscriber::notify;

            void notify( const cata::event &e ) override {
                if( e.type() != event_type::broken_bone ) {
                    return;
                }
                ++breaks;
                u.enchantment_cache->clear();
                if( change == contact_change::recreate ) {
                    u.recalculate_bodyparts();
                }
                if( change != contact_change::remove ) {
                    enchantment keep;
                    keep.load( json_loader::from_string( R"({
                        "modified_bodyparts": [ { "gain": "test_bird_wing_l" } ]
                    })" ).get_object() );
                    u.enchantment_cache->force_add( keep, u );
                }
                u.recalculate_bodyparts();
                u.set_part_temp_cur( body_part_hand_l, BODYTEMP_NORM );
            }

            int breaks = 0;

        private:
            avatar &u;
            contact_change change;
    } changer( u, change );
    get_event_bus().subscribe( &changer );

    const int raw_heat = 8 + heat_armor;
    damage_instance mixed( damage_heat, raw_heat );
    mixed.add_damage( damage_bash, 4 );
    const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l, mixed );
    const int heat = dealt.type_damage( damage_heat );
    REQUIRE( heat >= 4 );
    CHECK( heat < raw_heat );
    CHECK( dealt.type_damage( damage_bash ) == 4 );
    CHECK( changer.breaks == 1 );
    CHECK( u.get_part_hp_cur( body_part_arm_l ) == 0 );
    REQUIRE( u.has_part( body_part_hand_l ) );
    CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM );
    CHECK_FALSE( u.get_part( body_part_arm_l )->has_wound( wound_thermal_blister ) );
    CHECK_FALSE( u.get_part( body_part_arm_l )->has_wound( wound_thermal_burn ) );
    CHECK( u.has_part( wing ) == ( change != contact_change::remove ) );
    if( change != contact_change::remove ) {
        const bool survived = change == contact_change::retain;
        CHECK( u.get_part_hp_cur( wing ) == wing_hp );
        CHECK( u.get_part_temp_cur( wing ) == BODYTEMP_NORM +
               0.25_C_delta * ( survived ? heat : 0 ) );
        CHECK( u.get_part( wing )->has_wound( wound_thermal_blister ) == survived );
        CHECK_FALSE( u.get_part( wing )->has_wound( wound_thermal_burn ) );
    }
}

TEST_CASE( "thermal_contact_tracks_the_final_wound_site_across_anatomy_changes",
           "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const bodypart_id wing( "test_bird_wing_l" );
    const bodypart_id alt_wing( "test_partial_wing_l" );
    bodypart_str_id &arm_main = const_cast<body_part_type &>( *body_part_arm_l ).main_part;
    const restore_on_out_of_scope restore_main( arm_main );
    arm_main = wing.id();

    enchantment add_wing;
    add_wing.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_bird_wing_l" } ]
    })" ).get_object() );
    enchantment add_alt_wing;
    add_alt_wing.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_partial_wing_l" } ]
    })" ).get_object() );
    u.enchantment_cache->force_add( add_wing, u );
    u.recalculate_bodyparts();
    REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == wing );

    SECTION( "the original contact still warms, but a changed main gets no burn" ) {
        const bool recreate_main = GENERATE( false, true );
        CAPTURE( recreate_main );
        const override_option always_wound( "WOUND_CHANCE", "1" );
        u.set_all_parts_temp_cur( BODYTEMP_NORM );
        u.add_effect( effect_onfire, 1_turns, body_part_hand_l, false, 1, false, true );
        u.set_part_hp_cur( body_part_arm_l, 1 );

        class anatomy_changer : public event_subscriber
        {
            public:
                anatomy_changer( avatar &u, const enchantment &replacement ) :
                    u( u ), replacement( replacement ) {}
                using event_subscriber::notify;

                void notify( const cata::event &e ) override {
                    if( e.type() != event_type::broken_bone ) {
                        return;
                    }
                    u.enchantment_cache->clear();
                    u.recalculate_bodyparts();
                    u.enchantment_cache->force_add( replacement, u );
                    u.recalculate_bodyparts();
                }

            private:
                avatar &u;
                const enchantment &replacement;
        } changer( u, recreate_main ? add_wing : add_alt_wing );
        get_event_bus().subscribe( &changer );

        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l,
            damage_instance( damage_heat, 8 ) );
        REQUIRE( dealt.type_damage( damage_heat ) == 8 );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 0 );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM + 2_C_delta );
        const bodypart_id current_main = recreate_main ? wing : alt_wing;
        REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == current_main );
        CHECK_FALSE( u.get_part( current_main )->has_wounds() );
    }
    SECTION( "dose is kept only while the final wound site is unchanged" ) {
        bodypart &hand = *u.get_part( body_part_hand_l );
        hand.update_heat_exposure( 1 );
        REQUIRE( hand.has_heat_exposure() );

        u.enchantment_cache->force_add( add_alt_wing, u );
        u.recalculate_bodyparts();
        REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == wing );
        CHECK( hand.has_heat_exposure() );

        u.enchantment_cache->clear();
        u.enchantment_cache->force_add( add_alt_wing, u );
        u.recalculate_bodyparts();
        REQUIRE( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == alt_wing );
        CHECK_FALSE( hand.has_heat_exposure() );
    }
}

TEST_CASE( "recent_damage_records_only_adjusted_direct_hit_pain", "[character][thermal_burn]" )
{
    struct pain_callback_avatar : avatar {
        bool nest_hit = false;

        void on_stat_change( const std::string &stat, int value ) override {
            avatar::on_stat_change( stat, value );
            if( stat != "pain" || !nest_hit ) {
                return;
            }
            nest_hit = false;
            deal_damage( nullptr, body_part_torso, damage_instance( damage_bash, 40 ) );
            const auto nested = ccb::domains::character::take_recent_damage( *this );
            REQUIRE( nested );
            CHECK( nested->part == body_part_torso );
            CHECK( nested->pain == 6 );
            mod_pain_noresist( 7 );
        }
    } u;
    clear_character( u );
    const override_option no_wounds( "WOUND_CHANCE", "0" );
    ccb::domains::character::set_sensitive( u, 50 );
    u.set_pain( 9 );
    int hit_pain = 3;
    int extra_pain = 0;
    SECTION( "resisted pain is recorded, not the nominal pain" ) {
    }
    SECTION( "pain immunity records no pain" ) {
        u.set_mutation( trait_NOPAIN );
        REQUIRE( u.has_flag( json_flag_PAIN_IMMUNE ) );
        hit_pain = 0;
    }
    SECTION( "pain callbacks can deal other hits and change pain" ) {
        u.nest_hit = true;
        extra_pain = 6 + 7;
    }

    struct damage_observer : event_subscriber {
        int hits = 0;
        using event_subscriber::notify;

        void notify( const cata::event &e ) override {
            if( e.type() == event_type::character_takes_damage ) {
                ++hits;
                CHECK( e.get<int>( "pain" ) == 0 );
            }
        }
    } observer;
    get_event_bus().subscribe( &observer );
    const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_arm_l,
        damage_instance( damage_bash, 20 ) );
    REQUIRE( dealt.type_damage( damage_bash ) == 20 );
    CHECK( observer.hits == ( extra_pain == 0 ? 1 : 2 ) );
    CHECK( u.Creature::get_pain() == 9 + hit_pain + extra_pain );
    const auto recent = ccb::domains::character::take_recent_damage( u );
    REQUIRE( recent );
    CHECK( recent->part == body_part_arm_l );
    CHECK( recent->amount == 20 );
    CHECK( recent->pain == hit_pain );
}

TEST_CASE( "contact_burn_and_random_wound_share_one_chance_per_hit",
           "[character][thermal_burn]" )
{
    wound_type::load_wounds( json_loader::from_string( R"({
        "id": "test_thermal_contact_bruise",
        "name": "test bruise",
        "description": "A bruise for the thermal contact test.",
        "damage_types": [ "bash" ],
        "damage_required": [ 1, 1 ],
        "healing_time": [ "10 minutes", "10 minutes" ]
    })" ).get_object(), "thermal_burn_test" );
    const on_out_of_scope remove_bruise( [&]() {
        cata::lua_platform::detail::wound_type_registry().erase( wound_test_thermal_contact_bruise );
        cata::lua_platform::detail::refresh_body_part_wound_cache();
    } );
    wound_type::finalize_all();
    REQUIRE( wound_test_thermal_contact_bruise.is_valid() );

    avatar &u = get_avatar();
    clear_character( u );
    bodypart &arm = *u.get_part( body_part_arm_l );
    u.add_effect( effect_onfire, 1_turns, body_part_arm_l, false, 1, false, true );
    damage_instance mixed( damage_heat, 8 );
    mixed.add_damage( damage_bash, 1 );
    constexpr unsigned int seed = 462172;
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    rng_set_engine_seed( seed );
    constexpr int chances[] = { 0, 25, 100 };
    for( const int percent : chances ) {
        const override_option chance( "WOUND_CHANCE", std::to_string( percent / 100.0 ) );
        const int attempts = percent == 25 ? 64 : 1;
        int successes = 0;
        CAPTURE( seed, percent );
        for( int attempt = 0; attempt < attempts; ++attempt ) {
            CAPTURE( attempt );
            arm.set_hp_to_max();
            u.deal_damage( nullptr, body_part_arm_l, mixed );
            const bool burn = arm.has_wound( wound_thermal_blister );
            const bool random_wound = arm.has_wound( wound_test_thermal_contact_bruise );
            successes += burn;
            arm.remove_all_wounds_of_type( wound_test_thermal_contact_bruise );
            arm.remove_all_wounds_of_type( wound_thermal_blister );
            REQUIRE( random_wound == burn );
        }
        if( percent == 25 ) {
            CHECK( successes >= 5 );
            CHECK( successes <= 28 );
        } else {
            CHECK( successes == percent / 100 );
        }
    }
}

TEST_CASE( "thermal_exposure_depends_on_elapsed_time_at_actual_part_temperature",
           "[character][thermal_burn]" )
{
    clear_map();
    avatar &u = get_avatar();
    clear_character( u );
    const override_option no_contact_wounds( "WOUND_CHANCE", "0" );
    restore_on_out_of_scope restore_turn( calendar::turn );
    restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = 19_C;
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    bodypart &arm = *u.get_part( body_part_arm_l );
    const auto sample = [&]() {
        u.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING + 2_C_delta );
        ccb::domains::character::update_bodytemp( u, true );
    };
    SECTION( "strong radiant heat does not blister a still-cool part" ) {
        const restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
        g->sim_world().new_game = false;
        get_weather().forced_temperature.reset();
        map &here = get_map();
        const tripoint_bub_ms pos = u.pos_bub();
        const field_type_id fire( "fd_fire" );
        get_weather().clear_temp_cache();
        const units::temperature without_fire = get_weather().get_temperature( pos );
        const on_out_of_scope remove_fire( [&]() {
            here.remove_field( pos + tripoint::east, fire );
            here.remove_field( pos + tripoint::west, fire );
            get_weather().clear_temp_cache();
        } );
        REQUIRE( here.add_field( pos + tripoint::east, fire, 3, 0_turns, false ) );
        REQUIRE( here.add_field( pos + tripoint::west, fire, 3, 0_turns, false ) );
        get_weather().clear_temp_cache();
        REQUIRE( units::to_celsius_delta( get_heat_radiation( g->runtime(), pos ) ) > 44.0 );
        REQUIRE( get_weather().get_temperature( pos ) > without_fire );
        for( int turn = 0; turn <= 30; ++turn ) {
            u.set_all_parts_temp_cur( BODYTEMP_NORM );
            ccb::domains::character::update_bodytemp( u, true );
            REQUIRE( u.get_part_temp_cur( body_part_hand_l ) < BODYTEMP_SCORCHING );
            if( turn < 30 ) {
                calendar::turn += 1_turns;
            }
        }
        CHECK_FALSE( arm.has_wounds() );
    }
    SECTION( "repeated refreshes are not extra exposure; prolonged heat upgrades once" ) {
        calendar::turn += 1_turns;
        sample();
        for( int i = 0; i < 40; ++i ) {
            sample();
        }
        REQUIRE_FALSE( arm.has_wounds() );
        for( int i = 1; i < 29; ++i ) {
            calendar::turn += 1_turns;
            sample();
        }
        REQUIRE_FALSE( arm.has_wounds() );
        calendar::turn += 1_turns;
        sample();
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( u.get_part( body_part_arm_r )->has_wounds() );
        for( int i = 0; i < 90; ++i ) {
            calendar::turn += 1_turns;
            sample();
        }
        REQUIRE( arm.get_wounds().size() == 1 );
        REQUIRE( arm.has_wound( wound_thermal_burn ) );
        u.update_wounds( 1_hours );
        std::ostringstream save;
        JsonOut out( save );
        arm.serialize( out );
        bodypart restored;
        restored.deserialize( json_loader::from_string( save.str() ).get_object() );
        REQUIRE( restored.has_wound( wound_thermal_burn ) );
        CHECK( restored.get_wounds().front().get_healing_progress() == 1_hours );
        restored.update_wounds( restored.get_wounds().front().get_healing_time() );
        CHECK_FALSE( restored.has_wounds() );
    }
    SECTION( "worn heat immunity prevents new wounds without healing old ones" ) {
        ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, false );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        REQUIRE( u.wear_item( item( itype_test_zentai_immune_test_fire ), false ).has_value() );
        REQUIRE( u.is_immune_damage( damage_heat ) );
        for( int i = 0; i < 125; ++i ) {
            calendar::turn += 1_turns;
            sample();
        }
        ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, true );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }
}
