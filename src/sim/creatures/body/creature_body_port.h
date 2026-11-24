#pragma once
#ifndef CATA_SRC_SIM_CREATURES_BODY_CREATURE_BODY_PORT_H
#define CATA_SRC_SIM_CREATURES_BODY_CREATURE_BODY_PORT_H

#include <cstdint>
#include <string>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim::body
{

enum class body_part_tag : std::uint8_t {
    locomotion = 0,
    manipulator,
    sensor,
    vital,
    organ
};

struct body_part_state {
    std::string part_id;
    body_part_tag tag = body_part_tag::vital;
    int hp = 0;
    int hp_max = 0;
    float weight = 1.0f;

    bool broken() const noexcept {
        return hp <= 0;
    }
};

struct damage_application_result {
    bool target_found = false;
    bool target_killed = false;
    int total_damage_applied = 0;
    std::string hit_part_id;
};

class creature_body_iface
{
    public:
        virtual ~creature_body_iface() = default;
        virtual std::vector<body_part_state> read_parts( protocol::entity_handle target ) const = 0;
        virtual damage_application_result apply_damage(
            protocol::entity_handle target,
            const std::string &preferred_part_id,
            int raw_damage ) = 0;
};

float compute_capability_factor(
    const std::vector<body_part_state> &parts,
    body_part_tag tag ) noexcept;

} // namespace ccb::sim::body

#endif // CATA_SRC_SIM_CREATURES_BODY_CREATURE_BODY_PORT_H
