#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_overmap.h"

extern "C" {
#include <lua.h>
}
#include "domains/map/map_scale_constants.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/catacharset.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/map/map_iterator.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe_groups.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
struct mapgen_arguments;
#include "scripting/lua_platform/overmap/overmap_internal.h"

namespace cata::lua_platform::overmap_detail
{

namespace
{

struct parsed_overmap_edits {
    std::optional<script_game_id> requested_terrain;
    std::optional<om_vision_level> requested_seen;
    std::optional<bool> requested_explored;
    std::optional<overmap_note_edit> requested_note;
    std::optional<overmap_note_danger_edit> requested_note_danger;
};

struct overmap_tile_preimage {
    om_vision_level seen = om_vision_level::unseen;
    bool explored = false;
    bool note_present = false;
    std::string note;
    int note_danger_radius = -1;
    bool note_dangerous = false;
    oter_id terrain;
};

overmap_note_edit parse_set_note_edit( const sol::object &raw_value,
                                       const std::string_view api_name )
{
    if( raw_value.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " set_note requires { value = string } or { clear = true }" );
    }
    const sol::table descriptor = raw_value.as<sol::table>();
    std::optional<std::string> value;
    bool has_clear = false;
    for( const auto &field : descriptor ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " set_note descriptor keys must be strings" );
        }
        const std::string field_key = field.first.as<std::string>();
        if( field_key == "value" ) {
            if( !field.second.is<std::string>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_note value must be a string" );
            }
            value = field.second.as<std::string>();
        } else if( field_key == "clear" ) {
            if( !field.second.is<bool>() || !field.second.as<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_note clear must be true" );
            }
            has_clear = true;
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " set_note descriptor does not support field '" + field_key + "'" );
        }
    }
    if( value.has_value() == has_clear ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " set_note requires exactly { value = string } or { clear = true }" );
    }
    if( value ) {
        validate_note( *value, std::string( api_name ) + ".set_note" );
        overmap_note_edit parsed;
        parsed.value = std::move( *value );
        parsed.clear = parsed.value.empty();
        return parsed;
    }
    return overmap_note_edit{ true, std::string() };
}

overmap_note_danger_edit parse_set_note_danger_edit( const sol::object &raw_value,
        const std::string_view api_name )
{
    if( raw_value.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " set_note_danger requires { dangerous = bool, radius = int }" );
    }
    const sol::table descriptor = raw_value.as<sol::table>();
    bool has_dangerous = false;
    bool has_radius = false;
    bool dangerous = false;
    int radius = 0;
    for( const auto &field : descriptor ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " set_note_danger descriptor keys must be strings" );
        }
        const std::string field_key = field.first.as<std::string>();
        if( field_key == "dangerous" ) {
            if( !field.second.is<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_note_danger dangerous must be a boolean" );
            }
            dangerous = field.second.as<bool>();
            has_dangerous = true;
        } else if( field_key == "radius" ) {
            if( !field.second.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_note_danger radius must be an integer" );
            }
            const lua_Integer requested_radius = field.second.as<lua_Integer>();
            if( requested_radius < 0 ||
                requested_radius > static_cast<lua_Integer>( maximum_note_danger_radius ) ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_note_danger radius must be within 0..100" );
            }
            radius = static_cast<int>( requested_radius );
            has_radius = true;
        } else {
            throw std::invalid_argument(
                std::string( api_name ) +
                " set_note_danger descriptor does not support field '" + field_key + "'" );
        }
    }
    if( !has_dangerous || !has_radius ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " set_note_danger requires exactly { dangerous = bool, radius = int }" );
    }
    return overmap_note_danger_edit{ dangerous, radius };
}

std::optional<game_handle_error> parse_overmap_edits( const sol::table &changes,
        const std::string_view api_name, parsed_overmap_edits &out )
{
    bool has_change = false;
    for( const auto &entry : changes ) {
        has_change = true;
        if( !entry.first.is<std::string>() ) {
            return game_handle_error{
                "invalid_change", std::string( api_name ) + " changes must use string keys"
            };
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "set_seen" ) {
            if( !entry.second.is<script_enum_value>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_seen requires GameEnum<OmVisionLevel>" );
            }
            out.requested_seen = require_vision_level(
                                     entry.second.as<const script_enum_value &>(),
                                     std::string( api_name ) + ".set_seen" );
        } else if( key == "set_explored" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_explored requires a boolean" );
            }
            out.requested_explored = entry.second.as<bool>();
        } else if( key == "set_terrain" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_terrain requires GameId<overmap_terrain>" );
            }
            const script_game_id &terrain = entry.second.as<const script_game_id &>();
            if( terrain.kind() != "overmap_terrain" || !terrain.is_valid() ) {
                throw std::invalid_argument(
                    std::string( api_name ) + " set_terrain requires GameId<overmap_terrain>" );
            }
            out.requested_terrain = terrain;
        } else if( key == "set_note" ) {
            out.requested_note = parse_set_note_edit( entry.second, api_name );
        } else if( key == "set_note_danger" ) {
            out.requested_note_danger = parse_set_note_danger_edit( entry.second, api_name );
        } else {
            return game_handle_error{
                "invalid_change",
                std::string( api_name ) + " does not support change '" + key + "'"
            };
        }
    }
    if( !has_change ) {
        return game_handle_error{
            "invalid_change", std::string( api_name ) + " requires at least one change"
        };
    }
    return std::nullopt;
}

bool apply_and_verify_overmap_edits( const overmap_with_local_coords &located,
                                     const parsed_overmap_edits &edits,
                                     const std::optional<oter_id> &target_terrain,
                                     const bool requested_terrain_change,
                                     const bool final_note_present,
                                     const bool requested_note_change,
                                     const overmap_tile_preimage &before )
{
    if( requested_terrain_change ) {
        located.om->ter_set( located.local, *target_terrain );
    }
    if( edits.requested_seen && *edits.requested_seen != before.seen ) {
        located.om->set_seen( located.local, *edits.requested_seen, true );
    }
    if( edits.requested_explored && *edits.requested_explored != before.explored ) {
        located.om->explored( located.local ) = *edits.requested_explored;
    }
    if( edits.requested_note && requested_note_change ) {
        if( edits.requested_note->clear ) {
            located.om->mark_note_dangerous( located.local, 0, false );
            located.om->delete_note( located.local );
        } else {
            located.om->add_note( located.local, edits.requested_note->value );
            if( before.note_dangerous ) {
                located.om->mark_note_dangerous(
                    located.local, before.note_danger_radius, true );
            }
        }
    }
    if( edits.requested_note_danger && final_note_present ) {
        located.om->mark_note_dangerous(
            located.local,
            edits.requested_note_danger->dangerous ? edits.requested_note_danger->radius : 0,
            edits.requested_note_danger->dangerous );
    }

    const om_vision_level after_seen = located.om->seen( located.local );
    const oter_id after_terrain = located.om->ter( located.local );
    const bool after_explored = located.om->is_explored( located.local );
    if( edits.requested_terrain && after_terrain != *target_terrain ) {
        throw std::runtime_error( "overmap edit did not commit the requested terrain" );
    }
    const bool after_note_present = located.om->has_note( located.local );
    const std::string after_note = located.om->note( located.local );
    const int after_note_danger_radius = located.om->note_danger_radius( located.local );
    const bool after_note_dangerous = after_note_danger_radius >= 0;
    if( ( edits.requested_seen && after_seen != *edits.requested_seen ) ||
        ( edits.requested_explored && after_explored != *edits.requested_explored ) ) {
        throw std::runtime_error( "overmap edit did not commit the requested state" );
    }
    if( edits.requested_note ) {
        if( edits.requested_note->clear ) {
            if( after_note_present || after_note_dangerous ) {
                throw std::runtime_error( "overmap edit did not clear the requested note" );
            }
        } else if( !after_note_present || after_note != edits.requested_note->value ||
                   ( !edits.requested_note_danger &&
                     ( after_note_dangerous != before.note_dangerous ||
                       after_note_danger_radius != before.note_danger_radius ) ) ) {
            throw std::runtime_error( "overmap edit did not commit the requested note" );
        }
    }
    if( edits.requested_note_danger ) {
        const bool expected_note_dangerous = edits.requested_note_danger->dangerous;
        const int expected_note_danger_radius =
            expected_note_dangerous ? edits.requested_note_danger->radius : -1;
        if( after_note_dangerous != expected_note_dangerous ||
            after_note_danger_radius != expected_note_danger_radius ) {
            throw std::runtime_error(
                "overmap edit did not commit the requested note danger state" );
        }
    }
    return before.terrain != after_terrain || before.seen != after_seen ||
           before.explored != after_explored || before.note_present != after_note_present ||
           before.note != after_note || before.note_danger_radius != after_note_danger_radius;
}

void rollback_overmap_edits( const overmap_with_local_coords &located,
                             const overmap_tile_preimage &before )
{
    if( before.note_present ) {
        if( !located.om->has_note( located.local ) ||
            located.om->note( located.local ) != before.note ) {
            located.om->add_note( located.local, before.note );
        }
        if( before.note_dangerous ) {
            located.om->mark_note_dangerous( located.local, before.note_danger_radius, true );
        } else if( located.om->note_danger_radius( located.local ) >= 0 ) {
            located.om->mark_note_dangerous( located.local, 0, false );
        }
    } else if( located.om->has_note( located.local ) ) {
        located.om->mark_note_dangerous( located.local, 0, false );
        located.om->delete_note( located.local );
    }
    const bool rollback_note_present = located.om->has_note( located.local );
    const std::string rollback_note = located.om->note( located.local );
    const int rollback_note_danger_radius = located.om->note_danger_radius( located.local );
    const bool rollback_note_dangerous = rollback_note_danger_radius >= 0;
    if( rollback_note_present != before.note_present ||
        ( rollback_note_present && rollback_note != before.note ) ||
        rollback_note_dangerous != before.note_dangerous ||
        rollback_note_danger_radius != before.note_danger_radius ) {
        throw std::runtime_error( "overmap edit rollback did not restore the note preimage" );
    }
    if( located.om->is_explored( located.local ) != before.explored ) {
        located.om->explored( located.local ) = before.explored;
    }
    if( located.om->seen( located.local ) != before.seen ) {
        located.om->set_seen( located.local, before.seen, true );
    }
    if( located.om->is_explored( located.local ) != before.explored ||
        located.om->seen( located.local ) != before.seen ) {
        throw std::runtime_error( "overmap edit rollback did not restore the preimage" );
    }
    if( located.om->ter( located.local ) != before.terrain ) {
        located.om->ter_set( located.local, before.terrain );
    }
    if( located.om->ter( located.local ) != before.terrain ) {
        throw std::runtime_error( "overmap edit rollback did not restore the terrain preimage" );
    }
}

} // namespace

sol::table edit_overmap(
    sol::this_state lua,
    const overmap_tile_token &token,
    const std::size_t expected_revision,
    const sol::table &changes,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.overmap.edit";
    sol::state_view state( lua );
    parsed_overmap_edits edits;
    if( const std::optional<game_handle_error> parse_error =
            parse_overmap_edits( changes, api_name, edits ) ) {
        return make_game_error_result( state, *parse_error );
    }

    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token( token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const overmap_with_local_coords located =
        omb != nullptr ? omb->get_existing_om_global( token.native_position() )
        : overmap_with_local_coords{};
    if( !located ) {
        return make_game_error_result( state, {
            "not_found", "The requested overmap does not already exist"
        } );
    }

    const std::size_t previous_revision = overmap_tile_revision( token.native_position() );
    if( expected_revision != previous_revision ) {
        return make_game_error_result( state, {
            "stale_revision",
            "The OvermapTileToken edit expected revision " +
            std::to_string( expected_revision ) +
            " but the current tile revision is " + std::to_string( previous_revision )
        } );
    }

    overmap_tile_preimage before;
    before.seen = located.om->seen( located.local );
    before.explored = located.om->is_explored( located.local );
    before.note_present = located.om->has_note( located.local );
    before.note = located.om->note( located.local );
    before.note_danger_radius = located.om->note_danger_radius( located.local );
    before.note_dangerous = before.note_danger_radius >= 0;
    before.terrain = located.om->ter( located.local );
    const std::optional<oter_id> target_terrain =
        edits.requested_terrain ?
        std::optional<oter_id>( oter_str_id( edits.requested_terrain->value() ).id() ) :
        std::nullopt;
    const bool requested_terrain_change =
        edits.requested_terrain && *target_terrain != before.terrain;
    if( requested_terrain_change && located.om->is_omt_generated( located.local ) ) {
        return make_game_error_result( state, game_handle_error{
            "already_generated",
            "Cannot change terrain after the OMT has been map-generated"
        } );
    }
    const bool final_note_present =
        edits.requested_note ? !edits.requested_note->clear : before.note_present;
    if( edits.requested_note_danger && edits.requested_note_danger->dangerous &&
        !final_note_present ) {
        return make_game_error_result( state, {
            "invalid_change",
            std::string( api_name ) + " set_note_danger dangerous=true requires a final note"
        } );
    }
    const bool requested_note_change =
        edits.requested_note &&
        ( edits.requested_note->clear ?
          before.note_present || before.note_dangerous :
          !before.note_present || before.note != edits.requested_note->value );
    const bool requested_note_danger_change =
        edits.requested_note_danger && final_note_present &&
        ( edits.requested_note_danger->dangerous ?
          !before.note_dangerous ||
          before.note_danger_radius != edits.requested_note_danger->radius :
          before.note_dangerous );
    const bool requested_change =
        requested_terrain_change ||
        ( edits.requested_seen && *edits.requested_seen != before.seen ) ||
        ( edits.requested_explored && *edits.requested_explored != before.explored ) ||
        requested_note_change || requested_note_danger_change;

    std::size_t revision = previous_revision;
    bool changed = false;
    if( requested_change ) {
        try {
            changed = apply_and_verify_overmap_edits(
                          located, edits, target_terrain, requested_terrain_change,
                          final_note_present, requested_note_change, before );
        } catch( const std::exception &exception ) {
            try {
                rollback_overmap_edits( located, before );
            } catch( const std::exception &rollback_exception ) {
                bump_overmap_tile_revision( token.native_position() );
                return make_game_error_result( state, {
                    "rollback_failed",
                    std::string( "Overmap edit failed and rollback failed: " ) +
                    rollback_exception.what()
                } );
            }
            return make_game_error_result( state, {
                "edit_failed", std::string( "Overmap edit failed: " ) + exception.what()
            } );
        }
        if( changed ) {
            revision = bump_overmap_tile_revision( token.native_position() );
        }
    }

    sol::table snapshot_result = overmap_tile_snapshot_from_token(
                                     lua, token, runtime_generation, world_generation );
    if( !snapshot_result.get_or( "ok", false ) ) {
        return snapshot_result;
    }
    sol::table value = state.create_table();
    value["accepted"] = true;
    value["changed"] = changed;
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs, coords::scale::overmap_terrain,
                            token.native_position().raw() );
    value["epoch"] = current_overmap_mutation_epoch();
    value["previous_revision"] = previous_revision;
    value["revision"] = revision;
    value["snapshot"] = snapshot_result["value"].get<sol::table>();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::overmap_detail

#endif // CATA_ENABLE_LUA_PLATFORM
