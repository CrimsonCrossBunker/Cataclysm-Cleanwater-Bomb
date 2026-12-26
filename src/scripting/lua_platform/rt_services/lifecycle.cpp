#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/worldgen/mod_tileset.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_script_hook_adapter.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

using detail::active_runtimes;
using detail::active_world_generation;
using detail::dispatch_lifecycle;
using rt_services_detail::fnv1a;
using rt_services_detail::hash_part;

bool apply_runtime_content( const std::shared_ptr<runtime> &value, std::string &error,
                            ccb::sim::WorldRuntime *const world )
{
    if( !value ) {
        error = "missing Platform runtime";
        return false;
    }
    if( !value->content.apply( error, world ) ) {
        value->game_handle_owner->retire();
        return false;
    }
    try {
        const cata_path base_path(
            cata_path::root_path::unknown, value->mod_root );
        for( const mod_tileset_definition &definition : value->native_tilesets ) {
            add_native_mod_tileset(
                base_path, value->mod_id, value->generation, definition );
        }
        if( !value->native_tilesets.empty() ) {
            value->tileset_registry_generation = value->generation;
        }
    } catch( const std::exception &exception ) {
        remove_native_mod_tilesets( value->mod_id, value->generation );
        value->content.rollback();
        value->game_handle_owner->retire();
        error = "Lua-first Mod '" + value->mod_id +
                "' could not register its native tileset: " + exception.what();
        return false;
    }
    error.clear();
    return true;
}

bool validate_finalized_runtime_content( const std::shared_ptr<runtime> &value,
        std::string &error )
{
    if( !value ) {
        error = "missing Platform runtime";
        return false;
    }
    const bool valid = value->content.validate_finalized( error );
    if( !valid ) {
        rollback_runtime_content( value );
    }
    return valid;
}

void rollback_runtime_content( const std::shared_ptr<runtime> &value )
{
    if( value ) {
        if( value->tileset_registry_generation ) {
            remove_native_mod_tilesets(
                value->mod_id, *value->tileset_registry_generation );
            value->tileset_registry_generation.reset();
        }
        value->content.rollback();
        value->game_handle_owner->retire();
    }
}

void commit_runtime( const std::shared_ptr<runtime> &value, ccb::sim::WorldRuntime *const world )
{
    if( value ) {
        value->content.commit( world );
    }
}

void seal_runtime_content( const std::shared_ptr<runtime> &value )
{
    if( value ) {
        value->content.seal();
    }
}

void discard_runtime( const std::shared_ptr<runtime> &value )
{
    if( value ) {
        value->game_handle_owner->retire();
        if( value->tileset_registry_generation ) {
            remove_native_mod_tilesets(
                value->mod_id, *value->tileset_registry_generation );
            value->tileset_registry_generation.reset();
        }
        value->content.discard();
    }
}

std::string runtime_fingerprint( const std::shared_ptr<runtime> &value )
{
    if( !value ) {
        return {};
    }
    const std::string content_fingerprint = value->content.fingerprint();
    if( value->native_tilesets.empty() ) {
        return content_fingerprint;
    }
    std::uint64_t state = fnv1a( content_fingerprint );
    const auto hash_variations = [&state](
    const std::vector<mod_tileset_sprite_variation> &variations ) {
        hash_part( state, std::to_string( variations.size() ) );
        for( const mod_tileset_sprite_variation &variation : variations ) {
            hash_part( state, std::to_string( variation.weight ) );
            hash_part( state, std::to_string( variation.sprites.size() ) );
            for( const int sprite : variation.sprites ) {
                hash_part( state, std::to_string( sprite ) );
            }
        }
    };
    std::function<void( const mod_tileset_tile_definition & )> hash_tile;
    hash_tile = [&state, &hash_variations, &hash_tile](
    const mod_tileset_tile_definition & tile ) {
        hash_part( state, std::to_string( tile.ids.size() ) );
        for( const std::string &id : tile.ids ) {
            hash_part( state, id );
        }
        hash_variations( tile.foreground );
        hash_variations( tile.background );
        hash_part( state, tile.multitile ? "multitile" : "single" );
        hash_part( state, tile.rotates ? ( *tile.rotates ? "rotates" : "fixed" ) :
                   "default_rotation" );
        hash_part( state, tile.animated ? "animated" : "static" );
        hash_part( state, std::to_string( tile.height_3d ) );
        hash_part( state, std::to_string( tile.additional_tiles.size() ) );
        for( const mod_tileset_tile_definition &subtile : tile.additional_tiles ) {
            hash_tile( subtile );
        }
    };
    hash_part( state, "native_tilesets" );
    hash_part( state, std::to_string( value->native_tilesets.size() ) );
    for( const mod_tileset_definition &definition : value->native_tilesets ) {
        hash_part( state, definition.id );
        hash_part( state, std::to_string( definition.compatibility.size() ) );
        for( const std::string &compatible : definition.compatibility ) {
            hash_part( state, compatible );
        }
        hash_part( state, std::to_string( definition.atlases.size() ) );
        for( const mod_tileset_atlas_definition &atlas : definition.atlases ) {
            hash_part( state, atlas.file );
            hash_part( state, std::to_string( atlas.sprite_width ) );
            hash_part( state, std::to_string( atlas.sprite_height ) );
            hash_part( state, std::to_string( atlas.sprite_offset_x ) );
            hash_part( state, std::to_string( atlas.sprite_offset_y ) );
            hash_part( state, std::to_string( atlas.sprite_offset_x_retracted ) );
            hash_part( state, std::to_string( atlas.sprite_offset_y_retracted ) );
            hash_part( state, std::to_string( atlas.pixelscale ) );
            hash_part( state, std::to_string( atlas.transparency_r ) );
            hash_part( state, std::to_string( atlas.transparency_g ) );
            hash_part( state, std::to_string( atlas.transparency_b ) );
            hash_part( state, std::to_string( atlas.tiles.size() ) );
            for( const mod_tileset_tile_definition &tile : atlas.tiles ) {
                hash_tile( tile );
            }
            hash_part( state, std::to_string( atlas.ascii.size() ) );
            for( const mod_tileset_ascii_definition &entry : atlas.ascii ) {
                hash_part( state, std::to_string( entry.offset ) );
                hash_part( state, std::to_string( static_cast<int>( entry.color ) ) );
                hash_part( state, entry.bold ? "bold" : "normal" );
            }
            hash_part( state, std::to_string( atlas.global_warp_whitelist.size() ) );
            for( const std::string &prefix : atlas.global_warp_whitelist ) {
                hash_part( state, prefix );
            }
            hash_part( state, std::to_string( atlas.global_warp_blacklist.size() ) );
            for( const std::string &prefix : atlas.global_warp_blacklist ) {
                hash_part( state, prefix );
            }
            hash_part( state, std::to_string( atlas.state_modifiers.size() ) );
            for( const mod_tileset_state_modifier_group &group : atlas.state_modifiers ) {
                hash_part( state, group.id );
                hash_part( state, group.override_lower ? "override" : "chain" );
                hash_part( state, group.use_offset ? "offset" : "normalized" );
                hash_part( state, std::to_string( group.whitelist.size() ) );
                for( const std::string &prefix : group.whitelist ) {
                    hash_part( state, prefix );
                }
                hash_part( state, std::to_string( group.blacklist.size() ) );
                for( const std::string &prefix : group.blacklist ) {
                    hash_part( state, prefix );
                }
                hash_part( state, std::to_string( group.tiles.size() ) );
                for( const mod_tileset_state_modifier_tile &tile : group.tiles ) {
                    hash_part( state, tile.state_id );
                    hash_part( state, tile.fg ? std::to_string( *tile.fg ) : "nil" );
                    hash_part( state, tile.offset_x ? std::to_string( *tile.offset_x ) : "default" );
                    hash_part( state, tile.offset_y ? std::to_string( *tile.offset_y ) : "default" );
                }
            }
        }
        hash_part( state, std::to_string( definition.overlay_ordering.size() ) );
        for( const mod_tileset_overlay_ordering &ordering :
             definition.overlay_ordering ) {
            hash_part( state, std::to_string( ordering.ids.size() ) );
            for( const std::string &id : ordering.ids ) {
                hash_part( state, id );
            }
            hash_part( state, std::to_string( ordering.order ) );
        }
    }
    std::ostringstream result;
    result << std::hex << state;
    return result.str();
}

std::size_t runtime_world_generation() noexcept
{
    return active_world_generation;
}

void runtime_npc_identity_changed() noexcept
{
    const std::size_t previous_world_generation = active_world_generation;
    if( active_world_generation == std::numeric_limits<std::size_t>::max() ) {
        active_world_generation = 1;
    } else {
        ++active_world_generation;
    }
    cata::lua_platform::dialogue::retire_sessions_for_world(
        previous_world_generation );
}

namespace detail
{
namespace
{
std::vector<std::shared_ptr<runtime>> protected_baseline_runtimes;
} // namespace

bool is_protected_test_baseline_runtime( const std::shared_ptr<runtime> &owner ) noexcept
{
    if( !owner || protected_baseline_runtimes.empty() ) {
        return false;
    }
    return std::find( protected_baseline_runtimes.begin(), protected_baseline_runtimes.end(),
                      owner ) != protected_baseline_runtimes.end();
}

void set_protected_test_baseline_runtimes( std::vector<std::shared_ptr<runtime>> runtimes )
{
    protected_baseline_runtimes = std::move( runtimes );
}

const std::vector<std::shared_ptr<runtime>> &protected_test_baseline_runtimes() noexcept
{
    return protected_baseline_runtimes;
}
} // namespace detail

void set_active_runtimes( const std::vector<std::shared_ptr<runtime>> &values,
                          ccb::sim::WorldRuntime *const world )
{
    cata::lua_platform::dialogue::retire_all_sessions();
    cata::lua_platform::reset_map_tile_tokens();
    cata::lua_platform::reset_overmap_tile_tokens();
    cata::lua_platform::reset_horde_tokens();
    cata::lua_platform::retire_trade_quote_registry();
    cata::lua_platform::dialogue::clear_response_callbacks(
        cata::lua_platform::dialogue::response_callback_origin::platform );
    ccb::sim::WorldRuntime *const previous_world =
        !active_runtimes.empty() && active_runtimes.front()
        ? active_runtimes.front()->world_runtime : nullptr;
    active_runtimes = values;
    for( const std::shared_ptr<runtime> &owner : active_runtimes ) {
        if( !owner ) {
            continue;
        }
        if( owner->world_runtime == nullptr && world != nullptr ) {
            owner->world_runtime = world;
        }
        owner->game_handle_owner->set_world_runtime( owner->world_runtime );
    }
    if( active_runtimes.empty() ) {
        ccb::sim::WorldRuntime *const target_world = world != nullptr ? world : previous_world;
        if( target_world != nullptr ) {
            target_world->set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, nullptr );
            if( target_world->script_hooks() == &shared_lua_script_hook_adapter() ) {
                target_world->set_script_hooks( nullptr );
            }
        }
    } else {
        ccb::sim::WorldRuntime *const target_world =
            active_runtimes.front() && active_runtimes.front()->world_runtime != nullptr ?
            active_runtimes.front()->world_runtime : world;
        ensure_session_hook_registry( active_runtimes, target_world );
        mount_lua_script_hook_registry( active_runtimes.front()->world_runtime );
    }
}

void hot_swap_active_runtimes(
    const std::vector<std::shared_ptr<runtime>> &values,
    ccb::sim::WorldRuntime *const world )
{
    cata::lua_platform::dialogue::retire_all_sessions();
    cata::lua_platform::reset_map_tile_tokens();
    cata::lua_platform::reset_overmap_tile_tokens();
    cata::lua_platform::reset_horde_tokens();
    cata::lua_platform::retire_trade_quote_registry();
    cata::lua_platform::dialogue::clear_response_callbacks(
        cata::lua_platform::dialogue::response_callback_origin::platform );
    std::unordered_map<std::string, std::shared_ptr<runtime>> previous;
    std::set<std::string> previously_ready;
    for( const std::shared_ptr<runtime> &owner : active_runtimes ) {
        if( owner ) {
            previous.emplace( owner->mod_id, owner );
            if( owner->world_is_ready ) {
                previously_ready.insert( owner->mod_id );
            }
        }
    }
    for( auto owner = active_runtimes.rbegin(); owner != active_runtimes.rend(); ++owner ) {
        const std::shared_ptr<runtime> &value = *owner;
        if( value && value->world_is_ready ) {
            dispatch_lifecycle( *value, "shutdown" );
            value->world_is_ready = false;
        }
        if( value ) {
            value->game_handle_owner->retire();
        }
    }
    for( const std::shared_ptr<runtime> &owner : values ) {
        if( !owner ) {
            continue;
        }
        const auto found = previous.find( owner->mod_id );
        if( found == previous.end() || !found->second ) {
            if( owner->world_runtime == nullptr && world != nullptr ) {
                owner->world_runtime = world;
            }
            owner->game_handle_owner->set_world_runtime( owner->world_runtime );
            continue;
        }
        runtime &old = *found->second;
        owner->character_state = std::move( old.character_state );
        owner->world_state = std::move( old.world_state );
        owner->tasks = std::move( old.tasks );
        owner->next_world_task_id = old.next_world_task_id;
        owner->next_character_task_id = old.next_character_task_id;
        owner->random_engine = old.random_engine;
        owner->world_is_ready = previously_ready.count( owner->mod_id ) != 0;
        owner->world_runtime = old.world_runtime ? old.world_runtime : world;
        owner->game_handle_owner->set_world_runtime( owner->world_runtime );
        owner->tileset_registry_generation = old.tileset_registry_generation;
        old.tileset_registry_generation.reset();
    }
    active_runtimes = values;
    ccb::sim::WorldRuntime *swap_world = world;
    if( swap_world == nullptr && !active_runtimes.empty() && active_runtimes.front() ) {
        swap_world = active_runtimes.front()->world_runtime;
    }
    ensure_session_hook_registry( active_runtimes, swap_world );
    detail::freeze_and_dispatch_hooks( swap_world );
    for( const std::shared_ptr<runtime> &owner : active_runtimes ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        sol::table payload = owner->lua->create_table();
        payload["new_game"] = false;
        payload["reloaded"] = true;
        dispatch_lifecycle( *owner, "world_ready", payload );
    }
    runtime_process_tasks();
}

void clear_active_runtimes()
{
    cata::lua_platform::dialogue::retire_all_sessions();
    cata::lua_platform::reset_map_tile_tokens();
    cata::lua_platform::reset_overmap_tile_tokens();
    cata::lua_platform::reset_horde_tokens();
    cata::lua_platform::retire_trade_quote_registry();
    cata::lua_platform::dialogue::clear_response_callbacks(
        cata::lua_platform::dialogue::response_callback_origin::platform );
    ccb::sim::WorldRuntime *const previous_world =
        !active_runtimes.empty() && active_runtimes.front()
        ? active_runtimes.front()->world_runtime : nullptr;
    const bool had_active_world = !active_runtimes.empty();
    for( auto owner = active_runtimes.rbegin(); owner != active_runtimes.rend(); ++owner ) {
        const std::shared_ptr<runtime> &value = *owner;
        if( detail::is_protected_test_baseline_runtime( value ) ) {
            if( value ) {
                value->char_recurring_schedule_cache.clear();
                value->world_is_ready = false;
            }
            continue;
        }
        if( value && value->world_is_ready ) {
            dispatch_lifecycle( *value, "shutdown" );
            value->world_is_ready = false;
        }
        if( value ) {
            value->char_recurring_schedule_cache.clear();
            value->game_handle_owner->retire();
        }
        if( value && value->tileset_registry_generation ) {
            remove_native_mod_tilesets(
                value->mod_id, *value->tileset_registry_generation );
            value->tileset_registry_generation.reset();
        }
    }
    detail::stop_runtime_event_bridge();
    active_runtimes.clear();
    if( previous_world != nullptr ) {
        previous_world->set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, nullptr );
    }
    detail::clear_orphan_runtime_records();
    if( had_active_world ) {
        const std::size_t previous_world_generation = active_world_generation;
        if( active_world_generation != std::numeric_limits<std::size_t>::max() ) {
            ++active_world_generation;
        }
        cata::lua_platform::dialogue::retire_sessions_for_world(
            previous_world_generation );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
