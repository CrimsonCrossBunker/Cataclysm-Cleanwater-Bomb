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
#include "domains/systems/cata_scope_helpers.h"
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
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"

namespace
{

const bodypart_str_id body_part_test_tail( "test_tail" );
const efftype_id effect_onfire( "onfire" );

struct non_reigniting_npc : npc {
    void deal_damage_handle_type( const effect_source &source, const damage_unit &du,
                                  bodypart_id bp, int &damage, int &pain,
                                  std::optional<bodypart_id> ) override {
        npc::deal_damage_handle_type( source, du, bp, damage, pain, bodypart_str_id::NULL_ID().id() );
    }
};

struct fire_effect_fixture {
    explicit fire_effect_fixture( const int first_id = 4500 ) {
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

    bool query( const bool npc_target, const std::string &id,
                const std::string &part, const int intensity ) {
        sol::protected_function function = services["effects"]["has"];
        sol::protected_function_result call = function( handle( npc_target ),
                                              cata::lua_platform::script_game_id( "effect", id ),
                                              cata::lua_platform::script_game_id( "body_part", part ), intensity );
        REQUIRE( call.valid() );
        sol::table result = call;
        REQUIRE( result["ok"].get<bool>() );
        return result["value"].get<bool>();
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

} // namespace

TEST_CASE( "lua_platform_fire_add_returns_the_actual_part_without_aliasing_queries",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    fire_effect_fixture fixture( 4500 );
    Character &target = fixture.target( true );
    target.setpos( get_map(), tripoint_bub_ms( 50, 50, 0 ), false );
    const enchantment_id replacement( "ENCH_TEST_ALT_ARMS" );
    target.enchantment_cache->force_add( *replacement, target );
    target.recalculate_bodyparts();
    const bodypart_id requested_part = body_part_arm_r.id();
    const bodypart_id actual_part( "test_alt_arm_r" );
    REQUIRE_FALSE( target.has_part( requested_part, body_part_filter::strict ) );
    REQUIRE( target.has_part( actual_part, body_part_filter::strict ) );

    const auto handle = fixture.handle( true );
    const platform::script_game_id fire( "effect", "onfire" );
    const platform::script_game_id requested( "body_part", requested_part.id().str() );
    const platform::script_game_id actual( "body_part", actual_part.id().str() );
    sol::protected_function get = fixture.services["effects"]["get"];
    sol::protected_function remove = fixture.services["effects"]["remove"];

    const auto add_fire = [&]() -> sol::table {
        const sol::table added = add_targeted_fire( fixture, requested_part, 5_turns );
        REQUIRE( added["ok"].get<bool>() );
        const sol::table snapshot = added["value"];
        CHECK( snapshot["body_part"].get<platform::script_game_id>().value() == actual.value() );
        return snapshot;
    };

    CHECK_FALSE( target.has_effect( effect_onfire ) );
    const int initial_hp = target.get_part_hp_cur( actual_part );
    const sol::table first = add_fire();
    CHECK( first["duration"].get<platform::script_time_duration>().to_native() == 5_turns );
    CHECK( target.get_effect_dur( effect_onfire, actual_part ) == 5_turns );
    const int ignited_hp = target.get_part_hp_cur( actual_part );
    CHECK( ignited_hp < initial_hp );

    const sol::table refreshed = add_fire();
    CHECK( refreshed["duration"].get<platform::script_time_duration>().to_native() == 10_turns );
    CHECK( target.get_effect_dur( effect_onfire, actual_part ) == 10_turns );
    CHECK( target.get_part_hp_cur( actual_part ) == ignited_hp );

    const sol::protected_function_result get_call = get( handle, fire, requested );
    REQUIRE( get_call.valid() );
    const sol::table missing = get_call;
    CHECK_FALSE( missing["ok"].get<bool>() );
    CHECK( missing["error"]["code"].get<std::string>() == "not_found" );
    CHECK_FALSE( fixture.query( true, "onfire", "arm_r", 1 ) );
    const sol::protected_function_result alias_remove_call = remove( handle, fire, requested );
    REQUIRE( alias_remove_call.valid() );
    const sol::table alias_remove = alias_remove_call;
    REQUIRE( alias_remove["ok"].get<bool>() );
    CHECK_FALSE( alias_remove["value"].get<bool>() );
    CHECK( fixture.query( true, "onfire", "test_alt_arm_r", 1 ) );

    REQUIRE_FALSE( target.has_part( body_part_test_tail, body_part_filter::next_best ) );
    const sol::table rejected = add_targeted_fire( fixture, body_part_test_tail.id(), 5_turns );
    CHECK_FALSE( rejected["ok"].get<bool>() );
    CHECK( rejected["error"]["code"].get<std::string>() == "rejected" );
    const sol::protected_function_result remove_call = remove( handle, fire, actual );
    REQUIRE( remove_call.valid() );
    const sol::table removed = remove_call;
    REQUIRE( removed["ok"].get<bool>() );
    CHECK( removed["value"].get<bool>() );
    CHECK_FALSE( target.has_effect( effect_onfire ) );
    CHECK( first["duration"].get<platform::script_time_duration>().to_native() == 5_turns );
    CHECK( refreshed["duration"].get<platform::script_time_duration>().to_native() == 10_turns );
}

TEST_CASE( "lua_platform_fire_tick_uses_the_actual_part_after_anatomy_changes",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    struct ticking_fire_type : effect_type {
        ticking_fire_type() : effect_type( effect_onfire.obj() ) {
            flags.insert( flag_id( "EFFECT_LUA_ON_TICK" ) );
        }
    } fire_type;
    fire_effect_fixture fixture( 4550 );
    Character &target = fixture.target( true );
    target.setpos( get_map(), tripoint_bub_ms( 50, 50, 0 ), false );
    const bodypart_id left = body_part_arm_l.id();
    const bodypart_id old_right = body_part_arm_r.id();
    const bodypart_id new_right( "test_alt_arm_r" );
    REQUIRE( left < old_right );
    REQUIRE( old_right < new_right );

    enchantment gain_part;
    gain_part.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_alt_arm_r" } ]
    })" ).get_object() );
    enchantment lose_part;
    lose_part.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "lose": "arm_r" } ]
    })" ).get_object() );
    target.enchantment_cache->force_add( gain_part, target );
    target.recalculate_bodyparts();
    REQUIRE( target.has_part( new_right, body_part_filter::strict ) );

    const bool breaks = GENERATE( false, true );
    const effect_source source( &get_avatar() );
    const time_point start = calendar::turn - 5_turns;
    std::vector<effect> fires = {
        effect( effect_source::empty(), &fire_type, 5_turns, left.id(), false, 1, start ),
        effect( source, &fire_type, 10_turns, old_right.id(), false, 1, start )
    };
    if( breaks ) {
        target.set_part_hp_cur( new_right, 1 );
    } else {
        fires.emplace_back( effect_source::empty(), &fire_type, 1_turns, new_right.id(),
                            false, 1, calendar::turn );
    }
    target.restore_effects_snapshot( fires );
    const int right_hp = target.get_part_hp_cur( new_right );
    std::optional<sol::table> refresh_snapshot;

    struct damage_observer : event_subscriber {
        using event_subscriber::notify;
        character_id watched;
        std::function<void( bodypart_id )> on_damage;
        void notify( const cata::event &event ) override {
            if( event.type() == event_type::character_takes_damage &&
                event.get<character_id>( "character" ) == watched ) {
                on_damage( event.get<bodypart_id>( "bodypart" ) );
            }
        }
    } observer;
    std::vector<bodypart_id> damaged_parts;
    observer.watched = target.getID();
    observer.on_damage = [&]( bodypart_id part ) {
        damaged_parts.push_back( part );
        if( part == left ) {
            target.enchantment_cache->force_add( lose_part, target );
            target.recalculate_bodyparts();
            CHECK_FALSE( target.has_part( old_right, body_part_filter::strict ) );
        } else if( part == new_right ) {
            const effect &entry = target.get_effect( effect_onfire, old_right );
            REQUIRE_FALSE( entry.is_null() );
            CHECK( entry.get_bp() == old_right );
            CHECK( entry.get_source().get_character_id() == source.get_character_id() );
            if( !breaks ) {
                REQUIRE( entry.get_duration() == 10_turns );
                REQUIRE( target.get_effect_dur( effect_onfire, new_right ) == 1_turns );
                const sol::table added = add_targeted_fire( fixture, new_right, 5_turns );
                REQUIRE( added["ok"].get<bool>() );
                refresh_snapshot = added["value"].get<sol::table>();
                CHECK( target.get_effect_dur( effect_onfire, old_right ) == 15_turns );
                CHECK( target.get_effect_dur( effect_onfire, new_right ) == 1_turns );
            }
        }
    };
    get_event_bus().subscribe( &observer );

    std::vector<std::string> hook_parts;
    const auto previous = platform::detail::active_runtime_values();
    sol::state lua;
    lua.open_libraries( sol::lib::base );
    sol::table ccb = lua.create_named_table( "ccb" );
    const auto runtime = platform::make_runtime( "fire_contact_test", 4550, lua );
    const on_out_of_scope restore( [&]() {
        platform::set_active_runtimes( previous );
    } );
    platform::install_runtime_api( runtime, lua, ccb );
    lua.set_function( "record_fire_part", [&]( const platform::script_game_id & part ) {
        hook_parts.push_back( part.value() );
    } );
    const auto loaded = lua.safe_script( R"(
        ccb.runtime.handler("record_tick", function(ctx) record_fire_part(ctx.body_part) end, 1)
        ccb.runtime.hook("on_character_effect", "record_tick")
    )", sol::script_pass_on_error );
    REQUIRE( loaded.valid() );
    runtime->world_is_ready = true;
    platform::set_active_runtimes( { runtime } );

    target.process_effects();

    CHECK( damaged_parts == std::vector<bodypart_id> { left, new_right } );
    CHECK( hook_parts == std::vector<std::string> { left.id().str(), new_right.id().str() } );
    CHECK( target.get_part_hp_cur( new_right ) < right_hp );
    CHECK( target.get_effect( effect_onfire, old_right ).is_null() );
    const effect &remaining = target.get_effect( effect_onfire, new_right );
    if( breaks ) {
        CHECK( target.get_part_hp_cur( new_right ) == 0 );
        CHECK( remaining.is_null() );
    } else {
        REQUIRE_FALSE( remaining.is_null() );
        CHECK( remaining.get_duration() == 14_turns );
        CHECK( remaining.get_start_time() == start );
        CHECK( remaining.get_source().get_character_id() == source.get_character_id() );
        REQUIRE( refresh_snapshot.has_value() );
        const sol::table &snapshot = *refresh_snapshot;
        CHECK( snapshot["body_part"].get<platform::script_game_id>().value() == new_right.id().str() );
        CHECK( snapshot["duration"].get<platform::script_time_duration>().to_native() == 15_turns );
    }
}

TEST_CASE( "lua_platform_fire_add_snapshots_the_written_alias_before_merge",
           "[lua][platform][effects][semantic]" )
{
    namespace platform = cata::lua_platform;
    fire_effect_fixture fixture( 4560 );
    Character &target = fixture.target( true );
    const bodypart_id left = body_part_arm_l.id();
    const bodypart_id old_right = body_part_arm_r.id();
    const bodypart_id new_right( "test_alt_arm_r" );
    const enchantment_id replacement( "ENCH_TEST_ALT_ARMS" );
    enchantment gain_part;
    gain_part.load( json_loader::from_string( R"({
        "modified_bodyparts": [ { "gain": "test_alt_arm_r" } ]
    })" ).get_object() );
    target.enchantment_cache->force_add( gain_part, target );
    target.recalculate_bodyparts();
    REQUIRE( target.has_part( new_right ) );

    const bool permanent = GENERATE( false, true );
    target.add_effect( effect_onfire, 20_turns, left, false, 0, true, true );
    target.add_effect( effect_onfire, 10_turns, old_right, permanent, 0, true, true );
    target.add_effect( effect_onfire, 5_turns, new_right, false, 0, true, true );
    std::optional<sol::table> write_snapshot;
    fire_event_observer observer( event_type::character_loses_effect, target,
    [&]( const cata::event & event ) {
        REQUIRE( event.get<bodypart_id>( "bodypart" ) == left );
        target.enchantment_cache->force_add( *replacement, target );
        target.recalculate_bodyparts();
        REQUIRE_FALSE( target.has_part( old_right, body_part_filter::strict ) );
        REQUIRE( target.has_part( new_right, body_part_filter::strict ) );
        const sol::table result = add_targeted_fire( fixture, old_right, -12_turns );
        REQUIRE( result["ok"].get<bool>() );
        write_snapshot = result["value"].get<sol::table>();
        CHECK( target.get_effect_dur( effect_onfire, old_right ) == -2_turns );
        CHECK( target.get_effect_dur( effect_onfire, new_right ) == 5_turns );
    } );

    REQUIRE( target.remove_effect( effect_onfire, left ) );
    CHECK_FALSE( target.has_effect( effect_onfire, old_right ) );
    CHECK( target.get_effect_dur( effect_onfire, new_right ) == 5_turns );
    CHECK_FALSE( target.get_effect( effect_onfire, new_right ).is_permanent() );
    REQUIRE( write_snapshot.has_value() );
    const sol::table &snapshot = *write_snapshot;
    CHECK( snapshot["body_part"].get<platform::script_game_id>().value() == new_right.id().str() );
    CHECK( snapshot["duration"].get<platform::script_time_duration>().to_native() == -2_turns );
    CHECK( snapshot["permanent"].get<bool>() == permanent );
}

#endif // CATA_ENABLE_LUA_PLATFORM
