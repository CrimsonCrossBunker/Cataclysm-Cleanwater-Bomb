#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_INTERNAL_H

#include <optional>
#include <string>
#include <vector>

#include "domains/systems/color.h"
#include "protocol/command.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::legacy_frontends::menus::choice_ui_detail
{

bool are_all_enabled_options_selected( const protocol::ChoiceSpec &spec,
                                       const std::vector<int> &picked );
void toggle_all_enabled_options( const protocol::ChoiceSpec &spec, std::vector<int> &picked );

bool use_full_interactive_l3_ui( const sim::WorldRuntime *rt ) noexcept;

bool is_free_tile_look_around_choice( const std::string &choice_id ) noexcept;

protocol::ChoiceAnswer present_ranged_target_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt );

protocol::ChoiceAnswer present_overmap_coord_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt );

protocol::ChoiceAnswer present_look_around_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt );

struct text_input_popup_layout {
    int width = 55;
    std::string title;
    std::string description;
    nc_color description_color = c_green;
    bool description_monofont = false;
    std::string identifier;
};

text_input_popup_layout build_text_input_popup_layout(
    const protocol::ChoiceSpec &spec, const std::string &prompt, int screen_cols );

std::optional<protocol::ChoiceAnswer> try_present_rich_select_one(
    const protocol::ChoiceSpec &spec, const std::string &prompt );

} // namespace ccb::legacy_frontends::menus::choice_ui_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_INTERNAL_H
