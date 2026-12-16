#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_effects.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace
{

const efftype_id effect_onfire( "onfire" );

struct non_reigniting_npc : npc {
    void deal_damage_handle_type( const effect_source &source, const damage_unit &du,
                                  bodypart_id bp, int &damage, int &pain,
                                  std::optional<bodypart_id> ) override {
        npc::deal_damage_handle_type( source, du, bp, damage, pain, bodypart_str_id::NULL_ID().id() );
    }
};

struct fire_effect_fixture {
    explicit fire_effect_fixture( const int first_id = 4570 ) {
        if( g != nullptr ) {
            player.bind_world( &g->runtime() );
            other.bind_world( &g->runtime() );
        }
        player.normalize();
        ccb::domains::character::setID( player, character_id( first_id + 1 ), true );
        other.normalize();
        ccb::domains::character::setID( other, character_id( first_id + 2 ), true );
        cata::lua_platform::register_npc_handle_identity( other );
        cata::lua_platform::install_value_type_api( lua, services, []() {} );
        cata::lua_platform::install_game_handle_api(
        lua, services, [this]() {
            return runtime;
        },
        [this]() {
            return world;
        }, []() {} );
        cata::lua_platform::install_effect_api(
        services, [this]() {
            return runtime;
        },
        [this]() {
            return world;
        }, []() {}, [this]() {
            if( !writable ) {
                throw std::runtime_error( "test: mutation outside write phase" );
            }
        } );
    }

    ~fire_effect_fixture() {
        cata::lua_platform::retire_npc_handle_identity( other );
    }

    cata::lua_platform::game_handle handle( const bool npc_target ) {
        Character &target = npc_target ? static_cast<Character &>( other ) : player;
        return cata::lua_platform::game_handle::from_creature(
                   target, { npc_target ? "npc" : "avatar", target.getID().get_value(), 0, 0, 0, {} },
                   runtime, world );
    }

    Character &target( const bool npc_target ) {
        return npc_target ? static_cast<Character &>( other ) : player;
    }

    cata::lua_platform::game_handle_runtime_owner_ptr owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    cata::lua_platform::game_handle_runtime runtime{ owner, 1 };
    std::size_t world = 1;
    bool writable = true;
    avatar player;
    non_reigniting_npc other;
    sol::state lua;
    sol::table services = lua.create_table();
};

struct fire_event_observer : event_subscriber {
    using event_subscriber::notify;

    fire_event_observer( event_type watched_type, const Character &target,
                         std::function<void( const cata::event & )> on_event )
        : watched( watched_type ), who( target.getID() ), callback( std::move( on_event ) ) {
        get_event_bus().subscribe( this );
    }

    void notify( const cata::event &event ) override {
        if( event.type() == watched && event.get<character_id>( "character" ) == who &&
            event.get<efftype_id>( "effect" ) == effect_onfire ) {
            callback( event );
        }
    }

    event_type watched;
    character_id who;
    std::function<void( const cata::event & )> callback;
};

sol::table add_targeted_fire( fire_effect_fixture &fixture, bodypart_id part,
                              time_duration duration )
{
    namespace platform = cata::lua_platform;
    sol::table options = fixture.lua.create_table();
    options["body_part"] = platform::script_game_id( "body_part", part.id().str() );
    sol::protected_function add = fixture.services["effects"]["add"];
    const sol::protected_function_result call = add(
                fixture.handle( true ), platform::script_game_id( "effect", "onfire" ),
                platform::script_time_duration::from_native( duration ), options );
    REQUIRE( call.valid() );
    return call;
}

sol::table update_targeted_fire( fire_effect_fixture &fixture, bodypart_id part,
                                 time_duration duration )
{
    namespace platform = cata::lua_platform;
    sol::table options = fixture.lua.create_table();
    options["body_part"] = platform::script_game_id( "body_part", part.id().str() );
    options["duration"] = platform::script_time_duration::from_native( duration );
    sol::protected_function update = fixture.services["effects"]["update"];
    const sol::protected_function_result call = update(
                fixture.handle( true ), platform::script_game_id( "effect", "onfire" ), options );
    REQUIRE( call.valid() );
    return call;
}

} // namespace

TEST_CASE( "lua_platform_fire_add_avoids_keys_in_nested_loss_callbacks",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    fire_effect_fixture fixture( 4570 );
    Character &target = fixture.target( true );
    target.setpos( get_map(), tripoint_bub_ms( 50, 50, 0 ), false );
    const bodypart_id left = body_part_arm_l.id();
    const bodypart_id right = body_part_arm_r.id();
    const bodypart_id new_left( "test_alt_arm_l" );
    const bodypart_id new_right( "test_alt_arm_r" );
    const enchantment_id replacement( "ENCH_TEST_ALT_ARMS" );
    for( const bodypart_id part : {
             left, right
         } ) {
        target.add_effect( effect_onfire, 20_turns, part, false, 0, true, true );
    }
    fire_event_observer observer( event_type::character_loses_effect, target,
    [&]( const cata::event & event ) {
        const bodypart_id part = event.get<bodypart_id>( "bodypart" );
        if( part == left ) {
            const sol::table result = add_targeted_fire( fixture, left, 5_turns );
            CHECK_FALSE( result["ok"].get<bool>() );
            CHECK( result["error"]["code"].get<std::string>() == "rejected" );
            REQUIRE( target.remove_effect( effect_onfire, right ) );
        } else {
            REQUIRE( part == right );
            target.enchantment_cache->force_add( *replacement, target );
            target.recalculate_bodyparts();
            for( const bodypart_id old_part : {
                     left, right
                 } ) {
                const bodypart_id new_part = old_part == left ? new_left : new_right;
                REQUIRE_FALSE( target.has_part( old_part, body_part_filter::strict ) );
                REQUIRE( target.has_part( new_part, body_part_filter::strict ) );
                REQUIRE_FALSE( target.has_effect( effect_onfire, new_part ) );
                const sol::table result = add_targeted_fire( fixture, old_part, 5_turns );
                REQUIRE( result["ok"].get<bool>() );
                const sol::table snapshot = result["value"];
                CHECK( snapshot["body_part"].get<platform::script_game_id>().value() ==
                       new_part.id().str() );
                CHECK( snapshot["duration"].get<platform::script_time_duration>().to_native() ==
                       5_turns );
                CHECK( target.get_effect_dur( effect_onfire, new_part ) == 5_turns );
                CHECK( target.has_effect( effect_onfire, old_part ) );
                CHECK( target.get_effect_dur( effect_onfire, old_part ) == 20_turns );
            }
        }
    } );

    REQUIRE( target.remove_effect( effect_onfire, left ) );
    CHECK_FALSE( target.has_effect( effect_onfire, left ) );
    CHECK_FALSE( target.has_effect( effect_onfire, right ) );
    CHECK( target.get_effect_dur( effect_onfire, new_left ) == 5_turns );
    CHECK( target.get_effect_dur( effect_onfire, new_right ) == 5_turns );
}

TEST_CASE( "lua_platform_fire_expiry_rejects_updates_only_after_its_loss_is_announced",
           "[lua][platform][effects][semantic]" )
{
    fire_effect_fixture fixture( 4610 );
    Character &target = fixture.target( true );
    const bodypart_id first = body_part_arm_l.id();
    const bodypart_id second = body_part_arm_r.id();
    REQUIRE( first < second );
    for( bodypart_id part : {
             first, second
         } ) {
        target.add_effect( effect_onfire, 0_turns, part, false, 1, false, true );
    }

    std::vector<bodypart_id> losses;
    fire_event_observer observer( event_type::character_loses_effect, target,
    [&]( const cata::event & event ) {
        const bodypart_id part = event.get<bodypart_id>( "bodypart" );
        losses.push_back( part );
        if( part == first ) {
            const sol::table rejected = update_targeted_fire( fixture, first, 10_turns );
            CHECK_FALSE( rejected["ok"].get<bool>() );
            CHECK( rejected["error"]["code"].get<std::string>() == "rejected" );
            CHECK( target.get_effect_dur( effect_onfire, first ) == 0_turns );

            const sol::table refreshed = update_targeted_fire( fixture, second, 20_turns );
            REQUIRE( refreshed["ok"].get<bool>() );
        }
    } );

    REQUIRE( target.Creature::process_effects() );
    CHECK( losses == std::vector<bodypart_id> { first } );
    CHECK_FALSE( target.has_effect( effect_onfire, first ) );
    CHECK( target.get_effect_dur( effect_onfire, second ) == 20_turns );
}

TEST_CASE( "lua_platform_fire_expiry_allows_updating_a_same_key_replacement",
           "[lua][platform][effects][semantic]" )
{
    fire_effect_fixture fixture( 4620 );
    Character &target = fixture.target( true );
    const bodypart_id part = body_part_arm_r.id();
    target.add_effect( effect_onfire, 0_turns, part, false, 1, false, true );

    int losses = 0;
    fire_event_observer observer( event_type::character_loses_effect, target,
    [&]( const cata::event & event ) {
        CHECK( event.get<bodypart_id>( "bodypart" ) == part );
        ++losses;
        target.clear_effects();
        target.add_effect( effect_onfire, 5_turns, part, false, 1, false, true );
        const sol::table refreshed = update_targeted_fire( fixture, part, 15_turns );
        REQUIRE( refreshed["ok"].get<bool>() );
    } );

    REQUIRE( target.Creature::process_effects() );
    CHECK( losses == 1 );
    CHECK( target.get_effect_dur( effect_onfire, part ) == 15_turns );
}

TEST_CASE( "fire_intensity_event_retains_the_written_value_across_callbacks",
           "[lua][platform][effects][semantic]" )
{
    struct callback_npc : npc {
        bool modify_fire = false;
        bool erase_fire = false;

        void on_effect_int_change( const efftype_id &id, int intensity,
                                   const bodypart_id &part ) override {
            Character::on_effect_int_change( id, intensity, part );
            if( modify_fire && id == effect_onfire && intensity > 0 ) {
                get_effect( id, part ).set_duration( 1_turns );
                if( erase_fire ) {
                    remove_effect( id, part );
                }
            }
        }
    } target;
    target.bind_world( &g->runtime() );
    target.normalize();
    ccb::domains::character::setID( target, character_id( 4580 ), true );
    const bodypart_id right = body_part_arm_r.id();
    target.add_effect( effect_onfire, 5_turns, right, false, 0, true, true );
    target.modify_fire = true;
    target.erase_fire = GENERATE( false, true );

    std::vector<int> intensities;
    fire_event_observer observer( event_type::character_effect_intensity_changed, target,
    [&]( const cata::event & event ) {
        CHECK( event.get<bodypart_id>( "bodypart" ) == right );
        intensities.push_back( event.get<int>( "intensity" ) );
    } );
    target.add_effect( effect_onfire, 10_turns, right, false, 0, true, true );
    CHECK( intensities == std::vector<int> { 3 } );
    CHECK( target.has_effect( effect_onfire, right ) == !target.erase_fire );
}

TEST_CASE( "lua_platform_fire_add_revalidates_the_target_after_the_gain_callback",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    fire_effect_fixture fixture( 4590 );
    Character &target = fixture.target( true );
    target.setpos( get_map(), tripoint_bub_ms( 50, 50, 0 ), false );
    const bodypart_id right = body_part_arm_r.id();
    const bool stale_world = GENERATE( false, true );
    const enchantment_id replacement( "ENCH_TEST_ALT_ARMS" );
    int restored_hp = 0;
    fire_event_observer observer( event_type::character_gains_effect, target,
    [&]( const cata::event & ) {
        target.enchantment_cache->force_add( *replacement, target );
        target.recalculate_bodyparts();
        REQUIRE_FALSE( target.has_part( right ) );
        target.enchantment_cache->clear();
        target.recalculate_bodyparts();
        REQUIRE( target.has_part( right ) );
        restored_hp = target.get_part_hp_cur( right );
        if( stale_world ) {
            ++fixture.world;
        }
    } );

    const sol::table result = add_targeted_fire( fixture, right, 5_turns );
    REQUIRE( restored_hp > 0 );
    CHECK( target.get_part_hp_cur( right ) == restored_hp );
    REQUIRE( result["ok"].get<bool>() == !stale_world );
    if( stale_world ) {
        CHECK( result["error"]["code"].get<std::string>() == "stale_world" );
    } else {
        const sol::table snapshot = result["value"];
        CHECK( snapshot["body_part"].get<platform::script_game_id>().value() == right.id().str() );
        CHECK( snapshot["duration"].get<platform::script_time_duration>().to_native() == 5_turns );
        CHECK( target.get_effect_dur( effect_onfire, right ) == 5_turns );
    }
}

TEST_CASE( "lua_platform_fire_add_follows_the_written_record_after_anatomy_splits",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    fire_effect_fixture fixture( 4630 );
    Character &target = fixture.target( true );
    const bodypart_id right = body_part_arm_r.id();
    const bodypart_id alternate( "test_alt_arm_r" );
    const bool light_another_fire = GENERATE( false, true );
    enum class rekey_path { move, merge, merge_then_move };
    const rekey_path path = GENERATE( rekey_path::move, rekey_path::merge,
                                      rekey_path::merge_then_move );
    const bool merge_away = path != rekey_path::move;
    const bool return_to_right = path == rekey_path::merge_then_move;
    const bodypart_id expected_contact = return_to_right ? right : alternate;
    const bodypart_id independent_contact = return_to_right ? alternate : right;
    const enchantment_id replacement( "ENCH_TEST_ALT_ARMS" );
    enchantment gain_part;
    gain_part.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_alt_arm_r" } ]
    })" ).get_object() );

    if( merge_away ) {
        target.enchantment_cache->force_add( gain_part, target );
        target.recalculate_bodyparts();
        REQUIRE( target.has_part( right, body_part_filter::strict ) );
        REQUIRE( target.has_part( alternate, body_part_filter::strict ) );
        target.add_effect( effect_onfire, 18_turns, alternate, false, 1, false, true );
    }

    bool rekeyed = false;
    fire_event_observer observer( event_type::character_gains_effect, target,
    [&]( const cata::event & ) {
        if( rekeyed ) {
            return;
        }
        rekeyed = true;
        target.enchantment_cache->force_add( *replacement, target );
        target.recalculate_bodyparts();
        REQUIRE_FALSE( target.has_effect( effect_onfire, right ) );
        REQUIRE( target.has_effect( effect_onfire, alternate ) );

        target.enchantment_cache->clear();
        if( return_to_right ) {
            target.recalculate_bodyparts();
            REQUIRE_FALSE( target.has_effect( effect_onfire, alternate ) );
            REQUIRE( target.get_effect_dur( effect_onfire, right ) == 18_turns );
        }
        target.enchantment_cache->force_add( gain_part, target );
        target.recalculate_bodyparts();
        REQUIRE( target.has_part( right, body_part_filter::strict ) );
        REQUIRE( target.has_part( alternate, body_part_filter::strict ) );
        if( light_another_fire ) {
            target.add_effect( effect_onfire, 22_turns, independent_contact, false, 1, false, true );
        }
    } );

    const sol::table result = add_targeted_fire( fixture, right, 6_turns );
    REQUIRE( result["ok"].get<bool>() );
    const sol::table snapshot = result["value"];
    CHECK( snapshot["body_part"].get<platform::script_game_id>().value() ==
           expected_contact.id().str() );
    CHECK( snapshot["duration"].get<platform::script_time_duration>().to_native() == 6_turns );
    CHECK( target.get_effect_dur( effect_onfire, expected_contact ) ==
           ( merge_away ? 18_turns : 6_turns ) );
    CHECK( target.get_effect_dur( effect_onfire, independent_contact ) ==
           ( light_another_fire ? 22_turns : 0_turns ) );
}

#endif // CATA_ENABLE_LUA_PLATFORM
