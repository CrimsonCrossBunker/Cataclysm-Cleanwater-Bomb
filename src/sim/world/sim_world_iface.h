#pragma once
#ifndef CATA_SRC_SIM_WORLD_SIM_WORLD_IFACE_H
#define CATA_SRC_SIM_WORLD_SIM_WORLD_IFACE_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim
{

struct actor_summary {
    protocol::actor_handle handle;
    std::string name;
    protocol::world_coord pos;
    bool is_player_avatar = false;
    bool alive = true;
};

class sim_world_iface
{
    public:
        virtual ~sim_world_iface() = default;
        virtual std::int64_t current_turn() const = 0;
        virtual bool actor_exists( protocol::actor_handle handle ) const = 0;
        virtual std::optional<protocol::world_coord> actor_position(
            protocol::actor_handle handle ) const = 0;
        virtual std::vector<actor_summary> list_actors_near(
            protocol::world_coord origin, int radius ) const = 0;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_SIM_WORLD_IFACE_H
