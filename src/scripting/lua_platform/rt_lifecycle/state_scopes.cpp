#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_values.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_character_tasks.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/path_info.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include <cctype>
#include <cstddef>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <system_error>
#include <unordered_map>
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/rt_lifecycle/rt_lifecycle_internal.h"

namespace cata::lua_platform::rt_lifecycle_detail
{
cata_path character_state_path( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return cata_path{};
    }
    return PATH_INFO::player_base_save_path( world ) + ".lua_platform.json";
}

std::optional<cata_path> world_state_path( const ccb::sim::WorldRuntime *world )
{
    WORLD *cur_world = world ? world->current_world() : nullptr;
    if( cur_world == nullptr && world != nullptr && world->worlds() != nullptr ) {
        cur_world = world->worlds()->current_world;
    }
    if( cur_world == nullptr ) {
        return std::nullopt;
    }
    return cur_world->folder_path() / "lua_platform_world.json";
}

void clear_scope( const std::string &scope )
{
    orphan_records( scope ).clear();
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner ) {
            continue;
        }
        if( scope == "character" ) {
            owner->character_state.clear();
            owner->next_character_task_id = 1;
        } else {
            owner->world_state.clear();
            owner->next_world_task_id = 1;
        }
        owner->tasks.erase( std::remove_if( owner->tasks.begin(), owner->tasks.end(),
        [&scope]( const persistent_task & task ) {
            return task.owner == scope;
        } ), owner->tasks.end() );
    }
}

namespace
{

struct actor_uid_field_spec {
    const char *uid_key;
    const char *hint_scope_key;
    const char *hint_x_key;
    const char *hint_y_key;
    const char *hint_z_key;
    const char *pending_key;
    const char *non_positive_error;
    const char *multiple_actors_error;
    const char *incomplete_hint_error;
    const char *invalid_scope_error;
    const char *orphan_metadata_error;
};

void read_task_actor_uid_block(
    const JsonObject &task_json, const actor_uid_field_spec &spec,
    const bool has_prior_actor,
    std::optional<std::int64_t> &uid_out,
    std::optional<cata::lua_platform::game_handle_locator> &hint_out,
    bool &pending_out )
{
    if( task_json.has_member( spec.uid_key ) ) {
        const std::int64_t stored_uid = task_json.get_int64( spec.uid_key );
        if( stored_uid <= 0 ) {
            throw std::runtime_error( spec.non_positive_error );
        }
        if( has_prior_actor ) {
            throw std::runtime_error( spec.multiple_actors_error );
        }
        uid_out = stored_uid;
        const bool has_scope = task_json.has_member( spec.hint_scope_key );
        const bool has_x = task_json.has_member( spec.hint_x_key );
        const bool has_y = task_json.has_member( spec.hint_y_key );
        const bool has_z = task_json.has_member( spec.hint_z_key );
        if( has_scope || has_x || has_y || has_z ) {
            if( !has_scope || !has_x || !has_y || !has_z ) {
                throw std::runtime_error( spec.incomplete_hint_error );
            }
            cata::lua_platform::game_handle_locator hint;
            hint.scope = task_json.get_string( spec.hint_scope_key );
            if( hint.scope.size() > 64 ||
                hint.scope.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( spec.invalid_scope_error );
            }
            hint.stable_id = stored_uid;
            hint.x = task_json.get_int( spec.hint_x_key );
            hint.y = task_json.get_int( spec.hint_y_key );
            hint.z = task_json.get_int( spec.hint_z_key );
            hint_out = std::move( hint );
        }
        pending_out = task_json.has_member( spec.pending_key ) &&
                      task_json.get_bool( spec.pending_key );
    } else if( task_json.has_member( spec.pending_key ) ||
               task_json.has_member( spec.hint_scope_key ) ||
               task_json.has_member( spec.hint_x_key ) ||
               task_json.has_member( spec.hint_y_key ) ||
               task_json.has_member( spec.hint_z_key ) ) {
        throw std::runtime_error( spec.orphan_metadata_error );
    }
}

void load_task_actors( const JsonObject &task_json, persistent_task &task )
{
    if( task_json.has_member( "state_character_id" ) ) {
        const std::int64_t id = task_json.get_int64( "state_character_id" );
        if( id <= 0 || id > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "Platform task state character id is invalid" );
        }
        task.state_character_id = character_id( static_cast<int>( id ) );
    }
    if( task_json.has_member( "actor_character_id" ) ) {
        const std::int64_t stored_actor_id = task_json.get_int64( "actor_character_id" );
        if( stored_actor_id <= 0 ||
            stored_actor_id > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "Platform task actor character id is outside the native range" );
        }
        task.actor_character_id = character_id( static_cast<int>( stored_actor_id ) );
    }
    static constexpr actor_uid_field_spec item_spec{
        "actor_item_uid", "actor_item_hint_scope", "actor_item_hint_x",
        "actor_item_hint_y", "actor_item_hint_z", "actor_item_pending",
        "Platform task actor item uid must be positive",
        "Platform task cannot have Character and Item actors together",
        "Platform task actor item hint is incomplete",
        "Platform task actor item hint scope is invalid",
        "Platform task item metadata requires actor_item_uid"
    };
    read_task_actor_uid_block(
        task_json, item_spec, static_cast<bool>( task.actor_character_id ),
        task.actor_item_uid, task.actor_item_hint, task.actor_item_pending );

    static constexpr actor_uid_field_spec monster_spec{
        "actor_monster_uid", "actor_monster_hint_scope", "actor_monster_hint_x",
        "actor_monster_hint_y", "actor_monster_hint_z", "actor_monster_pending",
        "Platform task actor Monster uid must be positive",
        "Platform task cannot have multiple actor identities",
        "Platform task actor Monster hint is incomplete",
        "Platform task actor Monster hint scope is invalid",
        "Platform task Monster metadata requires actor_monster_uid"
    };
    read_task_actor_uid_block(
        task_json, monster_spec,
        static_cast<bool>( task.actor_character_id ) || static_cast<bool>( task.actor_item_uid ),
        task.actor_monster_uid, task.actor_monster_hint, task.actor_monster_pending );

    static constexpr actor_uid_field_spec vehicle_spec{
        "actor_vehicle_uid", "actor_vehicle_hint_scope", "actor_vehicle_hint_x",
        "actor_vehicle_hint_y", "actor_vehicle_hint_z", "actor_vehicle_pending",
        "Platform task actor Vehicle uid must be positive",
        "Platform task cannot have multiple actor identities",
        "Platform task actor Vehicle hint is incomplete",
        "Platform task actor Vehicle hint scope is invalid",
        "Platform task Vehicle metadata requires actor_vehicle_uid"
    };
    read_task_actor_uid_block(
        task_json, vehicle_spec,
        static_cast<bool>( task.actor_character_id ) || static_cast<bool>( task.actor_item_uid ) ||
        static_cast<bool>( task.actor_monster_uid ),
        task.actor_vehicle_uid, task.actor_vehicle_hint, task.actor_vehicle_pending );
}

void load_task_participants( const JsonObject &task_json, persistent_task &task )
{
    if( !task_json.has_member( "participants" ) ) {
        return;
    }
    const JsonArray stored_participants = task_json.get_array( "participants" );
    if( stored_participants.size() > maximum_task_participants ) {
        throw std::runtime_error( "Platform task exceeds the participant limit" );
    }
    std::set<std::string> roles;
    for( const JsonObject participant_json : stored_participants ) {
        persistent_task_participant participant;
        participant.role = participant_json.get_string( "role" );
        if( !valid_persistent_task_participant_role( participant.role ) ||
            !roles.insert( participant.role ).second ) {
            throw std::runtime_error( "Platform task participant role is invalid or repeated" );
        }
        const std::optional<persistent_task_participant_kind> kind =
            persistent_task_participant_kind_from_string( participant_json.get_string( "kind" ) );
        if( !kind ) {
            throw std::runtime_error( "Platform task participant kind is invalid" );
        }
        participant.kind = *kind;
        participant.stable_id = participant_json.get_int64( "stable_id" );
        if( participant.stable_id <= 0 ||
            ( participant.kind == persistent_task_participant_kind::character &&
              participant.stable_id > std::numeric_limits<int>::max() ) ) {
            throw std::runtime_error(
                "Platform task participant stable id is outside the native range" );
        }
        participant.hint.scope = participant_json.get_string( "hint_scope" );
        if( participant.hint.scope.size() > 64 ||
            participant.hint.scope.find( '\0' ) != std::string::npos ) {
            throw std::runtime_error( "Platform task participant hint scope is invalid" );
        }
        participant.hint.stable_id = participant.stable_id;
        participant.hint.x = participant_json.get_int( "hint_x" );
        participant.hint.y = participant_json.get_int( "hint_y" );
        participant.hint.z = participant_json.get_int( "hint_z" );
        participant.pending =
            participant_json.has_member( "pending" ) &&
            participant_json.get_bool( "pending" );
        task.participants.push_back( std::move( participant ) );
        participant_json.allow_omitted_members();
    }
    std::sort( task.participants.begin(), task.participants.end(),
               []( const persistent_task_participant & lhs,
    const persistent_task_participant & rhs ) {
        // Participant roles are stable protocol keys, not display text.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs.role < rhs.role;
    } );
}

persistent_task load_persistent_task(
    const JsonObject &task_json, const std::string &scope,
    const std::string &mod_name, const bool has_last_task_id,
    persistent_scope_record &record,
    std::set<std::uint64_t> &stored_task_ids,
    std::string &context,
    const ccb::sim::WorldRuntime *world )
{
    persistent_task task;
    const std::int64_t stored_id = task_json.get_int64( "id" );
    context += ", id=" + std::to_string( stored_id );
    if( stored_id <= 0 ) {
        throw std::runtime_error( "Platform task id must be positive" );
    }
    task.id = static_cast<std::uint64_t>( stored_id );
    if( has_last_task_id && task.id > record.last_task_id ) {
        throw std::runtime_error( "Platform task id exceeds its saved counter" );
    }
    record.last_task_id = std::max( record.last_task_id, task.id );
    if( !stored_task_ids.insert( task.id ).second ) {
        throw std::runtime_error( "Platform state repeats a persistent task id" );
    }
    task.handler_id = task_json.get_string( "handler" );
    if( task.handler_id.empty() ) {
        throw std::runtime_error( "Platform task handler id cannot be empty" );
    }
    task.due_turn = task_json.get_int64( "due_turn" );
    task.interval_turns = task_json.has_member( "interval_turns" ) ?
                          task_json.get_int64( "interval_turns" ) : 0;
    if( task.interval_turns < 0 ) {
        throw std::runtime_error( "Platform task interval cannot be negative" );
    }
    task.owner = scope;
    task.owner_mod_id = task_json.has_member( "owner_mod_id" ) ?
                        task_json.get_string( "owner_mod_id" ) : mod_name;
    if( task.owner_mod_id != mod_name ) {
        throw std::runtime_error( "Platform task owner Mod does not match its state record" );
    }
    load_task_actors( task_json, task );
    load_task_participants( task_json, task );
    task.payload_version = task_json.get_int( "payload_version" );
    if( task.payload_version <= 0 ) {
        throw std::runtime_error( "Platform task payload version must be positive" );
    }
    task.payload = read_typed_values( task_json.get_object( "payload" ) );
    if( task.owner == "character" && !task.state_character_id ) {
        if( task.actor_character_id ) {
            task.state_character_id = *task.actor_character_id;
        } else if( world != nullptr && world->primary_avatar() != nullptr ) {
            task.state_character_id = world->u().getID();
        }
    }
    task_json.allow_omitted_members();
    return task;
}

void load_scope_mod_record(
    const JsonMember &member, const std::string &scope,
    const ccb::sim::WorldRuntime *const world, std::string &context )
{
    const std::string record_context = "scope=" + scope + ", Mod='" + member.name() + "'";
    context = record_context;
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( member.name() );
    const JsonObject stored = member.get_object();
    persistent_scope_record record;
    const bool has_last_task_id = stored.has_member( "last_task_id" );
    if( has_last_task_id ) {
        const std::int64_t last_task_id = stored.get_int64( "last_task_id" );
        if( last_task_id < 0 ) {
            throw std::runtime_error( "Platform last task id must be non-negative" );
        }
        record.last_task_id = static_cast<std::uint64_t>( last_task_id );
    }
    record.values = read_typed_values( stored.get_object( "values" ) );
    std::set<std::uint64_t> stored_task_ids;
    if( stored.has_array( "tasks" ) ) {
        const JsonArray stored_tasks = stored.get_array( "tasks" );
        if( stored_tasks.size() > maximum_tasks_per_mod ) {
            throw std::runtime_error( "Platform state exceeds 1024 persistent tasks per Mod" );
        }
        std::size_t task_index = 0;
        for( const JsonObject task_json : stored_tasks ) {
            context = record_context + ", task[" + std::to_string( task_index++ ) + "]";
            record.tasks.push_back( load_persistent_task(
                                        task_json, scope, member.name(), has_last_task_id,
                                        record, stored_task_ids, context,
                                        ( owner && owner->world_runtime != nullptr )
                                        ? owner->world_runtime : world ) );
        }
    }
    context = record_context;
    if( owner ) {
        if( owner->tasks.size() + record.tasks.size() > maximum_tasks_per_mod ) {
            throw std::runtime_error( "Platform state exceeds 1024 persistent tasks per Mod" );
        }
        std::set<std::uint64_t> task_ids;
        for( const persistent_task &task : owner->tasks ) {
            if( task.owner == scope ) {
                task_ids.insert( task.id );
            }
        }
        for( const persistent_task &task : record.tasks ) {
            if( !task_ids.insert( task.id ).second ) {
                throw std::runtime_error( "Platform state repeats a persistent task id" );
            }
        }
        persistent_state &state = scope == "character" ?
                                  owner->character_state : owner->world_state;
        state = std::move( record.values );
        std::uint64_t &next_task_id = scope == "character" ?
                                      owner->next_character_task_id : owner->next_world_task_id;
        next_task_id = std::max( next_task_id, record.last_task_id + 1 );
        for( persistent_task &task : record.tasks ) {
            owner->tasks.push_back( std::move( task ) );
        }
    } else {
        orphan_records( scope )[member.name()] = std::move( record );
    }
    stored.allow_omitted_members();
}

} // namespace

void load_scope( const cata_path &path, const std::string &scope,
                 const ccb::sim::WorldRuntime *const world, std::string &error )
{
    clear_scope( scope );
    if( path.empty() || !file_exist( path ) ) {
        error.clear();
        return;
    }
    std::string context = "scope=" + scope;
    try {
        std::error_code size_error;
        const std::uintmax_t file_size = std::filesystem::file_size(
                                             path.get_unrelative_path(), size_error );
        if( size_error ) {
            throw std::runtime_error( "unable to inspect Platform state file: " +
                                      size_error.message() );
        }
        if( file_size > maximum_platform_state_file_bytes ) {
            throw std::runtime_error( "Platform state file exceeds 16 MiB" );
        }
        const JsonObject root = json_loader::from_path( path ).get_object();
        if( root.get_int( "version" ) != 1 ) {
            throw std::runtime_error( "unsupported Platform state version" );
        }
        if( root.get_string( "scope" ) != scope ) {
            throw std::runtime_error( "Platform state scope mismatch" );
        }
        const JsonObject mods = root.get_object( "mods" );
        for( const JsonMember member : mods ) {
            load_scope_mod_record( member, scope, world, context );
        }
        mods.allow_omitted_members();
        root.allow_omitted_members();
        error.clear();
    } catch( const std::exception &exception ) {
        clear_scope( scope );
        error = path.get_unrelative_path().generic_u8string() + " [" + context + "]: " +
                exception.what();
    }
}

void write_scope_record( JsonOut &json, const persistent_state &state,
                         const std::vector<persistent_task> &tasks,
                         const std::uint64_t last_task_id,
                         const std::string &scope, const std::string &mod_id )
{
    if( last_task_id > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
        throw std::runtime_error( "Platform last task id is outside the native range" );
    }
    json.start_object();
    json.member( "last_task_id", static_cast<std::int64_t>( last_task_id ) );
    json.member( "values" );
    write_typed_values( json, state );
    json.member( "tasks" );
    json.start_array();
    for( const persistent_task &task : tasks ) {
        if( task.owner != scope ) {
            continue;
        }
        if( !task.owner_mod_id.empty() && task.owner_mod_id != mod_id ) {
            throw std::runtime_error(
                "Platform task owner Mod does not match its runtime" );
        }
        if( task.id == 0 || task.id > last_task_id ) {
            throw std::runtime_error( "Platform task id exceeds its saved counter" );
        }
        json.start_object();
        json.member( "id", static_cast<std::int64_t>( task.id ) );
        json.member( "handler", task.handler_id );
        json.member( "due_turn", task.due_turn );
        json.member( "interval_turns", task.interval_turns );
        json.member( "owner_mod_id", mod_id );
        if( task.state_character_id ) {
            json.member( "state_character_id", task.state_character_id->get_value() );
        }
        if( task.actor_character_id ) {
            json.member( "actor_character_id",
                         task.actor_character_id->get_value() );
        }
        if( task.actor_item_uid ) {
            if( task.actor_character_id ) {
                throw std::runtime_error(
                    "Platform task cannot have Character and Item actors together" );
            }
            json.member( "actor_item_uid", *task.actor_item_uid );
            if( task.actor_item_hint ) {
                json.member( "actor_item_hint_scope", task.actor_item_hint->scope );
                json.member( "actor_item_hint_x", task.actor_item_hint->x );
                json.member( "actor_item_hint_y", task.actor_item_hint->y );
                json.member( "actor_item_hint_z", task.actor_item_hint->z );
            }
            json.member( "actor_item_pending", task.actor_item_pending );
        }
        if( task.actor_monster_uid ) {
            if( task.actor_character_id || task.actor_item_uid ) {
                throw std::runtime_error(
                    "Platform task cannot have multiple actor identities" );
            }
            json.member( "actor_monster_uid", *task.actor_monster_uid );
            if( task.actor_monster_hint ) {
                json.member( "actor_monster_hint_scope", task.actor_monster_hint->scope );
                json.member( "actor_monster_hint_x", task.actor_monster_hint->x );
                json.member( "actor_monster_hint_y", task.actor_monster_hint->y );
                json.member( "actor_monster_hint_z", task.actor_monster_hint->z );
            }
            json.member( "actor_monster_pending", task.actor_monster_pending );
        }
        if( task.actor_vehicle_uid ) {
            if( task.actor_character_id || task.actor_item_uid ||
                task.actor_monster_uid ) {
                throw std::runtime_error(
                    "Platform task cannot have multiple actor identities" );
            }
            json.member( "actor_vehicle_uid", *task.actor_vehicle_uid );
            if( task.actor_vehicle_hint ) {
                json.member( "actor_vehicle_hint_scope", task.actor_vehicle_hint->scope );
                json.member( "actor_vehicle_hint_x", task.actor_vehicle_hint->x );
                json.member( "actor_vehicle_hint_y", task.actor_vehicle_hint->y );
                json.member( "actor_vehicle_hint_z", task.actor_vehicle_hint->z );
            }
            json.member( "actor_vehicle_pending", task.actor_vehicle_pending );
        }
        if( !task.participants.empty() ) {
            if( task.participants.size() > maximum_task_participants ) {
                throw std::runtime_error(
                    "Platform task exceeds the participant limit" );
            }
            json.member( "participants" );
            json.start_array();
            std::set<std::string> roles;
            for( const persistent_task_participant &participant : task.participants ) {
                if( !valid_persistent_task_participant_role( participant.role ) ||
                    !roles.insert( participant.role ).second ||
                    participant.stable_id <= 0 ) {
                    throw std::runtime_error(
                        "Platform task participant identity is invalid" );
                }
                json.start_object();
                json.member( "role", participant.role );
                json.member( "kind",
                             persistent_task_participant_kind_name( participant.kind ) );
                json.member( "stable_id", participant.stable_id );
                json.member( "hint_scope", participant.hint.scope );
                json.member( "hint_x", participant.hint.x );
                json.member( "hint_y", participant.hint.y );
                json.member( "hint_z", participant.hint.z );
                json.member( "pending", participant.pending );
                json.end_object();
            }
            json.end_array();
        }
        json.member( "payload_version", task.payload_version );
        json.member( "payload" );
        write_typed_values( json, task.payload );
        json.end_object();
    }
    json.end_array();
    json.end_object();
}

void write_scope( const cata_path &path, const std::string &scope,
                  const ccb::sim::WorldRuntime *const world )
{
    detail::bounded_state_output_buffer storage( static_cast<std::size_t>
            ( maximum_platform_state_file_bytes ),
            "Platform state file exceeds 16 MiB" );
    std::ostream buffer( &storage );
    buffer.exceptions( std::ios::badbit | std::ios::failbit );
    JsonOut json( buffer, true );
    // JsonOut defaults to fixed precision; persistent doubles must round-trip.
    buffer.unsetf( std::ios_base::floatfield );
    buffer.precision( std::numeric_limits<double>::max_digits10 );
    json.start_object();
    json.member( "version", 1 );
    json.member( "scope", scope );
    json.member( "mods" );
    json.start_object();
    std::set<std::string> active_ids;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner && ( world == nullptr || owner->world_runtime == nullptr ||
                       owner->world_runtime == world ) ) {
            active_ids.insert( owner->mod_id );
        }
    }
    for( const auto &[mod_id, record] : orphan_records( scope ) ) {
        if( active_ids.count( mod_id ) != 0 ) {
            continue;
        }
        json.member( mod_id );
        write_scope_record( json, record.values, record.tasks, record.last_task_id, scope, mod_id );
    }
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || ( world != nullptr && owner->world_runtime != nullptr &&
                        owner->world_runtime != world ) ) {
            continue;
        }
        const persistent_state *character_override = nullptr;
        if( scope == "character" && world != nullptr && world->primary_avatar() != nullptr ) {
            character_override = world->u().identity().lua_character_state.find_for_mod( owner->mod_id );
        }
        const persistent_state &state = character_override != nullptr ? *character_override :
                                        ( scope == "character" ? owner->character_state : owner->world_state );
        const std::uint64_t next_task_id = scope == "character" ?
                                           owner->next_character_task_id : owner->next_world_task_id;
        json.member( owner->mod_id );
        write_scope_record( json, state, owner->tasks, next_task_id - 1, scope, owner->mod_id );
    }
    json.end_object();
    json.end_object();
    const std::string &serialized = storage.str();
    write_to_file( path, [&serialized]( std::ostream & output ) {
        output << serialized;
    } );
}

} // namespace cata::lua_platform::rt_lifecycle_detail

#endif // CATA_ENABLE_LUA_PLATFORM
