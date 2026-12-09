#pragma once
#ifndef CATA_SRC_SIM_WORLD_COMPONENT_CODEC_H
#define CATA_SRC_SIM_WORLD_COMPONENT_CODEC_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "protocol/component_schema.h"
#include "sim/world/blueprint.h"

namespace ccb::sim
{

struct blueprint_header_record {
    std::string id;
    int width = 0;
    int height = 0;
    int min_dz = 0;
    int max_dz = 0;
    std::uint32_t schema_version = 1;
};

struct mp_monster_snapshot_record {
    std::uint32_t nid = 0;
    std::string id;
    int x = 0;
    int y = 0;
    int z = 0;
    int hp = -1;
    int facing = -1;
    std::string nickname;
};

struct zeus_tile_snapshot_record {
    int x = 0;
    int y = 0;
    int z = 0;
    std::string terrain_id;
    std::string furniture_id;
};

struct zeus_entity_property_snapshot_record {
    std::uint64_t entity_uid = 0;
    std::uint32_t entity_kind = 0;
    int x = 0;
    int y = 0;
    int z = 0;
    int ai_order = 0;
    int order_radius = 0;
    bool has_target = false;
    int target_x = 0;
    int target_y = 0;
    int target_z = 0;
    std::string property_key;
    std::string property_value;
};

const ccb::protocol::component_schema<blueprint_header_record> &blueprint_header_schema();
const ccb::protocol::component_schema<blueprint_cell> &blueprint_cell_schema();
const ccb::protocol::component_schema<mp_monster_snapshot_record> &mp_monster_snapshot_schema();
const ccb::protocol::component_schema<zeus_tile_snapshot_record> &zeus_tile_snapshot_schema();
const ccb::protocol::component_schema<zeus_entity_property_snapshot_record> &
zeus_entity_property_snapshot_schema();

std::string encode_mp_monster_snapshot_json( const mp_monster_snapshot_record &rec );

std::vector<std::uint8_t> encode_blueprint_binary(
    const blueprint &bp,
    std::optional<ccb::protocol::schema_version_t> version_override = std::nullopt );

bool decode_blueprint_binary(
    const std::vector<std::uint8_t> &bytes,
    blueprint &out_bp,
    std::string &out_error );

std::vector<std::uint8_t> encode_zeus_tiles_binary(
    const std::vector<zeus_tile_snapshot_record> &tiles );

bool decode_zeus_tiles_binary(
    const std::vector<std::uint8_t> &bytes,
    std::vector<zeus_tile_snapshot_record> &out_tiles );

std::vector<std::uint8_t> encode_zeus_entity_snapshot_binary(
    const zeus_entity_property_snapshot_record &rec );

bool decode_zeus_entity_snapshot_binary(
    const std::vector<std::uint8_t> &bytes,
    zeus_entity_property_snapshot_record &out_rec );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_COMPONENT_CODEC_H
