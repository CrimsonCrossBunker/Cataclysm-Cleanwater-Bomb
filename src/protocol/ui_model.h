#pragma once
#ifndef CATA_SRC_PROTOCOL_UI_MODEL_H
#define CATA_SRC_PROTOCOL_UI_MODEL_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "protocol/handles.h"

namespace ccb::protocol
{

enum class prompt_kind : std::uint8_t {
    confirm_yn = 0,
    choose_option,
    text_input,
    number_input,
    target_tile
};

struct prompt_option {
    std::string id;
    std::string label;
    bool enabled = true;
};

struct prompt_request {
    std::uint64_t prompt_id = 0;
    prompt_kind kind = prompt_kind::confirm_yn;
    std::string title;
    std::string message;
    std::vector<prompt_option> options;
};

struct prompt_response {
    std::uint64_t prompt_id = 0;
    bool accepted = false;
    std::string selected_id;
    std::string text_value;
    std::int64_t number_value = 0;
    world_coord target_coord;
};

struct inventory_item_view {
    std::int64_t uid = 0;
    std::int64_t parent_uid = 0;
    std::string type_id;
    std::string display_name;
    int charges = 1;
    int weight_grams = 0;
    int volume_ml = 0;
    bool worn = false;
    bool wielded = false;
};

struct inventory_view_model {
    actor_handle owner;
    std::vector<inventory_item_view> items;
};

struct craft_recipe_view {
    std::string recipe_id;
    std::string name;
    std::string category;
    bool craftable = false;
    int time_moves = 0;
};

struct crafting_view_model {
    actor_handle owner;
    std::vector<craft_recipe_view> recipes;
};

struct dialogue_response_view {
    int index = 0;
    std::string text;
    bool enabled = true;
};

struct dialogue_view_model {
    std::uint64_t session_id = 0;
    std::string speaker_name;
    std::string body_text;
    std::vector<dialogue_response_view> responses;
};

struct ui_panel_state {
    std::vector<prompt_request> pending_prompts;
    std::optional<inventory_view_model> inventory;
    std::optional<crafting_view_model> crafting;
    std::optional<dialogue_view_model> dialogue;
    std::vector<std::string> recent_messages;
};

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_UI_MODEL_H
