#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H
#define CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H

#include <string>
#include <vector>

#include "climbing.h"
#include "item.h"

class avatar;
class Character;
class item_location;

namespace ccb::core
{
struct ui_prompt_option;
} // namespace ccb::core

namespace ccb::internal::game_split
{

bool notify_popup_or_headless( const char *source, const std::string &msg );
bool confirm_yn_or_headless( const char *source, const std::string &msg );
bool character_confirm_yn_or_headless( const Character &who, const char *source,
                                       const std::string &msg );
bool is_valid_headless_choice( const std::vector<ccb::core::ui_prompt_option> &options,
                               int chosen );
bool cancel_auto_move( Character &you, const std::string &text );
hint_rating rate_action_insert( const avatar &you, const item_location &loc );

bool is_vehicle_ladder_aid( const climbing_aid &aid );
int effective_vehicle_ladder_climb_height( const climbing_aid &aid,
        const climbing_aid::condition_list &conditions, int base_height );

// Implemented in src/game.cpp (touches cata_tiles / ImGui).
void mark_tileset_draw_cache_dirty();
float calc_imgui_text_width( const char *text );
float calc_imgui_menu_padding_width();
float calc_imgui_viewport_width();

} // namespace ccb::internal::game_split

#endif // CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H
