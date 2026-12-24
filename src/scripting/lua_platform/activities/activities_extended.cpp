#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_activities.h"

#include "activities/activity_actor.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_uid.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/items/visitable.h"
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

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/activity_type.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/npc/npctalk.h"
#include "activities/player_activity.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "scripting/lua_platform/activities/activities_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

namespace cata::lua_platform::activities_detail
{

namespace
{

Character *resolve_retained_character(
    const game_handle &handle, const game_handle_runtime &rt, const std::size_t world,
    shared_ptr_fast<Character> &lifetime, std::optional<game_handle_error> &error )
{
    Character *ch = resolve_exact_character( handle, rt, world, error );
    if( ch == nullptr ) {
        return nullptr;
    }
    lifetime = retain_activity_target( rt.world_runtime(), *ch );
    if( !lifetime ) {
        error = game_handle_error{
            "inactive_character", "The activity target is not owned by the active game"
        };
        return nullptr;
    }
    return ch;
}

item *resolve_map_pickup_item(
    const game_handle &item_handle, const std::int64_t quantity,
    const game_handle_runtime &runtime, const std::size_t world,
    map *&out_map, tripoint_abs_ms &out_absolute, std::optional<game_handle_error> &error )
{
    const native_handle_result<item> resolved =
        item_handle.resolve_item( runtime, world );
    if( !resolved ) {
        error = *resolved.error;
        return nullptr;
    }
    const game_handle_locator &locator = item_handle.locator();
    if( locator.scope != "map" || !locator.path.empty() ) {
        error = game_handle_error{
            "wrong_location",
            "services.activities.pickup_item requires a top-level map item handle"
        };
        return nullptr;
    }
    ccb::sim::WorldRuntime *const rt = runtime.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        error = game_handle_error{ "unavailable", "No active game map is available" };
        return nullptr;
    }
    map &here = rt->current_map();
    const tripoint_abs_ms absolute( locator.x, locator.y, locator.z );
    if( !here.inbounds( absolute ) ) {
        error = game_handle_error{ "out_of_bounds", "The pickup item is outside the active map" };
        return nullptr;
    }
    map_stack stack = here.i_at( here.get_bub( absolute ) );
    const auto found = std::find_if( stack.begin(), stack.end(), [&resolved]( item & candidate ) {
        return &candidate == resolved.value;
    } );
    if( found == stack.end() ) {
        error = game_handle_error{
            "wrong_location", "The referenced item is no longer at its map position"
        };
        return nullptr;
    }
    const std::int64_t available = found->count_by_charges() ? found->charges : 1;
    if( quantity > available || ( !found->count_by_charges() && quantity != 1 ) ) {
        error = game_handle_error{
            "insufficient_quantity", "The requested pickup quantity is unavailable"
        };
        return nullptr;
    }
    out_map = &here;
    out_absolute = absolute;
    return &*found;
}

void install_pickup_item_api(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    activities.set_function(
        "pickup_item",
        [require_write, current_runtime_generation, current_world_generation](
            sol::this_state lua, const game_handle & character_handle,
            const game_handle & item_handle, const std::int64_t quantity,
    const sol::optional<bool> &autopickup ) {
        require_write();
        if( quantity <= 0 || quantity > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.activities.pickup_item quantity is outside native bounds" );
        }
        sol::state_view state( lua );
        const game_handle_runtime runtime = current_runtime_generation();
        const std::size_t world = current_world_generation();
        std::optional<game_handle_error> error;
        shared_ptr_fast<Character> character_lifetime;
        Character *character = resolve_retained_character(
                                   character_handle, runtime, world, character_lifetime, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        map *here = nullptr;
        tripoint_abs_ms absolute;
        item *found = resolve_map_pickup_item(
                          item_handle, quantity, runtime, world, here, absolute, error );
        if( found == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const std::vector<item_location> targets = { item_location( map_cursor( *here, absolute ), found ) };
        const std::vector<int> quantities = { static_cast<int>( quantity ) };
        const std::int64_t item_uid = found->uid().get_value();
        retire_item_handle_identity( *found );
        character->assign_activity( pickup_activity_actor(
                                        targets, quantities, character->pos_bub(),
                                        autopickup.value_or( false ) ) );
        error.reset();
        character = resolve_exact_character( character_handle, current_runtime_generation(),
                                             current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        sol::table value = state.create_table();
        value["quantity"] = quantity;
        value["item_uid"] = item_uid;
        value["input_handle_retired"] = true;
        value["activity"] = activity_snapshot( state,
                                               capture_activity_snapshot( character->mind().activity ) );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );
}

void install_pickup_at_api(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback,
    const activity_pickup_selector &pickup_selector )
{
    activities.set_function( "pickup_at",
                             [require_write, has_active_callback, pickup_selector, current_runtime_generation,
                                             current_world_generation]( sol::this_state lua, const game_handle & character_handle,
    const script_tripoint_coord & target, const sol::optional<sol::table> &requested_options ) {
        constexpr std::string_view api_name = "services.activities.pickup_at";
        require_write();
        require_active_callback( has_active_callback, api_name );
        const pickup_at_options options = read_pickup_at_options( requested_options );
        if( target.native_origin() != coords::origin::abs ||
            target.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.activities.pickup_at target must be an absolute map-square Tripoint" );
        }
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        shared_ptr_fast<Character> character_lifetime;
        Character *character = resolve_retained_character(
                                   character_handle, current_runtime_generation(),
                                   current_world_generation(), character_lifetime, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const tripoint_abs_ms target_abs( target.to_native() );
        ccb::sim::WorldRuntime *const rt =
            character->world() != nullptr ? character->world() :
            current_runtime_generation().world_runtime();
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            return make_game_error_result( state, {
                "unavailable", "No active game map is available"
            } );
        }
        map &here = rt->current_map();
        const tripoint_bub_ms target_local = here.get_bub( target_abs );
        Pickup::pick_info info( options.extra_moves_per_item, options.max_volume, options.max_mass );
        const drop_locations selected = pickup_selector( { target_local }, info );
        if( !selected.empty() ) {
            character->pick_up( selected );
        }
        error.reset();
        character = resolve_exact_character( character_handle, current_runtime_generation(),
                                             current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        sol::table value = state.create_table();
        value["scheduled"] = !selected.empty();
        value["selected_count"] = static_cast<std::int64_t>( selected.size() );
        value["activity"] = activity_snapshot( state,
                                               capture_activity_snapshot( character->mind().activity ) );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );
}

std::optional<game_handle_error> collect_training_participants(
    const sol::table &trainee_handles,
    const std::size_t participant_count,
    const character_id &teacher_id,
    const game_handle_runtime &runtime,
    const std::size_t world,
    std::vector<game_handle> &trainee_handles_native,
    std::vector<character_id> &trainee_ids )
{
    std::set<character_id> unique_ids;
    trainee_handles_native.reserve( participant_count );
    trainee_ids.reserve( participant_count );
    std::optional<game_handle_error> error;
    for( std::size_t index = 1; index <= participant_count; ++index ) {
        const sol::object value =
            trainee_handles.raw_get<sol::object>( index );
        if( !value.is<game_handle>() ) {
            throw std::invalid_argument(
                "services.activities.start_training trainees must be a dense GameHandle array" );
        }
        const game_handle &trainee_handle = value.as<game_handle>();
        Character *trainee = resolve_exact_character(
                                 trainee_handle, runtime, world, error );
        if( trainee == nullptr ) {
            return error;
        }
        const character_id trainee_id = trainee->getID();
        if( trainee_id == teacher_id ||
            !unique_ids.insert( trainee_id ).second ) {
            throw std::invalid_argument(
                "services.activities.start_training trainees must be unique and exclude the teacher" );
        }
        trainee_handles_native.push_back( trainee_handle );
        trainee_ids.push_back( trainee_id );
    }
    return std::nullopt;
}

std::optional<game_handle_error> assign_training_to_trainees(
    const game_handle &teacher_handle,
    const character_id &teacher_id,
    const std::uint64_t teaching_identity,
    const std::vector<game_handle> &trainee_handles_native,
    const time_duration &native_duration,
    const talk_function::teach_domain subject,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation )
{
    std::optional<game_handle_error> error;
    for( const game_handle &trainee_handle : trainee_handles_native ) {
        error.reset();
        Character *teacher = resolve_exact_character(
                                 teacher_handle, current_runtime_generation(),
                                 current_world_generation(), error );
        if( teacher == nullptr ) {
            return error;
        }
        if( !teacher->mind().activity ||
            teacher->mind().activity.identity_generation() != teaching_identity ) {
            return game_handle_error{
                "assignment_rejected",
                "A synchronous activity callback replaced the teaching activity"
            };
        }
        error.reset();
        Character *trainee = resolve_exact_character(
                                 trainee_handle, current_runtime_generation(),
                                 current_world_generation(), error );
        if( trainee == nullptr ) {
            return error;
        }
        const shared_ptr_fast<Character> trainee_lifetime =
            retain_activity_target( current_runtime_generation().world_runtime(), *trainee );
        if( !trainee_lifetime ) {
            return game_handle_error{
                "inactive_character",
                "The activity target is not owned by the active game"
            };
        }
        trainee->assign_activity(
            training_activity_actor( native_duration, subject, teacher_id ) );
    }
    return std::nullopt;
}

sol::table finalize_training_result(
    sol::state_view state,
    const game_handle &teacher_handle,
    const std::uint64_t teaching_identity,
    const std::vector<game_handle> &trainee_handles_native,
    const script_game_id &subject_id,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation )
{
    std::optional<game_handle_error> error;
    std::vector<character_activity_snapshot_data> trainee_snapshots;
    trainee_snapshots.reserve( trainee_handles_native.size() );
    for( const game_handle &trainee_handle : trainee_handles_native ) {
        error.reset();
        Character *trainee = resolve_exact_character(
                                 trainee_handle, current_runtime_generation(),
                                 current_world_generation(), error );
        if( trainee == nullptr ) {
            return make_game_error_result( state, *error );
        }
        trainee_snapshots.push_back(
            capture_character_activity_snapshot( *trainee ) );
    }
    error.reset();
    Character *teacher = resolve_exact_character(
                             teacher_handle, current_runtime_generation(),
                             current_world_generation(), error );
    if( teacher == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !teacher->mind().activity ||
        teacher->mind().activity.identity_generation() != teaching_identity ) {
        return make_game_error_result( state, {
            "assignment_rejected",
            "A synchronous activity callback replaced the teaching activity"
        } );
    }
    const character_activity_snapshot_data teacher_snapshot =
        capture_character_activity_snapshot( *teacher );
    sol::table trainee_states = state.create_table(
                                    static_cast<int>( trainee_snapshots.size() ), 0 );
    for( std::size_t index = 0; index < trainee_snapshots.size(); ++index ) {
        trainee_states[index + 1] =
            character_activity_snapshot( state, trainee_snapshots[index] );
    }
    sol::table value = state.create_table();
    value["subject"] = subject_id;
    value["teacher"] = character_activity_snapshot( state, teacher_snapshot );
    value["trainees"] = std::move( trainee_states );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void install_start_training_api(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    activities.set_function(
        "start_training",
        [require_write, current_runtime_generation,
                        current_world_generation](
            sol::this_state lua,
            const game_handle & teacher_handle,
            const sol::table & trainee_handles,
            const script_game_id & subject_id,
    const script_time_duration & duration ) {
        require_write();
        const std::size_t participant_count = trainee_handles.size();
        if( participant_count == 0 ||
            participant_count > maximum_training_participants ) {
            throw std::invalid_argument(
                "services.activities.start_training requires 1..64 trainees" );
        }
        const time_duration native_duration =
            checked_activity_duration(
                duration, "services.activities.start_training" );
        const talk_function::teach_domain subject =
            checked_teach_domain( subject_id );
        sol::state_view state( lua );
        const game_handle_runtime runtime = current_runtime_generation();
        const std::size_t world = current_world_generation();
        std::optional<game_handle_error> error;
        Character *teacher = resolve_exact_character(
                                 teacher_handle, runtime, world, error );
        if( teacher == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const shared_ptr_fast<Character> teacher_lifetime =
            retain_activity_target( runtime.world_runtime(), *teacher );
        if( !teacher_lifetime ) {
            return make_game_error_result( state, {
                "inactive_character",
                "The activity target is not owned by the active game"
            } );
        }
        const character_id teacher_id = teacher->getID();
        std::vector<game_handle> trainee_handles_native;
        std::vector<character_id> trainee_ids;
        if( const std::optional<game_handle_error> collect_error =
                collect_training_participants(
                    trainee_handles, participant_count, teacher_id,
                    runtime, world, trainee_handles_native, trainee_ids ) ) {
            return make_game_error_result( state, *collect_error );
        }
        error.reset();
        teacher = resolve_exact_character(
                      teacher_handle, current_runtime_generation(),
                      current_world_generation(), error );
        if( teacher == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const training_activity_actor teaching_assignment(
            native_duration, subject, trainee_ids );
        teacher->assign_activity( teaching_assignment );
        error.reset();
        teacher = resolve_exact_character(
                      teacher_handle, current_runtime_generation(),
                      current_world_generation(), error );
        if( teacher == nullptr ) {
            return make_game_error_result( state, *error );
        }
        if( !teacher->mind().activity || !teacher->mind().activity.actor ||
            !teacher->mind().activity.actor->matches_training_assignment( teaching_assignment ) ) {
            return make_game_error_result( state, {
                "assignment_rejected",
                "A synchronous activity callback replaced the teaching activity"
            } );
        }
        const std::uint64_t teaching_identity = teacher->mind().activity.identity_generation();
        if( const std::optional<game_handle_error> assign_error =
                assign_training_to_trainees(
                    teacher_handle, teacher_id, teaching_identity,
                    trainee_handles_native, native_duration, subject,
                    current_runtime_generation, current_world_generation ) ) {
            return make_game_error_result( state, *assign_error );
        }
        return finalize_training_result(
                   state, teacher_handle, teaching_identity,
                   trainee_handles_native, subject_id,
                   current_runtime_generation, current_world_generation );
    } );
}

void install_wait_and_practice_apis(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    activities.set_function(
        "wait_for_npc",
        [require_write, current_runtime_generation,
                        current_world_generation](
            sol::this_state lua,
            const game_handle & character_handle,
            const game_handle & npc_handle,
    const script_time_duration & duration ) {
        require_write();
        const time_duration native_duration =
            checked_activity_duration(
                duration, "services.activities.wait_for_npc" );
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const shared_ptr_fast<Character> character_lifetime =
            retain_activity_target( current_runtime_generation().world_runtime(), *character );
        if( !character_lifetime ) {
            return make_game_error_result( state, {
                "inactive_character",
                "The activity target is not owned by the active game"
            } );
        }
        npc *waited_for = resolve_exact_npc(
                              npc_handle,
                              current_runtime_generation(),
                              current_world_generation(), error );
        if( waited_for == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const int npc_id = waited_for->getID().get_value();
        const std::string npc_name = waited_for->get_name();
        character->assign_activity(
            wait_npc_activity_actor( native_duration, npc_name ) );
        error.reset();
        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const activity_snapshot_data activity =
            capture_activity_snapshot( character->mind().activity );
        sol::table value = state.create_table();
        value["npc_id"] = npc_id;
        value["activity"] = activity_snapshot( state, activity );
        return make_game_value_result(
                   state, sol::make_object(
                       state, std::move( value ) ) );
    } );

    activities.set_function(
        "target_practice",
        [require_write, current_runtime_generation,
                        current_world_generation](
            sol::this_state lua,
    const game_handle & character_handle ) {
        require_write();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle,
                                   current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const shared_ptr_fast<Character> character_lifetime =
            retain_activity_target( current_runtime_generation().world_runtime(), *character );
        if( !character_lifetime ) {
            return make_game_error_result( state, {
                "inactive_character",
                "The activity target is not owned by the active game"
            } );
        }
        character->assign_activity(
            target_practice_activity_actor() );
        error.reset();
        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const activity_snapshot_data activity =
            capture_activity_snapshot( character->mind().activity );
        return make_game_value_result(
                   state, sol::make_object(
                       state, activity_snapshot( state, activity ) ) );
    } );
}

void install_suspend_and_resume_apis(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    activities.set_function( "suspend",
                             [require_write, current_runtime_generation, current_world_generation](
    sol::this_state lua, const game_handle & character_handle ) {
        require_write();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        shared_ptr_fast<Character> lifetime;
        Character *character = resolve_retained_character(
                                   character_handle, current_runtime_generation(),
                                   current_world_generation(), lifetime, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        if( !character->mind().activity ) {
            return make_game_error_result( state, { "no_activity", "The character has no active activity" } );
        }
        if( !character->mind().activity.can_resume() ) {
            return make_game_error_result( state, { "not_resumable", "The active activity cannot be suspended" } );
        }
        const activity_id suspended_id = character->mind().activity.id();
        character->cancel_activity();
        error.reset();
        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const character_activity_snapshot_data snapshot =
            capture_character_activity_snapshot( *character );
        sol::table value = state.create_table();
        value["suspended"] = script_game_id( "activity", suspended_id.str() );
        value["state"] = character_activity_snapshot( state, snapshot );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );

    activities.set_function( "resume",
                             [require_write, current_runtime_generation, current_world_generation](
    sol::this_state lua, const game_handle & character_handle ) {
        require_write();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle, current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        if( character->mind().activity ) {
            return make_game_error_result( state, {
                "activity_active", "The current activity must finish or be suspended before resuming another"
            } );
        }
        if( character->mind().backlog.empty() ) {
            return make_game_error_result( state, { "empty_backlog", "The character has no suspended activity" } );
        }
        character->mind().backlog.front().auto_resume = true;
        ccb::domains::character::resume_backlog_activity( *character );
        error.reset();
        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const bool resumed = static_cast<bool>( character->mind().activity );
        const character_activity_snapshot_data snapshot =
            capture_character_activity_snapshot( *character );
        sol::table value = state.create_table();
        value["resumed"] = resumed;
        value["state"] = character_activity_snapshot( state, snapshot );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );
}

void install_backlog_and_cancel_apis(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write )
{
    activities.set_function( "clear_backlog",
                             [require_write, current_runtime_generation, current_world_generation](
    sol::this_state lua, const game_handle & character_handle ) {
        require_write();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        Character *character = resolve_exact_character(
                                   character_handle, current_runtime_generation(),
                                   current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const std::size_t removed = character->mind().backlog.size();
        character->mind().backlog.clear();
        const character_activity_snapshot_data snapshot =
            capture_character_activity_snapshot( *character );
        sol::table value = state.create_table();
        value["removed"] = removed;
        value["state"] = character_activity_snapshot( state, snapshot );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );

    activities.set_function( "cancel",
                             [require_write, current_runtime_generation, current_world_generation](
    sol::this_state lua, const game_handle & character_handle ) {
        require_write();
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        shared_ptr_fast<Character> lifetime;
        Character *character = resolve_retained_character(
                                   character_handle, current_runtime_generation(),
                                   current_world_generation(), lifetime, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const bool had_activity = static_cast<bool>( character->mind().activity );
        const std::size_t backlog_size_before = character->mind().backlog.size();
        const bool backlog_auto_resume_before = !character->mind().backlog.empty() &&
                                                character->mind().backlog.front().auto_resume;
        character->cancel_activity();
        error.reset();
        character = resolve_exact_character(
                        character_handle, current_runtime_generation(),
                        current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const bool backlog_auto_resume_after = !character->mind().backlog.empty() &&
                                               character->mind().backlog.front().auto_resume;
        const bool changed = had_activity || backlog_size_before != character->mind().backlog.size() ||
                             ( backlog_auto_resume_before && !backlog_auto_resume_after );
        const character_activity_snapshot_data snapshot =
            capture_character_activity_snapshot( *character );
        sol::table value = state.create_table();
        value["changed"] = changed;
        value["activity"] = character_activity_snapshot( state, snapshot );
        return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
    } );
}

void install_interruption_apis(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<void()> &require_write )
{
    activities.set_function(
        "offer_interruption",
    [current_runtime_generation, require_write]( const std::string & reason ) {
        require_write();
        if( reason.size() > maximum_interruption_message_bytes ||
            reason.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.activities.offer_interruption reason exceeds its native string limit" );
        }
        ccb::sim::WorldRuntime *const rt = current_runtime_generation().world_runtime();
        if( rt == nullptr || rt->sim_ops() == nullptr ) {
            throw std::runtime_error( "services.activities.offer_interruption requires an active game" );
        }
        return rt->sim_ops()->cancel_activity_or_ignore_query(
                   static_cast<int>( distraction_type::eoc ), reason );
    } );
    activities.set_function(
        "offer_portal_storm_interruption",
    [current_runtime_generation, require_write]( const std::string & message ) {
        require_write();
        if( message.empty() || message.size() > maximum_interruption_message_bytes ||
            message.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.activities.offer_portal_storm_interruption message exceeds its native string limit" );
        }
        ccb::sim::WorldRuntime *const rt = current_runtime_generation().world_runtime();
        if( rt == nullptr || rt->sim_ops() == nullptr ) {
            throw std::runtime_error(
                "services.activities.offer_portal_storm_interruption requires an active game" );
        }
        return rt->sim_ops()->portal_storm_query(
                   static_cast<int>( distraction_type::portal_storm_popup ), message );
    } );
}

} // namespace

void install_activity_api_extended(
    sol::table &activities,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback,
    const activity_pickup_selector &pickup_selector )
{
    static_cast<void>( require_read );
    install_pickup_item_api( activities, current_runtime_generation, current_world_generation,
                             require_write );
    install_pickup_at_api( activities, current_runtime_generation, current_world_generation,
                           require_write, has_active_callback, pickup_selector );
    install_start_training_api( activities, current_runtime_generation, current_world_generation,
                                require_write );
    install_wait_and_practice_apis( activities, current_runtime_generation, current_world_generation,
                                    require_write );
    install_suspend_and_resume_apis( activities, current_runtime_generation, current_world_generation,
                                     require_write );
    install_backlog_and_cancel_apis( activities, current_runtime_generation, current_world_generation,
                                     require_write );
    install_interruption_apis( activities, current_runtime_generation, require_write );
}
} // namespace cata::lua_platform::activities_detail
#endif // CATA_ENABLE_LUA_PLATFORM
