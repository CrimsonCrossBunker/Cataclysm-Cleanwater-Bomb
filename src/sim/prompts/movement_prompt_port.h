#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_MOVEMENT_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_MOVEMENT_PROMPT_PORT_H

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim::prompts
{

struct WaterAffectPromptData {
    std::vector<std::string> dissolved;
    std::vector<std::string> destroyed;
    std::vector<std::string> wet;
};

struct NonHostileMeleePrompt {
    std::string critter_name;
};

struct VerticalPromptOptionView {
    std::string label;
    std::string confirmation;
    bool enabled = true;
    bool one_way = false;
    bool unwield = false;
    bool blocker = false;
    bool danger = false;
    bool detach_vine = false;
    bool drag = false;
};

struct VerticalPromptDecision {
    std::size_t selected_index = 0;
    bool allow_one_way = false;
    bool allow_blocker = false;
    bool allow_danger = false;
    bool detach_vine = false;
    std::optional<ccb::protocol::world_coord> drag_direction;
};

class IMovementPromptPort
{
    public:
        virtual ~IMovementPromptPort() = default;

        virtual bool confirm_movement_yn( const char *source, const std::string &msg ) = 0;
        virtual bool confirm_water_affect_items( const WaterAffectPromptData &data ) = 0;
        virtual bool confirm_non_hostile_melee(
            const NonHostileMeleePrompt &prompt,
            const std::function<bool()> &still_distracted ) = 0;
        virtual std::optional<bool> query_reprogram_manhack_menu(
            const std::string &title, const std::string &opt_label ) = 0;
        virtual std::optional<ccb::protocol::world_coord> select_movement_point(
            const ccb::protocol::world_coord &origin,
            const std::vector<ccb::protocol::world_coord> &pts,
            bool up ) = 0;
        virtual bool query_vertical_move_options(
            const std::string &title,
            const std::vector<VerticalPromptOptionView> &options,
            const std::function<bool()> &unchanged,
            const std::function<bool( const std::string & )> &char_confirm,
            const std::function<bool()> &resolve_unwield,
            VerticalPromptDecision &out_decision ) = 0;
        virtual std::optional<ccb::protocol::world_coord> prompt_push_direction(
            const std::string &msg ) = 0;
        virtual bool run_autopeek_prompt( const std::function<bool()> &look_around_fn ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_point(
            const std::string &message, bool allow_vertical ) = 0;
};

bool confirm_movement_yn( const char *source, const std::string &msg );
bool confirm_water_affect_items( const WaterAffectPromptData &data );
bool confirm_non_hostile_melee( const NonHostileMeleePrompt &prompt,
                                const std::function<bool()> &still_distracted );
std::optional<bool> query_reprogram_manhack_menu( const std::string &title,
        const std::string &opt_label );
std::optional<ccb::protocol::world_coord> select_movement_point(
    const ccb::protocol::world_coord &origin,
    const std::vector<ccb::protocol::world_coord> &pts, bool up );
bool query_vertical_move_options(
    const std::string &title,
    const std::vector<VerticalPromptOptionView> &options,
    const std::function<bool()> &unchanged,
    const std::function<bool( const std::string & )> &char_confirm,
    const std::function<bool()> &resolve_unwield,
    VerticalPromptDecision &out_decision );
std::optional<ccb::protocol::world_coord> prompt_push_direction( const std::string &msg );
bool run_autopeek_prompt( const std::function<bool()> &look_around_fn );
std::optional<ccb::protocol::world_coord> choose_adjacent_point(
    const std::string &message, bool allow_vertical = false );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_MOVEMENT_PROMPT_PORT_H
