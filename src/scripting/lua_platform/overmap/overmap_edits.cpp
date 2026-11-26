#if CATA_ENABLE_LUA_PLATFORM

#include "lua_platform_overmap.h"

extern "C" {
#include <lua.h>
}
#include <map_scale_constants.h>
#include <translation.h>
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

#include "catacharset.h"
#include "city.h"
#include "coordinates.h"
#include "enums.h"
#include "lua_platform_bindings_coords.h"
#include "lua_platform_bindings_enums.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_handle.h"
#include "map_iterator.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "recipe_groups.h"
#include "type_id.h"
struct mapgen_arguments;
#include "scripting/lua_platform/overmap/overmap_internal.h"

namespace cata::lua_platform::overmap_detail
{
sol::table edit_overmap(
    sol::this_state lua,
    const overmap_tile_token &token,
    const std::size_t expected_revision,
    const sol::table &changes,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.overmap.edit";
    sol::state_view state( lua );
    std::optional<script_game_id> requested_terrain;
    std::optional<om_vision_level> requested_seen;
    std::optional<bool> requested_explored;
    std::optional<overmap_note_edit> requested_note;
    std::optional<overmap_note_danger_edit> requested_note_danger;
    bool has_change = false;
    for( const auto &entry : changes ) {
        has_change = true;
        if( !entry.first.is<std::string>() ) {
            return make_game_error_result( state, {
                "invalid_change",
                std::string( api_name ) +
                " changes must use string keys"
            } );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "set_seen" ) {
            if( !entry.second.is<script_enum_value>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_seen requires GameEnum<OmVisionLevel>" );
            }
            requested_seen = require_vision_level(
                                 entry.second.as<const script_enum_value &>(),
                                 std::string( api_name ) + ".set_seen" );
        } else if( key == "set_explored" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_explored requires a boolean" );
            }
            requested_explored = entry.second.as<bool>();
        } else if( key == "set_terrain" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_terrain requires GameId<overmap_terrain>" );
            }
            const script_game_id &terrain =
                entry.second.as<const script_game_id &>();
            if( terrain.kind() != "overmap_terrain" ||
                !terrain.is_valid() ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_terrain requires GameId<overmap_terrain>" );
            }
            requested_terrain = terrain;
        } else if( key == "set_note" ) {
            if( entry.second.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_note requires { value = string } or { clear = true }" );
            }
            const sol::table descriptor =
                entry.second.as<sol::table>();
            std::optional<std::string> value;
            bool has_clear = false;
            for( const auto &field : descriptor ) {
                if( !field.first.is<std::string>() ) {
                    throw std::invalid_argument(
                        std::string( api_name ) +
                        " set_note descriptor keys must be strings" );
                }
                const std::string field_key =
                    field.first.as<std::string>();
                if( field_key == "value" ) {
                    if( !field.second.is<std::string>() ) {
                        throw std::invalid_argument(
                            std::string( api_name ) +
                            " set_note value must be a string" );
                    }
                    value = field.second.as<std::string>();
                } else if( field_key == "clear" ) {
                    if( !field.second.is<bool>() ||
                        !field.second.as<bool>() ) {
                        throw std::invalid_argument(
                            std::string( api_name ) +
                            " set_note clear must be true" );
                    }
                    has_clear = true;
                } else {
                    throw std::invalid_argument(
                        std::string( api_name ) +
                        " set_note descriptor does not support field '" +
                        field_key + "'" );
                }
            }
            if( value.has_value() == has_clear ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_note requires exactly { value = string } or { clear = true }" );
            }
            if( value ) {
                validate_note(
                    *value,
                    std::string( api_name ) + ".set_note" );
                overmap_note_edit parsed;
                parsed.value = std::move( *value );
                parsed.clear = parsed.value.empty();
                requested_note = std::move( parsed );
            } else {
                requested_note = overmap_note_edit{ true, std::string() };
            }
        } else if( key == "set_note_danger" ) {
            if( entry.second.get_type() != sol::type::table ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_note_danger requires { dangerous = bool, radius = int }" );
            }
            const sol::table descriptor =
                entry.second.as<sol::table>();
            bool has_dangerous = false;
            bool has_radius = false;
            bool dangerous = false;
            int radius = 0;
            for( const auto &field : descriptor ) {
                if( !field.first.is<std::string>() ) {
                    throw std::invalid_argument(
                        std::string( api_name ) +
                        " set_note_danger descriptor keys must be strings" );
                }
                const std::string field_key =
                    field.first.as<std::string>();
                if( field_key == "dangerous" ) {
                    if( !field.second.is<bool>() ) {
                        throw std::invalid_argument(
                            std::string( api_name ) +
                            " set_note_danger dangerous must be a boolean" );
                    }
                    dangerous = field.second.as<bool>();
                    has_dangerous = true;
                } else if( field_key == "radius" ) {
                    if( !field.second.is<lua_Integer>() ) {
                        throw std::invalid_argument(
                            std::string( api_name ) +
                            " set_note_danger radius must be an integer" );
                    }
                    const lua_Integer requested_radius =
                        field.second.as<lua_Integer>();
                    if( requested_radius < 0 ||
                        requested_radius >
                        static_cast<lua_Integer>( maximum_note_danger_radius ) ) {
                        throw std::invalid_argument(
                            std::string( api_name ) +
                            " set_note_danger radius must be within 0..100" );
                    }
                    radius = static_cast<int>( requested_radius );
                    has_radius = true;
                } else {
                    throw std::invalid_argument(
                        std::string( api_name ) +
                        " set_note_danger descriptor does not support field '" +
                        field_key + "'" );
                }
            }
            if( !has_dangerous || !has_radius ) {
                throw std::invalid_argument(
                    std::string( api_name ) +
                    " set_note_danger requires exactly { dangerous = bool, radius = int }" );
            }
            requested_note_danger = overmap_note_danger_edit{
                dangerous, radius
            };
        } else {
            return make_game_error_result( state, {
                "invalid_change",
                std::string( api_name ) +
                " does not support change '" + key + "'"
            } );
        }
    }
    if( !has_change ) {
        return make_game_error_result( state, {
            "invalid_change",
            std::string( api_name ) +
            " requires at least one change"
        } );
    }

    if( const std::optional<game_handle_error> error =
            validate_overmap_tile_token(
                token, runtime_generation, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    const overmap_with_local_coords located =
        overmap_buffer.get_existing_om_global(
            token.native_position() );
    if( !located ) {
        return make_game_error_result( state, {
            "not_found",
            "The requested overmap does not already exist"
        } );
    }

    const std::size_t previous_revision =
        overmap_tile_revision( token.native_position() );
    if( expected_revision != previous_revision ) {
        return make_game_error_result( state, {
            "stale_revision",
            "The OvermapTileToken edit expected revision " +
            std::to_string( expected_revision ) +
            " but the current tile revision is " +
            std::to_string( previous_revision )
        } );
    }

    const om_vision_level before_seen =
        located.om->seen( located.local );
    const bool before_explored =
        located.om->is_explored( located.local );
    const bool before_note_present =
        located.om->has_note( located.local );
    const std::string before_note =
        located.om->note( located.local );
    const int before_note_danger_radius =
        located.om->note_danger_radius( located.local );
    const bool before_note_dangerous =
        before_note_danger_radius >= 0;
    const oter_id before_terrain =
        located.om->ter( located.local );
    const std::optional<oter_id> target_terrain =
        requested_terrain ?
        std::optional<oter_id>(
            oter_str_id( requested_terrain->value() ).id() ) :
        std::nullopt;
    const bool requested_terrain_change =
        requested_terrain && *target_terrain != before_terrain;
    if( requested_terrain_change &&
        located.om->is_omt_generated( located.local ) ) {
        return make_game_error_result( state, game_handle_error{
            "already_generated",
            "Cannot change terrain after the OMT has been map-generated"
        } );
    }
    const bool final_note_present =
        requested_note ? !requested_note->clear : before_note_present;
    if( requested_note_danger &&
        requested_note_danger->dangerous &&
        !final_note_present ) {
        return make_game_error_result( state, {
            "invalid_change",
            std::string( api_name ) +
            " set_note_danger dangerous=true requires a final note"
        } );
    }
    const bool requested_note_change =
        requested_note &&
        ( requested_note->clear ?
          before_note_present || before_note_dangerous :
          !before_note_present ||
          before_note != requested_note->value );
    const bool requested_note_danger_change =
        requested_note_danger && final_note_present &&
        ( requested_note_danger->dangerous ?
          !before_note_dangerous ||
          before_note_danger_radius != requested_note_danger->radius :
          before_note_dangerous );
    const bool requested_change =
        requested_terrain_change ||
        ( requested_seen && *requested_seen != before_seen ) ||
        ( requested_explored && *requested_explored != before_explored ) ||
        requested_note_change || requested_note_danger_change;

    std::size_t revision = previous_revision;
    bool changed = false;
    if( requested_change ) {
        try {
            if( requested_terrain_change ) {
                located.om->ter_set(
                    located.local, *target_terrain );
            }
            if( requested_seen && *requested_seen != before_seen ) {
                located.om->set_seen(
                    located.local, *requested_seen, true );
            }
            if( requested_explored &&
                *requested_explored != before_explored ) {
                located.om->explored( located.local ) = *requested_explored;
            }
            if( requested_note && requested_note_change ) {
                if( requested_note->clear ) {
                    located.om->mark_note_dangerous(
                        located.local, 0, false );
                    located.om->delete_note(
                        located.local );
                } else {
                    located.om->add_note(
                        located.local, requested_note->value );
                    if( before_note_dangerous ) {
                        located.om->mark_note_dangerous(
                            located.local,
                            before_note_danger_radius,
                            true );
                    }
                }
            }
            if( requested_note_danger && final_note_present ) {
                located.om->mark_note_dangerous(
                    located.local,
                    requested_note_danger->dangerous ?
                    requested_note_danger->radius : 0,
                    requested_note_danger->dangerous );
            }

            const om_vision_level after_seen =
                located.om->seen( located.local );
            const oter_id after_terrain =
                located.om->ter( located.local );
            const bool after_explored =
                located.om->is_explored( located.local );
            if( requested_terrain && after_terrain != *target_terrain ) {
                throw std::runtime_error(
                    "overmap edit did not commit the requested terrain" );
            }
            const bool after_note_present =
                located.om->has_note( located.local );
            const std::string after_note =
                located.om->note( located.local );
            const int after_note_danger_radius =
                located.om->note_danger_radius( located.local );
            const bool after_note_dangerous =
                after_note_danger_radius >= 0;
            if( ( requested_seen && after_seen != *requested_seen ) ||
                ( requested_explored &&
                  after_explored != *requested_explored ) ) {
                throw std::runtime_error(
                    "overmap edit did not commit the requested state" );
            }
            if( requested_note ) {
                if( requested_note->clear ) {
                    if( after_note_present || after_note_dangerous ) {
                        throw std::runtime_error(
                            "overmap edit did not clear the requested note" );
                    }
                } else if( !after_note_present ||
                           after_note != requested_note->value ||
                           ( !requested_note_danger &&
                             ( after_note_dangerous != before_note_dangerous ||
                               after_note_danger_radius !=
                               before_note_danger_radius ) ) ) {
                    throw std::runtime_error(
                        "overmap edit did not commit the requested note" );
                }
            }
            if( requested_note_danger ) {
                const bool expected_note_dangerous =
                    requested_note_danger->dangerous;
                const int expected_note_danger_radius =
                    expected_note_dangerous ?
                    requested_note_danger->radius : -1;
                if( after_note_dangerous != expected_note_dangerous ||
                    after_note_danger_radius != expected_note_danger_radius ) {
                    throw std::runtime_error(
                        "overmap edit did not commit the requested note danger state" );
                }
            }
            changed = before_terrain != after_terrain ||
                      before_seen != after_seen ||
                      before_explored != after_explored ||
                      before_note_present != after_note_present ||
                      before_note != after_note ||
                      before_note_danger_radius !=
                      after_note_danger_radius;
        } catch( const std::exception &exception ) {
            try {
                if( before_note_present ) {
                    if( !located.om->has_note( located.local ) ||
                        located.om->note( located.local ) != before_note ) {
                        located.om->add_note(
                            located.local, before_note );
                    }
                    if( before_note_dangerous ) {
                        located.om->mark_note_dangerous(
                            located.local,
                            before_note_danger_radius,
                            true );
                    } else if( located.om->note_danger_radius(
                                   located.local ) >= 0 ) {
                        located.om->mark_note_dangerous(
                            located.local, 0, false );
                    }
                } else if( located.om->has_note( located.local ) ) {
                    located.om->mark_note_dangerous(
                        located.local, 0, false );
                    located.om->delete_note(
                        located.local );
                }
                const bool rollback_note_present =
                    located.om->has_note( located.local );
                const std::string rollback_note =
                    located.om->note( located.local );
                const int rollback_note_danger_radius =
                    located.om->note_danger_radius( located.local );
                const bool rollback_note_dangerous =
                    rollback_note_danger_radius >= 0;
                if( rollback_note_present != before_note_present ||
                    ( rollback_note_present &&
                      rollback_note != before_note ) ||
                    rollback_note_dangerous != before_note_dangerous ||
                    rollback_note_danger_radius !=
                    before_note_danger_radius ) {
                    throw std::runtime_error(
                        "overmap edit rollback did not restore the note preimage" );
                }
                if( located.om->is_explored( located.local ) !=
                    before_explored ) {
                    located.om->explored( located.local ) = before_explored;
                }
                if( located.om->seen( located.local ) != before_seen ) {
                    located.om->set_seen(
                        located.local, before_seen, true );
                }
                if( located.om->is_explored( located.local ) !=
                    before_explored ||
                    located.om->seen( located.local ) != before_seen ) {
                    throw std::runtime_error(
                        "overmap edit rollback did not restore the preimage" );
                }
                if( located.om->ter( located.local ) != before_terrain ) {
                    located.om->ter_set(
                        located.local, before_terrain );
                }
                if( located.om->ter( located.local ) != before_terrain ) {
                    throw std::runtime_error(
                        "overmap edit rollback did not restore the terrain preimage" );
                }
            } catch( const std::exception &rollback_exception ) {
                bump_overmap_tile_revision( token.native_position() );
                return make_game_error_result( state, {
                    "rollback_failed",
                    std::string(
                        "Overmap edit failed and rollback failed: " ) +
                    rollback_exception.what()
                } );
            }
            return make_game_error_result( state, {
                "edit_failed",
                std::string( "Overmap edit failed: " ) + exception.what()
            } );
        }
        if( changed ) {
            revision = bump_overmap_tile_revision(
                           token.native_position() );
        }
    }

    sol::table snapshot_result =
        overmap_tile_snapshot_from_token(
            lua, token, runtime_generation, world_generation );
    if( !snapshot_result.get_or( "ok", false ) ) {
        return snapshot_result;
    }
    sol::table value = state.create_table();
    value["accepted"] = true;
    value["changed"] = changed;
    value["position"] =
        script_tripoint_coord::from_native(
            coords::origin::abs,
            coords::scale::overmap_terrain,
            token.native_position().raw() );
    value["epoch"] = current_overmap_mutation_epoch();
    value["previous_revision"] = previous_revision;
    value["revision"] = revision;
    value["snapshot"] =
        snapshot_result["value"].get<sol::table>();
    return make_game_value_result(
               state,
               sol::make_object(
                   state, std::move( value ) ) );
}

} // namespace cata::lua_platform::overmap_detail

#endif // CATA_ENABLE_LUA_PLATFORM
