#include "domains/crafting/build_reqs.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
extern "C" {
#include <lua.h>
}
#endif
#include "domains/map/map_iterator.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/npc/npc_opinion.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include <plf/list.h>
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
// IWYU pragma: no_include <flexbuffer_json.h>
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_camps.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_factions.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_identity.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_vehicles.h"
#include "scripting/lua_platform/lua_platform_weather.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "scripting/lua_platform/lua_platform_world_content.h"
#include "scripting/lua_platform/lua_platform_world_services.h"
#include "scripting/lua_platform/lua_platform_zones.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/overmapbuffer.h"
#include "player_helpers.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_monster.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"

namespace cata::lua_platform
{
class runtime;
}  // namespace cata::lua_platform

namespace
{

static const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );

struct registrar_graph_entry {
    std::string id;
    std::string copy_from;
};

template<typename Type, typename = void>
struct has_legacy_dialogue_quote_trade_item : std::false_type {
};

template<typename Type>
struct has_legacy_dialogue_quote_trade_item<Type, std::void_t<
decltype( &Type::quote_trade_item )>> : std::true_type {
};

template<typename Type, typename = void>
struct has_legacy_dialogue_buy_quoted_item : std::false_type {
};

template<typename Type>
struct has_legacy_dialogue_buy_quoted_item<Type, std::void_t<
decltype( &Type::buy_quoted_item )>> : std::true_type {
};

} // namespace

TEST_CASE( "lua_platform_exposes_one_runtime_contract", "[lua][platform]" )
{
    cata::lua_platform::shutdown();
    CHECK( cata::lua_platform::platform_version == 1 );
    CHECK( cata::lua_platform::loaded_mod_ids().empty() );
}
TEST_CASE( "lua_platform_shutdown_is_idempotent", "[lua][platform]" )
{
    cata::lua_platform::shutdown();
    cata::lua_platform::shutdown();
    CHECK( cata::lua_platform::loaded_mod_ids().empty() );
}

TEST_CASE( "lua_platform_registrar_orders_forward_inheritance_deterministically",
           "[lua][platform][content]" )
{
    const std::vector<registrar_graph_entry> entries = {
        { "child", "parent" },
        { "sibling", "" },
        { "parent", "native_parent" },
    };
    std::vector<std::size_t> order;
    std::string error;
    const bool resolved = cata::lua_platform::detail::resolve_platform_inheritance_order(
                              entries,
    []( const registrar_graph_entry & entry ) {
        return entry.id;
    },
    []( const registrar_graph_entry & entry ) {
        return entry.copy_from;
    },
    []( const std::string & id ) {
        return id == "native_parent";
    },
    order, error, "test definition" );

    REQUIRE( resolved );
    CHECK( error.empty() );
    REQUIRE( order.size() == entries.size() );
    CHECK( order[0] == 2 );
    CHECK( order[1] == 0 );
    CHECK( order[2] == 1 );
}

TEST_CASE( "lua_platform_registrar_rejects_inheritance_cycles",
           "[lua][platform][content]" )
{
    const std::vector<registrar_graph_entry> entries = {
        { "first", "second" },
        { "second", "first" },
    };
    std::vector<std::size_t> order;
    std::string error;

    CHECK_FALSE( cata::lua_platform::detail::resolve_platform_inheritance_order(
                     entries,
    []( const registrar_graph_entry & entry ) {
        return entry.id;
    },
    []( const registrar_graph_entry & entry ) {
        return entry.copy_from;
    },
    []( const std::string & ) {
        return false;
    },
    order, error, "test definition" ) );
    CHECK( order.empty() );
    CHECK( error.find( "cycle" ) != std::string::npos );
}

TEST_CASE( "lua_platform_registrar_applies_typed_extend_delete_atomically",
           "[lua][platform][content]" )
{
    std::set<std::string> target = { "base" };
    const std::set<std::string> extend = { "added" };
    const std::set<std::string> remove = { "base" };
    std::string error;

    REQUIRE( cata::lua_platform::detail::apply_platform_collection_patch(
                 target, &extend, &remove,
    []( const std::string & value ) {
        return value;
    },
    "test flags", error ) );
    CHECK( target == std::set<std::string> { "added" } );

    const std::set<std::string> conflicting = { "added" };
    CHECK_FALSE( cata::lua_platform::detail::apply_platform_collection_patch(
                     target, &conflicting,
                     static_cast<const std::set<std::string> *>( nullptr ),
    []( const std::string & value ) {
        return value;
    },
    "test flags", error ) );
    CHECK( error.find( "conflicts" ) != std::string::npos );
}
