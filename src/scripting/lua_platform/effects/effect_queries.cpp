#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_effects.h"

extern "C" {
#include <lua.h>
}
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/creatures/creature.h"
#include "domains/character/effect.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"

#include "scripting/lua_platform/effects/effects_internal.h"

namespace cata::lua_platform::effects_detail
{
namespace
{
template<typename Id>
sol::table typed_id_page(
    sol::state_view lua, const std::vector<Id> &ids,
    const std::string &kind )
{
    const std::size_t returned = std::min(
                                     ids.size(),
                                     maximum_effect_relation_ids );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] =
            script_game_id( kind, ids[index].str() );
    }
    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = ids.size();
    result["returned"] = returned;
    result["truncated"] = returned < ids.size();
    return result;
}

} // namespace

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<" + kind + ">" );
    }
}

int effect_limit( const sol::optional<int> &requested,
                  const std::string &api_name )
{
    const int result = requested.value_or( default_effect_limit );
    if( result < 0 ) {
        throw std::invalid_argument(
            api_name + " limit cannot be negative" );
    }
    return std::min( result, maximum_effect_limit );
}

std::optional<bodypart_id> effect_body_part(
    const std::optional<script_game_id> &requested,
    const std::string &api_name )
{
    if( !requested ) {
        return std::nullopt;
    }
    require_id_kind( *requested, "body_part", api_name );
    // Effects are keyed by registered body-part IDs, independently of the
    // creature's current anatomy. Match native queries and mutations, including
    // effects retained after a body-part change.
    return bodypart_str_id( requested->value() ).id();
}

sol::table snapshot_effect_record(
    sol::state_view lua, const effect &snapshot, const time_point &now,
    const mod_manager *const mman, const ccb::sim::WorldRuntime *const world )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "effect", snapshot.get_id().str() );
    result["name"] = snapshot.disp_name();
    result["description"] = snapshot.disp_desc( false, now, world );
    result["short_description"] = snapshot.disp_short_desc();
    result["mod_source"] = snapshot.disp_mod_source_info( mman );
    result["uses_body_part_description"] =
        snapshot.use_part_descs();
    result["duration"] = script_time_duration::from_native(
                             snapshot.get_duration() );
    result["maximum_duration"] =
        script_time_duration::from_native(
            snapshot.get_max_duration() );
    result["start_time"] = script_time_point::from_native(
                               snapshot.get_start_time() );
    result["intensity"] = snapshot.get_intensity();
    result["maximum_intensity"] = snapshot.get_max_intensity();
    result["maximum_effective_intensity"] =
        snapshot.get_max_effective_intensity();
    result["effective_intensity"] =
        snapshot.get_effective_intensity();
    result["permanent"] = snapshot.is_permanent();
    result["impairs_movement"] = snapshot.impairs_movement();
    result["harmful_cough"] = snapshot.get_harmful_cough();
    result["duration_add_percent"] =
        snapshot.get_dur_add_perc();
    result["intensity_add"] = snapshot.get_int_add_val();
    result["intensity_duration"] =
        script_time_duration::from_native(
            snapshot.get_int_dur_factor() );

    const bodypart_str_id body_part = snapshot.get_bp().id();
    if( body_part.is_null() ) {
        result["body_part"] = sol::nil;
    } else {
        result["body_part"] = script_game_id(
                                  "body_part", body_part.str() );
    }

    sol::table resisted_by = lua.create_table();
    resisted_by["mutations"] = typed_id_page(
                                   lua, snapshot.get_resist_traits(),
                                   "mutation" );
    resisted_by["effects"] = typed_id_page(
                                 lua, snapshot.get_resist_effects(),
                                 "effect" );
    result["resisted_by"] = std::move( resisted_by );
    result["removes_effects"] = typed_id_page(
                                    lua, snapshot.get_removes_effects(),
                                    "effect" );
    result["blocks_effects"] = typed_id_page(
                                   lua, snapshot.get_blocks_effects(),
                                   "effect" );
    return result;
}

sol::table snapshot_effect(
    sol::state_view lua, const effect &entry, const time_point &now,
    const mod_manager *const mman, const ccb::sim::WorldRuntime *const world )
{
    const effect snapshot = entry;
    return snapshot_effect_record( lua, snapshot, now, mman, world );
}

const effect *find_effect(
    const Creature &creature, const efftype_id &id,
    const std::optional<bodypart_id> &body_part )
{
    const std::vector<std::reference_wrapper<const effect>> effects =
                creature.get_effects();
    const auto found = std::find_if(
                           effects.begin(), effects.end(),
    [&id, &body_part]( const std::reference_wrapper<const effect> &candidate ) {
        return candidate.get().get_id() == id &&
               ( !body_part ||
                 candidate.get().get_bp() == *body_part );
    } );
    return found == effects.end() ? nullptr : &found->get();
}

effect *find_effect(
    Creature &creature, const efftype_id &id,
    const std::optional<bodypart_id> &body_part )
{
    const effect *selected = find_effect(
                                 static_cast<const Creature &>( creature ),
                                 id, body_part );
    return selected == nullptr ? nullptr :
           &creature.get_effect( id, selected->get_bp() );
}

sol::table list_effects(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_limit,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const int limit = effect_limit(
                          requested_limit, "services.effects.list" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::vector<std::reference_wrapper<const effect>> effects =
                creature->get_effects();
    const std::size_t total = effects.size();
    const std::size_t returned = std::min(
                                     total,
                                     static_cast<std::size_t>( limit ) );
    std::vector<effect> snapshots;
    snapshots.reserve( returned );
    for( std::size_t index = 0; index < returned; ++index ) {
        snapshots.push_back( effects[index].get() );
    }
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    const time_point now = calendar::now( creature->world() );
    const mod_manager *const mman =
        ( creature->world() != nullptr && creature->world()->worlds() != nullptr ) ?
        &creature->world()->worlds()->get_mod_manager() : nullptr;
    for( std::size_t index = 0; index < returned; ++index ) {
        items[index + 1] =
            snapshot_effect( state, snapshots[index], now, mman, creature->world() );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["total"] = total;
    value["returned"] = returned;
    value["limit"] = limit;
    value["truncated"] = returned < total;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table has_effect(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const std::optional<script_game_id> &requested_body_part,
    const std::optional<double> &requested_intensity,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.has" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            requested_body_part,
            "services.effects.has" );
    if( requested_intensity &&
        ( !std::isfinite( *requested_intensity ) ||
          *requested_intensity < -1000000.0 ||
          *requested_intensity > 1000000.0 ) ) {
        throw std::invalid_argument(
            "services.effects.has intensity must be finite and within -1000000..1000000" );
    }
    const efftype_id id( requested_id.value() );
    const effect *entry = find_effect( *creature, id, body_part );
    const bool present = entry != nullptr &&
                         ( !requested_intensity ||
                           entry->get_intensity() >= *requested_intensity );
    return make_game_value_result(
               state, sol::make_object( state, present ) );
}

sol::table get_effect(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const std::optional<script_game_id> &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_id, "effect", "services.effects.get" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_creature(
                             handle, runtime_generation,
                             world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<bodypart_id> body_part =
        effect_body_part(
            requested_body_part,
            "services.effects.get" );
    const effect *entry = find_effect(
                              *creature,
                              efftype_id( requested_id.value() ),
                              body_part );
    if( entry == nullptr ) {
        return make_game_error_result(
        state, {
            "not_found",
            "The creature does not have the requested effect"
        } );
    }
    const mod_manager *const mman =
        ( creature->world() != nullptr && creature->world()->worlds() != nullptr ) ?
        &creature->world()->worlds()->get_mod_manager() : nullptr;
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_effect( state, *entry, calendar::now( creature->world() ), mman,
                                           creature->world() ) ) );
}


} // namespace cata::lua_platform::effects_detail

#endif // CATA_ENABLE_LUA_PLATFORM
