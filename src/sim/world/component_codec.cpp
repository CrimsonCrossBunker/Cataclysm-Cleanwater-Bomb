#include "sim/world/component_codec.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ccb::sim
{

const ccb::protocol::component_schema<blueprint_header_record> &blueprint_header_schema()
{
    static const ccb::protocol::component_schema<blueprint_header_record> schema{
        "blueprint_header",
        1U,
        {
            ccb::protocol::make_string_field( "id", &blueprint_header_record::id ),
            ccb::protocol::make_int_field( "width", &blueprint_header_record::width ),
            ccb::protocol::make_int_field( "height", &blueprint_header_record::height ),
            ccb::protocol::make_int_field( "min_dz", &blueprint_header_record::min_dz ),
            ccb::protocol::make_int_field( "max_dz", &blueprint_header_record::max_dz ),
            ccb::protocol::make_int_field<blueprint_header_record, std::uint32_t>(
                "schema_version", &blueprint_header_record::schema_version, 1U ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<blueprint_cell> &blueprint_cell_schema()
{
    static const ccb::protocol::component_schema<blueprint_cell> schema{
        "blueprint_cell",
        1U,
        {
            ccb::protocol::make_int_field( "dx", &blueprint_cell::dx ),
            ccb::protocol::make_int_field( "dy", &blueprint_cell::dy ),
            ccb::protocol::make_int_field( "dz", &blueprint_cell::dz ),
            ccb::protocol::make_string_field( "terrain_id", &blueprint_cell::terrain_id ),
            ccb::protocol::make_string_field( "furniture_id", &blueprint_cell::furniture_id ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<mp_monster_snapshot_record> &mp_monster_snapshot_schema()
{
    static const ccb::protocol::component_schema<mp_monster_snapshot_record> schema{
        "mp_monster_snapshot",
        1U,
        {
            ccb::protocol::make_int_field<mp_monster_snapshot_record, std::uint32_t>(
                "nid", &mp_monster_snapshot_record::nid, 0U ),
            ccb::protocol::make_string_field( "id", &mp_monster_snapshot_record::id ),
            ccb::protocol::make_int_field( "x", &mp_monster_snapshot_record::x ),
            ccb::protocol::make_int_field( "y", &mp_monster_snapshot_record::y ),
            ccb::protocol::make_int_field( "z", &mp_monster_snapshot_record::z ),
            ccb::protocol::make_int_field( "hp", &mp_monster_snapshot_record::hp, -1 ),
            ccb::protocol::make_int_field( "facing", &mp_monster_snapshot_record::facing, -1 ),
            ccb::protocol::make_string_field(
                "nickname", &mp_monster_snapshot_record::nickname ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<zeus_tile_snapshot_record> &zeus_tile_snapshot_schema()
{
    static const ccb::protocol::component_schema<zeus_tile_snapshot_record> schema{
        "zeus_tile_snapshot",
        1U,
        {
            ccb::protocol::make_int_field( "x", &zeus_tile_snapshot_record::x ),
            ccb::protocol::make_int_field( "y", &zeus_tile_snapshot_record::y ),
            ccb::protocol::make_int_field( "z", &zeus_tile_snapshot_record::z ),
            ccb::protocol::make_string_field(
                "terrain_id", &zeus_tile_snapshot_record::terrain_id ),
            ccb::protocol::make_string_field(
                "furniture_id", &zeus_tile_snapshot_record::furniture_id ),
        }
    };
    return schema;
}

const ccb::protocol::component_schema<zeus_entity_property_snapshot_record> &
zeus_entity_property_snapshot_schema()
{
    static const ccb::protocol::component_schema<zeus_entity_property_snapshot_record> schema{
        "zeus_entity_property_snapshot",
        1U,
        {
            ccb::protocol::make_int_field<zeus_entity_property_snapshot_record, std::uint64_t>(
                "entity_uid", &zeus_entity_property_snapshot_record::entity_uid, 0ULL ),
            ccb::protocol::make_int_field<zeus_entity_property_snapshot_record, std::uint32_t>(
                "entity_kind", &zeus_entity_property_snapshot_record::entity_kind, 0U ),
            ccb::protocol::make_int_field( "x", &zeus_entity_property_snapshot_record::x ),
            ccb::protocol::make_int_field( "y", &zeus_entity_property_snapshot_record::y ),
            ccb::protocol::make_int_field( "z", &zeus_entity_property_snapshot_record::z ),
            ccb::protocol::make_int_field(
                "ai_order", &zeus_entity_property_snapshot_record::ai_order ),
            ccb::protocol::make_int_field(
                "order_radius", &zeus_entity_property_snapshot_record::order_radius ),
            ccb::protocol::make_bool_field(
                "has_target", &zeus_entity_property_snapshot_record::has_target ),
            ccb::protocol::make_int_field(
                "target_x", &zeus_entity_property_snapshot_record::target_x ),
            ccb::protocol::make_int_field(
                "target_y", &zeus_entity_property_snapshot_record::target_y ),
            ccb::protocol::make_int_field(
                "target_z", &zeus_entity_property_snapshot_record::target_z ),
            ccb::protocol::make_string_field(
                "property_key", &zeus_entity_property_snapshot_record::property_key ),
            ccb::protocol::make_string_field(
                "property_value", &zeus_entity_property_snapshot_record::property_value ),
        }
    };
    return schema;
}

std::string encode_mp_monster_snapshot_json( const mp_monster_snapshot_record &rec )
{
    return ccb::protocol::encode_component_json_object(
               mp_monster_snapshot_schema(), rec, false );
}

std::vector<std::uint8_t> encode_blueprint_binary(
    const blueprint &bp,
    std::optional<ccb::protocol::schema_version_t> version_override )
{
    std::vector<std::uint8_t> out;
    out.reserve( 64 + bp.cells.size() * 48 );
    const ccb::protocol::schema_version_t ver =
        version_override.value_or( bp.schema_version );
    const blueprint_header_record hdr{
        bp.id,
        bp.width,
        bp.height,
        bp.min_dz,
        bp.max_dz,
        ver
    };
    ccb::protocol::append_encoded_component_binary(
        blueprint_header_schema(), hdr, out, ver );
    ccb::protocol::detail::append_u32(
        out, static_cast<std::uint32_t>( bp.cells.size() ) );
    for( const blueprint_cell &cell : bp.cells ) {
        ccb::protocol::append_encoded_component_binary(
            blueprint_cell_schema(), cell, out, ver );
    }
    return out;
}

bool decode_blueprint_binary(
    const std::vector<std::uint8_t> &bytes,
    blueprint &out_bp,
    std::string &out_error )
{
    std::size_t offset = 0;
    blueprint_header_record hdr;
    ccb::protocol::schema_version_t decoded_ver = 1;
    if( !ccb::protocol::decode_component_binary_at(
            blueprint_header_schema(),
            bytes.data(),
            bytes.size(),
            offset,
            hdr,
            &decoded_ver ) ) {
        out_error = "Invalid binary blueprint header";
        return false;
    }
    std::uint32_t cell_count = 0;
    if( !ccb::protocol::detail::read_u32( bytes.data(), bytes.size(), offset, cell_count ) ) {
        out_error = "Truncated binary blueprint cell count";
        return false;
    }
    blueprint parsed;
    parsed.id = std::move( hdr.id );
    parsed.width = hdr.width;
    parsed.height = hdr.height;
    parsed.min_dz = hdr.min_dz;
    parsed.max_dz = hdr.max_dz;
    parsed.schema_version = hdr.schema_version != 0 ? hdr.schema_version : decoded_ver;
    parsed.cells.reserve( cell_count );
    for( std::uint32_t i = 0; i < cell_count; ++i ) {
        blueprint_cell cell;
        if( !ccb::protocol::decode_component_binary_at(
                blueprint_cell_schema(), bytes.data(), bytes.size(), offset, cell ) ) {
            out_error = "Invalid binary blueprint cell record";
            return false;
        }
        parsed.cells.push_back( std::move( cell ) );
    }
    if( offset != bytes.size() ) {
        out_error = "Trailing bytes in binary blueprint payload";
        return false;
    }
    out_bp = std::move( parsed );
    return true;
}

std::vector<std::uint8_t> encode_zeus_tiles_binary(
    const std::vector<zeus_tile_snapshot_record> &tiles )
{
    std::vector<std::uint8_t> out;
    out.reserve( 8 + tiles.size() * 48 );
    ccb::protocol::detail::append_u32( out, static_cast<std::uint32_t>( tiles.size() ) );
    for( const zeus_tile_snapshot_record &tile : tiles ) {
        ccb::protocol::append_encoded_component_binary(
            zeus_tile_snapshot_schema(), tile, out );
    }
    return out;
}

bool decode_zeus_tiles_binary(
    const std::vector<std::uint8_t> &bytes,
    std::vector<zeus_tile_snapshot_record> &out_tiles )
{
    if( bytes.size() < 4 ) {
        return false;
    }
    std::size_t offset = 0;
    std::uint32_t count = 0;
    if( !ccb::protocol::detail::read_u32( bytes.data(), bytes.size(), offset, count ) ) {
        return false;
    }
    std::vector<zeus_tile_snapshot_record> decoded;
    decoded.reserve( count );
    for( std::uint32_t i = 0; i < count; ++i ) {
        zeus_tile_snapshot_record rec;
        if( !ccb::protocol::decode_component_binary_at(
                zeus_tile_snapshot_schema(), bytes.data(), bytes.size(), offset, rec ) ) {
            return false;
        }
        decoded.push_back( std::move( rec ) );
    }
    if( offset != bytes.size() ) {
        return false;
    }
    out_tiles = std::move( decoded );
    return true;
}

std::vector<std::uint8_t> encode_zeus_entity_snapshot_binary(
    const zeus_entity_property_snapshot_record &rec )
{
    return ccb::protocol::encode_component_binary(
               zeus_entity_property_snapshot_schema(), rec );
}

bool decode_zeus_entity_snapshot_binary(
    const std::vector<std::uint8_t> &bytes,
    zeus_entity_property_snapshot_record &out_rec )
{
    return ccb::protocol::decode_component_binary(
               zeus_entity_property_snapshot_schema(), bytes, out_rec );
}

} // namespace ccb::sim
