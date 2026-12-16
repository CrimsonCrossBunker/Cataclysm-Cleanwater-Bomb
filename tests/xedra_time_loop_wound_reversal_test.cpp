#include <memory>
#include <sstream>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/talker.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_native_hook_test_helpers.h"
#include "options_helpers.h"
#include "player_helpers.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const bodypart_str_id body_part_torso_slime( "torso_slime" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_onfire( "onfire" );
static const spell_id spell_xedra_chronomancer_revert_wound( "xedra_chronomancer_revert_wound" );
static const trait_id trait_XEDRA_CHRONOMANCER_LOOPING_WOUND( "XEDRA_CHRONOMANCER_LOOPING_WOUND" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

namespace
{
void set_legacy_last_damage( Character &who )
{
    who.set_value( "xedra_last_damage_taken", diag_value( 10 ) );
    who.set_value( "xedra_last_pain_taken", diag_value( 30 ) );
    who.set_value( "xedra_last_damage_taken_bodypart", diag_value( body_part_torso.str() ) );
}

dealt_damage_instance deal_one_heat_hit( Character &who, const bodypart_id &part, int heat )
{
    who.add_effect( effect_onfire, 1_turns, part, false, 1, false, true );
    const dealt_damage_instance dealt = who.deal_damage( nullptr, part,
                                        damage_instance( damage_heat, heat ) );
    who.remove_effect( effect_onfire );
    return dealt;
}

void earn_environmental_burn( Character &who, bool severe )
{
    who.set_all_parts_temp_cur( BODYTEMP_NORM );
    who.set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING +
                           ( severe ? 6_C_delta : 2_C_delta ) );
    const int turns = to_turns<int>( severe ? 1_minutes : 30_seconds );
    for( int i = 0; i < turns; ++i ) {
        calendar::turn += 1_turns;
        ccb::domains::character::update_thermal_exposure( who );
    }
}
} // namespace

TEST_CASE( "xedra_looping_wound_replaces_the_latest_hit_with_native_scripted_damage",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( trait_XEDRA_CHRONOMANCER_LOOPING_WOUND.is_valid() );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook(
                 "xedra:chronomancer.looping_wound_damage" ) );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const on_out_of_scope cleanup( [] { cata::lua_platform::runtime_world_ready( true ); } );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    struct torso_test_npc : standard_npc {
        using standard_npc::standard_npc;
        using Creature::body;
    };
    torso_test_npc injured( &g->runtime(), "Injured chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    injured.toggle_trait( trait_XEDRA_CHRONOMANCER_LOOPING_WOUND );
    const bodypart_str_id recipient = GENERATE( body_part_torso, body_part_torso_slime );
    if( recipient != body_part_torso ) {
        REQUIRE( recipient.is_valid() );
        injured.body.erase( body_part_torso );
        injured.body.emplace( recipient, bodypart( recipient ) );
    }
    REQUIRE( injured.get_part_id( body_part_torso ) == recipient );
    const bodypart &torso = *injured.get_part( recipient );
    const bodypart &arm = *injured.get_part( body_part_arm_l );
    const int hp = torso.get_hp_cur();
    const int arm_hp = arm.get_hp_cur();
    REQUIRE( deal_one_heat_hit( injured, body_part_hand_l, 6 ).type_damage( damage_heat ) == 6 );
    REQUIRE( arm.has_wound( wound_thermal_blister ) );
    const int pain = injured.Creature::get_pain();
    set_legacy_last_damage( injured );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.looping_wound_damage", injured ) );
    CHECK( torso.get_hp_cur() == hp - 10 );
    CHECK( injured.Creature::get_pain() == pain + 30 );
    CHECK( injured.has_effect( effect_bleed, recipient ) );
    if( recipient != body_part_torso ) {
        CHECK_FALSE( injured.has_effect( effect_bleed, body_part_torso ) );
    }
    CHECK_FALSE( injured.maybe_get_value( "xedra_last_damage_taken" ) );
    SECTION( "the scripted wound is reversible without curing the previous burn" ) {
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", injured ) );
        CHECK( torso.get_hp_cur() == hp );
        CHECK( injured.Creature::get_pain() == pain );
        CHECK_FALSE( injured.has_effect( effect_bleed, recipient ) );
    }
    SECTION( "the scripted wound does not reappear after a newer native hit" ) {
        const int leg_hp = injured.get_part_hp_cur( body_part_leg_r );
        injured.apply_damage( nullptr, body_part_leg_r, 5 );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", injured ) );
        CHECK( injured.get_part_hp_cur( body_part_leg_r ) == leg_hp );
        CHECK( torso.get_hp_cur() == hp - 10 );
    }

    const int remaining_hp = torso.get_hp_cur();
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", injured ) );
    CHECK( torso.get_hp_cur() == remaining_hp );
    CHECK( arm.get_hp_cur() == arm_hp - 6 );
    CHECK( arm.has_wound( wound_thermal_blister ) );
}

TEST_CASE( "xedra_revert_wound_uses_legacy_damage_only_without_a_native_record",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_map_without_vision();
    standard_npc injured( &g->runtime(), "Injured chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    const bodypart &torso = *injured.get_part( body_part_torso );
    const int hp = torso.get_hp_cur();
    injured.set_part_hp_cur( body_part_torso, hp - 20 );
    injured.set_pain( 35 );
    set_legacy_last_damage( injured );
    const bool spent = GENERATE( false, true );
    if( spent ) {
        ccb::domains::character::record_scripted_damage( injured, body_part_torso, 5, 0 );
        REQUIRE( ccb::domains::character::take_recent_damage( injured ) );
    }

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", injured ) );
    const int remaining_hp = spent ? hp - 20 : hp - 10;
    const int remaining_pain = spent ? 35 : 5;
    CHECK( torso.get_hp_cur() == remaining_hp );
    CHECK( injured.Creature::get_pain() == remaining_pain );
    CHECK_FALSE( injured.maybe_get_value( "xedra_last_damage_taken" ) );
    ccb::domains::character::forget_recent_damage( injured );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", injured ) );
    CHECK( torso.get_hp_cur() == remaining_hp );
    CHECK( injured.Creature::get_pain() == remaining_pain );
}

TEST_CASE( "xedra_revert_wound_removes_only_the_latest_contact_blister",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( spell_xedra_chronomancer_revert_wound.is_valid() );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    constexpr unsigned int seed = 421672;
    rng_set_engine_seed( seed );
    CAPTURE( seed );

    const bodypart &left = *u.get_part( body_part_arm_l );
    bodypart &right = *u.get_part( body_part_arm_r );
    const int left_hp = left.get_hp_cur();
    const int right_hp = right.get_hp_cur();
    REQUIRE( deal_one_heat_hit( u, body_part_hand_l, 6 ).type_damage( damage_heat ) == 6 );
    u.update_wounds( 2_minutes );
    REQUIRE( deal_one_heat_hit( u, body_part_hand_r, 8 ).type_damage( damage_heat ) == 8 );
    REQUIRE( left.has_wound( wound_thermal_blister ) );
    REQUIRE( right.has_wound( wound_thermal_blister ) );
    REQUIRE( right.get_hp_cur() == right_hp - 8 );

    const spell revert( spell_xedra_chronomancer_revert_wound );
    SECTION( "new contact blister disappears once" ) {
        revert.cast_all_effects( u, u.pos_bub() );
        CHECK_FALSE( right.has_wounds() );
        CHECK( right.get_hp_cur() == right_hp );
        revert.cast_all_effects( u, u.pos_bub() );
        CHECK( right.get_hp_cur() == right_hp );
    }
    SECTION( "a treated and recreated blister does not belong to the hit" ) {
        right.remove_wound( wound_thermal_blister );
        ccb::domains::character::apply_thermal_burn( u, body_part_hand_r, false );
        revert.cast_all_effects( u, u.pos_bub() );
        CHECK( right.has_wound( wound_thermal_blister ) );
        CHECK( right.get_hp_cur() == right_hp );
    }
    SECTION( "a same-tier hit did not create the older blister" ) {
        right.update_wounds( 30_seconds );
        deal_one_heat_hit( u, body_part_hand_r, 6 );
        revert.cast_all_effects( u, u.pos_bub() );
        REQUIRE( right.has_wound( wound_thermal_blister ) );
        CHECK( right.get_wounds().front().get_healing_progress() == 30_seconds );
        CHECK( right.get_hp_cur() == right_hp - 8 );
    }
    SECTION( "newer untyped damage supersedes the burn" ) {
        const int leg_hp = u.get_part_hp_cur( body_part_leg_r );
        u.apply_damage( nullptr, body_part_leg_r, 5 );
        revert.cast_all_effects( u, u.pos_bub() );
        CHECK( u.get_part_hp_cur( body_part_leg_r ) == leg_hp );
        CHECK( right.has_wound( wound_thermal_blister ) );
        CHECK( right.get_hp_cur() == right_hp - 8 );
    }
    CHECK( left.get_hp_cur() == left_hp - 6 );
    REQUIRE( left.has_wound( wound_thermal_blister ) );
    CHECK( left.get_wounds().front().get_healing_progress() == 2_minutes );
}

TEST_CASE( "xedra_revert_wound_succeeds_without_hp_loss",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    u.set_part_hp_cur( body_part_arm_l, 0 );
    REQUIRE_FALSE( u.is_dead_state() );
    u.add_effect( effect_onfire, 10_turns, body_part_hand_l, false, 1, false, true );
    u.add_effect( effect_bleed, 1_minutes, body_part_arm_l, false, 1, false, true );
    const bodypart &arm = *u.get_part( body_part_arm_l );
    REQUIRE( u.deal_damage( nullptr, body_part_hand_l,
                            damage_instance( damage_heat, 8 ) ).type_damage( damage_heat ) == 8 );
    REQUIRE( arm.has_wound( wound_thermal_blister ) );
    REQUIRE( arm.get_hp_cur() == 0 );
    const int pain = u.Creature::get_pain();

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    CHECK_FALSE( arm.has_wounds() );
    CHECK( arm.get_hp_cur() == 0 );
    CHECK( u.Creature::get_pain() == pain );
    CHECK( u.has_effect( effect_bleed, body_part_arm_l ) );
    const auto first_message = Messages::recent_messages( 1 );
    REQUIRE_FALSE( first_message.empty() );
    CHECK( first_message.back().second == "Your wound heals!" );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", u ) );
    const auto second_message = Messages::recent_messages( 1 );
    REQUIRE_FALSE( second_message.empty() );
    CHECK( second_message.back().second == "You don't have a previous wound to heal." );
}

TEST_CASE( "xedra_revert_wound_preserves_independently_earned_environmental_tiers",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const bool severe_contact = GENERATE( false, true );
    const bool severe_exposure = GENERATE( false, true );
    CAPTURE( severe_contact, severe_exposure );
    const int heat = severe_contact ? 15 : 8;
    standard_npc injured( &g->runtime(), "Exposed chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    injured.add_effect( effect_onfire, 10_turns, body_part_hand_l, false, 1, false, true );
    const bodypart &arm = *injured.get_part( body_part_arm_l );
    const int hp = arm.get_hp_cur();
    REQUIRE( injured.deal_damage( nullptr, body_part_hand_l,
                                  damage_instance( damage_heat, heat ) ).type_damage( damage_heat ) == heat );
    injured.remove_effect( effect_onfire );
    REQUIRE( arm.has_wound( severe_contact ? wound_thermal_burn : wound_thermal_blister ) );
    injured.update_wounds( 2_minutes );
    earn_environmental_burn( injured, severe_exposure );
    injured.update_wounds( 1_turns );

    std::ostringstream saved;
    JsonOut out( saved );
    injured.serialize( out );
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", restored ) );

    const bodypart &restored_arm = *restored.get_part( body_part_arm_l );
    CHECK( restored_arm.get_hp_cur() == hp );
    REQUIRE( restored_arm.get_wounds().size() == 1 );
    const wound &remaining = restored_arm.get_wounds().front();
    CHECK( remaining.type == ( severe_exposure ? wound_thermal_burn : wound_thermal_blister ) );
    CHECK( remaining.get_healing_progress() ==
           ( severe_contact == severe_exposure ? 2_minutes + 1_turns : 1_turns ) );
}

TEST_CASE( "xedra_thermal_rewinds_preserve_partial_environmental_dose",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    standard_npc injured( &g->runtime(), "Exposed chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    const bodypart_str_id contact = GENERATE( body_part_arm_l, body_part_hand_l );
    const bodypart &exposed = *injured.get_part( contact );
    const bodypart &arm = *injured.get_part( body_part_arm_l );
    injured.set_all_parts_temp_cur( BODYTEMP_NORM );
    injured.set_part_temp_cur( contact, BODYTEMP_SCORCHING + 2_C_delta );
    for( int i = 0; i < to_turns<int>( 29_seconds ); ++i ) {
        calendar::turn += 1_turns;
        ccb::domains::character::update_thermal_exposure( injured );
    }
    REQUIRE( exposed.has_heat_exposure() );
    REQUIRE_FALSE( arm.has_wounds() );
    SECTION( "reverting a contact hit does not cure the exposed part" ) {
        REQUIRE( deal_one_heat_hit( injured, body_part_hand_l, 6 ).type_damage( damage_heat ) == 6 );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                     "xedra:chronomancer.damage_reversal", injured ) );
        injured.set_part_temp_cur( contact, BODYTEMP_SCORCHING + 2_C_delta );
    }
    SECTION( "a timeline rewind restores dose without adding a new sample" ) {
        ccb::domains::character::save_thermal_wounds( injured, "before_blister" );
        calendar::turn += 1_turns;
        ccb::domains::character::update_thermal_exposure( injured );
        REQUIRE( arm.has_wound( wound_thermal_blister ) );
        ccb::domains::character::restore_thermal_wounds( injured, "before_blister" );
        ccb::domains::character::update_thermal_exposure( injured );
    }
    CHECK_FALSE( arm.has_wounds() );
    CHECK_FALSE( arm.needs_heat_exposure_reset() );
    CHECK( exposed.has_heat_exposure() );
    calendar::turn += 1_turns;
    ccb::domains::character::update_thermal_exposure( injured );
    CHECK( arm.has_wound( wound_thermal_blister ) );
}

TEST_CASE( "xedra_thermal_snapshot_persists_contact_provenance_across_load",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const override_option always_wound( "WOUND_CHANCE", "1" );
    standard_npc injured( &g->runtime(), "Injured chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    REQUIRE( ccb::domains::character::apply_thermal_burn( injured, body_part_hand_l, false ) );
    injured.update_wounds( 2_minutes );
    const int original_hp = injured.get_part_hp_cur( body_part_arm_l );
    REQUIRE( deal_one_heat_hit( injured, body_part_hand_l, 15 ).type_damage( damage_heat ) == 15 );
    injured.update_wounds( 1_minutes );
    ccb::domains::character::save_thermal_wounds( injured, "before_loop" );
    ccb::domains::character::forget_recent_damage( injured );
    injured.update_wounds( 3_minutes );

    std::ostringstream saved;
    JsonOut out( saved );
    injured.serialize( out );
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE( ccb::domains::character::restore_thermal_wounds( restored, "before_loop" ) );
    const bodypart &arm = *restored.get_part( body_part_arm_l );
    REQUIRE( arm.has_wound( wound_thermal_burn ) );
    CHECK( arm.get_wounds().front().get_healing_progress() == 1_minutes );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", restored ) );
    CHECK( arm.get_hp_cur() == original_hp );
    REQUIRE( arm.has_wound( wound_thermal_blister ) );
    CHECK( arm.get_wounds().front().get_healing_progress() == 3_minutes );
    CHECK_FALSE( ccb::domains::character::restore_thermal_wounds( restored, "before_loop" ) );
    CHECK( arm.has_wound( wound_thermal_blister ) );
}

TEST_CASE( "xedra_revert_contact_burn_restores_an_older_blister_after_load",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    constexpr unsigned int seed = 785874;
    rng_set_engine_seed( seed );
    CAPTURE( seed );

    standard_npc injured( &g->runtime(), "Injured chronomancer", tripoint_bub_ms( 50, 50, 0 ) );
    ccb::domains::character::apply_thermal_burn( injured, body_part_hand_l, false );
    injured.update_wounds( 2_minutes );
    const bodypart &arm = *injured.get_part( body_part_arm_l );
    REQUIRE( arm.has_wound( wound_thermal_blister ) );
    const wound original = arm.get_wounds().front();
    const int hp = arm.get_hp_cur();
    REQUIRE( deal_one_heat_hit( injured, body_part_hand_l, 15 ).type_damage( damage_heat ) == 15 );
    REQUIRE( arm.has_wound( wound_thermal_burn ) );
    CHECK_FALSE( arm.has_wound( wound_thermal_blister ) );
    calendar::turn += 1_turns;
    injured.process_turn();
    if( GENERATE( false, true ) ) {
        earn_environmental_burn( injured, false );
    }

    std::ostringstream saved;
    JsonOut out( saved );
    injured.serialize( out );
    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved.str() ).get_object() );
    const bodypart &restored_arm = *restored.get_part( body_part_arm_l );
    REQUIRE( restored_arm.has_wound( wound_thermal_burn ) );

    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", restored ) );
    CHECK( restored_arm.get_hp_cur() == hp );
    REQUIRE( restored_arm.get_wounds().size() == 1 );
    const wound &blister = restored_arm.get_wounds().front();
    CHECK( blister.type == wound_thermal_blister );
    CHECK( blister.get_healing_progress() == 2_minutes + 1_turns );
    CHECK( blister.get_healing_time() == original.get_healing_time() );
    CHECK( blister.get_base_pain() == original.get_base_pain() );
}

TEST_CASE( "xedra_revert_wound_tracks_actor_bound_nested_damage",
           "[.][mods][xedra_evolved]" )
{
    INFO( "Requires --mods xedra_evolved" );
    REQUIRE( lua_native_hook_test_helpers::has_native_hook( "xedra:chronomancer.damage_reversal" ) );
    cata::lua_platform::runtime_world_ready( true );
    clear_avatar();
    clear_map_without_vision();
    avatar &u = get_avatar();
    const on_out_of_scope cleanup( [&u] { u.clear_effects(); } );
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    constexpr unsigned int seed = 423675;
    rng_set_engine_seed( seed );
    CAPTURE( seed );
    standard_npc other( &g->runtime(), "Nested target", tripoint_bub_ms( 50, 50, 0 ) );

    class nested_hit : public event_subscriber
    {
        public:
            nested_hit( Character &first, Character &second ) : first( first ), second( second ) {}

            void notify( const cata::event &e ) override {
                if( e.type() == event_type::character_takes_damage ) {
                    FAIL( "Damage notifications must identify the actor even with no source." );
                }
            }

            void notify( const cata::event &e, std::unique_ptr<talker> alpha,
                         std::unique_ptr<talker> ) override {
                if( e.type() != event_type::character_takes_damage ) {
                    return;
                }
                REQUIRE( alpha );
                Character &actor = nested ? second : first;
                CHECK( alpha->get_character() == &actor );
                if( !nested ) {
                    nested = true;
                    second.deal_damage( nullptr, body_part_hand_r, damage_instance( damage_heat, 15 ) );
                }
            }

        private:
            Character &first;
            Character &second;
            bool nested = false;
    };

    const bool same_actor = GENERATE( true, false );
    Character &second = same_actor ? static_cast<Character &>( u ) : static_cast<Character &>( other );
    {
        nested_hit listener( u, second );
        get_event_bus().subscribe( &listener );
        u.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 6 ) );
    }
    const bodypart &left = *u.get_part( body_part_arm_l );
    const bodypart &right = *second.get_part( body_part_arm_r );
    REQUIRE( left.has_wound( wound_thermal_blister ) );
    REQUIRE( right.has_wound( wound_thermal_burn ) );
    REQUIRE( lua_native_hook_test_helpers::call_native_hook(
                 "xedra:chronomancer.damage_reversal", second ) );
    CHECK_FALSE( right.has_wounds() );
    CHECK( left.has_wound( wound_thermal_blister ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
