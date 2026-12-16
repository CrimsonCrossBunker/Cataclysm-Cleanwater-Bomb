#include <algorithm>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/player_control.h"
#include "domains/combat/damage.h"
#include "domains/combat/weakpoint.h"
#include "domains/creatures/monster.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_onfire( "onfire" );

TEST_CASE( "onfire_ticks_each_of_five_distinct_parts", "[character][thermal_burn]" )
{
    struct burning_avatar : avatar {
        std::vector<bodypart_id> hits;
        dealt_damage_instance deal_damage( Creature *, bodypart_id bp, const damage_instance &,
                                           const weakpoint_attack &, const weakpoint & ) override {
            hits.push_back( bp );
            return dealt_damage_instance();
        }
    } u;
    u.set_body();
    u.set_pos_abs_only( get_avatar().pos_abs() );
    const std::vector<bodypart_id> parts = {
        body_part_head, body_part_arm_l, body_part_arm_r, body_part_leg_l, body_part_leg_r
    };
    for( const bodypart_id &bp : parts ) {
        u.add_effect( effect_onfire, 10_turns, bp, false, 1, false, true );
    }
    u.process_effects();
    CHECK( std::is_permutation( parts.begin(), parts.end(), u.hits.begin(), u.hits.end() ) );
}

TEST_CASE( "onfire_tick_survives_replacement_of_the_effect_group", "[character][thermal_burn]" )
{
    struct burning_avatar : avatar {
        std::vector<bodypart_id> hits;

        dealt_damage_instance deal_damage( Creature *, bodypart_id part, const damage_instance &,
                                           const weakpoint_attack &, const weakpoint & ) override {
            hits.push_back( part );
            if( hits.size() == 1 ) {
                clear_effects();
                add_effect( effect_onfire, 20_turns, body_part_arm_r, false, 1, false, true );
            }
            return dealt_damage_instance();
        }
    } u;
    u.set_body();
    u.set_pos_abs_only( get_avatar().pos_abs() );
    REQUIRE( body_part_arm_l.id() < body_part_arm_r.id() );
    u.add_effect( effect_onfire, 10_turns, body_part_arm_l, false, 1, false, true );
    u.add_effect( effect_onfire, 10_turns, body_part_arm_r, false, 1, false, true );

    u.process_effects();
    REQUIRE( u.hits.size() == 1 );
    CHECK( u.hits.front() == body_part_arm_l );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_l ) );
    CHECK( u.get_effect_dur( effect_onfire, body_part_arm_r ) == 19_turns );

    u.process_effects();
    REQUIRE( u.hits.size() == 2 );
    CHECK( u.hits.back() == body_part_arm_r );
}

TEST_CASE( "onfire_ticks_only_once_when_live_fire_keys_converge",
           "[character][thermal_burn]" )
{
    struct changing_avatar : avatar {
        int heat_ticks = 0;
        dealt_damage_instance deal_damage( Creature *, bodypart_id, const damage_instance &,
                                           const weakpoint_attack &, const weakpoint & ) override {
            if( ++heat_ticks == 1 ) {
                enchantment_cache->force_add( *enchantment_id( "ENCH_TEST_ALT_ARMS" ), *this );
                recalculate_bodyparts();
            }
            return dealt_damage_instance();
        }
    } u;
    u.set_pos_abs_only( get_avatar().pos_abs() );
    enchantment extra_arm;
    extra_arm.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_alt_arm_l" } ]
    })" ).get_object() );
    u.enchantment_cache->force_add( extra_arm, u );
    u.recalculate_bodyparts();
    const bodypart_id alt_arm( "test_alt_arm_l" );
    REQUIRE( u.has_part( body_part_arm_l ) );
    REQUIRE( u.has_part( alt_arm ) );
    u.add_effect( effect_onfire, 12_turns, body_part_arm_l, false, 1, false, true );
    u.add_effect( effect_onfire, 4_turns, alt_arm, false, 1, false, true );

    u.process_effects();
    CHECK( u.heat_ticks == 1 );
    CHECK_FALSE( u.has_part( body_part_arm_l ) );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_l ) );
    CHECK( u.get_effect_dur( effect_onfire, alt_arm ) == 11_turns );
}

TEST_CASE( "onfire_ticks_the_strongest_live_record_when_unticked_keys_converge",
           "[character][thermal_burn]" )
{
    struct fixed_intensity_fire : effect_type {
        fixed_intensity_fire() : effect_type( effect_onfire.obj() ) {
            int_dur_factor = 0_turns;
        }
    } fire_type;
    struct changing_avatar : avatar {
        const enchantment *lose_arm = nullptr;
        bool break_arm = false;
        std::vector<std::pair<bodypart_id, int>> hits;

        dealt_damage_instance deal_damage( Creature *, bodypart_id bp, const damage_instance &damage,
                                           const weakpoint_attack &, const weakpoint & ) override {
            REQUIRE( damage.damage_units.size() == 1 );
            const int heat = static_cast<int>( damage.damage_units.front().amount );
            hits.emplace_back( bp, heat );
            if( hits.size() == 1 ) {
                enchantment_cache->force_add( *lose_arm, *this );
                recalculate_bodyparts();
            } else if( hits.size() == 2 && break_arm ) {
                mod_part_hp_cur( bp, -std::min( heat, get_part_hp_cur( bp ) ) );
            }
            return dealt_damage_instance();
        }
    } u;
    u.bind_world( &g->runtime() );

    const bodypart_id trigger = body_part_arm_l.id();
    const bodypart_id alias = body_part_arm_r.id();
    const bodypart_id actual( "test_alt_arm_r" );
    REQUIRE( trigger < alias );
    REQUIRE( alias < actual );
    enchantment gain_arm;
    gain_arm.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_alt_arm_r" } ]
    })" ).get_object() );
    enchantment lose_arm;
    lose_arm.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "lose": "arm_r" } ]
    })" ).get_object() );
    u.lose_arm = &lose_arm;
    ccb::domains::character::setID( u, character_id( 941802 ), true );
    u.set_pos_abs_only( get_avatar().pos_abs() );
    u.set_body();
    u.enchantment_cache->force_add( gain_arm, u );
    u.recalculate_bodyparts();
    const player_control control = g->runtime().controls()->claim( create_player_id(), u );
    REQUIRE( u.has_part( alias ) );
    REQUIRE( u.has_part( actual ) );

    const auto add_fires = [&]( time_duration weak_duration, time_duration strong_duration,
    bool permanent ) {
        u.restore_effects_snapshot( {
            effect( effect_source::empty(), &fire_type, 10_turns, trigger.id(), false, 1, time_point( 10 ) ),
            effect( effect_source::empty(), &fire_type, weak_duration, alias.id(), false, 1,
                    time_point( 20 ) ),
            effect( effect_source::empty(), &fire_type, strong_duration, actual.id(), permanent, 3,
                    time_point( 30 ) )
        } );
    };

    SECTION( "the strongest record supplies the tick and survives normalization" ) {
        const bool permanent = GENERATE( false, true );
        const time_duration duration = permanent ? 4_turns : 20_turns;
        add_fires( 12_turns, duration, permanent );

        u.process_effects();

        REQUIRE( u.hits.size() == 2 );
        CHECK( u.hits[0].first == trigger );
        CHECK( u.hits[1].first == actual );
        CHECK( u.hits[1].second >= 3 );
        CHECK_FALSE( u.has_effect( effect_onfire, alias ) );
        const effect &remaining = u.get_effect( effect_onfire, actual );
        REQUIRE_FALSE( remaining.is_null() );
        CHECK( remaining.get_duration() == duration - ( permanent ? 0_turns : 1_turns ) );
        CHECK( remaining.get_start_time() == time_point( 30 ) );
    }

    SECTION( "a break expires the winner and all aliases even if anatomy changes again" ) {
        enum class anatomy_after_break { unchanged, replace, split };
        const anatomy_after_break change = GENERATE( anatomy_after_break::unchanged,
                                           anatomy_after_break::replace, anatomy_after_break::split );
        struct break_observer : event_subscriber {
            using event_subscriber::notify;
            avatar &who;
            const enchantment &gain_arm;
            const bodypart_id limb;
            const anatomy_after_break change;
            int breaks = 0;

            break_observer( avatar &who, const enchantment &gain_arm, bodypart_id limb,
                            anatomy_after_break change ) :
                who( who ), gain_arm( gain_arm ), limb( limb ), change( change ) {}

            void notify( const cata::event &event ) override {
                if( event.type() != event_type::broken_bone ||
                    event.get<character_id>( "character" ) != who.getID() ) {
                    return;
                }
                CHECK( event.get<bodypart_id>( "part" ) == limb );
                ++breaks;
                if( change != anatomy_after_break::unchanged ) {
                    who.enchantment_cache->clear();
                    who.recalculate_bodyparts();
                    CHECK_FALSE( who.has_part( limb ) );
                    if( change == anatomy_after_break::split ) {
                        who.enchantment_cache->force_add( gain_arm, who );
                        who.recalculate_bodyparts();
                    }
                }
            }
        } observer( u, gain_arm, actual, change );
        get_event_bus().subscribe( &observer );
        u.break_arm = true;
        u.set_part_hp_cur( actual, 1 );
        add_fires( 12_turns, 20_turns, false );

        u.process_effects();

        REQUIRE( u.hits.size() == 2 );
        CHECK( u.hits[1].first == actual );
        CHECK( u.hits[1].second >= 3 );
        CHECK( observer.breaks == 1 );
        CHECK_FALSE( u.has_effect( effect_onfire, alias ) );
        CHECK_FALSE( u.has_effect( effect_onfire, actual ) );
        REQUIRE( u.get_effects().size() == 1 );
        CHECK( u.has_effect( effect_onfire, trigger ) );

        u.process_effects();
        REQUIRE( u.hits.size() == 3 );
        CHECK( u.hits.back().first == trigger );
    }
    SECTION( "a break callback removes and replaces a key before stale cleanup runs" ) {
        const bool replace_winner = GENERATE( false, true );
        const bodypart_id replacement = replace_winner ? actual : alias;
        struct break_reapply : event_subscriber {
            using event_subscriber::notify;
            avatar &who;
            const enchantment &gain_arm;
            bodypart_id replacement;
            int breaks = 0;

            break_reapply( avatar &who, const enchantment &gain_arm, bodypart_id replacement ) :
                who( who ), gain_arm( gain_arm ), replacement( replacement ) {}

            void notify( const cata::event &event ) override {
                if( event.type() != event_type::broken_bone ||
                    event.get<character_id>( "character" ) != who.getID() ) {
                    return;
                }
                ++breaks;
                who.enchantment_cache->clear();
                who.enchantment_cache->force_add( gain_arm, who );
                who.recalculate_bodyparts();
                REQUIRE( who.has_part( replacement ) );
                REQUIRE( who.remove_effect( effect_onfire, replacement ) );
                who.add_effect( effect_onfire, 25_turns, replacement, false, 1, false, true );
            }
        } observer( u, gain_arm, replacement );
        get_event_bus().subscribe( &observer );
        u.break_arm = true;
        u.set_part_hp_cur( actual, 1 );
        add_fires( 12_turns, 20_turns, false );

        u.process_effects();

        REQUIRE( u.hits.size() == 2 );
        CHECK( u.hits.back().first == actual );
        CHECK( observer.breaks == 1 );
        CHECK( u.get_effect_dur( effect_onfire, replacement ) == 24_turns );
        CHECK_FALSE( u.has_effect( effect_onfire, replace_winner ? alias : actual ) );
    }
}

TEST_CASE( "saved_onfire_aliases_merge_without_extending_or_ticking_fire",
           "[character][thermal_burn][save]" )
{
    struct save_test_avatar : avatar {
        using Creature::load;
    };
    save_test_avatar u;
    u.enchantment_cache->force_add( *enchantment_id( "ENCH_TEST_ALT_ARMS" ), u );
    u.recalculate_bodyparts();
    const bodypart_id alt_arm( "test_alt_arm_l" );
    REQUIRE( u.has_part( alt_arm ) );
    const int hp_before = u.get_part_hp_cur( alt_arm );
    const std::string effects = R"("effects":{"onfire":{
        "arm_l":{"eff_type":"onfire","bp":"arm_l","duration":20,"intensity":3,"start_turn":42},
        "test_alt_arm_l":{"eff_type":"onfire","bp":"test_alt_arm_l","duration":10,"intensity":2},
        "bp_null":{"eff_type":"onfire","bp":"bp_null","duration":4,"intensity":1}
    }})";

    SECTION( "save" ) {
        const restore_on_out_of_scope restore_version( savegame_loading_version );
        savegame_loading_version = savegame_version;
        u.load( json_loader::from_string( "{" + effects + "}" ).get_object() );
    }
    SECTION( "turn and player snapshots" ) {
        const bool full_snapshot = GENERATE( false, true );
        std::ostringstream text;
        JsonOut out( text );
        if( full_snapshot ) {
            ccb::domains::character::store_player_state( u, out );
        } else {
            u.store_turn_state( out );
        }
        std::string snapshot = text.str();
        const std::string empty_effects = "\"effects\":{}";
        const size_t pos = snapshot.find( empty_effects );
        REQUIRE( pos != std::string::npos );
        snapshot.replace( pos, empty_effects.size(), effects );
        if( full_snapshot ) {
            u.load_player_state( json_loader::from_string( snapshot ).get_object() );
        } else {
            u.load_turn_state( json_loader::from_string( snapshot ).get_object() );
        }
    }

    REQUIRE( u.get_effects().size() == 2 );
    CHECK_FALSE( u.has_effect( effect_onfire, body_part_arm_l ) );
    const effect &fire = u.get_effect( effect_onfire, alt_arm );
    REQUIRE_FALSE( fire.is_null() );
    CHECK( fire.get_bp() == alt_arm );
    CHECK( fire.get_duration() == 20_turns );
    CHECK( fire.get_intensity() == 3 );
    CHECK( fire.get_start_time() == time_point( 42 ) );
    CHECK( u.get_part_hp_cur( alt_arm ) == hp_before );
    CHECK( u.get_effect_dur( effect_onfire ) == 4_turns );
    CHECK( u.remove_effect( effect_onfire, alt_arm ) );
    CHECK( u.has_effect( effect_onfire ) );
    CHECK( u.remove_effect( effect_onfire ) );
    CHECK_FALSE( u.has_effect( effect_onfire ) );
}

TEST_CASE( "monster_onfire_keeps_targeted_and_untargeted_keys", "[thermal_burn][monster]" )
{
    monster z( mtype_id( "mon_zombie" ) );
    z.add_effect( effect_onfire, 10_turns, false, 0, false, true );
    z.add_effect( effect_onfire, 5_turns, body_part_arm_l, false, 0, false, true );
    REQUIRE( z.get_effects().size() == 2 );
    CHECK( z.get_effect_dur( effect_onfire ) == 10_turns );
    CHECK( z.get_effect_dur( effect_onfire, body_part_arm_l ) == 5_turns );
    SECTION( "explicit removal keeps exact and bulk behavior" ) {
        CHECK( z.remove_effect( effect_onfire, body_part_arm_l ) );
        CHECK( z.has_effect( effect_onfire ) );
        CHECK( z.remove_effect( effect_onfire ) );
    }
    SECTION( "expiring the untargeted fire keeps the targeted fire" ) {
        z.get_effect( effect_onfire ).set_duration( 0_turns );
        z.Creature::process_effects();
        CHECK( z.get_effect( effect_onfire ).is_null() );
        CHECK( z.get_effect_dur( effect_onfire, body_part_arm_l ) == 4_turns );
    }
}
