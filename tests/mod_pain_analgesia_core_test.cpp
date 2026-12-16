#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/creatures/monster.h"
#include "domains/map/map_helpers.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/lua_platform_bindings_values.h"
    #include "scripting/lua_platform/lua_platform_content.h"
    #include "scripting/lua_platform/lua_platform_handle.h"
    #include "scripting/lua_platform/lua_platform_runtime.h"
    #include "scripting/lua_platform/lua_platform_runtime_internal.h"
    #include "scripting/lua_platform/lua_platform_sol.h"
#endif

static const efftype_id effect_pain_relief( "pain_relief" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_wet( "wet" );

namespace
{
struct pain_test_loss_observer : event_subscriber {
    using event_subscriber::notify;

    explicit pain_test_loss_observer( const Character &target, const efftype_id &id = effect_wet ) :
        who( target.getID() ), watched( id ) {
        get_event_bus().subscribe( this );
    }

    void notify( const cata::event &event ) override {
        if( event.type() == event_type::character_loses_effect &&
            event.get<character_id>( "character" ) == who &&
            event.get<efftype_id>( "effect" ) == watched ) {
            parts.push_back( event.get<bodypart_id>( "bodypart" ) );
            if( on_loss ) {
                on_loss();
            }
        }
    }

    character_id who;
    efftype_id watched;
    std::vector<bodypart_id> parts;
    std::function<void()> on_loss;
};
} // namespace

TEST_CASE( "pain_delta_uses_native_effect_loss_targeting", "[eoc][mod_pain][pain_transition]" )
{
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18001 ), true );
    ccb::domains::character::set_sensitive( target, 100 );
    pain_test_loss_observer observer( target );

    SECTION( "ALL issues the same part events as an ordinary talker removal" ) {
        const auto add_effects = [&target]() {
            for( bodypart_id bp : {
                     bodypart_id(), body_part_arm_l.id(), body_part_arm_r.id()
                 } ) {
                target.add_effect( effect_wet, 5_minutes, bp, false, 1, true );
            }
        };
        add_effects();
        for( const bodypart_id &bp : target.get_all_body_parts( get_body_part_flags::none ) ) {
            target.remove_effect( effect_wet, bp );
        }
        target.remove_effect( effect_wet, bodypart_id() );
        const std::vector<bodypart_id> expected = observer.parts;
        observer.parts.clear();
        REQUIRE( expected.size() == 3 );
        CHECK( expected.back() == bodypart_id() );
        add_effects();

        ccb::domains::character::remove_effect_with_pain_delta( target, effect_wet, "ALL", 7, false );
        CHECK( observer.parts == expected );
        CHECK_FALSE( target.has_effect( effect_wet ) );
        CHECK( target.Creature::get_pain() == 7 );
    }
    SECTION( "RANDOM draws one normal main body part, not one of the affected parts" ) {
        const bool matches = GENERATE( false, true );
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        rng_get_engine().seed( 18001 );
        const auto seed = rng_get_engine();
        const bodypart_id selected = target.random_body_part( true );
        const bodypart_id affected = matches ? selected :
                                     selected == body_part_arm_l.id() ? body_part_arm_r.id() : body_part_arm_l.id();
        target.add_effect( effect_wet, 5_minutes, affected, false, 1, true );
        target.add_effect( effect_wet, 5_minutes, bodypart_id(), false, 1, true );
        rng_get_engine() = seed;

        ccb::domains::character::remove_effect_with_pain_delta( target, effect_wet, "RANDOM", 7, false );
        CHECK( observer.parts.size() == ( matches ? 1 : 0 ) );
        if( matches ) {
            REQUIRE_FALSE( observer.parts.empty() );
            CHECK( observer.parts.front() == selected );
        }
        CHECK( target.has_effect( effect_wet, affected ) == !matches );
        CHECK_FALSE( target.get_effect( effect_wet ).is_null() );
        CHECK( target.Creature::get_pain() == ( matches ? 7 : 0 ) );
    }
}

TEST_CASE( "pain_delta_is_not_reapplied_after_reentrant_loss", "[eoc][mod_pain][pain_transition]" )
{
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18002 ), true );
    ccb::domains::character::set_sensitive( target, 100 );
    target.add_effect( effect_sleep, 1_hours );
    target.add_effect( effect_wet, 5_minutes, body_part_arm_l, false, 1, true );
    pain_test_loss_observer observer( target );
    const bool nested_delta = GENERATE( false, true );
    observer.on_loss = [&target, &observer, nested_delta]() {
        if( observer.parts.size() == 1 ) {
            if( nested_delta ) {
                ccb::domains::character::remove_effect_with_pain_delta(
                    target, effect_wet, "arm_l", 1, false );
            } else {
                target.remove_effect( effect_wet, body_part_arm_l );
            }
        }
    };
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const auto before = rng_get_engine();
    if( nested_delta ) {
        rng( 3, 5 );
    }
    const auto expected_rng = rng_get_engine();
    rng_get_engine() = before;

    ccb::domains::character::remove_effect_with_pain_delta( target, effect_wet, "arm_l", 1, false );
    CHECK_FALSE( target.has_effect( effect_wet ) );
    CHECK( target.Creature::get_pain() == ( nested_delta ? 1 : 0 ) );
    CHECK( rng_get_engine() == expected_rng );
    CHECK( target.get_effect_dur( effect_sleep ) == 1_hours );
}

TEST_CASE( "pain_delta_ALL_stops_if_a_loss_callback_destroys_the_character",
           "[eoc][mod_pain][pain_transition]" )
{
    auto target = std::make_unique<npc>();
    target->bind_world( &g->runtime() );
    target->normalize();
    ccb::domains::character::setID( *target, character_id( 18003 ), true );
    target->add_effect( effect_wet, 5_minutes, body_part_arm_l, false, 1, true );
    target->add_effect( effect_wet, 5_minutes, body_part_arm_r, false, 1, true );
    pain_test_loss_observer observer( *target );
    observer.on_loss = [&target]() {
        target.reset();
    };

    ccb::domains::character::remove_effect_with_pain_delta( *target, effect_wet, "ALL", 7, false );
    CHECK_FALSE( target );
    CHECK( observer.parts == std::vector<bodypart_id> { body_part_arm_l.id() } );
}

TEST_CASE( "pain_delta_combines_relief_loss_with_the_base_change",
           "[eoc][mod_pain][pain_transition]" )
{
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::set_sensitive( target, 100 );
    target.set_pain( 10 );
    target.add_effect( effect_pain_relief, 5_minutes, false, 10 );
    target.add_effect( effect_sleep, 1_hours );
    REQUIRE( target.get_perceived_pain() == 0 );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const auto before = rng_get_engine();
    rng( 3, 5 );
    const auto after_one_wake_check = rng_get_engine();
    rng_get_engine() = before;

    ccb::domains::character::remove_effect_with_pain_delta(
        target, effect_pain_relief, "bp_null", -8, false );
    CHECK_FALSE( target.has_effect( effect_pain_relief ) );
    CHECK( target.Creature::get_pain() == 2 );
    CHECK( target.get_perceived_pain() == 2 );
    CHECK( target.get_effect_dur( effect_sleep ) == 1_hours );
    CHECK( rng_get_engine() == after_one_wake_check );
}

TEST_CASE( "pain_delta_preserves_a_same_key_replacement",
           "[eoc][mod_pain][pain_transition]" )
{
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18004 ), true );
    ccb::domains::character::set_sensitive( target, 100 );
    target.add_effect( effect_wet, 5_minutes, body_part_arm_l, false, 1, true );
    target.add_effect( effect_sleep, 1_hours );
    pain_test_loss_observer observer( target );
    observer.on_loss = [&target, &observer]() {
        if( observer.parts.size() == 1 ) {
            ccb::domains::character::remove_effect_with_pain_delta(
                target, effect_wet, "arm_l", 1, false );
            target.add_effect( effect_wet, 2_minutes, body_part_arm_l, false, 2, true );
        }
    };
    const std::string target_part =
        GENERATE( std::string( "arm_l" ), std::string( "ALL" ), std::string( "bp_null" ) );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const auto before = rng_get_engine();
    rng( 3, 5 );
    const auto after_one_wake_check = rng_get_engine();
    rng_get_engine() = before;

    ccb::domains::character::remove_effect_with_pain_delta(
        target, effect_wet, target_part, 10, false );
    CHECK( observer.parts.size() == 2 );
    CHECK( target.get_effect_dur( effect_wet, body_part_arm_l ) == 2_minutes );
    CHECK( target.get_effect_int( effect_wet, body_part_arm_l ) == 2 );
    CHECK( target.Creature::get_pain() == 1 );
    CHECK( target.get_effect_dur( effect_sleep ) == 1_hours );
    CHECK( rng_get_engine() == after_one_wake_check );
}

TEST_CASE( "losing_whole_body_analgesia_reveals_felt_pain",
           "[character][mod_pain][pain_transition]" )
{
    const efftype_id thermal_relief( "test_thermal_pain_transition" );
    const efftype_id thermal_ceiling( "test_thermal_pain_ceiling_transition" );
    const efftype_id ceiling( "pain_ceiling" );
    load_effect_type( json_loader::from_string( R"({
        "id": "test_thermal_pain_transition",
        "name": [ "" ],
        "desc": [ "" ],
        "flags": [ "THERMAL_PAIN_RELIEF" ],
        "max_intensity": 10,
        "int_decay_tick": 1,
        "int_decay_step": -8
    })" ).get_object(), "TEST_DATA" );
    load_effect_type( json_loader::from_string( R"({
        "id": "test_thermal_pain_ceiling_transition",
        "name": [ "" ],
        "desc": [ "" ],
        "flags": [ "THERMAL_PAIN_CEILING" ],
        "max_intensity": 10
    })" ).get_object(), "TEST_DATA" );
    const on_out_of_scope cleanup( [&]() {
        cata::lua_platform::detail::effect_type_registry_erase( thermal_relief.str() );
        cata::lua_platform::detail::effect_type_registry_erase( thermal_ceiling.str() );
    } );

    enum class modifier_source : int { relief, ceiling, thermal_relief, thermal_ceiling };
    const modifier_source source = GENERATE( modifier_source::relief, modifier_source::ceiling,
                                   modifier_source::thermal_relief, modifier_source::thermal_ceiling );
    const bool limited_by_ceiling = source == modifier_source::ceiling ||
                                    source == modifier_source::thermal_ceiling;
    const bool thermal_only = source == modifier_source::thermal_relief ||
                              source == modifier_source::thermal_ceiling;
    const efftype_id &modifier = source == modifier_source::thermal_ceiling ? thermal_ceiling :
                                 source == modifier_source::thermal_relief ? thermal_relief :
                                 limited_by_ceiling ? ceiling : effect_pain_relief;
    const int masked_pain = limited_by_ceiling ? 1 : 0;
    CAPTURE( modifier.str() );
    standard_npc target( &g->runtime(), "Pain modifier test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( target, true );
    const trait_id masochist( "MASOCHIST" );
    const morale_type masochist_morale( "morale_perm_masochist" );
    target.toggle_trait( masochist );
    ccb::domains::character::set_sensitive( target, 100 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( target, body_part_arm_l, true ) );
    REQUIRE( target.has_morale( masochist_morale ) == 10 );
    target.add_effect( modifier, 1_turns, false, limited_by_ceiling ? 1 : 10 );
    target.add_effect( effect_sleep, 1_hours );
    REQUIRE( target.get_perceived_pain() == masked_pain );
    REQUIRE( target.has_morale( masochist_morale ) == target.get_perceived_pain() );
    REQUIRE( target.get_effect_dur( effect_sleep ) == 1_hours );

    SECTION( "normal effect expiry updates morale and wakes the sleeper" ) {
        const bodypart_id sibling = body_part_arm_r;
        target.add_effect( modifier, 5_minutes, sibling, true, 1, true );
        effect &sibling_effect = target.get_effect( modifier, sibling );
        sibling_effect.set_duration( sibling_effect.get_max_duration() );
        target.Creature::process_effects();
        CHECK( target.get_perceived_pain() == ( thermal_only ? 10 : masked_pain ) );
        CHECK( target.has_morale( masochist_morale ) == target.get_perceived_pain() );
        CHECK( target.get_effect_dur( effect_sleep ) == ( thermal_only ? 0_turns :
                1_hours - 1_turns ) );
        target.Creature::process_effects();
        CHECK( target.get_effect( modifier ).is_null() );
        CHECK( target.has_effect( modifier, sibling ) );
        CHECK( target.get_perceived_pain() == 10 );
        CHECK( target.has_morale( masochist_morale ) == 10 );
        CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
    }
    SECTION( "reducing potency on refresh reacts to the felt increase" ) {
        target.add_effect( modifier, 5_minutes, false, limited_by_ceiling ? 8 : 2 );
        CHECK( target.get_perceived_pain() == 8 );
        CHECK( target.has_morale( masochist_morale ) == 8 );
        CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
    }
    SECTION( "explicit removal also reveals the remaining pain" ) {
        REQUIRE( target.remove_effect( modifier ) );
        CHECK( target.get_perceived_pain() == 10 );
        CHECK( target.has_morale( masochist_morale ) == 10 );
        CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
    }
    if( source == modifier_source::thermal_relief ) {
        SECTION( "intensity can decay while the relief remains active" ) {
            target.get_effect( modifier ).set_duration( 2_turns );
            target.Creature::process_effects();
            CHECK( target.get_effect_dur( modifier ) == 1_turns );
            CHECK( target.get_perceived_pain() == 8 );
            CHECK( target.has_morale( masochist_morale ) == 8 );
            CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
        }
    }
    CHECK( target.get_pain() == 10 );
    CHECK( target.Creature::get_pain() == 0 );
}

TEST_CASE( "only_losing_the_last_pain_immunity_effect_reveals_thermal_pain",
           "[character][mod_pain][pain_transition]" )
{
    const efftype_id immunity( "test_pain_immunity_transition" );
    load_effect_type( json_loader::from_string( R"({
        "id": "test_pain_immunity_transition",
        "name": [ "" ],
        "desc": [ "" ],
        "flags": [ "PAIN_IMMUNE" ]
    })" ).get_object(), "TEST_DATA" );
    const on_out_of_scope cleanup( [&immunity]() {
        cata::lua_platform::detail::effect_type_registry_erase( immunity.str() );
    } );

    standard_npc target( &g->runtime(), "Pain immunity test NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( target, true );
    const morale_type masochist_morale( "morale_perm_masochist" );
    target.toggle_trait( trait_id( "MASOCHIST" ) );
    ccb::domains::character::set_sensitive( target, 100 );
    REQUIRE( ccb::domains::character::apply_thermal_burn( target, body_part_arm_l, true ) );
    target.add_effect( immunity, 1_turns );
    target.add_effect( immunity, 5_minutes, body_part_arm_r );
    target.add_effect( effect_sleep, 1_hours );
    REQUIRE( target.get_perceived_pain() == 0 );
    REQUIRE( target.has_morale( masochist_morale ) == 0 );

    SECTION( "removing one source leaves the other until its exact expiry" ) {
        REQUIRE( target.remove_effect( immunity, body_part_arm_r ) );
        REQUIRE( target.get_perceived_pain() == 0 );
        REQUIRE( target.get_effect_dur( effect_sleep ) == 1_hours );
        REQUIRE( target.Creature::process_effects() );
        REQUIRE( target.get_perceived_pain() == 0 );
        REQUIRE( target.Creature::process_effects() );
    }
    SECTION( "expiry of the whole-body source leaves the localized source" ) {
        REQUIRE( target.Creature::process_effects() );
        REQUIRE( target.Creature::process_effects() );
        REQUIRE( target.get_effect( immunity ).is_null() );
        REQUIRE( target.get_perceived_pain() == 0 );
        REQUIRE( target.get_effect_dur( effect_sleep ) == 1_hours - 2_turns );
        REQUIRE( target.remove_effect( immunity, body_part_arm_r ) );
    }
    CHECK_FALSE( target.has_effect( immunity ) );
    CHECK( target.get_perceived_pain() == 10 );
    CHECK( target.has_morale( masochist_morale ) == 10 );
    CHECK( target.get_effect_dur( effect_sleep ) == 0_turns );
    CHECK( target.Creature::get_pain() == 0 );
}

TEST_CASE( "stale_analgesia_expiry_preserves_the_live_effect",
           "[character][mod_pain][pain_transition]" )
{
    npc target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 18005 ), true );
    ccb::domains::character::set_sensitive( target, 100 );
    target.set_pain( 10 );
    target.add_effect( effect_pain_relief, 1_turns, false, 10 );
    target.add_effect( effect_sleep, 1_hours );

    const efftype_id cold( "cold" );
    const bodypart_id part = body_part_arm_l;
    target.add_effect( cold, 1_turns, part, false, 1, true );
    target.Creature::process_effects();
    REQUIRE( target.get_effect_dur( cold, part ) == 0_turns );
    REQUIRE( target.get_effect_dur( effect_pain_relief ) == 0_turns );
    REQUIRE( target.get_perceived_pain() == 0 );

    const bool replace = GENERATE( false, true );
    pain_test_loss_observer observer( target, cold );
    observer.on_loss = [&target, replace]() {
        if( replace ) {
            REQUIRE( target.remove_effect( effect_pain_relief ) );
        }
        target.add_effect( effect_pain_relief, 5_minutes, false, 10 );
    };
    target.Creature::process_effects();

    CHECK( observer.parts == std::vector<bodypart_id> { part } );
    CHECK_FALSE( target.has_effect( cold, part ) );
    CHECK( target.get_effect_dur( effect_pain_relief ) == 5_minutes );
    CHECK( target.get_perceived_pain() == 0 );
    CHECK( target.get_effect_dur( effect_sleep ) == 1_hours - 2_turns );
}

TEST_CASE( "analgesia_expiry_can_invalidate_an_npc_during_a_native_turn",
           "[character][mod_pain][pain_transition]" )
{
    clear_map_without_vision();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    calendar::turn = calendar::turn_zero + 1_turns;
    auto target = std::make_unique<standard_npc>( &g->runtime(), "Analgesia expiry test NPC",
                  tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( *target, true );
    target->set_sleepiness( 100 );
    ccb::domains::character::set_sensitive( *target, 100 );
    target->set_pain( 10 );
    target->add_effect( effect_pain_relief, 1_turns, false, 10 );
    target->add_effect( effect_sleep, 1_hours );
    REQUIRE( target->Creature::process_effects() );
    REQUIRE( target->get_effect_dur( effect_pain_relief ) == 0_turns );
    REQUIRE( target->get_perceived_pain() == 0 );
    REQUIRE( target->get_effect_dur( effect_sleep ) > 1_turns );

    struct wake_observer : event_subscriber {
        using event_subscriber::notify;

        std::unique_ptr<standard_npc> &target;
        character_id id;

        explicit wake_observer( std::unique_ptr<standard_npc> &value ) :
            target( value ), id( value->getID() ) {
            get_event_bus().subscribe( this );
        }

        void notify( const cata::event &e ) override {
            if( e.type() == event_type::character_wakes_up && e.get<character_id>( "character" ) == id ) {
                target.reset();
            }
        }
    } observer( target );
    CHECK_FALSE( target->process_turn() );
    CHECK_FALSE( target );
}

TEST_CASE( "character_pain_modifiers_do_not_change_monster_pain",
           "[monster][mod_pain][pain_transition]" )
{
    monster target( mtype_id( "mon_zombie" ) );
    target.set_pain( 20 );
    const efftype_id ceiling( "pain_ceiling" );
    target.add_effect( ceiling, 5_minutes, false, 5 );
    target.add_effect( effect_pain_relief, 5_minutes, false, 10 );
    REQUIRE( target.has_effect( ceiling ) );
    REQUIRE( target.has_effect( effect_pain_relief ) );
    CHECK( target.get_perceived_pain() == 20 );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    sol::state lua;
    sol::table ccb = lua.create_table();
    const auto runtime = cata::lua_platform::make_runtime( "monster_pain_modifiers", 18006, lua );
    cata::lua_platform::install_runtime_api( runtime, lua, ccb );
    runtime->world_is_ready = true;
    const cata::lua_platform::detail::callback_scope scope( *runtime );
    const cata::lua_platform::game_handle target_handle =
        cata::lua_platform::detail::platform_creature_handle( *runtime, target );
    const sol::protected_function remove_with_pain_delta =
        ccb["services"]["effects"]["remove_with_pain_delta"];
    const sol::protected_function_result res = remove_with_pain_delta(
                target_handle, cata::lua_platform::script_game_id( "effect", "pain_relief" ), 7 );
    REQUIRE( res.valid() );
    const sol::table envelope = res;
    CHECK_FALSE( envelope["ok"].get<bool>() );
    CHECK( envelope["error"]["code"].get<std::string>() == "wrong_target" );
#endif
    CHECK( target.has_effect( effect_pain_relief ) );
    CHECK( target.get_pain() == 20 );
}
