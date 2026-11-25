#include <cassert>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/zeus_commands.h"
#include "sim/inspect/inspector.h"
#include "sim/world/blueprint.h"
#include "sim/world/undo_stack.h"
#include "sim/world/zeus_executor.h"

namespace
{

struct coord_key {
    int x = 0;
    int y = 0;
    int z = 0;

    bool operator<( const coord_key &other ) const noexcept {
        return std::tie( z, y, x ) < std::tie( other.z, other.y, other.x );
    }
};

struct fake_tile {
    std::string terrain_id = "t_grass";
    std::string furniture_id = "f_null";
};

struct fake_entity {
    ccb::protocol::entity_handle handle;
    std::string type_id;
    ccb::protocol::world_coord pos;
    std::string faction_id;
    ccb::protocol::ai_order_kind order = ccb::protocol::ai_order_kind::idle;
    ccb::protocol::world_coord order_dest;
    int order_radius = 0;
};

class fake_zeus_world final : public ccb::sim::zeus_world_iface
{
    public:
        void set_tile( const ccb::protocol::world_coord &pos,
                       std::string ter,
                       std::string furn ) {
            tiles_[ { pos.x, pos.y, pos.z } ] = fake_tile{ std::move( ter ), std::move( furn ) };
        }

        void set_reject_terrain( std::string bad_ter ) {
            reject_terrain_ = std::move( bad_ter );
        }

        const fake_tile *find_tile( const ccb::protocol::world_coord &pos ) const {
            const auto it = tiles_.find( { pos.x, pos.y, pos.z } );
            return it == tiles_.end() ? nullptr : &it->second;
        }

        const fake_entity *find_entity( const std::uint64_t id ) const {
            const auto it = entities_.find( id );
            return it == entities_.end() ? nullptr : &it->second;
        }

        std::size_t entity_count() const noexcept {
            return entities_.size();
        }

        int turn_delta_total() const noexcept {
            return turn_delta_total_;
        }

        const std::string &weather_id() const noexcept {
            return weather_id_;
        }

        ccb::sim::zeus_spawn_result spawn_entity(
            const ccb::protocol::spawn_entity_cmd &cmd ) override {
            ccb::sim::zeus_spawn_result res;
            res.ok = true;
            for( int i = 0; i < cmd.count; ++i ) {
                const std::uint64_t id = next_id_++;
                const ccb::protocol::entity_handle handle{ cmd.kind, id, 0 };
                entities_[id] = fake_entity{
                    handle,
                    cmd.type_id,
                    ccb::protocol::world_coord{ cmd.position.x + i, cmd.position.y, cmd.position.z },
                    cmd.faction_id,
                    ccb::protocol::ai_order_kind::idle,
                    {},
                    0
                };
                res.spawned.push_back( handle );
            }
            return res;
        }

        ccb::core::status delete_entity( const ccb::protocol::world_target &target,
                                         const int /*radius*/ ) override {
            if( const auto *eh = std::get_if<ccb::protocol::entity_handle>( &target ) ) {
                if( entities_.erase( eh->id ) > 0 ) {
                    return ccb::core::status::success();
                }
                return ccb::core::status::failure( ccb::core::status_code::not_found,
                                                   "Entity not found" );
            }
            return ccb::core::status::failure( ccb::core::status_code::invalid_argument,
                                               "Expected entity_handle target" );
        }

        ccb::core::status teleport_entity( const ccb::protocol::world_target &target,
                                           const ccb::protocol::world_coord &destination,
                                           ccb::protocol::world_coord &out_previous_pos ) override {
            if( const auto *eh = std::get_if<ccb::protocol::entity_handle>( &target ) ) {
                const auto it = entities_.find( eh->id );
                if( it == entities_.end() ) {
                    return ccb::core::status::failure( ccb::core::status_code::not_found,
                                                       "Entity not found" );
                }
                out_previous_pos = it->second.pos;
                it->second.pos = destination;
                return ccb::core::status::success();
            }
            return ccb::core::status::failure( ccb::core::status_code::invalid_argument,
                                               "Expected entity_handle target" );
        }

        bool read_tile( const ccb::protocol::world_coord &pos,
                        std::string &out_terrain_id,
                        std::string &out_furniture_id ) const override {
            const auto it = tiles_.find( { pos.x, pos.y, pos.z } );
            if( it == tiles_.end() ) {
                out_terrain_id = "t_grass";
                out_furniture_id = "f_null";
                return true;
            }
            out_terrain_id = it->second.terrain_id;
            out_furniture_id = it->second.furniture_id;
            return true;
        }

        ccb::core::status write_tile( const ccb::protocol::world_coord &pos,
                                      const std::string &terrain_id,
                                      const std::string &furniture_id ) override {
            if( !reject_terrain_.empty() && terrain_id == reject_terrain_ ) {
                return ccb::core::status::failure( ccb::core::status_code::invalid_argument,
                                                   "Rejected terrain_id" );
            }
            fake_tile &tile = tiles_[ { pos.x, pos.y, pos.z } ];
            if( !terrain_id.empty() ) {
                tile.terrain_id = terrain_id;
            }
            if( !furniture_id.empty() ) {
                tile.furniture_id = furniture_id;
            }
            return ccb::core::status::success();
        }

        ccb::core::status set_ai_order( const ccb::protocol::set_ai_order_cmd &cmd ) override {
            if( const auto *eh = std::get_if<ccb::protocol::entity_handle>( &cmd.target ) ) {
                const auto it = entities_.find( eh->id );
                if( it == entities_.end() ) {
                    return ccb::core::status::failure( ccb::core::status_code::not_found,
                                                       "Entity not found" );
                }
                it->second.order = cmd.order;
                it->second.order_dest = cmd.destination;
                it->second.order_radius = cmd.radius;
                if( !cmd.faction_id.empty() ) {
                    it->second.faction_id = cmd.faction_id;
                }
                return ccb::core::status::success();
            }
            return ccb::core::status::failure( ccb::core::status_code::invalid_argument,
                                               "Expected entity_handle target" );
        }

        ccb::core::status set_environment(
            const ccb::protocol::set_environment_cmd &cmd ) override {
            if( cmd.turn_delta.has_value() ) {
                turn_delta_total_ += *cmd.turn_delta;
            }
            if( !cmd.weather_id.empty() ) {
                weather_id_ = cmd.weather_id;
            }
            return ccb::core::status::success();
        }

    private:
        std::map<coord_key, fake_tile> tiles_;
        std::map<std::uint64_t, fake_entity> entities_;
        std::uint64_t next_id_ = 100;
        std::string reject_terrain_;
        int turn_delta_total_ = 0;
        std::string weather_id_ = "clear";
};

class fake_inspect_backend final : public ccb::sim::inspect_target_iface
{
    public:
        fake_inspect_backend() {
            snapshot_.target = ccb::protocol::world_target{
                ccb::protocol::entity_handle{ ccb::protocol::entity_kind::monster, 100, 0 }
            };
            snapshot_.type_id = "mon_zombie";
            snapshot_.display_name = "zombie";
            snapshot_.fields = {
                { "hp", "HP", "stats", std::int64_t{ 80 }, false },
                { "name", "Name", "identity", std::string{ "zombie" }, false },
                { "hp_max", "Max HP", "stats", std::int64_t{ 80 }, true }
            };
        }

        bool inspect_target( const ccb::protocol::world_target &target,
                             ccb::protocol::inspect_snapshot &out_snapshot,
                             std::string &out_error ) const override {
            if( target != snapshot_.target ) {
                out_error = "Target not found";
                return false;
            }
            out_snapshot = snapshot_;
            return true;
        }

        bool apply_patch( const ccb::protocol::world_target &target,
                          const ccb::protocol::property_patch &patch,
                          ccb::protocol::property_value &out_previous_value,
                          std::string &out_error ) override {
            if( target != snapshot_.target ) {
                out_error = "Target not found";
                return false;
            }
            for( ccb::protocol::property_field &field : snapshot_.fields ) {
                if( field.key == patch.key ) {
                    out_previous_value = field.value;
                    field.value = patch.value;
                    return true;
                }
            }
            out_error = "Unknown field";
            return false;
        }

        const ccb::protocol::inspect_snapshot &snapshot() const noexcept {
            return snapshot_;
        }

    private:
        ccb::protocol::inspect_snapshot snapshot_;
};

void test_undo_stack_basics()
{
    ccb::sim::undo_stack stack( 2 );
    int value = 0;

    assert( !stack.can_undo() );
    assert( !stack.can_redo() );
    assert( !stack.undo().ok() );
    assert( !stack.redo().ok() );

    stack.push( {
        "op1",
        [&]()
        {
            value = 0;
            return ccb::core::status::success();
        },
        [&]()
        {
            value = 1;
            return ccb::core::status::success();
        }
    } );
    value = 1;

    stack.push( {
        "op2",
        [&]()
        {
            value = 1;
            return ccb::core::status::success();
        },
        [&]()
        {
            value = 2;
            return ccb::core::status::success();
        }
    } );
    value = 2;

    stack.push( {
        "op3",
        [&]()
        {
            value = 2;
            return ccb::core::status::success();
        },
        [&]()
        {
            value = 3;
            return ccb::core::status::success();
        }
    } );
    value = 3;

    // Max depth 2 dropped op1.
    assert( stack.undo_depth() == 2 );
    assert( stack.undo().ok() );
    assert( value == 2 );
    assert( stack.undo().ok() );
    assert( value == 1 );
    assert( !stack.can_undo() );
    assert( stack.redo_depth() == 2 );
    assert( stack.redo().ok() );
    assert( value == 2 );

    // Pushing clears redo.
    stack.push( {
        "op4",
        [&]()
        {
            value = 2;
            return ccb::core::status::success();
        },
        [&]()
        {
            value = 4;
            return ccb::core::status::success();
        }
    } );
    assert( !stack.can_redo() );
    stack.clear();
    assert( !stack.can_undo() );
    assert( !stack.can_redo() );
}

void test_blueprint_roundtrip_and_rotation()
{
    ccb::sim::blueprint src;
    src.id = "watchtower_slice";
    src.width = 3;
    src.height = 2;
    src.min_dz = 0;
    src.max_dz = 1;
    src.cells = {
        { 0, 0, 0, "t_wall", "f_null" },
        { 2, 0, 0, "t_door_c", "f_null" },
        { 1, 1, 1, "t_floor", "f_table" }
    };

    const std::string lua = ccb::sim::export_blueprint_lua( src );
    assert( lua.find( "return {" ) != std::string::npos );

    ccb::sim::blueprint parsed;
    std::string err;
    assert( ccb::sim::parse_blueprint_lua( lua, parsed, err ) );
    assert( err.empty() );
    assert( parsed.id == src.id );
    assert( parsed.width == 3 );
    assert( parsed.height == 2 );
    assert( parsed.min_dz == 0 );
    assert( parsed.max_dz == 1 );
    assert( parsed.cells.size() == 3 );

    // 90 deg clockwise: (dx, dy) -> (height - 1 - dy, dx), 3x2 -> 2x3
    const ccb::sim::blueprint r90 = ccb::sim::rotate_blueprint( parsed, 1 );
    assert( r90.width == 2 );
    assert( r90.height == 3 );
    assert( r90.cells[0].dx == 1 && r90.cells[0].dy == 0 && r90.cells[0].dz == 0 );
    assert( r90.cells[1].dx == 1 && r90.cells[1].dy == 2 && r90.cells[1].dz == 0 );
    assert( r90.cells[2].dx == 0 && r90.cells[2].dy == 1 && r90.cells[2].dz == 1 );

    // 180 deg clockwise: (dx, dy) -> (width - 1 - dx, height - 1 - dy)
    const ccb::sim::blueprint r180 = ccb::sim::rotate_blueprint( parsed, 2 );
    assert( r180.width == 3 );
    assert( r180.height == 2 );
    assert( r180.cells[0].dx == 2 && r180.cells[0].dy == 1 );
    assert( r180.cells[1].dx == 0 && r180.cells[1].dy == 1 );
    assert( r180.cells[2].dx == 1 && r180.cells[2].dy == 0 );

    // 270 deg clockwise (also -1 mod 4): (dx, dy) -> (dy, width - 1 - dx)
    const ccb::sim::blueprint r270 = ccb::sim::rotate_blueprint( parsed, -1 );
    assert( r270.width == 2 );
    assert( r270.height == 3 );
    assert( r270.cells[0].dx == 0 && r270.cells[0].dy == 2 );
    assert( r270.cells[1].dx == 0 && r270.cells[1].dy == 0 );
    assert( r270.cells[2].dx == 1 && r270.cells[2].dy == 1 );

    // Malformed Lua rejected cleanly.
    ccb::sim::blueprint bad_bp;
    assert( !ccb::sim::parse_blueprint_lua( "return { width = \"nope\" }", bad_bp, err ) );
    assert( !err.empty() );
}

void test_executor_authority_and_world_edits()
{
    fake_zeus_world world;
    fake_inspect_backend inspect_backend;
    ccb::sim::zeus_executor exec;

    // 1. Authority rejection for player.
    const ccb::sim::zeus_exec_result denied = exec.execute( {
        1,
        ccb::protocol::command_authority::player,
        ccb::protocol::set_terrain_brush_cmd{
            { 0, 0, 0 }, { 1, 1, 0 }, "t_floor", "f_null"
        }
    }, world );
    assert( !denied.status.ok() );
    assert( denied.status.code == ccb::core::status_code::unauthorized );

    // 2. Terrain brush (with reversed corners) + undo/redo.
    world.set_tile( { 0, 0, 0 }, "t_dirt", "f_bush" );
    const ccb::sim::zeus_exec_result brush_res = exec.execute( {
        2,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::set_terrain_brush_cmd{
            { 1, 1, 0 }, { 0, 0, 0 }, "t_floor", "f_chair"
        }
    }, world );
    assert( brush_res.status.ok() );
    assert( brush_res.affected == 4 );
    assert( exec.undo_depth() == 1 );
    assert( world.find_tile( { 0, 0, 0 } )->terrain_id == "t_floor" );
    assert( world.find_tile( { 0, 0, 0 } )->furniture_id == "f_chair" );
    assert( world.find_tile( { 1, 1, 0 } )->terrain_id == "t_floor" );

    assert( exec.execute( {
        3, ccb::protocol::command_authority::dev_mcp, ccb::protocol::undo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.find_tile( { 0, 0, 0 } )->terrain_id == "t_dirt" );
    assert( world.find_tile( { 0, 0, 0 } )->furniture_id == "f_bush" );
    assert( world.find_tile( { 1, 1, 0 } )->terrain_id == "t_grass" );
    assert( exec.redo_depth() == 1 );

    assert( exec.execute( {
        4, ccb::protocol::command_authority::script_director, ccb::protocol::redo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.find_tile( { 0, 0, 0 } )->terrain_id == "t_floor" );

    // 3. Export multi-Z blueprint and stamp rotated + undo.
    world.set_tile( { 2, 0, 1 }, "t_metal_floor", "f_console" );
    const ccb::sim::zeus_exec_result exp_res = exec.execute( {
        5,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::export_blueprint_cmd{ { 0, 0, 0 }, { 2, 0, 1 }, "bunker" }
    }, world );
    assert( exp_res.status.ok() );
    assert( exp_res.affected == 6 );
    assert( !exp_res.exported_lua.empty() );

    const ccb::sim::zeus_exec_result stamp_res = exec.execute( {
        6,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::stamp_blueprint_cmd{ { 10, 10, 0 }, 1, exp_res.exported_lua }
    }, world );
    assert( stamp_res.status.ok() );
    assert( stamp_res.affected == 6 );
    // Exported 3x1x2 (dx 0..2, dy 0, dz 0..1) rotated 90 deg -> dx=0, dy=0..2.
    assert( world.find_tile( { 10, 10, 0 } )->terrain_id == "t_floor" );
    assert( world.find_tile( { 10, 12, 1 } )->terrain_id == "t_metal_floor" );
    assert( world.find_tile( { 10, 12, 1 } )->furniture_id == "f_console" );

    assert( exec.execute( {
        7, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.find_tile( { 10, 12, 1 } )->terrain_id == "t_grass" );

    // 4. Spawn + AI order + teleport + undo/redo + delete.
    const ccb::sim::zeus_exec_result spawn_res = exec.execute( {
        8,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::spawn_entity_cmd{
            ccb::protocol::entity_kind::monster, "mon_zombie", { 5, 5, 0 }, 1, 2, "zombie"
        }
    }, world );
    assert( spawn_res.status.ok() );
    assert( spawn_res.spawned.size() == 1 );
    const ccb::protocol::entity_handle mon = spawn_res.spawned[0];
    assert( world.entity_count() == 1 );

    assert( exec.execute( {
        9,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::set_ai_order_cmd{
            ccb::protocol::world_target{ mon },
            ccb::protocol::ai_order_kind::guard_area,
            { 6, 6, 0 },
            4,
            "cult"
        }
    }, world ).status.ok() );
    assert( world.find_entity( mon.id )->order == ccb::protocol::ai_order_kind::guard_area );
    assert( world.find_entity( mon.id )->faction_id == "cult" );

    const ccb::sim::zeus_exec_result tp_res = exec.execute( {
        10,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::teleport_entity_cmd{ ccb::protocol::world_target{ mon }, { 20, 21, 1 } }
    }, world );
    assert( tp_res.status.ok() );
    assert( world.find_entity( mon.id )->pos == ( ccb::protocol::world_coord{ 20, 21, 1 } ) );

    assert( exec.execute( {
        11, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.find_entity( mon.id )->pos == ( ccb::protocol::world_coord{ 5, 5, 0 } ) );

    assert( exec.execute( {
        12, ccb::protocol::command_authority::zeus_gm, ccb::protocol::redo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.find_entity( mon.id )->pos == ( ccb::protocol::world_coord{ 20, 21, 1 } ) );

    // Undo teleport, then undo spawn (deletes entity), then redo spawn.
    assert( exec.execute( {
        13, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 2 }
    }, world ).status.ok() );
    assert( world.entity_count() == 0 );
    assert( exec.execute( {
        14, ccb::protocol::command_authority::zeus_gm, ccb::protocol::redo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.entity_count() == 1 );
    // Undo respawned entity cleanly (proves handle update on redo).
    assert( exec.execute( {
        15, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 1 }
    }, world ).status.ok() );
    assert( world.entity_count() == 0 );

    // Re-spawn and test explicit delete_entity_cmd.
    const ccb::sim::zeus_exec_result spawn2 = exec.execute( {
        16,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::spawn_entity_cmd{
            ccb::protocol::entity_kind::monster, "mon_zombie", { 5, 5, 0 }, 1, 2, "zombie"
        }
    }, world );
    assert( spawn2.status.ok() );
    assert( exec.execute( {
        17,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::delete_entity_cmd{ ccb::protocol::world_target{ spawn2.spawned[0] }, 0 }
    }, world ).status.ok() );
    assert( world.entity_count() == 0 );

    // 5. Environment edit.
    const ccb::sim::zeus_exec_result env_res = exec.execute( {
        18,
        ccb::protocol::command_authority::dev_mcp,
        ccb::protocol::set_environment_cmd{ 120, "acid_drizzle" }
    }, world );
    assert( env_res.status.ok() );
    assert( world.turn_delta_total() == 120 );
    assert( world.weather_id() == "acid_drizzle" );

    // 6. Property edit + undo/redo.
    const ccb::protocol::world_target prop_target{
        ccb::protocol::entity_handle{ ccb::protocol::entity_kind::monster, 100, 0 }
    };
    assert( !exec.execute( {
        19,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::edit_property_cmd{ prop_target, "hp", "45" }
    }, world, nullptr ).status.ok() );

    const ccb::sim::zeus_exec_result edit_res = exec.execute( {
        20,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::edit_property_cmd{ prop_target, "hp", "45" }
    }, world, &inspect_backend );
    assert( edit_res.status.ok() );
    assert( std::get<std::int64_t>( inspect_backend.snapshot().fields[0].value ) == 45 );

    assert( exec.execute( {
        21, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 1 }
    }, world, &inspect_backend ).status.ok() );
    assert( std::get<std::int64_t>( inspect_backend.snapshot().fields[0].value ) == 80 );

    assert( exec.execute( {
        22, ccb::protocol::command_authority::zeus_gm, ccb::protocol::redo_edit_cmd{ 1 }
    }, world, &inspect_backend ).status.ok() );
    assert( std::get<std::int64_t>( inspect_backend.snapshot().fields[0].value ) == 45 );
}

} // namespace

int main()
{
    test_undo_stack_basics();
    test_blueprint_roundtrip_and_rotation();
    test_executor_authority_and_world_edits();
    return 0;
}
