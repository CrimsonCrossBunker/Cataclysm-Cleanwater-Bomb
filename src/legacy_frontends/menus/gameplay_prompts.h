#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "color.h"
#include "coordinates.h"
#include "item_location.h"
#include "point.h"
#include "units.h"

class avatar;
class basecamp;
class Character;
struct computer_terminal_window;
class Creature;
class game;
struct game_frontend_windows;
class input_context;
class map;
class scent_map;
class tinymap;

namespace catacurses
{
class window;
} // namespace catacurses

namespace ccb::legacy_frontends::menus
{

constexpr int GAMEPLAY_PROMPT_CANCEL = -1027;

struct gameplay_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;
    bool use_empty_input_event = false;
    bool header_yellow = false;
    std::string binding;

    gameplay_menu_option() = default;
    gameplay_menu_option( int retval_, std::string id_, std::string label_,
                          bool enabled_ = true, int hotkey_ = -1,
                          std::string desc_ = {}, std::string col2_ = {},
                          bool use_empty_input_event_ = false,
                          bool header_yellow_ = false,
                          std::string binding_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ),
        use_empty_input_event( use_empty_input_event_ ),
        header_yellow( header_yellow_ ),
        binding( std::move( binding_ ) ) {}
};

struct gameplay_menu_config {
    std::string title;
    std::string text;
    std::string input_category;
    bool allow_cancel = true;
    bool allow_anykey = false;
    bool desc_enabled = false;
    bool hilight_disabled = false;
    int initial_selected = 0;
};

bool is_gameplay_prompt_headless();

bool confirm_gameplay_yn( const char *source, const std::string &msg );
int confirm_gameplay_ynq( const char *source, const std::string &msg );
bool notify_gameplay_popup( const char *source, const std::string &msg, int flags = 0 );
bool notify_gameplay_popup_getkey( const char *source, const std::string &msg );
bool notify_gameplay_popup_ontop( const char *source, const std::string &msg );

int choose_gameplay_menu( const char *source, const gameplay_menu_config &config,
                          const std::vector<gameplay_menu_option> &options,
                          int *out_selected = nullptr,
                          std::string *out_ret_act = nullptr );

int choose_gameplay_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids = {},
                           bool allow_cancel = true );

std::optional<int> prompt_gameplay_int(
    const char *source, const std::string &title, int default_val,
    int width = 34, const std::string &desc = {} );

std::optional<int> prompt_gameplay_int_labeled(
    const char *source, int width, int default_val,
    const std::string &label, const std::string &desc = {} );

std::optional<std::string> prompt_gameplay_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, int max_length = 0,
    bool only_digits = false, bool desc_monofont = false );

std::optional<std::string> prompt_gameplay_text(
    const char *source, const std::string &title,
    const std::string &default_val = {}, int width = 55,
    const std::string &desc = {}, int max_length = 0,
    bool only_digits = false );

int prompt_gameplay_getkey( const char *source, const std::string &msg );

int prompt_terminal_ynq(
    const char *source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal );

bool wait_terminal_any_key( const char *source, const std::string &msg,
                            const std::function<void()> &redraw_terminal );

std::optional<tripoint_abs_omt> prompt_gameplay_omt_point(
    const std::string &message, int z_level = 0 );

std::optional<int> prompt_gameplay_query_int(
    const char *source, const std::string &msg, bool show_default = false,
    int default_val = 0 );

void wait_gameplay_any_key();
bool navigate_gameplay_list( const std::string &action, int &val, int page_delta, int size,
                             bool wrap );

int choose_gameplay_point_menu(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<tripoint_bub_ms> &locations );

int choose_gameplay_point_menu(
    const char *source, const gameplay_menu_config &config,
    const std::vector<gameplay_menu_option> &options,
    const std::vector<tripoint_bub_ms> &locations );

std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase );

void prompt_portal_storm_ack( const std::string &text );

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    bool on_top = false, bool wait_msg = false );

void show_gameplay_wait_spinner( const std::string &msg );

void show_gameplay_progress_popup( game &g_inst, const std::string &wait_message );

void reset_gameplay_wait_popup( game &g_inst );

void redraw_gameplay_ui();
void redraw_invalidated_gameplay_ui();
int gameplay_ui_stack_depth();
void copy_text_to_clipboard( const std::string &text );
bool is_imgui_clear_pending();
void show_gameplay_wait_overlay( game &g_inst, const std::string &wait_message );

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

enum class autodrive_overlay_color {
    red = 0,
    green,
    yellow,
    bright_yellow,
    cyan,
    white,
};

int autodrive_overlay_color_code( autodrive_overlay_color c );
void show_blood_test_results( const std::vector<std::string> &effect_descriptions,
                              const std::vector<nc_color> &colors );

class scoped_gameplay_status_popup
{
    public:
        scoped_gameplay_status_popup();
        ~scoped_gameplay_status_popup();
        scoped_gameplay_status_popup( const scoped_gameplay_status_popup & ) = delete;
        scoped_gameplay_status_popup &operator=( const scoped_gameplay_status_popup & ) = delete;

        void update( const std::string &msg, bool pump_events = false );

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

class scoped_gameplay_deathcam_popup
{
    public:
        explicit scoped_gameplay_deathcam_popup( const std::string &msg );
        ~scoped_gameplay_deathcam_popup();
        scoped_gameplay_deathcam_popup( const scoped_gameplay_deathcam_popup & ) = delete;
        scoped_gameplay_deathcam_popup &operator=( const scoped_gameplay_deathcam_popup & ) = delete;

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

class scoped_gameplay_world_gen_wait
{
    public:
        explicit scoped_gameplay_world_gen_wait( const std::string &msg );
        ~scoped_gameplay_world_gen_wait();
        scoped_gameplay_world_gen_wait( const scoped_gameplay_world_gen_wait & ) = delete;
        scoped_gameplay_world_gen_wait &operator=( const scoped_gameplay_world_gen_wait & ) = delete;

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

void show_gameplay_scrollable_text( const std::string &title, const std::string &text );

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

class scoped_computer_terminal_ui
{
    public:
        scoped_computer_terminal_ui(
            computer_terminal_window &win, std::function<void()> on_redraw );
        ~scoped_computer_terminal_ui();
        scoped_computer_terminal_ui( const scoped_computer_terminal_ui & ) = delete;
        scoped_computer_terminal_ui &operator=( const scoped_computer_terminal_ui & ) = delete;

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

game_frontend_windows *create_game_frontend_windows();
void destroy_game_frontend_windows( game_frontend_windows *win );

computer_terminal_window *create_computer_terminal_window();
void destroy_computer_terminal_window( computer_terminal_window *win );
int computer_terminal_window_width( const computer_terminal_window *win );
int computer_terminal_window_height( const computer_terminal_window *win );
void refresh_computer_terminal_window(
    computer_terminal_window *win, int left, int top,
    const std::vector<std::pair<int, std::string>> &lines );

void display_messages_in_window(
    const catacurses::window &ipk_target, int left, int top, int right, int bottom );

void draw_scent_map_on_terrain(
    game &g_inst, const scent_map &scent, int div, const tripoint_bub_ms &center );
void draw_terrain_printz(
    game &g_inst, const point &p, const nc_color &fg, const std::string &text );
void draw_terrain_putch(
    game &g_inst, const point &p, const nc_color &fg, int ch );
void draw_terrain_putch(
    game &g_inst, const point &p, const nc_color &fg, const std::string &ch );
void draw_terrain_creature(
    game &g_inst, const Creature &critter, const point_bub_ms &origin, bool inverted );
void draw_terrain_creature(
    game &g_inst, const Creature &critter, const tripoint_bub_ms &origin, bool inverted );
void draw_terrain_highlight_tile(
    game &g_inst, const map &here, const tripoint_bub_ms &p,
    const std::optional<tripoint_bub_ms> &center = std::nullopt );
std::optional<tripoint_bub_ms> get_terrain_mouse_coordinates(
    const game &g_inst, const input_context &ctxt, const point &offset,
    bool center_cursor = false );
void set_imgui_alloced_pair_count_bridge( int count );
void reset_imgui_client_bridge();
void prime_imgui_frame_bridge();
void open_item_action_menu( avatar &u, item_location loc = item_location() );
std::optional<tripoint_abs_omt> choose_teleport_location_from_map(
    const std::map<tripoint_abs_omt, std::string> &known_teleporters );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H
