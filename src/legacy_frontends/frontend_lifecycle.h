#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_FRONTEND_LIFECYCLE_H
#define CATA_SRC_LEGACY_FRONTENDS_FRONTEND_LIFECYCLE_H

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class basecamp;
class Character;
using avatar = Character;
class game;
struct game_frontend_windows;
class input_context;
class item;
class npc;
class scent_map;
class tinymap;

namespace catacurses
{
class window;
} // namespace catacurses

namespace cata_mp
{
struct dialogue_view_prompt;
} // namespace cata_mp

namespace ccb::legacy_frontends::menus
{

point gameplay_terrain_window_dims();
bool has_gameplay_pixel_minimap();
void refresh_gameplay_pixel_minimap( bool clear_before_refresh );

void init_curses_interface_bridge();
void shutdown_curses_interface_bridge();
void set_curses_cursor_visibility_bridge( int visibility );
void refresh_frontend_invalidated_bridge();
void initialize_imgui_frontend_bridge();
bool has_curses_screen_bridge();
bool show_debug_error_prompt_ui( const std::string &formatted_report,
                                 const std::string &error_message,
                                 const std::string &instructions );
bool supports_256_colors_bridge();
void init_curses_color_pairs_bridge();
void set_imgui_alloced_pair_count_bridge( int count );
void reset_imgui_client_bridge();
void prime_imgui_frame_bridge();

struct gameplay_message_entry {
    std::string text_with_count;
    std::string elapsed_clipped;
    nc_color color;
    int type = 0;
    bool is_recent = false;
    bool in_cooldown = false;
};

void show_messages_dialog_ui(
    const std::vector<gameplay_message_entry> &history_newest_first,
    const std::vector<std::pair<int, const char *>> &msg_types,
    bool log_from_top );

void draw_messages_window_ui(
    const catacurses::window &ipk_target, int left, int top, int right, int bottom,
    const std::vector<gameplay_message_entry> &entries_newest_first,
    bool log_from_top );

void display_messages_in_window(
    const catacurses::window &ipk_target, int left, int top, int right, int bottom );

class scoped_main_ui_bridge
{
    public:
        scoped_main_ui_bridge();
        ~scoped_main_ui_bridge();
        scoped_main_ui_bridge( const scoped_main_ui_bridge & ) = delete;
        scoped_main_ui_bridge &operator=( const scoped_main_ui_bridge & ) = delete;

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

game_frontend_windows *create_game_frontend_windows();
void destroy_game_frontend_windows( game_frontend_windows *win );

void draw_scent_map_on_terrain(
    game &g_inst, const scent_map &scent, int div, const tripoint_bub_ms &center );
std::optional<tripoint_bub_ms> get_terrain_mouse_coordinates(
    const game &g_inst, const input_context &ctxt, const point &offset,
    bool center_cursor = false );

void open_item_action_menu( avatar &u, item_location loc = item_location() );
std::optional<tripoint_abs_omt> choose_teleport_location_from_map(
    const std::map<tripoint_abs_omt, std::string> &known_teleporters );
void show_dialogue_npc_om_path( npc &p );

drop_locations select_basecamp_equipment(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty );

drop_locations select_give_basecamp_equipment(
    basecamp &camp,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass );

drop_locations select_get_basecamp_equipment(
    basecamp &camp,
    tinymap *target_bay,
    const tripoint_omt_ms &target,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass );

void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items );

item_location pick_mortar_projectile(
    Character &you, int pickup_range, const std::vector<ammotype> &ammo_types );

item_location pick_dialogue_map_item(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter );

drop_locations multipick_dialogue_map_items(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter );

item_location prompt_item_pick_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    int radius );

drop_locations prompt_item_multiselect_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<std::pair<item_location, int>> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *empty_hook_source,
    const std::string &empty_msg,
    int radius );

drop_locations prompt_haul_items(
    Character &who,
    const tripoint_bub_ms &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint );

bool is_inventory_key_bound_for_avatar( char ch );
int run_exosuit_interact_ui( item *it );

void sync_active_mp_dialogue_window(
    bool reset, const cata_mp::dialogue_view_prompt &prompt );
void clear_active_mp_dialogue_window();

} // namespace ccb::legacy_frontends::menus

namespace ccb::legacy_frontends
{

bool flush_deferred_options_save( bool force = false );
bool has_pending_deferred_options_save();

} // namespace ccb::legacy_frontends

#endif // CATA_SRC_LEGACY_FRONTENDS_FRONTEND_LIFECYCLE_H
