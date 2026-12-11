#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/prompts/session_prompt_port.h"
#include "sim/session/legacy_runtime_bridge.h"
#include "sim/session/viewport_presentation_port.h"

class Creature {};
class Character {};
using avatar = Character;
class npc : public Character {};
class monster {};
class item {};
class item_location {
    public:
        int tag = 0;
};
class known_magic {};
class spell {};
class aim_activity_actor {};
class turret_data {};
class vehicle {};
class player_morale {};
class faction_manager {};
class diary {};
class help {};
class end_screen_data {};
class safemode {};
class color_manager {};
class live_view {};
struct dialogue {};
struct talk_topic {
    std::string id;
};
struct view_action {
    int code = 0;
};
struct weather_printable {};
struct input_event {};
enum action_id : int {
    ACTION_TEST_NONE = 0,
    ACTION_TEST_KB = 42
};
enum peek_act : int {
    PEEK_TEST_NONE = 0,
    PEEK_TEST_MOVE = 2
};
namespace auto_pickup
{
class npc_settings {};
} // namespace auto_pickup
namespace cata_mp
{
struct dialogue_view_prompt {
    int seq = 0;
};
} // namespace cata_mp

namespace
{

namespace sp = ccb::sim::prompts;
namespace ss = ccb::sim::session;
using ccb::protocol::world_coord;

class MockSessionPromptPort final : public sp::ISessionPromptPort
{
    public:
        int calls = 0;
        std::string last_option_cycled;
        spell dummy_spell;

        bool handle_player_turn_action() override {
            ++calls;
            return true;
        }
        action_id display_keybindings_menu( const bool /*permit_execute_action*/ ) override {
            ++calls;
            return ACTION_TEST_KB;
        }
        void run_computer_terminal_ui(
            const std::function<void( int width, int height )> &run_body,
            const std::function<void()> &on_redraw ) override {
            ++calls;
            if( on_redraw ) {
                on_redraw();
            }
            if( run_body ) {
                run_body( 80, 25 );
            }
        }
        void inv_map_splice_item_into(
            const std::function<bool( const item & )> & /*filter*/,
            const std::string & /*title*/, const int /*radius*/,
            const std::string & /*none_message*/, item_location &out_selected ) override {
            ++calls;
            out_selected.tag = 77;
        }
        void inv_map_splice_loc_into(
            const std::function<bool( const item_location & )> & /*filter*/,
            const std::string & /*title*/, const int /*radius*/,
            const std::string & /*none_message*/, item_location &out_selected ) override {
            ++calls;
            out_selected.tag = 88;
        }
        void reload_item_menu() override {
            ++calls;
        }
        void item_action_menu_default() override {
            ++calls;
        }
        void item_action_menu_for( const item_location & /*loc*/ ) override {
            ++calls;
        }
        std::vector<world_coord> run_target_ui( const sp::TargetUiRequest & /*req*/ ) override {
            ++calls;
            return { world_coord{ 1, 2, 0 }, world_coord{ 2, 3, 0 } };
        }
        std::optional<world_coord> look_around_simple() override {
            ++calls;
            return world_coord{ 10, 11, -1 };
        }
        void look_around_ext_into(
            sp::LookAroundRequest &req,
            sp::LookAroundResponse &out_res,
            std::optional<view_action> *const out_selection ) override {
            ++calls;
            req.center_bub = world_coord{ 9, 8, 0 };
            out_res.position_bub = world_coord{ 9, 8, 0 };
            out_res.peek_action = PEEK_TEST_MOVE;
            if( out_selection != nullptr ) {
                *out_selection = view_action{ 5 };
            }
        }
        void run_dialogue_conversation_loop(
            dialogue & /*d*/, const sp::DialogueSessionUiConfig & /*cfg*/ ) override {
            ++calls;
        }
        spell *select_known_spell_ptr( known_magic & /*km*/, Character & /*guy*/ ) override {
            ++calls;
            return &dummy_spell;
        }
        std::optional<sp::MartialStyleChoiceDto> query_martial_style_choice_dto(
            const Character & /*who*/,
            const std::optional<unsigned int> /*activating_bionic*/ ) override {
            ++calls;
            return sp::MartialStyleChoiceDto{ 0, "style_crane" };
        }
        std::optional<world_coord> choose_teleport_location(
            const std::vector<std::pair<world_coord, std::string>> &known_teleporters ) override {
            ++calls;
            if( known_teleporters.empty() ) {
                return std::nullopt;
            }
            return known_teleporters.front().first;
        }
        bool play_videogame_ui(
            const std::string & /*function_name*/,
            std::map<std::string, std::string> &game_data, int &score ) override {
            ++calls;
            game_data["played"] = "1";
            score = 900;
            return true;
        }
        void show_character_info( Character & /*who*/, const bool /*customize*/ ) override {
            ++calls;
        }
        bool show_medical_menu( Character & /*who*/ ) override {
            ++calls;
            return true;
        }
        void show_power_bionics( Character & /*who*/ ) override {
            ++calls;
        }
        void show_power_mutations( Character & /*who*/ ) override {
            ++calls;
        }
        void show_missions_list() override {
            ++calls;
        }
        void show_morale_ui( player_morale & /*m*/, int, int, int ) override {
            ++calls;
        }
        void show_factions_ui( const faction_manager & /*mgr*/ ) override {
            ++calls;
        }
        void show_diary_ui( diary * /*d*/ ) override {
            ++calls;
        }
        void show_help_ui( const help & /*h*/ ) override {
            ++calls;
        }
        void show_scores_ui() override {
            ++calls;
        }
        std::string show_end_screen_ui( end_screen_data & /*es*/, const bool /*dead*/ ) override {
            ++calls;
            return "last words";
        }
        void poll_activity_interrupt_ui( const int /*timeout_ms*/ ) override {
            ++calls;
        }
        void show_bodygraph( const Character & /*u*/, const std::string & /*bg*/ ) override {
            ++calls;
        }
        void show_follower_rules_ui( npc * /*guy*/ ) override {
            ++calls;
        }
        void show_safemode_ui( safemode & /*sm*/ ) override {
            ++calls;
        }
        void show_safemode_custom_ui(
            safemode & /*sm*/, const std::string & /*name*/, bool /*is_sm*/ ) override {
            ++calls;
        }
        void show_auto_pickup_player_ui() override {
            ++calls;
        }
        void show_auto_pickup_npc_ui(
            auto_pickup::npc_settings & /*s*/, const std::string & /*n*/ ) override {
            ++calls;
        }
        void show_auto_note_ui() override {
            ++calls;
        }
        void show_color_manager_ui( color_manager & /*cm*/ ) override {
            ++calls;
        }
        void show_distraction_manager_ui() override {
            ++calls;
        }
        void show_panel_adm_ui() override {
            ++calls;
        }
        std::string show_options_ui( bool, bool, bool ) override {
            ++calls;
            return "OPTION_SAVED";
        }
        void show_active_world_mods_ui( const std::vector<std::string> & /*mods*/ ) override {
            ++calls;
        }
        void show_debug_menu() override {
            ++calls;
        }
        void open_mp_chat() override {
            ++calls;
        }
        void open_mp_session_menu() override {
            ++calls;
        }
        bool prompt_worldgen_setup( sp::WorldgenPromptData &data ) override {
            ++calls;
            data.world_name = "mock_world";
            return true;
        }
};

class MockViewportPresentationPort final : public ss::IViewportPresentationPort
{
    public:
        int zoom = 32;
        int draw_calls = 0;

        void invalidate_main_ui() override {
            ++draw_calls;
        }
        void mark_main_ui_resize() override {}
        void refresh_display() override {}
        void drain_renderer_recovery() override {}
        std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb ) override {
            if( cb ) {
                cb();
            }
            return std::make_shared<int>( 1 );
        }
        void temp_exit_fullscreen() override {}
        void reenter_fullscreen() override {}
        void toggle_fullscreen() override {}
        void toggle_pixel_minimap() override {}
        void load_tileset() override {}
        void reload_tileset() override {}
        bool take_screenshot() override {
            return true;
        }
        void set_window_title( const std::string & /*title*/ ) override {}
        std::vector<std::string> capture_curses_screen_text() override {
            return { "line0" };
        }
        bool show_crash_error_dialog(
            const std::string & /*t*/, const std::string & /*b*/, std::string &err ) override {
            err.clear();
            return true;
        }
        void shutdown_curses_on_crash() override {}
        int get_zoom() override {
            return zoom;
        }
        void set_zoom( const int level ) override {
            zoom = level;
        }
        void zoom_in() override {
            zoom += 4;
        }
        void zoom_out() override {
            zoom -= 4;
        }
        void set_overmap_zoom( int ) override {}
        bool is_tileset_isometric() override {
            return true;
        }
        bool camera_map_to_screen_delta( int &, int & ) override {
            return false;
        }
        bool camera_screen_to_map_delta( int &, int & ) override {
            return false;
        }
        bool is_in_viewport( const world_coord & /*p*/, int /*m*/ ) override {
            return true;
        }
        bool is_valid_in_terrain_window( int, int ) override {
            return true;
        }
        void release_game_windows( const void * /*game_ptr*/ ) override {
            ++draw_calls;
        }
        void panel_manager_init() override {}
        void ensure_mp_hud() override {}
        void mark_mp_hud_resize() override {}
        void reset_mp_hud() override {}
        void draw_ter_default( bool ) override {
            ++draw_calls;
        }
        void draw_ter_at( const world_coord &, bool, bool ) override {
            ++draw_calls;
        }
        void draw_async_anim( const world_coord &, std::string_view, const std::string &,
                              const ss::PresentationColorAttr & ) override {}
        void draw_bullet( const world_coord &, int, const std::vector<world_coord> &,
                          char, std::string_view ) override {}
        void draw_bullet_line( const std::vector<world_coord> &, char, std::string_view ) override {}
        void draw_bullet_async( const std::vector<world_coord> &, char, bool,
                                std::string_view ) override {}
        void draw_creature_attack( const Creature &, const Creature & ) override {}
        void draw_hit_mon( const world_coord &, const monster &, bool, int,
                           const Creature * ) override {}
        void draw_hit_player( const Character &, int, float, const Creature * ) override {}
        void draw_highlight( const world_coord & ) override {}
        void draw_line_center( const world_coord &, const world_coord &,
                               const std::vector<world_coord> &, bool ) override {}
        void draw_line_path( const world_coord &, const std::vector<world_coord> & ) override {}
        void draw_sct() override {}
        void draw_weather( const weather_printable & ) override {}
        void draw_explosion( const world_coord &, int, const ss::PresentationColorAttr & ) override {}
        void draw_custom_explosion( const ss::CustomExplosionDrawParams & ) override {}
        bool is_tileset_build_enabled() override {
            return true;
        }
        void sync_tileset_zoom( int, int ) override {}
        std::string find_bullet_sprite_id(
            const std::string &, bool, const std::string & ) override {
            return "bullet_mock";
        }
        void mark_tileset_draw_cache_dirty() override {}
        bool has_gliding_or_shake_anim() override {
            return false;
        }
        bool void_tileset_async_anim() override {
            return false;
        }
        bool has_blinking_minimap() override {
            return false;
        }
        bool expire_tileset_hit_animations() override {
            return false;
        }
        bool has_animated_tiles() override {
            return false;
        }
        void start_creature_move_anim( const world_coord &, const world_coord &, bool ) override {}
        void loading_ui_show( const std::string &, const std::string & ) override {}
        void loading_ui_done() override {}
        void input_init() override {}
        void pump_input_events() override {}
        bool poll_search_cancel() override {
            return false;
        }
        bool is_mouse_enabled() override {
            return true;
        }
        int key_f_code( const int n ) override {
            return 0x108 + n;
        }
        int default_mode_first_bound_key( const std::string &, const int fallback ) override {
            return fallback;
        }
        std::string default_mode_press_x( const std::string &, const std::string &,
                                          const std::string &, const std::string & ) override {
            return "press";
        }
        bool default_mode_has_bound_keys( const std::string & ) override {
            return true;
        }
        std::string get_keybind_action_name( const std::string &, const std::string & ) override {
            return "Action";
        }
        std::string format_dialogue_keybind_tag(
            const std::string &, const std::string &, const std::string &raw ) override {
            return raw;
        }
        bool is_key_bound_in_spell_menu( char ) override {
            return false;
        }
        ss::RgbaColor4 curses_color_to_rgba( const ss::PresentationColorAttr &col ) override {
            return ss::RgbaColor4{
                static_cast<std::uint8_t>( col.color_pair_index ), 128, 64, 255
            };
        }
        void render_terminal_screen(
            int, int, const std::vector<std::pair<int, std::string>> & ) override {
            ++draw_calls;
        }
        void sync_mp_dialogue_view(
            bool, const cata_mp::dialogue_view_prompt & ) override {
            ++draw_calls;
        }
        void clear_mp_dialogue_view() override {
            ++draw_calls;
        }
        void sync_music_volume() override {
            ++draw_calls;
        }
        void omap_force_quit() override {
            ++draw_calls;
        }
        void redraw_viewport() override {
            ++draw_calls;
        }
};

class MockLegacyRuntimeBridge final : public ss::ILegacyRuntimeBridgePort
{
    public:
        int calls = 0;
        int dummy_env = 1;
        int dummy_activity = 2;

        void *android_get_jni_env() override {
            ++calls;
            return &dummy_env;
        }
        void *android_get_activity() override {
            ++calls;
            return &dummy_activity;
        }
        void android_handle_extra_buttons() override {
            ++calls;
        }
};

} // namespace
