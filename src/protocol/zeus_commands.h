#pragma once
#ifndef CATA_SRC_PROTOCOL_ZEUS_COMMANDS_H
#define CATA_SRC_PROTOCOL_ZEUS_COMMANDS_H

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "protocol/commands.h"
#include "protocol/handles.h"

namespace ccb::protocol
{

enum class ai_order_kind : std::uint8_t {
    idle = 0,
    move_to,
    patrol,
    guard_area,
    attack_target
};

struct spawn_entity_cmd {
    entity_kind kind = entity_kind::monster;
    std::string type_id;
    world_coord position;
    int count = 1;
    int radius = 3;
    std::string faction_id;
};

struct delete_entity_cmd {
    world_target target;
    int radius = 0;
};

struct teleport_entity_cmd {
    world_target target;
    world_coord destination;
};

struct set_terrain_brush_cmd {
    world_coord min_corner;
    world_coord max_corner;
    std::string terrain_id;
    std::string furniture_id;
};

struct stamp_blueprint_cmd {
    world_coord origin;
    int rotation_steps = 0;
    std::string lua_source;
};

struct export_blueprint_cmd {
    world_coord min_corner;
    world_coord max_corner;
    std::string blueprint_id;
};

struct set_ai_order_cmd {
    world_target target;
    ai_order_kind order = ai_order_kind::idle;
    world_coord destination;
    int radius = 6;
    std::string faction_id;
};

struct edit_property_cmd {
    world_target target;
    std::string key;
    std::string value_repr;
};

struct set_environment_cmd {
    std::optional<int> turn_delta;
    std::string weather_id;
};

struct undo_edit_cmd {
    int steps = 1;
};

struct redo_edit_cmd {
    int steps = 1;
};

using zeus_command_payload = std::variant <
                             spawn_entity_cmd,
                             delete_entity_cmd,
                             teleport_entity_cmd,
                             set_terrain_brush_cmd,
                             stamp_blueprint_cmd,
                             export_blueprint_cmd,
                             set_ai_order_cmd,
                             edit_property_cmd,
                             set_environment_cmd,
                             undo_edit_cmd,
                             redo_edit_cmd >;

struct zeus_command_envelope {
    std::uint64_t sequence = 0;
    command_authority authority = command_authority::zeus_gm;
    zeus_command_payload payload;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_ZEUS_COMMANDS_H
