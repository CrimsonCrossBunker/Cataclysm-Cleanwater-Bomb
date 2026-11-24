#pragma once
#ifndef CATA_SRC_PROTOCOL_WORLD_VIEW_H
#define CATA_SRC_PROTOCOL_WORLD_VIEW_H

#include <cstdint>
#include <string>
#include <vector>

#include "protocol/commands.h"
#include "protocol/handles.h"

namespace ccb::protocol
{

struct tile_cell_view {
    world_coord pos;
    std::string terrain_id;
    std::string furniture_id;
    std::string field_id;
    int field_intensity = 0;
    std::uint8_t light_level = 0;
    bool seen = true;
};

struct dynamic_entity_view {
    entity_handle handle;
    std::string type_id;
    std::string display_name;
    world_coord pos;
    int hp = 0;
    int hp_max = 0;
    std::string faction_id;
};

enum class world_event_kind : std::uint8_t {
    entity_moved = 0,
    melee_strike,
    projectile_fired,
    entity_damaged,
    entity_died,
    tile_changed,
    sound_emitted,
    vfx_triggered,
    prompt_opened,
    controller_changed
};

struct world_event {
    std::uint64_t seq = 0;
    world_event_kind kind = world_event_kind::entity_moved;
    world_target actor;
    world_target target;
    world_coord from_pos;
    world_coord to_pos;
    int magnitude = 0;
    std::string tag;
    std::string text;
};

struct world_view_snapshot {
    std::int64_t turn = 0;
    world_coord origin;
    int radius = 8;
    controller_mode mode = controller_mode::attached_actor;
    actor_handle active_actor;
    std::vector<tile_cell_view> tiles;
    std::vector<dynamic_entity_view> entities;
    std::vector<world_event> events;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_WORLD_VIEW_H
