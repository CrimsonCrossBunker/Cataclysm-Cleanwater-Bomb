#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character_modifier.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_capabilities.h"
#include "domains/game/legacy_command_bridge.h"
#include "domains/character/effect.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic_enchantment.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "session/multiplayer/mp_throw.h"
#include "domains/items/pickup.h"
#include "player_helpers.h"
#include "sim/world/world_mutation_log.h"
#include "domains/systems/spell_casting_choice.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/movement/walking.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

namespace
{

const anatomy_id anatomy_human_anatomy( "human_anatomy" );
const bionic_id test_bio_ench( "test_bio_ench" );
const character_modifier_id character_modifier_limb_dodge_mod( "limb_dodge_mod" );
const efftype_id effect_beartrap( "beartrap" );
const efftype_id effect_lightsnare( "lightsnare" );
const efftype_id effect_heavysnare( "heavysnare" );
const efftype_id effect_winded( "winded" );
const itype_id itype_test_BONUS_DODGE_ench_item_1( "test_BONUS_DODGE_ench_item_1" );
const itype_id itype_test_SPEED_ench_item( "test_SPEED_ench_item" );
const itype_id itype_test_rollerskates( "test_rollerskates" );
const limb_score_id limb_score_reaction( "reaction" );
const mtype_id mon_zombie( "mon_zombie" );
const skill_id skill_dodge( "dodge" );
const trait_id trait_FLEET( "FLEET" );
const trait_id trait_PROF_SKATER( "PROF_SKATER" );
const trait_id trait_QUICK( "QUICK" );
const trait_id trait_SUNLIGHT_DEPENDENT( "SUNLIGHT_DEPENDENT" );

int reference_speed_bonus( const Character &who, const int pre_enchant_override )
{
    int total = pre_enchant_override;
    units::mass weight_cap = who.weight_capacity();
    if( weight_cap < 1_milligram ) {
        weight_cap = 1_milligram;
    }
    if( who.weight_carried() > weight_cap ) {
        total -= 25 * ( who.weight_carried() - weight_cap ) / weight_cap;
    }
    total -= ccb::domains::character::get_pain_penalty( who ).speed;
    if( who.get_thirst() > 40 ) {
        total += ccb::domains::character::thirst_speed_penalty( who.get_thirst() );
    }
    total += ccb::domains::character::kcal_speed_penalty( who );
    for( const effect &eff : who.get_effects() ) {
        const bool reduced = who.resists_effect( eff );
        total += eff.get_mod( "SPEED", reduced );
    }
    total += ccb::domains::character::mabuff_speed_bonus( who );
    if( g != nullptr && who.has_trait( trait_SUNLIGHT_DEPENDENT ) &&
        !g->is_in_sunlight( who.pos_bub() ) ) {
        total -= g->light_level( who.posz() ) >= 12 ? 5 : 10;
    }
    const int pre_speed = who.get_speed_base() + total;
    const int with_ench = std::round(
                              who.enchantment_cache->modify_value( enchant_vals::mod::SPEED, pre_speed ) -
                              who.get_speed_base() );
    total = with_ench;
    const int min_bonus = static_cast<int>( -0.75 * who.get_speed_base() );
    return std::max( total, min_bonus );
}

float reference_dodge( const Character &who )
{
    if( !ccb::domains::character::can_try_dodge( who ).success() ) {
        return 0.0f;
    }
    float ret = who.get_dodge_base() + who.get_dodge_bonus();
    if( who.has_effect( effect_beartrap ) || who.has_effect( effect_lightsnare ) ||
        who.has_effect( effect_heavysnare ) ) {
        ret /= 2;
    }
    if( who.worn_with_flag( flag_ROLLER_INLINE ) || who.worn_with_flag( flag_ROLLER_QUAD ) ||
        who.worn_with_flag( flag_ROLLER_ONE ) ) {
        ret /= who.has_trait( trait_PROF_SKATER ) ? 2 : 5;
    }
    const int speed_stat = who.get_speed();
    if( speed_stat < 100 ) {
        ret *= speed_stat / 100.0f;
    }
    ret *= ccb::domains::character::get_stamina_dodge_modifier( who );
    ret *= who.get_limb_score( limb_score_reaction );
    ret *= ccb::domains::character::get_modifier( who,  character_modifier_limb_dodge_mod );
    ret /= anatomy( who.get_all_body_parts() ).get_size_ratio( anatomy_human_anatomy );
    ret *= clamp(
               1.0 + 0.05 * std::log( std::clamp( ccb::domains::character::get_sensitive( who ), 1,
                                      250 ) / 100.0 ) / std::log( 2.5 ),
               0.95, 1.05 );
    return std::max( 0.0f, ret );
}

class TestDomainListener final : public domain_event_subscriber
{
    public:
        std::vector<ccb::sim::DomainEvent> received;
        void on_domain_event( const ccb::sim::DomainEvent &ev ) override {
            received.push_back( ev );
        }
};

} // namespace

TEST_CASE( "modifier_stack_speed_equivalence", "[modifier_stack][refactor_safety]" )
{
    clear_map_without_vision();
    avatar &dummy = get_avatar();

    for( const int pain : {
             0, 45, 250
         } ) {
        for( const int thirst : {
                 0, 140
             } ) {
            for( const int mode : {
                     0, 1, 2
                 } ) {
                clear_character( dummy );
                if( mode == 1 ) {
                    dummy.toggle_trait( trait_QUICK );
                    dummy.toggle_trait( trait_SUNLIGHT_DEPENDENT );
                    dummy.add_bionic( test_bio_ench );
                } else if( mode == 2 ) {
                    dummy.toggle_trait( trait_FLEET );
                    dummy.wear_item( item( itype_test_SPEED_ench_item ), false );
                    dummy.add_effect( effect_beartrap, 10_turns );
                }
                dummy.set_pain( pain );
                dummy.set_thirst( thirst );
                dummy.recalculate_enchantment_cache();
                dummy.reset_bonuses();
                dummy.reset_stats();
                const int expected_bonus = reference_speed_bonus( dummy, dummy.get_speed_bonus() );
                ccb::domains::character::recalc_speed_bonus( dummy );
                CAPTURE( pain, thirst, mode, dummy.get_speed(), expected_bonus );
                CHECK( dummy.get_speed_bonus() == expected_bonus );
                CHECK( dummy.get_speed() == dummy.get_speed_base() + expected_bonus );
            }
        }
    }
}

TEST_CASE( "modifier_stack_dodge_equivalence", "[modifier_stack][refactor_safety]" )
{
    clear_map_without_vision();
    avatar &dummy = get_avatar();

    for( const int str_val : {
             4, 10, 18
         } ) {
        for( const int dex_val : {
                 8, 14
             } ) {
            for( const int skate_mode : {
                     0, 1, 2
                 } ) {
                for( const int trap_mode : {
                         0, 1, 2
                     } ) {
                    clear_character( dummy );
                    dummy.set_str_base( str_val );
                    dummy.set_dex_base( dex_val );
                    dummy.set_skill_level( skill_dodge, 5 );
                    ccb::domains::character::set_dodges_left( dummy,  1 );
                    if( skate_mode >= 1 ) {
                        dummy.wear_item( item( itype_test_rollerskates ), false );
                    }
                    if( skate_mode == 2 ) {
                        dummy.toggle_trait( trait_PROF_SKATER );
                        dummy.wear_item( item( itype_test_BONUS_DODGE_ench_item_1 ), false );
                    }
                    if( trap_mode == 1 ) {
                        dummy.add_effect( effect_beartrap, 10_turns );
                    } else if( trap_mode == 2 ) {
                        dummy.add_effect( effect_winded, 10_turns );
                    }
                    dummy.set_stamina( static_cast<int>( 0.65 * dummy.get_stamina_max() ) );
                    dummy.recalculate_enchantment_cache();
                    dummy.reset();
                    const float expected = reference_dodge( dummy );
                    CAPTURE( str_val, dex_val, skate_mode, trap_mode, expected );
                    CHECK( dummy.get_dodge() == Approx( expected ).margin( 1e-4f ) );
                }
            }
        }
    }
}

TEST_CASE( "wave2b_domain_events_bridges_and_capabilities", "[modifier_stack][refactor_safety]" )
{
    clear_map_without_vision();
    avatar &dummy = get_avatar();
    clear_character( dummy );

    // 1. event_bus domain event publishing
    TestDomainListener listener;
    get_event_bus().subscribe_domain( &listener );
    ccb::sim::WorldMutationLog log;
    log.emit_message( ccb::sim::MessageSpec{
        "test_msg", ccb::sim::MessageSeverity::good,
        ccb::protocol::entity_ref::from_character( 1 ),
        ccb::protocol::entity_ref{},
        ccb::protocol::world_coord{ 2, 3, 0 },
        "You test it.", "{subject} tests it.", {}
    }, 10 );
    get_event_bus().publish_mutation_log( log );
    REQUIRE( listener.received.size() == 1 );
    CHECK( listener.received[0].tag == "test_msg" );
    get_event_bus().unsubscribe_domain( &listener );
    get_event_bus().publish_mutation_log( log );
    CHECK( listener.received.size() == 1 );

    // 2. pickup_activity_actor::declare_mutations()
    const pickup_activity_actor pickup_act( {}, {}, std::nullopt, false );
    const ccb::sim::MutationScope scope = pickup_act.declare_mutations();
    CHECK( scope.mutates_actor_inventory );
    CHECK( scope.mutates_world_tiles );
    CHECK( scope.touches( ccb::sim::MutationDomain::inventory ) );

    // 3. legacy_command_bridge roundtrips
    walk_move_choices wmc;
    wmc.allow_danger = true;
    wmc.allow_theft = true;
    wmc.destination = tripoint_abs_ms( 4, 5, 0 );
    wmc.theft_vehicles = { 77 };
    const ccb::protocol::WalkMoveCmd walk_cmd =
        ccb::domains::game::to_walk_move_cmd( wmc, 1, 0, 0 );
    const ccb::protocol::WorldCommand env{
        9, ccb::protocol::ActorRef::from_character( 1 ),
        ccb::protocol::command_authority::player, walk_cmd
    };
    const auto roundtrip = ccb::protocol::world_command_from_json( ccb::protocol::to_json( env ) );
    REQUIRE( roundtrip.has_value() );
    CHECK( *roundtrip == env );
    const walk_move_choices restored_wmc =
        ccb::domains::game::from_walk_move_cmd( std::get<ccb::protocol::WalkMoveCmd>
                ( roundtrip->payload ) );
    CHECK( restored_wmc.allow_danger );
    CHECK( restored_wmc.allow_theft );
    CHECK( restored_wmc.theft_vehicles == wmc.theft_vehicles );
    CHECK( restored_wmc.confirms( tripoint_abs_ms( 4, 5, 0 ) ) );

    const Pickup::selection sel{ {}, {}, true };
    const ccb::protocol::PickupCmd pcmd = ccb::domains::game::to_pickup_cmd( sel, get_map() );
    CHECK( pcmd.autopickup );

    cata_mp::throw_intent ti;
    ti.origin = tripoint_abs_ms( 1, 2, 0 );
    ti.target = tripoint_abs_ms( 5, 6, 0 );
    ti.item.kind = "wielded";
    ti.wielded = 42;
    const ccb::protocol::ThrowCmd tcmd = ccb::session::mp::to_throw_cmd( ti );
    const cata_mp::throw_intent restored_ti = ccb::session::mp::from_throw_cmd( tcmd );
    CHECK( restored_ti.origin == ti.origin );
    CHECK( restored_ti.target == ti.target );
    CHECK( restored_ti.wielded == 42 );

    spell_casting_choice sc;
    sc.target = tripoint_abs_ms( 7, 8, 0 );
    const ccb::protocol::CastSpellCmd scmd =
        ccb::domains::game::to_cast_spell_cmd( sc, "test_spell" );
    CHECK( scmd.spell_id == "test_spell" );
    REQUIRE( scmd.target.has_value() );
    CHECK( *scmd.target == ( ccb::protocol::world_coord{ 7, 8, 0 } ) );

    // 4. ActorCapabilities bridges
    const ccb::sim::ActorCapabilities human_caps = ccb::domains::creatures::actor_capabilities_for(
                dummy );
    CHECK( human_caps.opens_doors );
    CHECK( human_caps.uses_items );
    const monster zed( mon_zombie );
    const ccb::sim::ActorCapabilities mon_caps = ccb::domains::creatures::actor_capabilities_for( zed );
    CHECK( mon_caps.archetype == ccb::sim::ActorArchetype::monster );
    CHECK( !mon_caps.uses_items );
}
