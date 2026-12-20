#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/pimpl.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/combat/weakpoint.h"
#include "domains/creatures/creature.h"
#include "item.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/material.h"
#include "domains/map/fire.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"

static const bionic_id bionic_test_bio_limb_leg_l( "test_bio_limb_leg_l" );
static const bodypart_str_id body_part_test_bird_wing_l( "test_bird_wing_l" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cold( "cold" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_onfire( "onfire" );
static const enchantment_id enchantment_ENCH_TEST_ALT_ARMS( "ENCH_TEST_ALT_ARMS" );
static const enchantment_id enchantment_ENCH_TEST_BIRD_PARTS( "ENCH_TEST_BIRD_PARTS" );
static const itype_id itype_test_bird_boots( "test_bird_boots" );
static const itype_id itype_test_protective_clothing( "test_protective_clothing" );
static const itype_id itype_test_winglets( "test_winglets" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const limb_score_id limb_score_manip( "manip" );
static const material_id material_leather( "leather" );
static const trait_id trait_NOPAIN( "NOPAIN" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

TEST_CASE( "thermal_contact_uses_resolved_damage_at_the_contacted_part",
           "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    u.set_part_temp_cur( body_part_hand_l, BODYTEMP_COLD );
    bodypart &arm = *u.get_part( body_part_arm_l );
    // An existing fire can be extended, but will not deal its first tick as a side effect of the hit.
    u.add_effect( effect_onfire, 1_turns, body_part_hand_l, false, 1, false, true );

    SECTION( "cold hand can burn before it feels hot; HP and wound belong to the arm" ) {
        const int hp = arm.get_hp_cur();
        const units::temperature target = u.get_part_temp_conv( body_part_hand_l );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l,
            damage_instance( damage_heat, 8 ) );
        REQUIRE( dealt.type_damage( damage_heat ) == 8 );
        CHECK( hp - arm.get_hp_cur() == 8 );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_COLD + 2_C_delta );
        CHECK( u.get_part_temp_cur( body_part_arm_l ) == BODYTEMP_NORM );
        CHECK( u.get_part_temp_conv( body_part_hand_l ) == target );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        CHECK_FALSE( u.get_part( body_part_hand_l )->has_wounds() );

        u.update_wounds( 1_minutes );
        ccb::domains::character::apply_thermal_burn( u, body_part_arm_l, false );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.get_wounds().front().get_healing_progress() == 1_minutes );
        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 15 ) );
        REQUIRE( arm.get_wounds().size() == 1 );
        CHECK( arm.has_wound( wound_thermal_burn ) );
        CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
    }
    SECTION( "cold outweighs heat without cancelling the contact burn" ) {
        damage_instance mixed( damage_cold, 15 );
        mixed.add_damage( damage_heat, 7 );
        u.deal_damage( nullptr, body_part_hand_l, mixed );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_COLD - 2_C_delta );
        CHECK( arm.has_wound( wound_thermal_blister ) );
    }
    SECTION( "mixed heat and cold commit before callbacks even on a broken limb" ) {
        class temperature_observer : public event_subscriber
        {
            public:
                explicit temperature_observer( avatar &u ) : u( u ) {}
                using event_subscriber::notify;

                void notify( const cata::event &e ) override {
                    if( e.type() != event_type::character_takes_damage ) {
                        return;
                    }
                    ++hits;
                    CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_COLD - 2_C_delta );
                    CHECK( u.get_part( body_part_arm_l )->has_wound( wound_thermal_blister ) );
                    u.set_part_temp_cur( body_part_hand_l, BODYTEMP_NORM );
                }

                int hits = 0;

            private:
                avatar &u;
        } observer( u );

        u.set_part_hp_cur( body_part_arm_l, 0 );
        REQUIRE_FALSE( u.is_dead_state() );
        get_event_bus().subscribe( &observer );
        damage_instance mixed( damage_cold, 15 );
        mixed.add_damage( damage_heat, 7 );
        mixed.add_damage( damage_bash, 1 );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l, mixed );
        REQUIRE( dealt.type_damage( damage_heat ) == 7 );
        REQUIRE( dealt.type_damage( damage_cold ) == 15 );
        CHECK( observer.hits == 1 );
        CHECK( arm.get_hp_cur() == 0 );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM );
    }
    SECTION( "disabling random wounds does not disable temperature impulses" ) {
        const override_option no_wounds( "WOUND_CHANCE", "0" );
        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 30 ) );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_COLD + 5_C_delta );
        CHECK_FALSE( arm.has_wounds() );
    }
    SECTION( "pain immunity suppresses burn pain but not injury or limb penalties" ) {
        u.set_mutation( trait_NOPAIN );
        REQUIRE( u.has_flag( json_flag_PAIN_IMMUNE ) );
        const int hp = arm.get_hp_cur();
        const float unwounded_score = arm.get_limb_score( u, limb_score_manip );

        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 15 ) );
        CHECK( hp - arm.get_hp_cur() == 15 );
        REQUIRE( arm.has_wound( wound_thermal_burn ) );
        CHECK( u.get_pain() == 0 );
        CHECK( u.get_perceived_pain() == 0 );
        arm.set_hp_to_max();
        CHECK( arm.get_limb_score( u, limb_score_manip ) < unwounded_score );

        u.unset_mutation( trait_NOPAIN );
        CHECK( u.get_perceived_pain() > 0 );
    }
    SECTION( "fully absorbed heat leaves neither a wound nor a temperature impulse" ) {
        REQUIRE( u.wear_item( item( itype_test_protective_clothing ), false ).has_value() );
        const int armor = u.get_armor_type( damage_heat, body_part_torso );
        REQUIRE( armor >= 4 );
        const int hp = u.get_hp( body_part_torso );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_torso,
            damage_instance( damage_heat, 4 ) );
        CHECK( dealt.type_damage( damage_heat ) == 0 );
        CHECK( u.get_hp( body_part_torso ) == hp );
        CHECK( u.get_part_temp_cur( body_part_torso ) == BODYTEMP_NORM );
        CHECK_FALSE( u.get_part( body_part_torso )->has_wounds() );
    }
}

TEST_CASE( "thermal_contact_resolves_replacement_anatomy", "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const override_option always_wound( "WOUND_CHANCE", "1" );

    SECTION( "a missing hand alias warms and cools its actual contact without redirecting HP" ) {
        u.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, u );
        u.recalculate_bodyparts();
        REQUIRE_FALSE( u.has_part( body_part_hand_l, body_part_filter::strict ) );
        CHECK( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) ==
               bodypart_str_id::NULL_ID() );
        const bodypart_id contact = u.get_part_id( body_part_hand_l );
        const bodypart_id main = contact->main_part;
        REQUIRE( u.has_part( main, body_part_filter::strict ) );
        REQUIRE( main != body_part_arm_l );
        u.set_all_parts_temp_cur( BODYTEMP_NORM );
        u.add_effect( effect_onfire, 1_turns, contact, false, 1, false, true );
        const int arm_hp = u.get_part_hp_cur( body_part_arm_l );
        const int main_hp = u.get_part_hp_cur( main );

        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 8 ) );
        CHECK( u.get_part_temp_cur( contact ) == BODYTEMP_NORM + 2_C_delta );
        CHECK( u.get_part( main )->has_wound( wound_thermal_blister ) );
        CHECK_FALSE( u.get_part( body_part_arm_l )->has_wounds() );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == arm_hp - 8 );
        CHECK( u.get_part_hp_cur( main ) == main_hp );

        SECTION( "a subsequent cold hit keeps sending HP damage to the same arm" ) {
            u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_cold, 8 ) );
            CHECK( u.get_part_temp_cur( contact ) == BODYTEMP_NORM );
            CHECK( u.get_part_hp_cur( body_part_arm_l ) == arm_hp - 16 );
            CHECK( u.get_part_hp_cur( main ) == main_hp );
        }
        SECTION( "losing the HP recipient does not prevent undoing the surviving burn" ) {
            ccb::domains::character::save_thermal_wounds( u, "before_arm_replacement" );
            u.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, u );
            u.recalculate_bodyparts();
            REQUIRE_FALSE( u.has_part( body_part_arm_l ) );
            REQUIRE( u.has_part( body_part_arm_l, body_part_filter::next_best ) );
            REQUIRE( u.has_part( main ) );
            if( GENERATE( false, true ) ) {
                REQUIRE( ccb::domains::character::restore_thermal_wounds( u, "before_arm_replacement" ) );
            }
            REQUIRE( u.get_part( main )->has_wound( wound_thermal_blister ) );
            const auto hit = ccb::domains::character::take_recent_damage( u );
            REQUIRE( hit );
            CHECK( hit->amount == 0 );
            CHECK( hit->pain == 0 );
            CHECK( hit->burn_reverted );
            CHECK_FALSE( u.get_part( main )->has_wound( wound_thermal_blister ) );
        }
    }
    SECTION( "a fresh fire still deals its first tick at an unchanged contact" ) {
        u.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, u );
        u.recalculate_bodyparts();
        REQUIRE_FALSE( u.has_part( body_part_hand_l ) );
        const bodypart_id contact = u.get_part_id( body_part_hand_l );
        const bodypart_id main = contact->main_part;
        REQUIRE( u.has_part( main ) );
        REQUIRE( main != body_part_arm_l );

        u.set_part_hp_max( body_part_arm_l, 200 );
        u.set_part_hp_cur( body_part_arm_l, 200 );
        const int main_hp = u.get_part_hp_cur( main );
        REQUIRE( u.deal_damage( nullptr, body_part_hand_l,
                                damage_instance( damage_heat, 150 ) ).type_damage( damage_heat ) == 150 );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 50 );
        CHECK( u.get_part_hp_cur( main ) < main_hp );
        CHECK( u.has_effect( effect_onfire, contact ) );
    }
    SECTION( "an actual hand can burn its replacement main part" ) {
        const bodypart_id alt_arm( "test_alt_arm_l" );
        u.enchantment_cache->force_add( *enchantment_ENCH_TEST_ALT_ARMS, u );
        u.recalculate_bodyparts();
        REQUIRE( u.has_part( body_part_hand_l, body_part_filter::strict ) );
        REQUIRE_FALSE( u.has_part( body_part_arm_l, body_part_filter::strict ) );
        REQUIRE( u.has_part( alt_arm, body_part_filter::strict ) );
        CHECK( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == alt_arm );
        u.set_all_parts_temp_cur( BODYTEMP_NORM );
        u.add_effect( effect_onfire, 1_turns, body_part_hand_l, false, 1, false, true );
        const int hp = u.get_part_hp_cur( alt_arm );

        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 8 ) );
        CHECK( u.get_part_hp_cur( alt_arm ) == hp - 8 );
        CHECK( u.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM + 2_C_delta );
        CHECK( u.get_part_temp_cur( alt_arm ) == BODYTEMP_NORM );
        CHECK( u.get_part( alt_arm )->has_wound( wound_thermal_blister ) );
        CHECK_FALSE( u.get_part( body_part_hand_l )->has_wounds() );
        const auto hit = ccb::domains::character::take_recent_damage( u );
        REQUIRE( hit );
        CHECK( hit->part == alt_arm.id() );
        CHECK( hit->amount == 8 );
        CHECK( hit->burn_reverted );
        bodypart_str_id &main = const_cast<body_part_type &>( *alt_arm ).main_part;
        const restore_on_out_of_scope restore_main( main );
        SECTION( "follow a remapped main that is itself a minor part" ) {
            main = body_part_torso;
            CHECK( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) == body_part_torso );
            REQUIRE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, false ) );
            CHECK( u.get_part( body_part_torso )->has_wound( wound_thermal_blister ) );
        }
        SECTION( "reject a cycle through the replacement" ) {
            main = body_part_hand_l;
            CHECK( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) ==
                   bodypart_str_id::NULL_ID() );
            CHECK_FALSE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, true ) );
        }
        SECTION( "reject a missing main with no equivalent" ) {
            main = body_part_test_bird_wing_l;
            REQUIRE_FALSE( u.has_part( main, body_part_filter::next_best ) );
            CHECK( ccb::domains::character::thermal_wound_part( u, body_part_hand_l ) ==
                   bodypart_str_id::NULL_ID() );
            CHECK_FALSE( ccb::domains::character::apply_thermal_burn( u, body_part_hand_l, true ) );
        }
    }
    SECTION( "a bionic replacement takes HP damage without a temperature impulse or burn" ) {
        const bodypart_id bionic_leg( "test_bionic_basic_leg_l" );
        u.add_bionic( bionic_test_bio_limb_leg_l );
        REQUIRE_FALSE( u.has_part( body_part_leg_l, body_part_filter::strict ) );
        REQUIRE( u.has_part( bionic_leg, body_part_filter::strict ) );
        CHECK( ccb::domains::character::thermal_wound_part( u, bionic_leg ) ==
               bodypart_str_id::NULL_ID() );
        u.set_all_parts_temp_cur( BODYTEMP_NORM );
        u.add_effect( effect_onfire, 1_turns, bionic_leg, false, 1, false, true );
        const int hp = u.get_part_hp_cur( bionic_leg );

        u.deal_damage( nullptr, body_part_leg_l, damage_instance( damage_heat, 8 ) );
        CHECK( u.get_part_hp_cur( bionic_leg ) == hp - 8 );
        CHECK( u.get_part_temp_cur( bionic_leg ) == BODYTEMP_NORM );
        CHECK_FALSE( u.get_part( bionic_leg )->has_wounds() );

        auto &protection = const_cast<bionic_data &>( *bionic_test_bio_limb_leg_l ).protec;
        const restore_on_out_of_scope restore_protection( protection );
        protection[bionic_leg.id()].set_resist( damage_cold, 5 );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_leg_l,
            damage_instance( damage_cold, 8 ) );
        CHECK( dealt.type_damage( damage_cold ) == 3 );
        CHECK( u.get_part_hp_cur( bionic_leg ) == hp - 11 );
        CHECK( u.get_part_temp_cur( bionic_leg ) == BODYTEMP_NORM );
    }
}

TEST_CASE( "thermal_contact_mitigates_only_thermal_units_on_replacement_parts",
           "[character][thermal_burn]" )
{
    avatar &u = get_avatar();
    clear_character( u );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    u.enchantment_cache->force_add( *enchantment_ENCH_TEST_BIRD_PARTS, u );
    u.recalculate_bodyparts();
    REQUIRE_FALSE( u.has_part( body_part_hand_l, body_part_filter::strict ) );
    const bodypart_id contact = u.get_part_id( body_part_hand_l );
    const bodypart_id main = ccb::domains::character::thermal_wound_part( u, contact );
    REQUIRE( main != bodypart_str_id::NULL_ID() );
    REQUIRE( main != body_part_arm_l );

    const item armor( contact->primary_limb_type() == bp_type::wing ?
                      itype_test_winglets : itype_test_bird_boots );
    REQUIRE( ccb::domains::items::covers( armor, contact ) );
    REQUIRE_FALSE( ccb::domains::items::covers( armor, body_part_hand_l ) );
    REQUIRE( u.wear_item( armor, false ).has_value() );
    REQUIRE( u.get_armor_type( damage_heat, contact ) > 0 );
    REQUIRE( u.get_armor_type( damage_bash, contact ) > 0 );

    u.set_all_parts_temp_cur( BODYTEMP_NORM );
    u.add_effect( effect_onfire, 1_turns, contact, false, 0, false, true );
    const int main_hp = u.get_part_hp_cur( main );
    SECTION( "mitigation applies only to heat, not bash or the HP target" ) {
        const int arm_hp = u.get_part_hp_cur( body_part_arm_l );
        damage_instance mixed( damage_heat, 4 );
        mixed.add_damage( damage_bash, 4 );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l, mixed );
        const int heat = dealt.type_damage( damage_heat );
        CHECK( heat < 4 );
        CHECK( dealt.type_damage( damage_bash ) == 4 );
        CHECK( u.get_part_temp_cur( contact ) == BODYTEMP_NORM + 0.25_C_delta * heat );
        CHECK_FALSE( u.get_part( main )->has_wound( wound_thermal_blister ) );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == arm_hp - ( 4 + heat ) );
        CHECK( u.get_part_hp_cur( main ) == main_hp );
    }
    SECTION( "heat reuses the replacement's fire key rather than igniting the missing hand" ) {
        u.set_part_hp_max( body_part_arm_l, 200 );
        u.set_part_hp_cur( body_part_arm_l, 200 );
        const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l,
            damage_instance( damage_heat, 150 ) );
        const int heat = dealt.type_damage( damage_heat );
        REQUIRE( heat > 100 );
        CHECK( u.get_effect_dur( effect_onfire, contact ) > 1_turns );
        CHECK_FALSE( u.has_effect( effect_onfire, body_part_hand_l ) );
        CHECK( u.get_part_hp_cur( body_part_arm_l ) == 200 - heat );
        CHECK( u.get_part_hp_cur( main ) == main_hp );
    }
    SECTION( "burning armor and penetrating heat start only one fire without extra HP damage" ) {
        REQUIRE( u.remove_effect( effect_onfire, contact ) );
        mat_burn_data &leather = const_cast<mat_burn_data &>( material_leather->burn_data( 2 ) );
        const restore_on_out_of_scope restore_burn_data( leather );
        leather.volume_per_turn = 0_ml;
        leather.fuel = 10.0f;
        fire_data fire( 2 );
        ccb::domains::items::simulate_burn( armor, fire );
        REQUIRE( fire.fuel_produced >= 10.0f );
        SECTION( "an armor ignition callback invalidates later ignition on the old contact" ) {
            const bool recreate_contact = GENERATE( false, true );
            CAPTURE( recreate_contact );
            class ignition_observer : public event_subscriber
            {
                public:
                    ignition_observer( avatar &u, const enchantment &parts, bool recreate ) :
                        u( u ), parts( parts ), recreate( recreate ) {}
                    using event_subscriber::notify;

                    void notify( const cata::event &e ) override {
                        if( e.type() != event_type::character_gains_effect ||
                            e.get<efftype_id>( "effect" ) != effect_onfire ) {
                            return;
                        }
                        if( ++ignitions != 1 ) {
                            return;
                        }
                        u.clear_effects();
                        u.enchantment_cache->clear();
                        u.recalculate_bodyparts();
                        if( recreate ) {
                            u.enchantment_cache->force_add( parts, u );
                            u.recalculate_bodyparts();
                        }
                        u.set_all_parts_temp_cur( BODYTEMP_NORM );
                    }

                    int ignitions = 0;

                private:
                    avatar &u;
                    const enchantment &parts;
                    bool recreate;
            } observer( u, *enchantment_ENCH_TEST_BIRD_PARTS, recreate_contact );
            get_event_bus().subscribe( &observer );

            u.set_part_hp_max( body_part_arm_l, 400 );
            u.set_part_hp_cur( body_part_arm_l, 400 );
            damage_instance hit( damage_heat, 150 );
            hit.damage_units.emplace_back( damage_heat, 150 );
            const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l, hit );
            const int heat = dealt.type_damage( damage_heat );
            REQUIRE( heat > 250 );
            CHECK( observer.ignitions == 1 );
            CHECK_FALSE( u.has_effect( effect_onfire ) );
            CHECK( u.get_part_hp_cur( body_part_arm_l ) == 400 - heat );
            const bodypart_id current = u.get_part_id( body_part_hand_l );
            REQUIRE( current == ( recreate_contact ? contact : body_part_hand_l.id() ) );
            CHECK( u.get_part_temp_cur( current ) == BODYTEMP_NORM );
            CHECK_FALSE( u.get_part( ccb::domains::character::thermal_wound_part( u,
                    current ) )->has_wounds() );
        }

        SECTION( "the ignition event takes off the burning layer before it can absorb damage" ) {
            leather.burn = 1.0f / armor.made_of().at( material_leather );
            const item_location inner( u, ccb::domains::character::item_worn_with_id( u, armor.typeId() ) );
            REQUIRE( inner );
            const auto outer = u.wear_item( armor, false );
            REQUIRE( outer );

            class ignition_observer : public event_subscriber
            {
                public:
                    ignition_observer( avatar &u, const item_location &outer ) :
                        u( u ), outer( outer ) {}
                    using event_subscriber::notify;

                    void notify( const cata::event &e ) override {
                        if( e.type() == event_type::character_gains_effect &&
                            e.get<character_id>( "character" ) == u.getID() &&
                            e.get<efftype_id>( "effect" ) == effect_onfire && ++ignitions == 1 ) {
                            part = e.get<bodypart_id>( "bodypart" );
                            u.takeoff( outer, &removed );
                        }
                    }

                    int ignitions = 0;
                    bodypart_id part;
                    std::list<item> removed;

                private:
                    avatar &u;
                    item_location outer;
            } observer( u, item_location( u, & **outer ) );
            get_event_bus().subscribe( &observer );

            damage_instance hit( damage_heat, 20 );
            damage_unit expected = hit.damage_units.front();
            REQUIRE( contact->sub_parts.size() == 1 );
            ccb::domains::items::mitigate_damage( armor, expected, contact->sub_parts.front().id(), -1 );
            REQUIRE( expected.amount < hit.type_damage( damage_heat ) );
            u.absorb_hit( weakpoint_attack(), body_part_hand_l, hit, weakpoint(), false );

            CHECK( observer.ignitions == 1 );
            CHECK( observer.part == contact );
            REQUIRE( observer.removed.size() == 1 );
            CHECK( observer.removed.front().burnt == 1 );
            CHECK( u.amount_worn( armor.typeId() ) == 1 );
            REQUIRE( inner );
            CHECK( inner->burnt == 0 );
            CHECK( hit.type_damage( damage_heat ) == Approx( expected.amount ) );
        }

        SECTION( "the same contact's fire is extended by penetrating heat" ) {
            u.set_part_hp_max( body_part_arm_l, 200 );
            u.set_part_hp_cur( body_part_arm_l, 200 );
            const dealt_damage_instance dealt = u.deal_damage( nullptr, body_part_hand_l,
                damage_instance( damage_heat, 150 ) );
            const int heat = dealt.type_damage( damage_heat );
            REQUIRE( heat > 100 );
            REQUIRE( u.get_effects().size() == 1 );
            CHECK( u.get_effect_dur( effect_onfire, contact ) >= 12_turns );
            CHECK_FALSE( u.has_effect( effect_onfire, body_part_hand_l ) );
            CHECK( u.get_part_hp_cur( body_part_arm_l ) == 200 - heat );
            CHECK( u.get_part_hp_cur( main ) == main_hp );
        }
    }
}
