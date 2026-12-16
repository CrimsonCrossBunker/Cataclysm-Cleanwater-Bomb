#include "domains/character/char_inventory_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vision_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/items/item_uid.h"
#include "domains/character/pimpl.h"
#include <cstddef>
#include <cstdint>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/npc/faction.h"
#include "game.h"
#include "legacy_frontends/game.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

static const faction_id faction_your_followers( "your_followers" );
static const itype_id itype_apple( "apple" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_bandages( "bandages" );
static const itype_id itype_rock( "rock" );

TEST_CASE( "lua_platform_npc_follow_preserves_native_state_transitions",
           "[lua][platform][npc][semantic]" )
{
    clear_avatar();
    clear_npcs();
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
        clear_avatar();
    } );
    avatar &player = get_avatar();
    npc &legacy = spawn_npc( player.pos_bub().xy() + point::south, "thug" );
    npc &migrated = spawn_npc( player.pos_bub().xy() + point::north, "thug" );
    for( npc *subject : {
             &legacy, &migrated
         } ) {
        subject->set_attitude( NPCATT_FOLLOW );
        subject->set_mission( NPC_MISSION_GUARD );
        subject->goal = tripoint_abs_omt( 12, 13, 0 );
        subject->guard_pos = tripoint_abs_ms( 24, 25, 0 );
        subject->set_ai_guard_pos( tripoint_abs_ms( 26, 27, 0 ) );
        subject->set_committed_goal( "patrol" );
        subject->identity().cash = 47;
        subject->identity().custom_profession = "test profession";
    }
    const bool temporary = GENERATE( false, true );
    player.identity().cash = 100;
    if( temporary ) {
        talk_function::follow_only( legacy );
    } else {
        talk_function::follow( legacy );
    }
    const int expected_player_cash = player.identity().cash;
    player.identity().cash = 100;

    namespace platform = cata::lua_platform;
    sol::state lua;
    sol::table services = lua.create_table();
    const platform::game_handle_runtime_owner_ptr owner = platform::make_game_handle_runtime_owner();
    const platform::game_handle_runtime runtime{ owner, 1 };
    platform::install_value_type_api( lua, services, []() {} );
    platform::install_game_handle_api( lua, services, [&]() {
        return runtime;
    },
    []() {
        return 1;
    }, []() {} );
    platform::install_npc_api( services, [&]() {
        return runtime;
    },
    []() {
        return 1;
    }, []() {}, []() {}, []() {} );
    platform::register_npc_handle_identity( migrated );
    const platform::game_handle npc_handle = platform::game_handle::from_creature(
                migrated, { "npc", migrated.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const platform::game_handle avatar_handle = platform::game_handle::from_creature(
                player, { "avatar", player.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    sol::protected_function function = services["npcs"][temporary ? "follow_temporarily" :
                                       "join_player"];
    sol::protected_function_result call = temporary ? function( npc_handle ) :
                                          function( npc_handle, avatar_handle );
    REQUIRE( call.valid() );
    sol::table result = call;
    REQUIRE( result["ok"].get<bool>() );
    if( temporary ) {
        CHECK( result["value"]["changed"].get<bool>() );
    }
    CHECK( migrated.get_attitude() == legacy.get_attitude() );
    CHECK( migrated.mission == legacy.mission );
    CHECK( migrated.mission == NPC_MISSION_NULL );
    CHECK( migrated.goal == npc::no_goal_point );
    CHECK_FALSE( migrated.guard_pos );
    CHECK_FALSE( migrated.get_ai_guard_pos() );
    CHECK( migrated.get_committed_goal().empty() );
    CHECK( migrated.identity().cash == legacy.identity().cash );
    CHECK( player.identity().cash == expected_player_cash );
    CHECK( migrated.identity().custom_profession == legacy.identity().custom_profession );
    if( !temporary ) {
        CHECK( migrated.get_faction()->id == legacy.get_faction()->id );
        CHECK( ccb::domains::character::follower_ids( player ).count( migrated.getID() ) == 1 );
    }
}

TEST_CASE( "lua_platform_drop_stolen_items_matches_native_item_return",
           "[lua][platform][npc][items][semantic]" )
{
    clear_avatar();
    clear_npcs();
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
        clear_avatar();
        clear_map_without_vision();
    } );

    g->sim_world().faction_manager_ptr->create_if_needed();
    avatar &setup_player = get_avatar();
    npc &subject = spawn_npc( setup_player.pos_bub().xy() + point::east, "thug" );
    subject.set_fac( faction_your_followers );
    REQUIRE( subject.get_faction() != nullptr );
    const faction_id owner = subject.get_faction()->id;

    struct stolen_inventory {
        item *flat = nullptr;
        item *container = nullptr;
        item *nested = nullptr;
        item *retained = nullptr;
    };
    const auto add_inventory = [&]( avatar & holder ) {
        stolen_inventory added;
        item flat( itype_rock, calendar::turn_zero );
        if( !holder.Character::wield( flat, std::nullopt, false ) ) {
            return added;
        }
        item_location flat_location = holder.get_wielded_item();
        if( !flat_location ) {
            return added;
        }
        ccb::domains::items::set_old_owner( *(flat_location),  owner );
        added.flat = flat_location.get_item();

        item container( itype_backpack, calendar::turn_zero );
        item nested( itype_bandages, calendar::turn_zero );
        ccb::domains::items::set_old_owner( nested,  owner );
        if( !container.put_in( nested, pocket_type::CONTAINER ).success() ) {
            return stolen_inventory{};
        }
        item retained( itype_apple, calendar::turn_zero );
        if( !container.put_in( retained, pocket_type::CONTAINER ).success() ) {
            return stolen_inventory{};
        }
        const std::optional<std::list<item>::iterator> worn = holder.wear_item( container, false );
        if( !worn ) {
            return stolen_inventory{};
        }
        added.container = & **worn;
        for( item *const contained : added.container->all_items_top() ) {
            if( contained->typeId() == itype_bandages ) {
                added.nested = contained;
            } else if( contained->typeId() == itype_apple ) {
                added.retained = contained;
            }
        }
        return added;
    };
    const auto ground_signature = []( const tripoint_bub_ms & position ) {
        std::vector<std::pair<std::string, std::string>> result;
        const map_stack ground = get_map().i_at( position );
        for( const item &entry : ground ) {
            result.emplace_back( entry.typeId().str(), entry.get_owner().str() );
        }
        return result;
    };
    const auto contains_type = []( const Character & holder, const itype_id & type ) {
        return holder.has_item_with( [&type]( const item & entry ) {
            return entry.typeId() == type;
        } );
    };
    const auto contains_item = []( const Character & holder, const item * candidate ) {
        return holder.has_item_with( [candidate]( const item & entry ) {
            return &entry == candidate;
        } );
    };
    const auto is_in_native_inventory_dump = []( const avatar & holder, const item * candidate ) {
        for( const item *entry : holder.inv_dump() ) {
            if( entry == candidate ) {
                return true;
            }
        }
        return false;
    };

    avatar &native_player = get_avatar();
    const stolen_inventory native_items = add_inventory( native_player );
    REQUIRE( native_items.flat != nullptr );
    REQUIRE( native_items.container != nullptr );
    REQUIRE( native_items.nested != nullptr );
    REQUIRE( native_items.retained != nullptr );
    REQUIRE( is_in_native_inventory_dump( native_player, native_items.flat ) );
    REQUIRE( is_in_native_inventory_dump( native_player, native_items.container ) );
    REQUIRE( contains_item( native_player, native_items.nested ) );
    REQUIRE( contains_item( native_player, native_items.retained ) );
    subject.known_stolen_item = native_items.flat;
    subject.set_attitude( NPCATT_MUG );
    ccb::domains::character::start_hauling( native_player,  {} );
    REQUIRE( native_player.is_hauling() );
    const tripoint_bub_ms native_position = native_player.pos_bub();

    // The native dialogue effect's static WRAP calls this exact NPC overload;
    // compare its recursive item selection and state changes with the service.
    talk_function::drop_stolen_item( subject );
    const auto native_ground = ground_signature( native_position );
    REQUIRE( native_ground.size() == 2 );
    CHECK_FALSE( contains_type( native_player, itype_rock ) );
    CHECK_FALSE( contains_type( native_player, itype_bandages ) );
    CHECK( contains_type( native_player, itype_apple ) );
    CHECK_FALSE( native_player.is_hauling() );
    CHECK( subject.known_stolen_item == nullptr );
    CHECK( subject.get_attitude() == NPCATT_NULL );
    CHECK( native_ground[0].second == owner.str() );
    CHECK( native_ground[1].second == owner.str() );

    clear_avatar();
    get_map().i_clear( native_position );
    avatar &platform_player = get_avatar();
    const stolen_inventory platform_items = add_inventory( platform_player );
    REQUIRE( platform_items.flat != nullptr );
    REQUIRE( platform_items.container != nullptr );
    REQUIRE( platform_items.nested != nullptr );
    REQUIRE( platform_items.retained != nullptr );
    REQUIRE( is_in_native_inventory_dump( platform_player, platform_items.flat ) );
    REQUIRE( is_in_native_inventory_dump( platform_player, platform_items.container ) );
    REQUIRE( contains_item( platform_player, platform_items.nested ) );
    REQUIRE( contains_item( platform_player, platform_items.retained ) );
    subject.known_stolen_item = platform_items.flat;
    subject.set_attitude( NPCATT_MUG );
    ccb::domains::character::start_hauling( platform_player,  {} );
    REQUIRE( platform_player.is_hauling() );
    const tripoint_bub_ms platform_position = platform_player.pos_bub();

    namespace platform = cata::lua_platform;
    sol::state lua;
    sol::table services = lua.create_table();
    const platform::game_handle_runtime_owner_ptr runtime_owner =
        platform::make_game_handle_runtime_owner();
    const platform::game_handle_runtime runtime{ runtime_owner, 247 };
    platform::install_value_type_api( lua, services, []() {} );
    platform::install_game_handle_api( lua, services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {} );
    platform::install_npc_api( services, [&]() {
        return runtime;
    }, []() {
        return std::size_t( 1 );
    }, []() {}, []() {}, []() {} );
    platform::register_npc_handle_identity( subject );
    const platform::game_handle npc_handle = platform::game_handle::from_creature(
                subject, { "npc", subject.getID().get_value(), 0, 0, 0, {} }, runtime, 1 );
    const auto make_item_handle = [&]( item & entry ) {
        return platform::game_handle::from_item(
                   entry, { "character_inventory", entry.uid().get_value(), 0, 0, 0, {} },
                   runtime, 1 );
    };
    const platform::game_handle flat_handle = make_item_handle( *platform_items.flat );
    const platform::game_handle nested_handle = make_item_handle( *platform_items.nested );
    const platform::game_handle container_handle = make_item_handle( *platform_items.container );
    const platform::game_handle retained_handle = make_item_handle( *platform_items.retained );
    const std::uint64_t generation_before = platform::item_holder_mutation_generation();

    const sol::protected_function drop_stolen_items =
        services["npcs"]["drop_stolen_items"];
    const sol::protected_function_result call = drop_stolen_items( npc_handle );
    REQUIRE( call.valid() );
    const sol::table envelope = call;
    REQUIRE( envelope["ok"].get<bool>() );
    const sol::table value = envelope["value"];
    CHECK( value["dropped"].get<bool>() );
    CHECK( value["claim_cleared"].get<bool>() );

    const auto platform_ground = ground_signature( platform_position );
    CHECK( platform_ground == native_ground );
    CHECK_FALSE( contains_type( platform_player, itype_rock ) );
    CHECK_FALSE( contains_type( platform_player, itype_bandages ) );
    CHECK( contains_type( platform_player, itype_apple ) );
    CHECK_FALSE( platform_player.is_hauling() );
    CHECK( subject.known_stolen_item == nullptr );
    CHECK( subject.get_attitude() == NPCATT_NULL );
    CHECK( platform::item_holder_mutation_generation() == generation_before + 1 );
    CHECK( flat_handle.validation_error( runtime, 1 ) );
    CHECK( nested_handle.validation_error( runtime, 1 ) );
    CHECK_FALSE( container_handle.validation_error( runtime, 1 ) );
    CHECK_FALSE( retained_handle.validation_error( runtime, 1 ) );
    const std::list<item *> remaining_container_contents =
        platform_items.container->all_items_top();
    REQUIRE( remaining_container_contents.size() == 1 );
    CHECK( remaining_container_contents.front() == platform_items.retained );
    platform::retire_npc_handle_identity( subject );
}

#endif
