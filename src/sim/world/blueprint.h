#pragma once
#ifndef CATA_SRC_SIM_WORLD_BLUEPRINT_H
#define CATA_SRC_SIM_WORLD_BLUEPRINT_H

#include <cstdint>
#include <string>
#include <vector>

namespace ccb::sim
{

struct blueprint_cell {
    int dx = 0;
    int dy = 0;
    int dz = 0;
    std::string terrain_id;
    std::string furniture_id;
};

struct blueprint {
    std::string id;
    int width = 0;
    int height = 0;
    int min_dz = 0;
    int max_dz = 0;
    std::vector<blueprint_cell> cells;
    std::uint32_t schema_version = 1;
};

blueprint rotate_blueprint( const blueprint &src, int rotation_steps );

std::string export_blueprint_lua( const blueprint &bp );

bool parse_blueprint_lua( const std::string &lua_source,
                          blueprint &out_bp,
                          std::string &out_error );

std::vector<std::uint8_t> export_blueprint_binary( const blueprint &bp );

bool parse_blueprint_binary( const std::vector<std::uint8_t> &bytes,
                             blueprint &out_bp,
                             std::string &out_error );

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_BLUEPRINT_H
