#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_activities.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <activity_actor.h>
#include <calendar.h>
#include <character_id.h>
#include <clone_ptr.h>
#include <coordinates.h>
#include <enums.h>
#include <game_inventory.h>
#include <item_uid.h>
#include <map_selector.h>
#include <memory_fast.h>
#include <monster_uid.h>
#include <pickup.h>
#include <point.h>
#include <translation.h>
#include <visitable.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "creature_tracker.h"
#include "item_location.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "monster.h"
#include "npctalk.h"
#include "player_activity.h"
#include "sim/world/world_runtime.h"
#include "type_id.h"
#include "units.h"

#include "scripting/lua_platform/activities/activities_internal.h"

namespace cata::lua_platform
{
using namespace activities_detail;

namespace
{

struct activity_api_context {
    std::function<game_handle_runtime()> current_runtime_generation;
    std::function<std::size_t()> current_world_generation;
    std::function<void()> require_read;
    std::function<void()> require_write;
};

drop_locations default_activity_pickup_selector(
    const std::set<tripoint_bub_ms> &targets,
    Pickup::pick_info &info )
{
    std::vector<ccb::protocol::world_coord> target_coords;
    target_coords.reserve( targets.size() );
    for( const tripoint_bub_ms &pt : targets ) {
        target_coords.push_back( { pt.x(), pt.y(), pt.z() } );
    }
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into(
        target_coords, {}, &info,
    [&picked]( const item_location & loc, const int qty ) {
        picked.emplace_back( loc, qty );
    } );
    return picked;
}

sol::table handle_activity_snapshot(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &handle )
{
    ctx.require_read();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, ctx.current_runtime_generation(),
                               ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const character_activity_snapshot_data snapshot =
        capture_character_activity_snapshot( *character );
    return make_game_value_result(
               state, sol::make_object(
                   state, character_activity_snapshot(
                       state, snapshot ) ) );
}

sol::table handle_assign_timed(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &handle,
    const script_game_id &id,
    const script_time_duration &duration,
    const sol::optional<sol::table> &options )
{
    ctx.require_write();
    const bool allow_auto_needs = options && options->get_or( "allow_auto_needs", false );
    if( id.kind() != "activity" || !id.is_valid() ) {
        throw std::invalid_argument(
            "services.activities.assign_timed requires a valid GameId<activity>" );
    }
    const time_duration native_duration =
        checked_activity_duration(
            duration, "services.activities.assign_timed" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, ctx.current_runtime_generation(),
                               ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<Character> character_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *character );
    if( !character_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    const activity_id native_id( id.value() );
    if( activity_actors::deserialize_functions.count( native_id ) != 0 ) {
        return make_game_error_result( state, {
            "specialized_activity",
            "services.activities.assign_timed cannot construct an activity that requires a native actor"
        } );
    }
    const activity_type &definition = native_id.obj();
    if( !definition.do_turn_EOC.is_null() ||
        !definition.completion_EOC.is_null() ) {
        return make_game_error_result( state, {
            "legacy_activity_policy",
            "services.activities.assign_timed never enters an EOC-backed activity policy"
        } );
    }
    if( definition.based_on() != based_on_type::TIME ) {
        return make_game_error_result( state, {
            "not_timed_activity",
            "services.activities.assign_timed requires a time-based activity"
        } );
    }
    if( definition.multi_activity() || ( definition.valid_auto_needs() && !allow_auto_needs ) ) {
        return make_game_error_result( state, {
            "specialized_activity",
            "services.activities.assign_timed cannot construct a managed activity workflow"
        } );
    }
    character->assign_activity(
        native_id, to_moves<int>( native_duration ) );
    error.reset();
    character = resolve_exact_character(
                    handle, ctx.current_runtime_generation(),
                    ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !character->mind().activity ||
        character->mind().activity.id() != native_id ) {
        return make_game_error_result( state, {
            "assignment_rejected",
            "Native character rules rejected the requested activity"
        } );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( character->mind().activity );
    sol::table value = state.create_table();
    value["changed"] = true;
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

std::optional<sol::table> assign_npc_find_mount_job(
    const activity_api_context &ctx,
    sol::state_view state,
    const game_handle &handle,
    npc *&worker,
    std::optional<game_handle_error> &error )
{
    monster *mount = nullptr;
    ccb::sim::WorldRuntime *const world = ctx.current_runtime_generation().world_runtime();
    if( world != nullptr && world->creatures() != nullptr ) {
        for( monster &candidate : world->creatures()->all_monsters() ) {
            if( worker->can_mount( candidate ) ) {
                mount = &candidate;
                break;
            }
        }
    }
    if( mount == nullptr ) {
        if( worker->has_player_activity() ) {
            worker->revert_after_activity();
        }
        return make_game_error_result( state, {
            "no_match", "No mountable creature is available"
        } );
    }
    const ccb::sim::WorldRuntime *const mount_world =
        mount->world() != nullptr ? mount->world() : world;
    const shared_ptr_fast<monster> mount_lifetime =
        mount_world != nullptr && mount_world->creatures() != nullptr ?
        mount_world->creatures()->shared_from( *mount ) : shared_ptr_fast<monster>();
    if( !mount_lifetime ) {
        return make_game_error_result( state, {
            "stale_mount", "The selected mount is no longer active"
        } );
    }
    worker->chosen_mount = mount_lifetime;
    worker->assign_activity( find_mount_activity_actor(
                                 mount_lifetime->uid().get_value() ) );
    error.reset();
    worker = resolve_exact_npc(
                 handle, ctx.current_runtime_generation(),
                 ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return std::nullopt;
}

bool dispatch_simple_npc_job( npc &worker, const std::string &job )
{
    if( job == "sort_loot" ) {
        worker.assign_activity( zone_sort_activity_actor() );
    } else if( job == "construction" ) {
        worker.assign_activity( multi_build_construction_activity_actor() );
    } else if( job == "mining" ) {
        worker.assign_activity( multi_mine_activity_actor( false ) );
    } else if( job == "mopping" ) {
        worker.assign_activity( multi_mop_activity_actor() );
    } else if( job == "read" ) {
        worker.do_npc_read();
    } else if( job == "read_ebook" ) {
        worker.do_npc_read( true );
    } else if( job == "read_repeatedly" ) {
        worker.assign_activity( multi_read_activity_actor() );
    } else if( job == "study" ) {
        worker.assign_activity( multi_study_activity_actor() );
    } else if( job == "butcher" ) {
        worker.assign_activity( multi_butchery_activity_actor() );
    } else if( job == "chop_planks" ) {
        worker.assign_activity( multi_chop_planks_activity_actor() );
    } else if( job == "vehicle_deconstruct" ) {
        worker.assign_activity( multi_vehicle_deconstruct_activity_actor() );
    } else if( job == "vehicle_repair" ) {
        worker.assign_activity( multi_vehicle_repair_activity_actor() );
    } else if( job == "chop_trees" ) {
        worker.assign_activity( multi_chop_trees_activity_actor() );
    } else if( job == "farming" ) {
        worker.assign_activity( multi_farm_activity_actor() );
    } else if( job == "fishing" ) {
        worker.assign_activity( multi_fish_activity_actor() );
    } else if( job == "craft" ) {
        worker.do_npc_craft();
    } else if( job == "disassembly" ) {
        worker.assign_activity( multi_disassemble_activity_actor() );
    } else {
        return false;
    }
    return true;
}

sol::table handle_assign_npc_job(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &handle,
    const std::string &job )
{
    ctx.require_write();
    if( job.empty() || job.size() > maximum_activity_job_bytes ||
        job.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.activities.assign_npc_job requires a bounded job name" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *worker = resolve_exact_npc(
                      handle, ctx.current_runtime_generation(),
                      ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<npc> worker_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *worker );
    if( !worker_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    const activity_snapshot_data before =
        capture_activity_snapshot( worker->mind().activity );
    if( job == "find_mount" ) {
        if( std::optional<sol::table> mount_error =
                assign_npc_find_mount_job( ctx, state, handle, worker, error ) ) {
            return *mount_error;
        }
    } else if( !dispatch_simple_npc_job( *worker, job ) ) {
        throw std::invalid_argument(
            "services.activities.assign_npc_job received an unknown job" );
    }
    error.reset();
    worker = resolve_exact_npc(
                 handle, ctx.current_runtime_generation(),
                 ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !worker->mind().activity ) {
        return make_game_error_result( state, {
            "assignment_rejected",
            "Native NPC rules rejected the requested job"
        } );
    }
    const activity_snapshot_data after =
        capture_activity_snapshot( worker->mind().activity );
    const std::string mission = io::enum_to_string( worker->mission );
    const std::string attitude = npc_attitude_id( worker->get_attitude() );
    sol::table value = state.create_table();
    value["job"] = job;
    value["before"] = activity_snapshot( state, before );
    value["after"] = activity_snapshot( state, after );
    value["mission"] = mission;
    value["attitude"] = attitude;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_dismount(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &npc_handle )
{
    ctx.require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *worker = resolve_exact_npc(
                      npc_handle, ctx.current_runtime_generation(),
                      ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool before = worker->is_mounted();
    if( before ) {
        worker->npc_dismount();
    }
    error.reset();
    worker = resolve_exact_npc(
                 npc_handle, ctx.current_runtime_generation(),
                 ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool mounted_after = worker->is_mounted();
    sol::table value = state.create_table();
    value["accepted"] = before;
    value["changed"] = before && !mounted_after;
    value["mounted_before"] = before;
    value["mounted_after"] = mounted_after;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_drop_nonfavorite_items(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &npc_handle )
{
    ctx.require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *worker = resolve_exact_npc(
                      npc_handle, ctx.current_runtime_generation(),
                      ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<npc> worker_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *worker );
    if( !worker_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    std::vector<drop_or_stash_item_info> to_drop;
    for( const item_location &entry : worker->all_items_loc() ) {
        if( !entry->is_favorite &&
            entry.where() == item_location::type::container &&
            entry.parent_item().where() ==
            item_location::type::character ) {
            to_drop.emplace_back( entry, entry->count() );
        }
    }
    const std::size_t selected = to_drop.size();
    if( !to_drop.empty() ) {
        worker->assign_activity(
            drop_activity_actor(
                to_drop, tripoint_rel_ms::zero, false ) );
    }
    error.reset();
    worker = resolve_exact_npc(
                 npc_handle, ctx.current_runtime_generation(),
                 ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( worker->mind().activity );
    sol::table value = state.create_table();
    value["accepted"] = selected != 0;
    value["selected"] = selected;
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_revert_npc_job(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &handle )
{
    ctx.require_write();
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *worker = resolve_exact_npc(
                      handle, ctx.current_runtime_generation(),
                      ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data before =
        capture_activity_snapshot( worker->mind().activity );
    const bool changed = static_cast<bool>( worker->mind().activity ) ||
                         worker->has_player_activity();
    // Native restoration also resets mission, attitude, destination and
    // backlog when there is no active job.
    worker->revert_after_activity();
    error.reset();
    worker = resolve_exact_npc(
                 handle, ctx.current_runtime_generation(),
                 ctx.current_world_generation(), error );
    if( worker == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data after =
        capture_activity_snapshot( worker->mind().activity );
    const std::string mission = io::enum_to_string( worker->mission );
    const std::string attitude = npc_attitude_id( worker->get_attitude() );
    sol::table value = state.create_table();
    value["changed"] = changed;
    value["restored"] = true;
    value["before"] = activity_snapshot( state, before );
    value["after"] = activity_snapshot( state, after );
    value["mission"] = mission;
    value["attitude"] = attitude;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_socialize(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &character_handle,
    const game_handle &partner_handle,
    const script_time_duration &duration )
{
    ctx.require_write();
    const time_duration native_duration =
        checked_activity_duration(
            duration, "services.activities.socialize" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle,
                               ctx.current_runtime_generation(),
                               ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<Character> character_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *character );
    if( !character_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    npc *partner = resolve_exact_npc(
                       partner_handle,
                       ctx.current_runtime_generation(),
                       ctx.current_world_generation(), error );
    if( partner == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( character->script_actor_kind() != "avatar" ) {
        return make_game_error_result( state, {
            "wrong_target",
            "Native socializing currently requires the avatar as the acting character"
        } );
    }
    const character_id partner_id = partner->getID();
    character->assign_activity(
        socialize_activity_actor(
            native_duration, partner_id ) );
    error.reset();
    character = resolve_exact_character(
                    character_handle, ctx.current_runtime_generation(),
                    ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( character->mind().activity );
    sol::table value = state.create_table();
    value["partner_id"] = partner_id.get_value();
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_read(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &character_handle,
    const game_handle &book_handle,
    const script_time_duration &duration,
    const sol::optional<game_handle> &ereader_handle,
    const sol::optional<bool> &continuous,
    const sol::optional<game_handle> &learner_handle )
{
    ctx.require_write();
    const time_duration native_duration =
        checked_activity_duration(
            duration, "services.activities.read" );
    sol::state_view state( lua );
    const game_handle_runtime runtime =
        ctx.current_runtime_generation();
    const std::size_t world = ctx.current_world_generation();
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime,
                               world, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<Character> character_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *character );
    if( !character_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    std::optional<item_location> book =
        resolve_owned_item_location(
            *character, character_handle, book_handle,
            runtime, world, error );
    if( !book ) {
        return make_game_error_result( state, *error );
    }
    if( !( **book ).is_book() ) {
        return make_game_error_result( state, {
            "wrong_item", "The referenced item is not a readable book"
        } );
    }
    item_location ereader;
    if( ereader_handle ) {
        std::optional<item_location> resolved_ereader =
            resolve_owned_item_location(
                *character, character_handle, *ereader_handle,
                runtime, world, error );
        if( !resolved_ereader ) {
            return make_game_error_result( state, *error );
        }
        ereader = *resolved_ereader;
    }
    int learner_id = -1;
    if( learner_handle ) {
        Character *learner = resolve_exact_character(
                                 *learner_handle, runtime,
                                 world, error );
        if( learner == nullptr ) {
            return make_game_error_result( state, *error );
        }
        learner_id = learner->getID().get_value();
    }
    item_location native_book = *book;
    const std::int64_t book_uid = ( **book ).uid().get_value();
    character->assign_activity(
        read_activity_actor(
            native_duration, native_book, ereader,
            continuous.value_or( false ), learner_id ) );
    error.reset();
    character = resolve_exact_character(
                    character_handle, ctx.current_runtime_generation(),
                    ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( character->mind().activity );
    sol::table value = state.create_table();
    value["book_uid"] = book_uid;
    value["continuous"] = continuous.value_or( false );
    value["learner_id"] = learner_id;
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table handle_drop_item(
    const activity_api_context &ctx,
    sol::this_state lua,
    const game_handle &character_handle,
    const game_handle &item_handle,
    const std::int64_t quantity,
    const sol::optional<script_tripoint_coord> &placement,
    const sol::optional<bool> &force_ground )
{
    ctx.require_write();
    if( quantity <= 0 ||
        quantity > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.activities.drop_item quantity is outside native bounds" );
    }
    sol::state_view state( lua );
    if( !placement ) {
        return make_game_error_result( state, {
            "missing_placement",
            "services.activities.drop_item requires an explicit relative map-square placement"
        } );
    }
    if( placement->native_origin() != coords::origin::relative ||
        placement->native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            "services.activities.drop_item placement must be a relative map-square Tripoint" );
    }
    const tripoint_rel_ms native_placement = tripoint_rel_ms(
            placement->to_native() );
    const game_handle_runtime runtime =
        ctx.current_runtime_generation();
    const std::size_t world = ctx.current_world_generation();
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime,
                               world, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const shared_ptr_fast<Character> character_lifetime =
        retain_activity_target(
            ctx.current_runtime_generation().world_runtime(), *character );
    if( !character_lifetime ) {
        return make_game_error_result( state, {
            "inactive_character",
            "The activity target is not owned by the active game"
        } );
    }
    std::optional<item_location> location =
        resolve_owned_item_location(
            *character, character_handle, item_handle,
            runtime, world, error );
    if( !location ) {
        return make_game_error_result( state, *error );
    }
    if( quantity > ( **location ).count() ) {
        return make_game_error_result( state, {
            "insufficient_quantity",
            "The requested drop quantity exceeds the item count"
        } );
    }
    const std::int64_t item_uid = ( **location ).uid().get_value();
    retire_item_handle_identity( **location );
    const std::vector<drop_or_stash_item_info> items = {
        drop_or_stash_item_info(
            *location, static_cast<int>( quantity ) )
    };
    character->assign_activity(
        drop_activity_actor(
            items, native_placement,
            force_ground.value_or( false ) ) );
    error.reset();
    character = resolve_exact_character(
                    character_handle, ctx.current_runtime_generation(),
                    ctx.current_world_generation(), error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const activity_snapshot_data activity =
        capture_activity_snapshot( character->mind().activity );
    sol::table value = state.create_table();
    value["quantity"] = quantity;
    value["item_uid"] = item_uid;
    value["input_handle_retired"] = true;
    value["activity"] = activity_snapshot( state, activity );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace

void install_activity_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback,
    activity_pickup_selector pickup_selector )
{
    sol::state_view lua( services.lua_state() );
    sol::table activities = lua.create_table();
    if( !pickup_selector ) {
        pickup_selector = default_activity_pickup_selector;
    }

    const activity_api_context ctx{
        current_runtime_generation, current_world_generation,
        require_read, require_write
    };

    activities.set_function( "snapshot", [ctx]( sol::this_state s, const game_handle & h ) {
        return handle_activity_snapshot( ctx, s, h );
    } );
    activities.set_function( "assign_timed", [ctx]( sol::this_state s, const game_handle & h,
    const script_game_id & id, const script_time_duration & d, const sol::optional<sol::table> &o ) {
        return handle_assign_timed( ctx, s, h, id, d, o );
    } );
    activities.set_function( "assign_npc_job", [ctx]( sol::this_state s, const game_handle & h,
    const std::string & job ) {
        return handle_assign_npc_job( ctx, s, h, job );
    } );
    activities.set_function( "dismount", [ctx]( sol::this_state s, const game_handle & h ) {
        return handle_dismount( ctx, s, h );
    } );
    activities.set_function( "drop_nonfavorite_items", [ctx]( sol::this_state s, const game_handle & h ) {
        return handle_drop_nonfavorite_items( ctx, s, h );
    } );
    activities.set_function( "revert_npc_job", [ctx]( sol::this_state s, const game_handle & h ) {
        return handle_revert_npc_job( ctx, s, h );
    } );
    activities.set_function( "socialize", [ctx]( sol::this_state s, const game_handle & ch,
    const game_handle & ph, const script_time_duration & d ) {
        return handle_socialize( ctx, s, ch, ph, d );
    } );
    activities.set_function( "read", [ctx]( sol::this_state s, const game_handle & ch,
    const game_handle & bh, const script_time_duration & d,
    const sol::optional<game_handle> &eh, const sol::optional<bool> &cont,
    const sol::optional<game_handle> &lh ) {
        return handle_read( ctx, s, ch, bh, d, eh, cont, lh );
    } );
    activities.set_function( "drop_item", [ctx]( sol::this_state s, const game_handle & ch,
    const game_handle & ih, const std::int64_t qty,
    const sol::optional<script_tripoint_coord> &p, const sol::optional<bool> &fg ) {
        return handle_drop_item( ctx, s, ch, ih, qty, p, fg );
    } );

    install_activity_api_extended(
        activities, current_runtime_generation, current_world_generation,
        require_read, require_write, has_active_callback, pickup_selector );
    services["activities"] = std::move( activities );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
