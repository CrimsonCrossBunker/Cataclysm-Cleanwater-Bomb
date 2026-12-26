#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_activities_helpers.h"

#include <memory>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_uid.h"
#include "domains/npc/npc.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform
{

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

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
