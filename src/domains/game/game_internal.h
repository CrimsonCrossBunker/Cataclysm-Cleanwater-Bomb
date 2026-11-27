#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H
#define CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H

#include <optional>
#include <string>
#include <vector>

#include "climbing.h"

class avatar;
class Character;
class item_location;
class map;
class monster;
class npc;
enum class hint_rating;
struct vertical_move_choices;
struct walk_move_choices;

namespace ccb::core
{
struct ui_prompt_option;
} // namespace ccb::core

namespace ccb::internal::game_split
{

struct climb_down_option_entry {
    int encoded_id = 0;
    bool enabled = true;
    int hotkey = 0;
    std::string text;
};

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
std::vector<climb_down_option_entry> collect_climb_down_options( Character &you,
        const tripoint_bub_ms &examp );
bool dispatch_grabbed_veh_move( Character &who, const tripoint_rel_ms &dp, bool stairs_move );
bool dispatch_grabbed_move( Character &who, const tripoint_rel_ms &dp, bool via_ramp,
                            bool stairs_move, const walk_move_choices *choices );

enum class autopeek_outcome {
    continue_move,
    revert_move,
    ignored_enemy
};

std::vector<std::string> get_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc );
bool prompt_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff );
void draw_sprint_trail_anim( const tripoint_bub_ms &oldpos, const char *anim_id,
                             const char *glyph );
point_rel_sm place_character( Character &who, const tripoint_bub_ms &dest_loc );
void start_hauling( Character &who, const tripoint_bub_ms &oldpos );
void on_move_effects( Character &who );
bool phasing_move( Character &who, const tripoint_bub_ms &dest_loc, bool via_ramp );
bool phasing_move_enchant( Character &who, const tripoint_bub_ms &dest_loc, int phase_distance );
bool slip_down( Character &who, bool climbing_up, const climbing_aid_id &aid );
std::optional<tripoint_bub_ms> find_or_make_stairs( Character &who, map &here, int z_after,
        bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos,
        const vertical_move_choices *choices );
bool vertical_shift( int dest_z );
void update_map( Character &who, bool z_level_changed );
bool check_safe_mode_allowed();
bool is_tileset_isometric();
void draw_hit_mon( const tripoint_bub_ms &dest_loc, const monster &critter, bool dead,
                   int dam_dealt, Character *attacker );
void open_npc_menu( npc &np );
void moving_vehicle_dismount( Character &who, const tripoint_bub_ms &dest_loc );
bool has_no_seen_monsters();
bool disable_robot( const tripoint_bub_ms &dest_loc );
autopeek_outcome evaluate_avatar_autopeek( Character &you, map &here,
        const tripoint_bub_ms &dest_loc, const tripoint_abs_ms &old_abs_pos );

// Implemented in src/game.cpp (touches cata_tiles / ImGui).
void mark_tileset_draw_cache_dirty();
float calc_imgui_text_width( const char *text );
float calc_imgui_menu_padding_width();
float calc_imgui_viewport_width();

} // namespace ccb::internal::game_split

#endif // CATA_SRC_DOMAINS_GAME_GAME_INTERNAL_H
