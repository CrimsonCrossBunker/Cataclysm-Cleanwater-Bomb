#include "sim/world/zeus_executor.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

#include "protocol/commands.h"
#include "sim/world/blueprint.h"

namespace ccb::sim
{

namespace
{

constexpr std::int64_t max_brush_tiles = 1000000;

struct tile_edit_record {
    protocol::world_coord pos;
    std::string old_terrain_id;
    std::string old_furniture_id;
    std::string new_terrain_id;
    std::string new_furniture_id;
};

bool has_zeus_authority( const protocol::command_authority auth ) noexcept
{
    return auth == protocol::command_authority::zeus_gm ||
           auth == protocol::command_authority::dev_mcp ||
           auth == protocol::command_authority::script_director;
}

bool has_target( const protocol::world_target &target ) noexcept
{
    return !std::holds_alternative<std::monostate>( target );
}

core::status apply_tile_batch( zeus_world_iface &world,
                               const std::vector<tile_edit_record> &edits )
{
    for( std::size_t i = 0; i < edits.size(); ++i ) {
        const tile_edit_record &rec = edits[i];
        const core::status st = world.write_tile( rec.pos, rec.new_terrain_id, rec.new_furniture_id );
        if( !st.ok() ) {
            for( std::size_t j = i; j > 0; --j ) {
                const tile_edit_record &prev = edits[j - 1];
                world.write_tile( prev.pos, prev.old_terrain_id, prev.old_furniture_id );
            }
            return st;
        }
    }
    return core::status::success();
}

undo_entry make_tile_batch_undo( std::string label,
                                 zeus_world_iface *world_ptr,
                                 std::vector<tile_edit_record> records )
{
    return undo_entry{
        std::move( label ),
        [world_ptr, records]() -> core::status {
            for( auto it = records.rbegin(); it != records.rend(); ++it )
            {
                const core::status st = world_ptr->write_tile(
                    it->pos, it->old_terrain_id, it->old_furniture_id );
                if( !st.ok() ) {
                    return st;
                }
            }
            return core::status::success();
        },
        [world_ptr, records]() -> core::status {
for( const tile_edit_record &rec : records )
        {
            const core::status st = world_ptr->write_tile(
                rec.pos, rec.new_terrain_id, rec.new_furniture_id );
                if( !st.ok() ) {
                    return st;
                }
            }
            return core::status::success();
        }
    };
}

} // namespace

zeus_executor::zeus_executor( const std::size_t max_undo_depth )
    : history_( max_undo_depth )
{
}

zeus_exec_result zeus_executor::execute( const protocol::zeus_command_envelope &cmd,
        zeus_world_iface &world,
        inspect_target_iface *inspect_backend )
{
    if( !has_zeus_authority( cmd.authority ) ) {
        return zeus_exec_result{
            core::status::failure(
            core::status_code::unauthorized,
            "Zeus command requires zeus_gm, dev_mcp, or script_director authority" ),
            0,
            {},
            {}
        };
    }

    return std::visit( [&]( const auto & payload ) -> zeus_exec_result {
        using payload_t = std::decay_t<decltype( payload )>;

        if constexpr( std::is_same_v<payload_t, protocol::spawn_entity_cmd> )
        {
            if( payload.type_id.empty() || payload.count <= 0 ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "spawn_entity_cmd requires type_id and positive count" ),
                    0, {}, {}
                };
            }
            zeus_spawn_result sr = world.spawn_entity( payload );
            if( !sr.ok ) {
                return zeus_exec_result{
                    core::status::failure(
                    core::status_code::precondition_failed,
                    sr.error.empty() ? std::string( "Failed to spawn entity" ) : std::move( sr.error ) ),
                    0, {}, {}
                };
            }

            zeus_world_iface *world_ptr = &world;
            auto handles = std::make_shared<std::vector<protocol::entity_handle>>( sr.spawned );
            const protocol::spawn_entity_cmd cmd_copy = payload;
            history_.push( undo_entry{
                "spawn_entity:" + payload.type_id,
                [world_ptr, handles]() -> core::status {
for( const protocol::entity_handle &h : *handles )
                {
                    const core::status st = world_ptr->delete_entity(
                    protocol::world_target{ h }, 0 );
                        if( !st.ok() ) {
                            return st;
                        }
                    }
                    return core::status::success();
                },
                [world_ptr, handles, cmd_copy]() -> core::status {
                    zeus_spawn_result redo_sr = world_ptr->spawn_entity( cmd_copy );
                    if( !redo_sr.ok )
                    {
                        return core::status::failure(
                            core::status_code::precondition_failed,
                            redo_sr.error.empty() ? std::string( "Failed to respawn entity" )
                            : std::move( redo_sr.error ) );
                    }
                    *handles = std::move( redo_sr.spawned );
                    return core::status::success();
                }
            } );

            const std::size_t count = sr.spawned.size();
            return zeus_exec_result{
                core::status::success(),
                count,
                std::move( sr.spawned ),
                {}
            };
        } else if constexpr( std::is_same_v<payload_t, protocol::delete_entity_cmd> )
        {
            if( !has_target( payload.target ) ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "delete_entity_cmd requires a non-empty target" ),
                    0, {}, {}
                };
            }
            const core::status st = world.delete_entity( payload.target, payload.radius );
            return zeus_exec_result{ st, st.ok() ? std::size_t{ 1 } : std::size_t{ 0 }, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::teleport_entity_cmd> )
        {
            if( !has_target( payload.target ) ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "teleport_entity_cmd requires a non-empty target" ),
                    0, {}, {}
                };
            }
            protocol::world_coord prev_pos;
            const core::status st = world.teleport_entity( payload.target, payload.destination, prev_pos );
            if( !st.ok() ) {
                return zeus_exec_result{ st, 0, {}, {} };
            }

            zeus_world_iface *world_ptr = &world;
            const protocol::world_target target_copy = payload.target;
            const protocol::world_coord dest_copy = payload.destination;
            history_.push( undo_entry{
                "teleport_entity",
                [world_ptr, target_copy, prev_pos]() -> core::status {
                    protocol::world_coord ignored;
                    return world_ptr->teleport_entity( target_copy, prev_pos, ignored );
                },
                [world_ptr, target_copy, dest_copy]() -> core::status {
                    protocol::world_coord ignored;
                    return world_ptr->teleport_entity( target_copy, dest_copy, ignored );
                }
            } );
            return zeus_exec_result{ st, 1, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::set_terrain_brush_cmd> )
        {
            if( payload.terrain_id.empty() && payload.furniture_id.empty() ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "set_terrain_brush_cmd requires terrain_id or furniture_id" ),
                    0, {}, {}
                };
            }
            const int min_x = std::min( payload.min_corner.x, payload.max_corner.x );
            const int max_x = std::max( payload.min_corner.x, payload.max_corner.x );
            const int min_y = std::min( payload.min_corner.y, payload.max_corner.y );
            const int max_y = std::max( payload.min_corner.y, payload.max_corner.y );
            const int min_z = std::min( payload.min_corner.z, payload.max_corner.z );
            const int max_z = std::max( payload.min_corner.z, payload.max_corner.z );

            const std::int64_t dx = static_cast<std::int64_t>( max_x ) - min_x + 1;
            const std::int64_t dy = static_cast<std::int64_t>( max_y ) - min_y + 1;
            const std::int64_t dz = static_cast<std::int64_t>( max_z ) - min_z + 1;
            if( dx <= 0 || dy <= 0 || dz <= 0 || dx > max_brush_tiles / dy ||
                dx * dy > max_brush_tiles / dz ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "Terrain brush volume exceeds safety limit" ),
                    0, {}, {}
                };
            }

            std::vector<tile_edit_record> records;
            records.reserve( static_cast<std::size_t>( dx * dy * dz ) );
            for( int z = min_z; z <= max_z; ++z ) {
                for( int y = min_y; y <= max_y; ++y ) {
                    for( int x = min_x; x <= max_x; ++x ) {
                        const protocol::world_coord pos{ x, y, z };
                        std::string old_ter;
                        std::string old_furn;
                        if( !world.read_tile( pos, old_ter, old_furn ) ) {
                            return zeus_exec_result{
                                core::status::failure( core::status_code::not_found,
                                "Terrain brush tile out of bounds" ),
                                0, {}, {}
                            };
                        }
                        records.push_back( tile_edit_record{
                            pos,
payload.terrain_id.empty() ? std::string{} : std::move( old_ter ),
payload.furniture_id.empty() ? std::string{} : std::move( old_furn ),
                            payload.terrain_id,
                            payload.furniture_id
                        } );
                    }
                }
            }

            const core::status st = apply_tile_batch( world, records );
            if( !st.ok() ) {
                return zeus_exec_result{ st, 0, {}, {} };
            }
            const std::size_t count = records.size();
            history_.push( make_tile_batch_undo(
                               "set_terrain_brush", &world, std::move( records ) ) );
            return zeus_exec_result{ core::status::success(), count, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::stamp_blueprint_cmd> )
        {
            blueprint parsed;
            std::string parse_err;
            if( !parse_blueprint_lua( payload.lua_source, parsed, parse_err ) ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    std::move( parse_err ) ),
                    0, {}, {}
                };
            }
            const blueprint rotated = rotate_blueprint( parsed, payload.rotation_steps );

            std::vector<tile_edit_record> records;
            records.reserve( rotated.cells.size() );
            for( const blueprint_cell &cell : rotated.cells ) {
                if( cell.terrain_id.empty() && cell.furniture_id.empty() ) {
                    continue;
                }
                const protocol::world_coord pos{
                    payload.origin.x + cell.dx,
                    payload.origin.y + cell.dy,
                    payload.origin.z + cell.dz
                };
                std::string old_ter;
                std::string old_furn;
                if( !world.read_tile( pos, old_ter, old_furn ) ) {
                    return zeus_exec_result{
                        core::status::failure( core::status_code::not_found,
                        "Blueprint stamp tile out of bounds" ),
                        0, {}, {}
                    };
                }
                records.push_back( tile_edit_record{
                    pos,
cell.terrain_id.empty() ? std::string{} : std::move( old_ter ),
cell.furniture_id.empty() ? std::string{} : std::move( old_furn ),
                    cell.terrain_id,
                    cell.furniture_id
                } );
            }

            const core::status st = apply_tile_batch( world, records );
            if( !st.ok() ) {
                return zeus_exec_result{ st, 0, {}, {} };
            }
            const std::size_t count = records.size();
            if( count > 0 ) {
                history_.push( make_tile_batch_undo(
                                   "stamp_blueprint:" + rotated.id, &world, std::move( records ) ) );
            }
            return zeus_exec_result{ core::status::success(), count, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::export_blueprint_cmd> )
        {
            const int min_x = std::min( payload.min_corner.x, payload.max_corner.x );
            const int max_x = std::max( payload.min_corner.x, payload.max_corner.x );
            const int min_y = std::min( payload.min_corner.y, payload.max_corner.y );
            const int max_y = std::max( payload.min_corner.y, payload.max_corner.y );
            const int min_z = std::min( payload.min_corner.z, payload.max_corner.z );
            const int max_z = std::max( payload.min_corner.z, payload.max_corner.z );

            const std::int64_t dx = static_cast<std::int64_t>( max_x ) - min_x + 1;
            const std::int64_t dy = static_cast<std::int64_t>( max_y ) - min_y + 1;
            const std::int64_t dz = static_cast<std::int64_t>( max_z ) - min_z + 1;
            if( dx <= 0 || dy <= 0 || dz <= 0 || dx > max_brush_tiles / dy ||
                dx * dy > max_brush_tiles / dz ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "Blueprint export volume exceeds safety limit" ),
                    0, {}, {}
                };
            }

            blueprint bp;
            bp.id = payload.blueprint_id.empty() ? std::string( "exported_blueprint" )
                    : payload.blueprint_id;
            bp.width = static_cast<int>( dx );
            bp.height = static_cast<int>( dy );
            bp.min_dz = 0;
            bp.max_dz = static_cast<int>( dz - 1 );
            bp.cells.reserve( static_cast<std::size_t>( dx * dy * dz ) );

            for( int z = min_z; z <= max_z; ++z ) {
                for( int y = min_y; y <= max_y; ++y ) {
                    for( int x = min_x; x <= max_x; ++x ) {
                        std::string ter;
                        std::string furn;
                        if( !world.read_tile( { x, y, z }, ter, furn ) ) {
                            return zeus_exec_result{
                                core::status::failure( core::status_code::not_found,
                                "Blueprint export tile out of bounds" ),
                                0, {}, {}
                            };
                        }
                        bp.cells.push_back( blueprint_cell{
                            x - min_x, y - min_y, z - min_z,
                            std::move( ter ), std::move( furn )
                        } );
                    }
                }
            }

            const std::size_t count = bp.cells.size();
            return zeus_exec_result{
                core::status::success(),
                count,
                {},
                export_blueprint_lua( bp )
            };
        } else if constexpr( std::is_same_v<payload_t, protocol::set_ai_order_cmd> )
        {
            if( !has_target( payload.target ) ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "set_ai_order_cmd requires a non-empty target" ),
                    0, {}, {}
                };
            }
            const core::status st = world.set_ai_order( payload );
            return zeus_exec_result{ st, st.ok() ? std::size_t{ 1 } : std::size_t{ 0 }, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::edit_property_cmd> )
        {
            if( inspect_backend == nullptr ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::precondition_failed,
                    "No inspect backend available for edit_property_cmd" ),
                    0, {}, {}
                };
            }
            if( !has_target( payload.target ) || payload.key.empty() ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "edit_property_cmd requires target and key" ),
                    0, {}, {}
                };
            }

            const inspect_apply_result ar = inspector_.apply_string_edit(
                                                *inspect_backend, payload.target, payload.key, payload.value_repr );
            if( !ar.status.ok() ) {
                return zeus_exec_result{ ar.status, 0, {}, {} };
            }

            if( ar.inverse.has_value() ) {
                const protocol::world_target target_copy = payload.target;
                const protocol::property_patch inverse_patch = *ar.inverse;
                const std::string key_copy = payload.key;
                const std::string val_copy = payload.value_repr;
                history_.push( undo_entry{
                    "edit_property:" + payload.key,
                    [inspect_backend, target_copy, inverse_patch]() -> core::status {
                        inspect_engine eng;
                        return eng.apply_typed_patch( *inspect_backend, target_copy, inverse_patch ).status;
                    },
                    [inspect_backend, target_copy, key_copy, val_copy]() -> core::status {
                        inspect_engine eng;
                        return eng.apply_string_edit( *inspect_backend, target_copy, key_copy, val_copy ).status;
                    }
                } );
            }
            return zeus_exec_result{ ar.status, 1, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::set_environment_cmd> )
        {
            if( !payload.turn_delta.has_value() && payload.weather_id.empty() ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "set_environment_cmd requires turn_delta or weather_id" ),
                    0, {}, {}
                };
            }
            const core::status st = world.set_environment( payload );
            return zeus_exec_result{ st, st.ok() ? std::size_t{ 1 } : std::size_t{ 0 }, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::undo_edit_cmd> )
        {
            if( payload.steps <= 0 ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "undo_edit_cmd steps must be positive" ),
                    0, {}, {}
                };
            }
            if( !history_.can_undo() ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::precondition_failed,
                    "Nothing to undo" ),
                    0, {}, {}
                };
            }
            std::size_t applied = 0;
            for( int i = 0; i < payload.steps && history_.can_undo(); ++i ) {
                const core::status st = history_.undo();
                if( !st.ok() ) {
                    return zeus_exec_result{ st, applied, {}, {} };
                }
                ++applied;
            }
            return zeus_exec_result{ core::status::success(), applied, {}, {} };
        } else if constexpr( std::is_same_v<payload_t, protocol::redo_edit_cmd> )
        {
            if( payload.steps <= 0 ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::invalid_argument,
                    "redo_edit_cmd steps must be positive" ),
                    0, {}, {}
                };
            }
            if( !history_.can_redo() ) {
                return zeus_exec_result{
                    core::status::failure( core::status_code::precondition_failed,
                    "Nothing to redo" ),
                    0, {}, {}
                };
            }
            std::size_t applied = 0;
            for( int i = 0; i < payload.steps && history_.can_redo(); ++i ) {
                const core::status st = history_.redo();
                if( !st.ok() ) {
                    return zeus_exec_result{ st, applied, {}, {} };
                }
                ++applied;
            }
            return zeus_exec_result{ core::status::success(), applied, {}, {} };
        } else
        {
            return zeus_exec_result{
                core::status::failure( core::status_code::unsupported,
                "Unsupported Zeus command payload" ),
                0, {}, {}
            };
        }
    }, cmd.payload );
}

} // namespace ccb::sim
