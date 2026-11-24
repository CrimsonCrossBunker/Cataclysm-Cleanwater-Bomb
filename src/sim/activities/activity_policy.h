#pragma once
#ifndef CATA_SRC_SIM_ACTIVITIES_ACTIVITY_POLICY_H
#define CATA_SRC_SIM_ACTIVITIES_ACTIVITY_POLICY_H

#include <cstdint>

#include "sim/control/prompt_queue.h"

namespace ccb::sim::activities
{

enum class interrupt_reason : std::uint8_t {
    none = 0,
    hostile_spotted,
    danger_tile,
    low_stamina,
    pain
};

struct activity_step_decision {
    bool should_continue = true;
    bool finished = false;
    std::uint64_t prompt_id = 0;
};

activity_step_decision evaluate_activity_tick( int moves_left,
        interrupt_reason reason,
        bool auto_ignore_interrupts,
        prompt_queue &prompts );

} // namespace ccb::sim::activities

#endif // CATA_SRC_SIM_ACTIVITIES_ACTIVITY_POLICY_H
