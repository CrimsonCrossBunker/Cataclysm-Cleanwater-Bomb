#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/legacy_runtime_bridge.h"
#include "sim/session/viewport_presentation_port.h"

class Creature {};
class Character {};
class avatar : public Character {};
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

void check_impl( const bool cond, const char *expr, const int line )
{
    if( !cond ) {
        std::fprintf( stderr, "sim_session_ports_test failed at line %d: %s\n", line, expr );
        std::abort();
    }
}

#define CHECK( expr ) check_impl( ( expr ), #expr, __LINE__ )

class MockSessionPromptPort final : public sp::ISessionPromptPort
{
    public:
        int calls = 0;
        std::string last_option_cycled;
        spell dummy_spell;
        int last_timeout_ms = 0;
        bool last_deathcam = false;
        bool last_dialogue_computer = false;

        sp::TurnInputSessionId open_turn_input_session( const bool deathcam_mode ) override {
            ++calls;
            last_deathcam = deathcam_mode;
            return deathcam_mode ? 2 : 1;
        }
        void close_turn_input_session( const sp::TurnInputSessionId /*session_id*/ ) override {
            ++calls;
        }
        std::string poll_turn_input_action(
            const sp::TurnInputSessionId /*session_id*/, const int /*timeout_ms*/ ) override {
            ++calls;
            return "QUIT";
        }
        void set_turn_input_timeout(
            const sp::TurnInputSessionId /*session_id*/, const int timeout_ms ) override {
            ++calls;
            last_timeout_ms = timeout_ms;
        }
        void reset_turn_input_timeout( const sp::TurnInputSessionId /*session_id*/ ) override {
            ++calls;
            last_timeout_ms = -1;
        }
        std::string get_turn_input_category( const sp::TurnInputSessionId session_id ) override {
            ++calls;
            return session_id == 2 ? "DEATHCAM" : "DEFAULTMODE";
        }
        std::string get_turn_input_desc(
            const sp::TurnInputSessionId /*session_id*/,
            const std::string &action_id_str ) override {
            ++calls;
            return "KEY_" + action_id_str;
        }
        action_id display_turn_keybindings_menu(
            const sp::TurnInputSessionId /*session_id*/, const bool /*permit*/ ) override {
            ++calls;
            return ACTION_TEST_KB;
        }
        std::optional<world_coord> get_turn_terrain_mouse_coord(
            const sp::TurnInputSessionId /*session_id*/,
            const int x, const int y, const bool /*center*/ ) override {
            ++calls;
            return world_coord{ x + 1, y + 2, 0 };
        }
        void log_turn_unknown_command( const sp::TurnInputSessionId /*session_id*/ ) override {
            ++calls;
        }
        std::optional<world_coord> get_active_gamepad_stick_delta() override {
            ++calls;
            return world_coord{ 1, 0, 0 };
        }
        std::string poll_default_mode_action( const int /*timeout_ms*/ ) override {
            ++calls;
            return "pause";
        }
        action_id display_keybindings_menu( const bool /*permit_execute_action*/ ) override {
            ++calls;
            return ACTION_TEST_KB;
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
        sp::DialogueSessionId open_dialogue_ui_session(
            const sp::DialogueSessionUiConfig &cfg ) override {
            ++calls;
            last_dialogue_computer = cfg.is_computer;
            return 7;
        }
        void close_dialogue_ui_session( const sp::DialogueSessionId /*session_id*/ ) override {
            ++calls;
        }
        void run_dialogue_opt_into(
            dialogue & /*d*/, const sp::DialogueSessionId /*session_id*/,
            const talk_topic & /*topic*/, talk_topic &out_next ) override {
            ++calls;
            out_next.id = "TALK_MOCK";
        }
        void update_mp_dialogue_session(
            const sp::DialogueSessionId /*session_id*/, const bool /*reset*/,
            const cata_mp::dialogue_view_prompt & /*prompt*/ ) override {
            ++calls;
        }
        void query_mp_client_dialogue_prompt(
            const sp::DialogueSessionId /*session_id*/,
            const cata_mp::dialogue_view_prompt & /*prompt*/ ) override {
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
        void cycle_option_next_by_name( const std::string &option_name ) override {
            ++calls;
            last_option_cycled = option_name;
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
        bool is_in_viewport( const world_coord & /*p*/, int /*m*/ ) override {
            return true;
        }
        bool is_valid_in_terrain_window( int, int ) override {
            return true;
        }
        bool is_live_view_enabled( live_view & /*lv*/ ) override {
            return false;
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
        bool is_mouse_enabled() override {
            return true;
        }
        int key_f_code( const int n ) override {
            return 0x108 + n;
        }
        int input_event_first_input( const input_event & ) override {
            return 0;
        }
        std::string input_event_short_desc( const input_event & ) override {
            return "k";
        }
        std::string input_event_long_desc( const input_event & ) override {
            return "key";
        }
        void default_mode_keys_bound_to_into(
            const std::string &, int, bool, std::vector<input_event> &out ) override {
            out.clear();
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
        ss::ComputerTerminalSessionId open_computer_terminal_session() override {
            ++draw_calls;
            return 11;
        }
        void close_computer_terminal_session( const ss::ComputerTerminalSessionId ) override {
            ++draw_calls;
        }
        ss::TerminalDims2D computer_terminal_session_dims(
            const ss::ComputerTerminalSessionId ) override {
            return ss::TerminalDims2D{ 80, 25 };
        }
        void refresh_computer_terminal_session(
            const ss::ComputerTerminalSessionId, int, int,
            const std::vector<std::pair<int, std::string>> & ) override {
            ++draw_calls;
        }
        ss::FrontendWindowsHandleId open_frontend_windows() override {
            ++draw_calls;
            return 22;
        }
        void close_frontend_windows( const ss::FrontendWindowsHandleId ) override {
            ++draw_calls;
        }
        void sync_music_volume() override {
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

void test_session_port_unregistered_and_scripted()
{
    sp::reset_all_prompt_ports();
    CHECK( sp::session_prompt_port() == nullptr );
    CHECK( !sp::has_interactive_prompt_ports() );

    CHECK( sp::open_turn_input_session( false ) == 0 );
    CHECK( sp::poll_turn_input_action( 0, 50 ) == "TIMEOUT" );
    sp::set_turn_input_timeout( 0, 50 );
    sp::reset_turn_input_timeout( 0 );
    CHECK( sp::get_turn_input_category( 0 ).empty() );
    CHECK( sp::get_turn_input_desc( 0, "QUIT" ).empty() );
    CHECK( sp::display_turn_keybindings_menu( 0 ) == ACTION_TEST_NONE );
    CHECK( !sp::get_turn_terrain_mouse_coord( 0, 0, 0 ).has_value() );
    sp::log_turn_unknown_command( 0 );
    CHECK( !sp::get_active_gamepad_stick_delta().has_value() );
    CHECK( sp::poll_default_mode_action( 50 ) == "TIMEOUT" );
    CHECK( sp::display_keybindings_menu() == ACTION_TEST_NONE );
    CHECK( sp::run_target_ui( sp::TargetUiRequest{} ).empty() );
    CHECK( !sp::look_around_simple().has_value() );

    sp::LookAroundRequest lreq;
    sp::LookAroundResponse lres;
    lres.position_bub = world_coord{ 1, 2, 3 };
    sp::look_around_ext_into( lreq, lres );
    CHECK( !lres.position_bub.has_value() && !lres.peek_action.has_value() );
    CHECK( sp::open_dialogue_ui_session( sp::DialogueSessionUiConfig{ true, false, "" } ) == 0 );

    known_magic km;
    avatar av;
    CHECK( sp::select_known_spell_ptr( km, av ) == nullptr );
    CHECK( !sp::choose_teleport_location( {} ).has_value() );
    std::map<std::string, std::string> gdata;
    int score = 0;
    CHECK( !sp::play_videogame_ui( "snake", gdata, score ) );
    CHECK( !sp::show_medical_menu( av ) );
    CHECK( sp::show_options_ui().empty() );

    sp::ScriptedPromptQueueDriver driver;
    driver.enqueue_decision( sp::ScriptedPromptDecision{ false, true, false } );
    sp::ScriptedPromptDecision d_id;
    d_id.selected_id = "style_karate";
    driver.enqueue_decision( d_id );
    sp::ScriptedPromptDecision d_toggle;
    d_toggle.selected_retval = 1;
    driver.enqueue_decision( d_toggle );

    sp::ScopedScriptedPromptDriver guard( &driver );
    CHECK( !sp::query_martial_style_choice_dto( av ).has_value() );
    const auto c1 = sp::query_martial_style_choice_dto( av );
    CHECK( c1.has_value() && c1->action == 0 && c1->style_id == "style_karate" );
    const auto c2 = sp::query_martial_style_choice_dto( av );
    CHECK( c2.has_value() && c2->action == 1 && c2->style_id.empty() );
}

void test_session_port_dispatch_and_reset()
{
    MockSessionPromptPort mock;
    sp::register_session_prompt_port( &mock );
    CHECK( sp::session_prompt_port() == &mock );
    CHECK( sp::has_interactive_prompt_ports() );

    const sp::TurnInputSessionId dctx = sp::open_turn_input_session( true );
    CHECK( dctx == 2 && sp::get_turn_input_category( dctx ) == "DEATHCAM" );
    CHECK( sp::poll_turn_input_action( dctx, 30 ) == "QUIT" );
    sp::set_turn_input_timeout( dctx, 30 );
    CHECK( mock.last_timeout_ms == 30 );
    sp::reset_turn_input_timeout( dctx );
    CHECK( mock.last_timeout_ms == -1 );
    CHECK( sp::get_turn_input_desc( dctx, "QUIT" ) == "KEY_QUIT" );
    CHECK( sp::display_turn_keybindings_menu( dctx, true ) == ACTION_TEST_KB );
    const auto mpos = sp::get_turn_terrain_mouse_coord( dctx, 2, 3, true );
    CHECK( mpos.has_value() && mpos->x == 3 && mpos->y == 5 );
    sp::log_turn_unknown_command( dctx );
    sp::close_turn_input_session( dctx );
    const auto gpad = sp::get_active_gamepad_stick_delta();
    CHECK( gpad.has_value() && gpad->x == 1 );
    CHECK( sp::poll_default_mode_action( 30 ) == "pause" );
    CHECK( sp::display_keybindings_menu( true ) == ACTION_TEST_KB );

    item_location sel;
    sp::inv_map_splice_item_into( {}, "item", 1, "none", sel );
    CHECK( sel.tag == 77 );
    sp::inv_map_splice_loc_into( {}, "loc", 1, "none", sel );
    CHECK( sel.tag == 88 );
    sp::reload_item_menu();
    sp::item_action_menu_default();
    sp::item_action_menu_for( sel );
    CHECK( sp::run_target_ui( sp::TargetUiRequest{} ).size() == 2 );
    CHECK( sp::look_around_simple().has_value() );

    sp::LookAroundRequest lreq;
    sp::LookAroundResponse lres;
    std::optional<view_action> vsel;
    sp::look_around_ext_into( lreq, lres, &vsel );
    CHECK( lres.position_bub.has_value() && lres.position_bub->x == 9 );
    CHECK( vsel.has_value() && vsel->code == 5 );

    const sp::DialogueSessionId dwin =
        sp::open_dialogue_ui_session( sp::DialogueSessionUiConfig{ true, false, "guest" } );
    CHECK( dwin == 7 && mock.last_dialogue_computer );
    sp::close_dialogue_ui_session( dwin );
    avatar av;
    const auto style = sp::query_martial_style_choice_dto( av );
    CHECK( style.has_value() && style->style_id == "style_crane" );
    const auto tp = sp::choose_teleport_location( { { world_coord{ 50, 60, 0 }, "Base" } } );
    CHECK( tp.has_value() && tp->x == 50 && tp->y == 60 );
    CHECK( sp::show_options_ui() == "OPTION_SAVED" );
    sp::show_active_world_mods_ui( { "dda" } );
    sp::cycle_option_next_by_name( "AUTO_FEATURES" );
    CHECK( mock.last_option_cycled == "AUTO_FEATURES" );
    CHECK( mock.calls >= 15 );

    sp::reset_all_prompt_ports();
    CHECK( sp::session_prompt_port() == nullptr );
    CHECK( !sp::has_interactive_prompt_ports() );
}

void test_presentation_and_runtime_bridge_ports()
{
    ss::register_viewport_presentation_port( nullptr );
    ss::register_legacy_runtime_bridge_port( nullptr );
    CHECK( ss::viewport_presentation_port() == nullptr );
    CHECK( ss::legacy_runtime_bridge_port() == nullptr );
    CHECK( ss::get_zoom() == 16 );
    CHECK( !ss::is_tileset_isometric() );
    CHECK( ss::open_computer_terminal_session() == 0 );
    CHECK( ss::computer_terminal_session_dims( 0 ).width == 78 );
    CHECK( ss::computer_terminal_session_dims( 0 ).height == 22 );
    CHECK( ss::open_frontend_windows() == 0 );
    ss::sync_music_volume();
    CHECK( ss::android_get_jni_env() == nullptr );
    CHECK( ss::android_get_activity() == nullptr );
    ss::android_handle_extra_buttons();

    MockViewportPresentationPort vp;
    ss::register_viewport_presentation_port( &vp );
    CHECK( ss::get_zoom() == 32 );
    ss::zoom_in();
    CHECK( ss::get_zoom() == 36 );
    CHECK( ss::is_tileset_isometric() );
    const ss::RgbaColor4 rgba = ss::curses_color_to_rgba( ss::PresentationColorAttr{ 12, true, false } );
    CHECK( rgba.r == 12 && rgba.g == 128 );
    const ss::ComputerTerminalSessionId term_id = ss::open_computer_terminal_session();
    CHECK( term_id == 11 );
    CHECK( ss::computer_terminal_session_dims( term_id ).width == 80 );
    CHECK( ss::computer_terminal_session_dims( term_id ).height == 25 );
    ss::close_computer_terminal_session( term_id );
    const ss::FrontendWindowsHandleId fwin = ss::open_frontend_windows();
    CHECK( fwin == 22 );
    ss::close_frontend_windows( fwin );
    ss::sync_music_volume();
    CHECK( vp.draw_calls >= 5 );
    ss::register_viewport_presentation_port( nullptr );
    CHECK( ss::viewport_presentation_port() == nullptr );

    MockLegacyRuntimeBridge bridge;
    ss::register_legacy_runtime_bridge_port( &bridge );
    CHECK( ss::android_get_jni_env() == &bridge.dummy_env );
    CHECK( ss::android_get_activity() == &bridge.dummy_activity );
    ss::android_handle_extra_buttons();
    CHECK( bridge.calls == 3 );
    ss::register_legacy_runtime_bridge_port( nullptr );
    CHECK( ss::legacy_runtime_bridge_port() == nullptr );
}

} // namespace

int main()
{
    test_session_port_unregistered_and_scripted();
    test_session_port_dispatch_and_reset();
    test_presentation_and_runtime_bridge_ports();
    return 0;
}
