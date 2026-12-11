#pragma once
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
#include "legacy_frontends/legacy_world_globals.h"
#include "sim/world/world_runtime.h"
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
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform
{
class runtime;
}  // namespace cata::lua_platform

// Split domain tests intentionally retain translation-unit-local fixture types.
// NOLINTNEXTLINE(cert-dcl59-cpp,misc-anonymous-namespace-in-header)
namespace
{
const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );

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


struct platform_lua_test_directory {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    explicit platform_lua_test_directory( const std::filesystem::path &temporary_root =
                std::filesystem::temp_directory_path() ) {
        for( std::size_t attempt = 0; attempt < 100; ++attempt ) {
            const std::filesystem::path candidate = temporary_root /
                                                    std::filesystem::u8path( "cata-lua-platform-loader-" + std::to_string( attempt ) );
            std::error_code filesystem_error;
            if( std::filesystem::create_directory( candidate, filesystem_error ) ) {
                root = candidate;
                return;
            }
            if( filesystem_error && filesystem_error != std::errc::file_exists ) {
                throw std::runtime_error( "Cannot create Lua Platform test directory: " +
                                          filesystem_error.message() );
            }
        }
        throw std::runtime_error( "Cannot reserve a Lua Platform test directory" );
    }

    ~platform_lua_test_directory() {
        if( root.empty() ) {
            return;
        }
        std::error_code filesystem_error;
        std::filesystem::remove_all( root, filesystem_error );
    }

    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    void write( const std::filesystem::path &relative, const std::string &contents ) const {
        const std::filesystem::path destination = root / relative;
        std::error_code filesystem_error;
        if( !destination.parent_path().empty() &&
            !std::filesystem::create_directories( destination.parent_path(), filesystem_error ) &&
            filesystem_error ) {
            throw std::runtime_error( "Cannot create Lua Platform test file directory: " +
                                      filesystem_error.message() );
        }
        std::ofstream output( destination, std::ios::binary );
        if( !output ) {
            throw std::runtime_error( "Cannot write Lua Platform test file '" +
                                      destination.generic_u8string() + "'" );
        }
        output << contents;
    }

    std::filesystem::path root;
};

const char *const platform_loader_policy_probe = R"lua(
local ccb = require("ccb")

for _, name in ipairs({ "assert", "error", "pcall", "pairs", "require" }) do
    if type(_G[name]) ~= "function" then
        error("missing allowed base function " .. name)
    end
end
for _, name in ipairs({ "math", "string", "table", "utf8", "coroutine" }) do
    if type(_G[name]) ~= "table" then
        error("missing allowed library " .. name)
    end
end
for _, name in ipairs({ "io", "os", "debug" }) do
    assert(type(_G[name]) == "table", "missing standard library " .. name)
end
for _, name in ipairs({ "dofile", "loadfile", "load", "collectgarbage" }) do
    assert(type(_G[name]) == "function", "missing standard function " .. name)
end
assert(load("return 6 * 7")() == 42)
assert(type(debug.traceback("probe")) == "string")
assert(type(os.date("!%Y")) == "string")
assert(type(package.path) == "string" and type(package.cpath) == "string")
assert(type(package.loadlib) == "function")
assert(type(package.searchpath) == "function")
assert(type(package.searchers) == "table")
assert(type(package.preload) == "table")
assert(package.loaded["ccb"] == ccb)
package.loaded["ccb"] = { value = "spoofed" }
assert(require("ccb") == ccb, "Platform root must remain stable")
package.loaded["ccb"] = ccb

package.preload["preloaded_probe"] = function(name, loader_data)
    assert(name == "preloaded_probe")
    return { value = 42 }
end
assert(require("preloaded_probe").value == 42)
package.loaded["../external-cache"] = { value = 7 }
assert(require("../external-cache").value == 7)
package.loaded["../external-cache"] = nil

-- Local modules take priority over ordinary preload and path searchers.
package.preload["foo"] = function() error("preload shadowed local module") end

local foo = require("foo")
if foo.value ~= "foo" or require("foo") ~= foo then
    error("root-local foo.lua require was not cached")
end
-- Ordinary Lua semantics: false exports are reloaded; nil exports become true.
assert(require("false_export") == false)
assert(require("false_export") == false)
assert(false_export_loads == 2)
assert(require("empty_export") == true)
assert(require("empty_export") == true)
assert(empty_export_loads == 1)

local searcher_count = #package.searchers
package.searchers[searcher_count + 1] = function(name)
    if name == "custom:probe" then
        return function(requested, loader_data)
            assert(requested == name and loader_data == "custom-loader-data")
            return { value = 19 }
        end, "custom-loader-data"
    end
end
local custom, custom_data = require("custom:probe")
assert(custom.value == 19 and custom_data == "custom-loader-data")
package.searchers[searcher_count + 1] = nil

assert(require("模块") == 23)
assert(require("nested..value") == 29)
local nested = require("nested")
if nested.value ~= "nested" then
    error("root-local nested/init.lua require failed")
end
local first_ok = pcall(require, "broken")
if first_ok or package.loaded["broken"] ~= nil then
    error("failed module was not rolled back")
end
local second_ok = pcall(require, "broken")
if second_ok or package.loaded["broken"] ~= nil then
    error("failed module was not retryable after rollback")
end
)lua";

struct platform_test_camp_scope {
    explicit platform_test_camp_scope( const std::string &name,
                                       const tripoint_abs_omt &position,
                                       const faction_id &owner ) : position( position ) {
        basecamp seed( name, position, overmap_buffer.world() );
        seed.set_owner( owner );
        overmap_buffer.add_camp( seed );
        if( const std::optional<basecamp *> found = overmap_buffer.find_camp( position.xy() ) ) {
            camp = *found;
        }
    }

    ~platform_test_camp_scope() {
        if( camp != nullptr ) {
            overmap_buffer.get( project_to<coords::om>( position.xy() ) ).remove_camp( position.xy() );
        }
    }

    tripoint_abs_omt position;
    basecamp *camp = nullptr;
};

npc_ptr make_platform_test_npc( const character_id id, const faction_id &owner,
                                const tripoint_abs_omt &position )
{
    npc_ptr result = make_shared_fast<npc>();
    if( g != nullptr ) {
        if( g->runtime().factions() != nullptr ) {
            g->runtime().factions()->create_if_needed();
        }
        result->bind_world( &g->runtime() );
    }
    result->normalize();
    ccb::domains::character::setID( *(result),  id, true );
    result->set_fac( owner );
    result->spawn_at_omt( position );
    return result;
}

struct platform_npc_dialogue_fixture {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    platform_npc_dialogue_fixture() :
        runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        other_runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        runtime( runtime_owner, 71 ),
        other_runtime( other_runtime_owner, 71 ),
        newer_runtime( runtime_owner, 72 ),
        active_runtime( runtime ),
        services( lua.create_table() ) {
        runtime_owner->set_world_runtime( &g->runtime() );
        other_runtime_owner->set_world_runtime( &g->runtime() );
        target.bind_world( &g->runtime() );
        target.normalize();
        ccb::domains::character::setID( target,  character_id( 1271 ), true );
        speaker.bind_world( &g->runtime() );
        speaker.normalize();
        ccb::domains::character::setID( speaker,  character_id( 1272 ), true );
        target_handle = cata::lua_platform::game_handle::from_creature(
                            target, { "npc", 1271, 0, 0, 0, {} },
                            runtime, active_world );
        speaker_handle = cata::lua_platform::game_handle::from_creature(
                             speaker, { "avatar", 1272, 0, 0, 0, {} },
                             runtime, active_world );
        cata::lua_platform::install_game_handle_api(
            lua, services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world;
        }, []() {} );
        cata::lua_platform::install_npc_api(
            services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world;
        }, []() {},
        [this]() {
            write_called = true;
        },
        [this]() {
            handles_invalidated = true;
        } );
    }

    sol::protected_function open_dialogue() const {
        const sol::table npcs = services["npcs"];
        return npcs["open_dialogue"];
    }

    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner>
    runtime_owner;
    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner>
    other_runtime_owner;
    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime other_runtime;
    cata::lua_platform::game_handle_runtime newer_runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world = 17;
    npc target;
    avatar speaker;
    sol::state lua;
    sol::table services;
    cata::lua_platform::game_handle target_handle;
    cata::lua_platform::game_handle speaker_handle;
    bool write_called = false;
    bool handles_invalidated = false;
};

struct platform_registered_dialogue_call_fixture {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    platform_registered_dialogue_call_fixture(
        const cata::lua_platform::game_handle_runtime &runtime_identity,
        const std::size_t world_generation,
        const int first_character_id ) :
        runtime( runtime_identity ), active_runtime( runtime_identity ),
        active_world( world_generation ), services( lua.create_table() ) {
        target.bind_world( &g->runtime() );
        target.normalize();
        ccb::domains::character::setID( target,  character_id( first_character_id ), true );
        target.set_attitude( NPCATT_KILL );
        speaker.bind_world( &g->runtime() );
        speaker.normalize();
        ccb::domains::character::setID( speaker,  character_id( first_character_id + 1 ), true );
        target_handle = cata::lua_platform::game_handle::from_creature(
                            target, { "npc", first_character_id, 0, 0, 0, {} },
                            runtime, active_world );
        speaker_handle = cata::lua_platform::game_handle::from_creature(
                             speaker, {
            "avatar", first_character_id + 1, 0, 0, 0, {}
        }, runtime, active_world );
        cata::lua_platform::install_game_handle_api(
            lua, services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world;
        }, []() {} );
        cata::lua_platform::install_npc_api(
            services,
        [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world;
        }, []() {}, []() {}, []() {} );
    }

    sol::protected_function open_dialogue() const {
        const sol::table npcs = services["npcs"];
        return npcs["open_dialogue"];
    }

    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world;
    npc target;
    avatar speaker;
    sol::state lua;
    sol::table services;
    cata::lua_platform::game_handle target_handle;
    cata::lua_platform::game_handle speaker_handle;
};

basecamp_platform_task make_platform_test_task( const basecamp &camp,
        const faction_id &owner, const character_id manager, const npc &worker )
{
    basecamp_platform_task task;
    task.camp_id = camp.platform_id();
    task.owner_faction = owner;
    task.manager = manager;
    task.manager_identity_generation = 0;
    task.worker = worker.getID();
    task.worker_identity_generation = worker.platform_identity_generation();
    task.kind = std::string( basecamp_platform_worker_reservation_kind );
    return task;
}

[[maybe_unused]] basecamp_platform_task make_platform_resource_work_test_task(
    const basecamp &camp, const faction_id &owner, const character_id manager,
    const npc &worker, const basecamp_platform_resource_work &work )
{
    basecamp_platform_task task = make_platform_test_task( camp, owner, manager, worker );
    task.kind = std::string( basecamp_platform_resource_work_kind );
    task.parameters = std::string( basecamp_platform_resource_work_parameter_schema );
    task.resource_work = work;
    return task;
}

basecamp_platform_recipe_holder make_platform_recipe_holder(
    const character_id character, const std::uint64_t generation,
    const std::string &slot = "inventory" )
{
    basecamp_platform_recipe_holder holder;
    holder.kind = basecamp_platform_recipe_holder_kind::character;
    holder.character = character;
    holder.identity_generation = generation;
    holder.slot = slot;
    return holder;
}

std::string serialize_platform_recipe_test_item( const item &value )
{
    std::ostringstream serialized;
    JsonOut json( serialized );
    value.serialize( json );
    return serialized.str();
}

basecamp_platform_recipe_escrow_item make_platform_recipe_escrow_test_item(
    const item &value, const basecamp_platform_recipe_holder &source_holder,
    const bool tool = false )
{
    basecamp_platform_recipe_escrow_item result;
    result.stable_uid = value.uid().get_value();
    result.identity_generation = 1;
    result.charges = value.count_by_charges() ? value.charges : 1;
    result.tool = tool;
    result.serialized_item = serialize_platform_recipe_test_item( value );
    result.source_holder = source_holder;
    return result;
}

basecamp_platform_task make_platform_recipe_work_test_task(
    const basecamp &camp, const faction_id &owner, const character_id manager,
    const npc &worker, const std::string &recipe_name = "tinder",
    const std::int64_t duration_turns = 1 )
{
    basecamp_platform_task task = make_platform_test_task( camp, owner, manager, worker );
    task.kind = std::string( basecamp_platform_recipe_work_kind );
    task.parameters = std::string( basecamp_platform_recipe_work_parameter_schema );
    const basecamp_platform_recipe_holder holder = make_platform_recipe_holder(
                worker.getID(), worker.platform_identity_generation() );
    basecamp_platform_recipe_work work;
    work.recipe_id = recipe_name;
    work.batch = 1;
    work.duration_turns = duration_turns;
    work.source_holders = { holder };
    work.destination_holder = holder;
    task.recipe_work = work;
    return task;
}

[[maybe_unused]] sol::table make_platform_recipe_holder_table( sol::state &lua,
        const cata::lua_platform::game_handle &character,
        const std::string &slot = "inventory" )
{
    sol::table holder = lua.create_table();
    holder["kind"] = "character";
    holder["character"] = character;
    holder["slot"] = slot;
    return holder;
}

struct platform_recipe_task_fixture {
    explicit platform_recipe_task_fixture( const std::string &name,
                                           const tripoint_abs_omt &position,
                                           const character_id worker_id ) :
        owner( "your_followers" ),
        camp( name, position, overmap_buffer.world() ),
        worker( make_platform_test_npc( worker_id, owner, position ) ) {
        camp.set_owner( owner );
        worker->set_skill_level( skill_id( "survival" ), 10 );
        const recipe &making = recipe_id( "tinder" ).obj();
        worker->learn_recipe( &making, true );
        holder = make_platform_recipe_holder(
                     worker->getID(), worker->platform_identity_generation() );
        work.recipe_id = "tinder";
        work.batch = 1;
        work.duration_turns = to_turns<std::int64_t>(
                                  making.batch_duration( *worker,
                                          crafting_cost_context::for_recipe( *worker, making ), 1 ) );
        work.source_holders = { holder };
        work.destination_holder = holder;
        task = make_platform_recipe_work_test_task(
                   camp, owner, get_avatar().getID(), *worker, work.recipe_id,
                   work.duration_turns );
        item component( itype_id( "stick" ), calendar::turn_zero, item::default_charges_tag{},
                        g != nullptr ? &g->runtime() : nullptr );
        escrow.push_back( make_platform_recipe_escrow_test_item( component, holder ) );
        item tool( itype_id( "knife_combat" ), calendar::turn_zero, item::default_charges_tag{},
                   g != nullptr ? &g->runtime() : nullptr );
        escrow.push_back( make_platform_recipe_escrow_test_item( tool, holder, true ) );
    }

    bool start() {
        if( !camp.platform_create_task( task, error ) ) {
            return false;
        }
        return camp.platform_start_task(
                   task.task_id, task.identity_generation, worker,
                   calendar::turn_zero,
                   time_duration::from_turns( work.duration_turns ), escrow, error );
    }

    faction_id owner;
    basecamp camp;
    npc_ptr worker;
    basecamp_platform_recipe_holder holder;
    basecamp_platform_recipe_work work;
    basecamp_platform_task task;
    std::vector<basecamp_platform_recipe_escrow_item> escrow;
    std::string error;
};

using platform_food_storage = std::remove_reference_t<
    decltype( std::declval<faction &>().debug_food_supply() )>;

struct platform_food_state_scope {
    explicit platform_food_state_scope( faction &owner ) : owner( owner ),
        saved( owner.debug_food_supply() ), consumes_food( owner.consumes_food ) {}

    ~platform_food_state_scope() {
        owner.debug_food_supply().swap( saved );
        owner.consumes_food = consumes_food;
    }

    faction &owner;
    platform_food_storage saved;
    bool consumes_food;
};

struct platform_trade_quote_fixture {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    platform_trade_quote_fixture( const std::size_t runtime_number,
                                  const std::size_t world_number,
                                  const int seller_number,
                                  const int buyer_number ) :
        runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        runtime( runtime_owner, runtime_number ),
        active_runtime( runtime ),
        active_world_generation( world_number ),
        buyer( make_platform_test_npc(
                   character_id( buyer_number ), faction_id( "your_followers" ),
                   tripoint_abs_omt{ 220, 220, 0 } ) ) {
        seller.normalize();
        seller.bind_world( &g->runtime() );
        buyer->bind_world( &g->runtime() );
        ccb::domains::character::setID( seller,  character_id( seller_number ), true );
        buyer->identity().cash = std::numeric_limits<int>::max();
        cata::lua_platform::register_npc_handle_identity( *buyer );

        item charge_stack( itype_id( "9mm" ), calendar::turn_zero, item::default_charges_tag{}, &g->runtime() );
        charge_stack.charges = 8;
        live_item = &seller.inventory_state().inv->add_item(
                         std::move( charge_stack ), false, false, false );

        seller_handle = cata::lua_platform::game_handle::from_creature(
                            seller,
                            { "avatar", seller.getID().get_value(), 0, 0, 0, {} },
                            runtime, active_world_generation );
        buyer_handle = cata::lua_platform::game_handle::from_creature(
                           *buyer,
                           { "npc", buyer->getID().get_value(), 0, 0, 0, {} },
                           runtime, active_world_generation );
        item_handle = cata::lua_platform::game_handle::from_item(
                          *live_item,
                          { "character_inventory", live_item->uid().get_value(), 0, 0, 0, {} },
                          runtime, active_world_generation );

        services = lua.create_table();
        cata::lua_platform::install_game_handle_api(
            lua, services,
            [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        },
        []() {} );
        cata::lua_platform::install_trade_api(
            services,
            [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        },
        []() {}, []() {} );
    }

    ~platform_trade_quote_fixture() {
        cata::lua_platform::retire_trade_quote_registry();
        if( buyer ) {
            cata::lua_platform::retire_npc_handle_identity( *buyer );
        }
    }

    bool ready() const {
        return live_item != nullptr && services.valid();
    }

    sol::table holder( const cata::lua_platform::game_handle &character,
                       const std::string &slot = "inventory" ) {
        sol::table result = lua.create_table();
        result["kind"] = "character";
        result["character"] = character;
        result["slot"] = slot;
        return result;
    }

    sol::table line( const std::string &direction, const std::int64_t quantity,
                     const cata::lua_platform::game_handle &item_value,
                     const cata::lua_platform::game_handle &source,
                     const cata::lua_platform::game_handle &destination ) {
        sol::table result = lua.create_table();
        result["direction"] = direction;
        result["item"] = item_value;
        result["quantity"] = quantity;
        result["source_holder"] = holder( source );
        result["destination_holder"] = holder( destination );
        return result;
    }

    sol::table lines( const std::int64_t quantity,
                      const std::string &direction = "seller_to_buyer",
                      const cata::lua_platform::game_handle &item_value =
                          cata::lua_platform::game_handle{} ) {
        sol::table result = lua.create_table();
        result[1] = line( direction, quantity,
                          item_value.kind() == cata::lua_platform::game_handle_kind::none ?
                          item_handle : item_value,
                          direction == "seller_to_buyer" ? seller_handle : buyer_handle,
                          direction == "seller_to_buyer" ? buyer_handle : seller_handle );
        return result;
    }

    sol::table options( const std::optional<std::int64_t> &expiry = std::nullopt ) {
        sol::table result = lua.create_table();
        sol::table settlement = lua.create_table();
        settlement["strategy"] = "cash";
        settlement["currency"] = "cash";
        result["settlement"] = std::move( settlement );
        if( expiry ) {
            result["expiry_turns"] = *expiry;
        }
        return result;
    }

    sol::protected_function_result quote( const sol::table &requested_lines,
                                          const sol::table &requested_options ) {
        return quote_participants( seller_handle, buyer_handle, requested_lines,
                                   requested_options );
    }

    sol::protected_function_result quote_participants(
        const cata::lua_platform::game_handle &seller_value,
        const cata::lua_platform::game_handle &buyer_value,
        const sol::table &requested_lines,
        const sol::table &requested_options ) {
        const sol::table trade = services["trade"];
        const sol::protected_function quote_function = trade["quote"];
        return quote_function( seller_value, buyer_value, requested_lines,
                               requested_options );
    }

    sol::protected_function_result quote( const std::int64_t quantity,
                                          const std::optional<std::int64_t> &expiry =
                                              std::nullopt ) {
        return quote( lines( quantity ), options( expiry ) );
    }

    sol::protected_function_result get(
        const cata::lua_platform::trade_quote_token &token ) {
        const sol::table trade = services["trade"];
        const sol::protected_function get_function = trade["get"];
        return get_function( token );
    }

    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner> runtime_owner;
    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world_generation;
    avatar seller;
    npc_ptr buyer;
    item *live_item = nullptr;
    cata::lua_platform::game_handle seller_handle;
    cata::lua_platform::game_handle buyer_handle;
    cata::lua_platform::game_handle item_handle;
    sol::state lua;
    sol::table services;
};

struct platform_trade_commit_fixture {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    platform_trade_commit_fixture( const std::size_t runtime_number,
                                   const std::size_t world_number,
                                   const int seller_number,
                                   const int buyer_number ) :
        runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        runtime( runtime_owner, runtime_number ),
        active_runtime( runtime ),
        active_world_generation( world_number ),
        buyer( make_platform_test_npc(
                   character_id( buyer_number ), faction_id( "no_faction" ),
                   tripoint_abs_omt{ 230, 230, 0 } ) ) {
        seller.normalize();
        seller.bind_world( &g->runtime() );
        buyer->bind_world( &g->runtime() );
        ccb::domains::character::setID( seller,  character_id( seller_number ), true );
        buyer->identity().cash = std::numeric_limits<int>::max();
        cata::lua_platform::register_npc_handle_identity( *buyer );

        item seller_stack( itype_id( "9mm" ), calendar::turn_zero, item::default_charges_tag{}, &g->runtime() );
        seller_stack.charges = 8;
        live_item = &seller.inventory_state().inv->add_item(
                         std::move( seller_stack ), false, false, false );

        item buyer_value( itype_id( "2x4" ), calendar::turn_zero, item::default_charges_tag{}, &g->runtime() );
        buyer_item = &buyer->inventory_state().inv->add_item(
                          std::move( buyer_value ), false, false, false );

        seller_handle = cata::lua_platform::game_handle::from_creature(
                            seller,
                            { "avatar", seller.getID().get_value(), 0, 0, 0, {} },
                            runtime, active_world_generation );
        buyer_handle = cata::lua_platform::game_handle::from_creature(
                           *buyer,
                           { "npc", buyer->getID().get_value(), 0, 0, 0, {} },
                           runtime, active_world_generation );
        seller_item_handle = cata::lua_platform::game_handle::from_item(
                                 *live_item,
                                 { "avatar_inventory", live_item->uid().get_value(),
                                   0, 0, 0, {} },
                                 runtime, active_world_generation );
        buyer_item_handle = cata::lua_platform::game_handle::from_item(
                                *buyer_item,
                                { "npc_inventory", buyer_item->uid().get_value(),
                                  0, 0, 0, {} },
                                runtime, active_world_generation );

        services = lua.create_table();
        cata::lua_platform::install_game_handle_api(
            lua, services,
            [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        },
        []() {} );
        cata::lua_platform::install_trade_api(
            services,
            [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        },
        []() {}, []() {} );
    }

    ~platform_trade_commit_fixture() {
        cata::lua_platform::retire_trade_quote_registry();
        if( buyer ) {
            cata::lua_platform::retire_npc_handle_identity( *buyer );
        }
    }

    bool ready() const {
        return live_item != nullptr && buyer_item != nullptr && services.valid();
    }

    sol::table holder( const cata::lua_platform::game_handle &character,
                       const std::string &slot = "inventory" ) {
        sol::table result = lua.create_table();
        result["kind"] = "character";
        result["character"] = character;
        result["slot"] = slot;
        return result;
    }

    sol::table line( const std::string &direction, const std::int64_t quantity,
                     const cata::lua_platform::game_handle &item_value,
                     const cata::lua_platform::game_handle &source,
                     const cata::lua_platform::game_handle &destination ) {
        sol::table result = lua.create_table();
        result["direction"] = direction;
        result["item"] = item_value;
        result["quantity"] = quantity;
        result["source_holder"] = holder( source );
        result["destination_holder"] = holder( destination );
        return result;
    }

    sol::table options() {
        sol::table result = lua.create_table();
        sol::table settlement = lua.create_table();
        settlement["strategy"] = "npc_debt";
        settlement["currency"] = "cash";
        result["settlement"] = std::move( settlement );
        return result;
    }

    sol::table settlement( const std::string &strategy = "npc_debt" ) {
        sol::table result = lua.create_table();
        result["strategy"] = strategy;
        result["currency"] = "cash";
        return result;
    }

    sol::protected_function_result quote( const sol::table &requested_lines ) {
        const sol::table trade = services["trade"];
        const sol::protected_function quote_function = trade["quote"];
        return quote_function( seller_handle, buyer_handle, requested_lines,
                               options() );
    }

    sol::protected_function_result get(
        const cata::lua_platform::trade_quote_token &token ) {
        const sol::table trade = services["trade"];
        const sol::protected_function get_function = trade["get"];
        return get_function( token );
    }

    sol::protected_function_result commit(
        const cata::lua_platform::trade_quote_token &token,
        const std::string &strategy = "npc_debt" ) {
        const sol::table trade = services["trade"];
        const sol::protected_function commit_function = trade["commit"];
        return commit_function( token, settlement( strategy ) );
    }

    item *add_buyer_item( const itype_id &id, const int charges = -1 ) {
        item value( id, calendar::turn_zero, item::default_charges_tag{},
                    g != nullptr ? &g->runtime() : nullptr );
        if( charges > 0 && value.count_by_charges() ) {
            value.charges = charges;
        }
        return &buyer->inventory_state().inv->add_item(
                   std::move( value ), false, false, false );
    }

    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner> runtime_owner;
    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world_generation;
    avatar seller;
    npc_ptr buyer;
    item *live_item = nullptr;
    item *buyer_item = nullptr;
    cata::lua_platform::game_handle seller_handle;
    cata::lua_platform::game_handle buyer_handle;
    cata::lua_platform::game_handle seller_item_handle;
    cata::lua_platform::game_handle buyer_item_handle;
    sol::state lua;
    sol::table services;
};

[[maybe_unused]] item *find_platform_trade_item( Character &character,
        const std::int64_t uid )
{
    item *result = nullptr;
    character.visit_items( [&result, uid]( item *candidate, item * ) {
        if( candidate != nullptr && candidate->uid().get_value() == uid ) {
            result = candidate;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

[[maybe_unused]] int count_platform_trade_items( Character &character,
        const std::int64_t uid )
{
    int result = 0;
    character.visit_items( [&result, uid]( item *candidate, item * ) {
        if( candidate != nullptr && candidate->uid().get_value() == uid ) {
            ++result;
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

struct platform_calendar_turn_scope {
    platform_calendar_turn_scope() : saved( calendar::turn ) {}

    ~platform_calendar_turn_scope() {
        calendar::turn = saved;
    }

    decltype( calendar::turn ) saved;
};

struct platform_weather_read_fixture {
    platform_weather_read_fixture() {
        services = lua.create_table();
        cata::lua_platform::install_value_type_api(
            lua, services, []() {} );
        cata::lua_platform::install_weather_api(
            services,
        [this]() {
            ++read_gate_calls;
        },
        [this]() {
            ++write_gate_calls;
        } );
    }

    sol::state lua;
    sol::table services;
    int read_gate_calls = 0;
    int write_gate_calls = 0;
};

struct platform_zones_read_fixture {
    // TU-local fixture setup stays with its owning test helper.
    // NOLINTNEXTLINE(cata-large-inline-function)
    platform_zones_read_fixture() :
        runtime_owner( cata::lua_platform::make_game_handle_runtime_owner() ),
        runtime( runtime_owner, 1 ),
        active_runtime( runtime ),
        active_world_generation( 1 ) {
        services = lua.create_table();
        cata::lua_platform::install_value_type_api(
            lua, services, []() {} );
        cata::lua_platform::install_zone_api(
            lua, services,
            [this]() {
            return active_runtime;
        },
        [this]() {
            return active_world_generation;
        },
        [this]() {
            ++read_gate_calls;
        },
        [this]() {
            ++write_gate_calls;
        } );
    }

    std::shared_ptr<const cata::lua_platform::game_handle_runtime_owner> runtime_owner;
    cata::lua_platform::game_handle_runtime runtime;
    cata::lua_platform::game_handle_runtime active_runtime;
    std::size_t active_world_generation;
    sol::state lua;
    sol::table services;
    int read_gate_calls = 0;
    int write_gate_calls = 0;
};

} // namespace
