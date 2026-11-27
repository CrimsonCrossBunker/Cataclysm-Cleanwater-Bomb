#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_MOVEMENT_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_MOVEMENT_PROMPTS_H

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "coordinates.h"

namespace ccb::legacy_frontends::menus
{

struct water_affect_prompt_data {
    std::vector<std::string> dissolved;
    std::vector<std::string> destroyed;
    std::vector<std::string> wet;
};

struct non_hostile_melee_prompt {
    std::string critter_name;
};

struct vertical_prompt_option_view {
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

struct vertical_prompt_decision {
    size_t selected_index = 0;
    bool allow_one_way = false;
    bool allow_blocker = false;
    bool allow_danger = false;
    bool detach_vine = false;
    std::optional<tripoint_rel_ms> drag_direction;
};

bool confirm_movement_yn( const char *source, const std::string &msg );
bool confirm_water_affect_items( const water_affect_prompt_data &data );
bool confirm_non_hostile_melee( const non_hostile_melee_prompt &prompt,
                                const std::function<bool()> &still_distracted );
std::optional<bool> query_reprogram_manhack_menu( const std::string &title,
        const std::string &opt_label );
std::optional<tripoint_bub_ms> select_point_menu( const tripoint_bub_ms &origin,
        const std::vector<tripoint_bub_ms> &pts, bool up );
bool query_vertical_move_options( const std::string &title,
                                const std::vector<vertical_prompt_option_view> &options,
                                const std::function<bool()> &unchanged,
                                const std::function<bool( const std::string & )> &char_confirm,
                                const std::function<bool()> &resolve_unwield,
                                vertical_prompt_decision &out_decision );
std::optional<tripoint_rel_ms> prompt_push_direction( const std::string &msg );
bool run_autopeek_prompt( const std::function<bool()> &look_around_fn );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_MOVEMENT_PROMPTS_H
