#include <cassert>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include "protocol/component_schema.h"
#include "protocol/commands.h"
#include "protocol/zeus_commands.h"
#include "sim/inspect/inspector.h"
#include "sim/world/blueprint.h"
#include "sim/world/component_codec.h"
#include "sim/world/undo_stack.h"
#include "sim/world/zeus_executor.h"

namespace
{

struct evolution_sample {
    int calories = 0;
    double ratio = 0.0;
    std::string label;
    bool upgraded_flag = false;
};

const ccb::protocol::component_schema<evolution_sample> &evolution_sample_schema_v2()
{
    static const ccb::protocol::component_schema<evolution_sample> schema{
        "evolution_sample",
        32U,
        {
            ccb::protocol::make_int_field(
                "calories",
                &evolution_sample::calories,
                0,
                1U,
                "legacy_kcal",
                ccb::protocol::legacy_scale_rule{ 31U, 1000, 1, true } ),
            ccb::protocol::make_double_field(
                "ratio", &evolution_sample::ratio, 1.5, 1U ),
            ccb::protocol::make_string_field(
                "label", &evolution_sample::label, "default_label", 1U ),
            ccb::protocol::make_bool_field(
                "upgraded_flag", &evolution_sample::upgraded_flag, true, 32U ),
        }
    };
    return schema;
}

class fake_codec_world final : public ccb::sim::zeus_world_iface
{
    public:
        void set_tile( const ccb::protocol::world_coord &pos,
                       std::string ter,
                       std::string furn ) {
            tiles_[pos_key( pos )] = { std::move( ter ), std::move( furn ) };
        }

        std::pair<std::string, std::string> tile_at( const ccb::protocol::world_coord &pos ) const {
            const auto it = tiles_.find( pos_key( pos ) );
            return it == tiles_.end()
                   ? std::pair<std::string, std::string>{ "t_grass", "f_null" }
                   : it->second;
        }

        ccb::sim::zeus_spawn_result spawn_entity(
            const ccb::protocol::spawn_entity_cmd & ) override {
            return {};
        }

        ccb::core::status delete_entity( const ccb::protocol::world_target &, int ) override {
            return ccb::core::status::success();
        }

        ccb::core::status teleport_entity( const ccb::protocol::world_target &target,
                                           const ccb::protocol::world_coord &dest,
                                           ccb::protocol::world_coord &out_prev ) override {
            const auto *er = std::get_if<ccb::protocol::entity_ref>( &target );
            const std::uint64_t id = er != nullptr ? er->raw_id() : 0ULL;
            auto it = entity_pos_.find( id );
            out_prev = it == entity_pos_.end() ? ccb::protocol::world_coord{ 0, 0, 0 } : it->second;
            entity_pos_[id] = dest;
            return ccb::core::status::success();
        }

        ccb::protocol::world_coord entity_pos( std::uint64_t id ) const {
            const auto it = entity_pos_.find( id );
            return it == entity_pos_.end() ? ccb::protocol::world_coord{} : it->second;
        }

        void set_entity_pos( std::uint64_t id, ccb::protocol::world_coord pos ) {
            entity_pos_[id] = pos;
        }

        bool read_tile( const ccb::protocol::world_coord &pos,
                        std::string &out_ter,
                        std::string &out_furn ) const override {
            const auto p = tile_at( pos );
            out_ter = p.first;
            out_furn = p.second;
            return true;
        }

        ccb::core::status write_tile( const ccb::protocol::world_coord &pos,
                                      const std::string &ter_id,
                                      const std::string &furn_id ) override {
            tiles_[pos_key( pos )] = {
                ter_id.empty() ? "t_grass" : ter_id,
                furn_id.empty() ? "f_null" : furn_id
            };
            return ccb::core::status::success();
        }

        ccb::core::status set_ai_order( const ccb::protocol::set_ai_order_cmd & ) override {
            return ccb::core::status::success();
        }

        ccb::core::status set_environment( const ccb::protocol::set_environment_cmd & ) override {
            return ccb::core::status::success();
        }

    private:
        using key_t = std::tuple<int, int, int>;
        static key_t pos_key( const ccb::protocol::world_coord &p ) {
            return std::make_tuple( p.z, p.y, p.x );
        }
        std::map<key_t, std::pair<std::string, std::string>> tiles_;
        std::map<std::uint64_t, ccb::protocol::world_coord> entity_pos_;
};

void test_schema_binary_json_and_migration()
{
    const auto &schema = evolution_sample_schema_v2();

    // 1. Legacy v31 payload omits upgraded_flag (min_schema_version = 32) and stores kcal.
    evolution_sample src_v31{ 42, 2.25, "line\t1\n\"quoted\"", false };
    const std::vector<std::uint8_t> legacy_bytes =
        ccb::protocol::encode_component_binary( schema, src_v31, 31U );

    evolution_sample decoded_v31;
    ccb::protocol::schema_version_t seen_ver = 0;
    assert( ccb::protocol::decode_component_binary(
                schema, legacy_bytes, decoded_v31, &seen_ver ) );
    assert( seen_ver == 31U );
    assert( decoded_v31.calories == 42000 );
    assert( decoded_v31.ratio == 2.25 );
    assert( decoded_v31.label == "line\t1\n\"quoted\"" );
    assert( decoded_v31.upgraded_flag ); // injected default from schema v32

    // 2. Modern v32 payload does NOT re-scale calories.
    evolution_sample src_v32{ 42000, 3.5, "clean", false };
    const std::vector<std::uint8_t> modern_bytes =
        ccb::protocol::encode_component_binary( schema, src_v32 );
    evolution_sample decoded_v32;
    assert( ccb::protocol::decode_component_binary(
                schema, modern_bytes, decoded_v32, &seen_ver ) );
    assert( seen_ver == 32U );
    assert( decoded_v32.calories == 42000 );
    assert( !decoded_v32.upgraded_flag );

    // 3. JSON wire encoding preserves escaping & schema_version.
    const std::string wire =
        ccb::protocol::encode_component_json_object( schema, src_v31, true );
    assert( wire.find( "\"schema_version\":32" ) != std::string::npos );
    assert( wire.find( "\"label\":\"line\\t1\\n\\\"quoted\\\"\"" ) != std::string::npos );
}

void test_mp_monster_snapshot_codec()
{
    ccb::sim::mp_monster_snapshot_record rec;
    rec.nid = 77U;
    rec.id = "mon_zombie_tough";
    rec.x = 12;
    rec.y = -4;
    rec.z = 1;
    rec.hp = 95;
    rec.facing = 0;
    rec.nickname = "Tank \"01\"";

    const std::string json_wire = ccb::sim::encode_mp_monster_snapshot_json( rec );
    assert( json_wire ==
            "{\"nid\":77,\"id\":\"mon_zombie_tough\",\"x\":12,\"y\":-4,\"z\":1,"
            "\"hp\":95,\"facing\":0,\"nickname\":\"Tank \\\"01\\\"\"}" );

    const std::vector<std::uint8_t> bin =
        ccb::protocol::encode_component_binary( ccb::sim::mp_monster_snapshot_schema(), rec );
    ccb::sim::mp_monster_snapshot_record decoded;
    assert( ccb::protocol::decode_component_binary(
                ccb::sim::mp_monster_snapshot_schema(), bin, decoded ) );
    assert( decoded.nid == 77U );
    assert( decoded.id == rec.id );
    assert( decoded.x == 12 && decoded.y == -4 && decoded.z == 1 );
    assert( decoded.hp == 95 && decoded.facing == 0 );
    assert( decoded.nickname == rec.nickname );
}

void test_blueprint_and_zeus_snapshot_roundtrip()
{
    ccb::sim::blueprint bp;
    bp.id = "codec_outpost";
    bp.width = 2;
    bp.height = 2;
    bp.min_dz = 0;
    bp.max_dz = 0;
    bp.cells = {
        { 0, 0, 0, "t_concrete", "f_table" },
        { 1, 1, 0, "t_wall_metal", "f_null" }
    };

    const std::string lua = ccb::sim::export_blueprint_lua( bp );
    assert( lua.find( "schema_version = 1" ) != std::string::npos );
    ccb::sim::blueprint parsed_lua;
    std::string err;
    assert( ccb::sim::parse_blueprint_lua( lua, parsed_lua, err ) );
    assert( parsed_lua.schema_version == 1U );
    assert( parsed_lua.cells.size() == 2 );

    // Legacy Lua without schema_version still parses with default schema_version = 1.
    ccb::sim::blueprint legacy_lua_parsed;
    assert( ccb::sim::parse_blueprint_lua(
                "return { id = \"old\", width = 1, height = 1, min_dz = 0, max_dz = 0, "
                "cells = { { dx = 0, dy = 0, dz = 0, terrain_id = \"t_floor\", furniture_id = \"f_null\" } } }",
                legacy_lua_parsed,
                err ) );
    assert( legacy_lua_parsed.schema_version == 1U );
    assert( legacy_lua_parsed.id == "old" );

    const std::vector<std::uint8_t> bp_bin = ccb::sim::export_blueprint_binary( bp );
    ccb::sim::blueprint parsed_bin;
    assert( ccb::sim::parse_blueprint_binary( bp_bin, parsed_bin, err ) );
    assert( parsed_bin.id == bp.id );
    assert( parsed_bin.width == 2 && parsed_bin.height == 2 );
    assert( parsed_bin.cells.size() == 2 );
    assert( parsed_bin.cells[0].furniture_id == "f_table" );
    assert( parsed_bin.cells[1].terrain_id == "t_wall_metal" );

    // Zeus tile + teleport undo/redo rollback through binary component blobs
    fake_codec_world world;
    world.set_tile( { 3, 4, 0 }, "t_dirt", "f_bush" );
    world.set_entity_pos( 99ULL, { 1, 2, 0 } );
    ccb::sim::zeus_executor exec;

    assert( exec.execute( {
        1,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::set_terrain_brush_cmd{
            { 3, 4, 0 }, { 3, 4, 0 }, "t_pavement", "f_chair"
        }
    }, world ).status.ok() );
    assert( world.tile_at( { 3, 4, 0 } ).first == "t_pavement" );
    assert( world.tile_at( { 3, 4, 0 } ).second == "f_chair" );

    assert( exec.execute( {
        2,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::teleport_entity_cmd{
            ccb::protocol::world_target{
                ccb::protocol::entity_ref::from_raw( ccb::protocol::entity_kind::monster, 99ULL )
            },
            { 10, 20, 0 }
        }
    }, world ).status.ok() );
    assert( world.entity_pos( 99ULL ).x == 10 );
    assert( world.entity_pos( 99ULL ).y == 20 );

    // Undo both, then redo both
    assert( exec.execute( {
        3, ccb::protocol::command_authority::zeus_gm, ccb::protocol::undo_edit_cmd{ 2 }
    }, world ).status.ok() );
    assert( world.entity_pos( 99ULL ).x == 1 && world.entity_pos( 99ULL ).y == 2 );
    assert( world.tile_at( { 3, 4, 0 } ).first == "t_dirt" );
    assert( world.tile_at( { 3, 4, 0 } ).second == "f_bush" );

    assert( exec.execute( {
        4, ccb::protocol::command_authority::zeus_gm, ccb::protocol::redo_edit_cmd{ 2 }
    }, world ).status.ok() );
    assert( world.tile_at( { 3, 4, 0 } ).first == "t_pavement" );
    assert( world.entity_pos( 99ULL ).x == 10 && world.entity_pos( 99ULL ).y == 20 );

    // Binary snapshot payload verification directly
    ccb::sim::undo_stack direct_stack;
    std::string applied = "initial";
    ccb::sim::zeus_entity_property_snapshot_record before_prop;
    before_prop.property_key = "name";
    before_prop.property_value = "initial";
    ccb::sim::zeus_entity_property_snapshot_record after_prop = before_prop;
    after_prop.property_value = "updated";
    ccb::sim::undo_entry direct_entry{
        "prop",
        [&]() {
            return ccb::core::status::success();
        },
        [&]() {
            return ccb::core::status::success();
        },
        1U,
        ccb::sim::encode_zeus_entity_snapshot_binary( before_prop ),
        ccb::sim::encode_zeus_entity_snapshot_binary( after_prop )
    };
    assert( !direct_entry.before_blob.empty() );
    assert( !direct_entry.after_blob.empty() );
    ccb::sim::zeus_entity_property_snapshot_record decoded_prop;
    assert( ccb::sim::decode_zeus_entity_snapshot_binary( direct_entry.after_blob, decoded_prop ) );
    assert( decoded_prop.property_value == "updated" );
    direct_stack.push( std::move( direct_entry ) );
    assert( direct_stack.undo().ok() );
    ( void )applied;
}

} // namespace

int main()
{
    test_schema_binary_json_and_migration();
    test_mp_monster_snapshot_codec();
    test_blueprint_and_zeus_snapshot_roundtrip();
    return 0;
}
