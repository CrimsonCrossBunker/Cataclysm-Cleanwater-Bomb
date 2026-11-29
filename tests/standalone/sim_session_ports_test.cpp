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
class game {};
class input_context
{
    public:
        std::string cat = "DEFAULTMODE";
        int timeout_ms = 0;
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
class options_manager {};
class worldfactory {};
class live_view {};
class widget {};
class uistatedata {};
class JsonOut {};
class JsonObject {};
struct WORLD {};
struct bodygraph_part {};
struct const_dialogue {};
struct mutation_branch {};
struct dialogue {};
struct dialogue_window {
    bool is_computer = false;
};
struct talk_topic {
    std::string id;
};
struct view_action {
    int code = 0;
};
struct computer_terminal_window {
    int w = 80;
    int h = 25;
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
        computer_terminal_window *last_term = nullptr;

        std::shared_ptr<input_context> create_turn_input_context(
            const bool deathcam_mode ) override {
            ++calls;
            auto ctx = std::make_shared<input_context>();
            ctx->cat = deathcam_mode ? "DEATHCAM" : "DEFAULTMODE";
            return ctx;
        }
        void set_turn_input_timeout( input_context &ctxt, const int timeout_ms ) override {
            ++calls;
            ctxt.timeout_ms = timeout_ms;
        }
        void reset_turn_input_timeout( input_context &ctxt ) override {
            ++calls;
            ctxt.timeout_ms = -1;
        }
        std::string get_turn_input_category( input_context &ctxt ) override {
            ++calls;
            return ctxt.cat;
        }
        std::string get_turn_input_desc(
            input_context & /*ctxt*/, const std::string &action_id_str ) override {
            ++calls;
            return "KEY_" + action_id_str;
        }
        action_id display_turn_keybindings_menu(
            input_context & /*ctxt*/, const bool /*permit*/ ) override {
            ++calls;
            return ACTION_TEST_KB;
        }
        std::optional<world_coord> get_turn_terrain_mouse_coord(
            const game & /*g_inst*/, const input_context & /*ctxt*/,
            const int x, const int y, const bool /*center*/ ) override {
            ++calls;
            return world_coord{ x + 1, y + 2, 0 };
        }
        void log_turn_unknown_command( input_context & /*ctxt*/ ) override {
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
        void run_dialogue_opt_into(
            dialogue & /*d*/, dialogue_window & /*d_win*/,
            const talk_topic & /*topic*/, talk_topic &out_next ) override {
            ++calls;
            out_next.id = "TALK_MOCK";
        }
        std::shared_ptr<dialogue_window> create_mp_dialogue_window(
            const bool is_computer, const bool /*is_not_conversation*/,
            const std::string & /*remote_name*/ ) override {
            ++calls;
            auto win = std::make_shared<dialogue_window>();
            win->is_computer = is_computer;
            return win;
        }
        void update_mp_dialogue_window(
            std::shared_ptr<dialogue_window> & /*ui*/, const bool /*reset*/,
            const cata_mp::dialogue_view_prompt & /*prompt*/ ) override {
            ++calls;
        }
        void query_mp_client_dialogue_prompt(
            dialogue_window & /*d_win*/,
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
        void show_end_screen_ui( end_screen_data & /*es*/, const bool /*dead*/ ) override {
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
        std::string show_options_ui(
            options_manager & /*mgr*/, bool, bool, bool ) override {
            ++calls;
            return "OPTION_SAVED";
        }
        void show_active_world_mods_ui(
            worldfactory & /*wf*/, const std::vector<std::string> & /*mods*/ ) override {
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
};

class MockViewportPresentationPort final : public ss::IViewportPresentationPort
{
    public:
        int zoom = 32;
        int draw_calls = 0;
        computer_terminal_window term_win;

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
        computer_terminal_window *create_computer_terminal_window() override {
            return &term_win;
        }
        void destroy_computer_terminal_window( computer_terminal_window * ) override {
            ++draw_calls;
        }
        int computer_terminal_window_width( const computer_terminal_window *win ) override {
            return win != nullptr ? win->w : 0;
        }
        int computer_terminal_window_height( const computer_terminal_window *win ) override {
            return win != nullptr ? win->h : 0;
        }
        void refresh_computer_terminal_window(
            computer_terminal_window *, int, int,
            const std::vector<std::pair<int, std::string>> & ) override {
            ++draw_calls;
        }
};

class MockLegacyRuntimeBridge final : public ss::ILegacyRuntimeBridgePort
{
    public:
        int calls = 0;
        WORLD dummy_world;

        void wf_init( worldfactory & /*wf*/ ) override {
            ++calls;
        }
        WORLD *wf_make_new_world_prompt( worldfactory &, bool, const std::string & ) override { return &dummy_world; }
        WORLD *wf_make_new_world_special( worldfactory &, int ) override { return &dummy_world; }
        WORLD *wf_make_new_world_named(
            worldfactory &, const std::string &, const std::vector<std::string> & ) override { return &dummy_world; }
        WORLD *wf_make_new_world_mods(
            worldfactory &, const std::vector<std::string> & ) override { return &dummy_world; }
        void wf_set_active_world( worldfactory &, WORLD * ) override {}
        void wf_save_last_world_info( const worldfactory & ) override {}
        bool wf_delete_world( worldfactory &, const std::string &, bool ) override { return true; }
        bool opt_save( const options_manager & ) override {
            ++calls;
            return true;
        }
        void opt_apply_mod_world_options( options_manager &, std::string_view, const void * ) override {}
        void opt_restore_mod_world_options( options_manager & ) override {}
        bool opt_copt_check_prerequisite( const void * ) override { return false; }
        std::string opt_copt_get_group_name( const void * ) override { return "debug_group"; }
        void opt_copt_set_prerequisites( void *, const std::string &, const std::vector<std::string> & ) override {}
        void uistate_serialize( const uistatedata &, JsonOut & ) override {}
        void uistate_deserialize( uistatedata &, const JsonObject & ) override {}
        void character_initialize( Character &, bool ) override {}
        void character_randomize( Character &, bool, bool ) override {}
        void character_add_profession_items( Character &, bool ) override {}
        std::string character_get_random_trait_id(
            Character &, const std::function<bool( const mutation_branch & )> & ) override { return "TRAIT_MOCK"; }
        void character_pick_name( Character &, bool ) override {}
        generic_factory<widget> *widget_registry_ptr() override { return nullptr; }
        bool widget_id_is_valid( const std::string &id ) override { return id == "w_ok"; }
        const widget *widget_id_obj_ptr( const std::string & ) override { return nullptr; }
        void widget_reset() override {}
        const std::vector<widget> *widget_get_all_ptr() override { return nullptr; }
        std::string widget_get_id_str( const widget & ) override { return "w_ok"; }
        std::size_t widget_stage_condition( std::function<bool( const const_dialogue & )> ) override { return 9; }
        void widget_make_reading_into(
            const std::string &, const std::optional<std::string> &,
            std::function<double( const const_dialogue & )> & ) override {}
        void widget_set_platform_custom_handler( widget &, const std::string &, const std::string & ) override {}
        void widget_append_sidebar_children(
            widget &, const std::string &, const std::vector<std::string> & ) override {
            ++calls;
        }
        std::vector<std::string> get_bodygraph_lines_bridged(
            const Character &, const std::function<std::string( const bodygraph_part *, std::string )> &,
            const std::string &, int, int, std::string_view ) override {
            return { "head", "torso" };
        }
        bool is_debug_character() override {
            return true;
        }
        void do_debug_quick_setup() override {
            ++calls;
        }
        void export_save_archive_and_game_report() override {
            ++calls;
        }
        void *android_get_jni_env() override {
            return nullptr;
        }
        void *android_get_activity() override {
            return nullptr;
        }
        void android_handle_extra_buttons() override {}
};

void test_session_port_unregistered_and_scripted()
{
    sp::reset_all_prompt_ports();
    CHECK( sp::session_prompt_port() == nullptr );
    CHECK( !sp::has_interactive_prompt_ports() );

    game g_inst;
    input_context ctx;
    CHECK( sp::create_turn_input_context( false ) == nullptr );
    sp::set_turn_input_timeout( ctx, 50 );
    sp::reset_turn_input_timeout( ctx );
    CHECK( sp::get_turn_input_category( ctx ).empty() );
    CHECK( sp::get_turn_input_desc( ctx, "QUIT" ).empty() );
    CHECK( sp::display_turn_keybindings_menu( ctx ) == ACTION_TEST_NONE );
    CHECK( !sp::get_turn_terrain_mouse_coord( g_inst, ctx, 0, 0 ).has_value() );
    sp::log_turn_unknown_command( ctx );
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
    CHECK( sp::create_mp_dialogue_window( true, false, "" ) == nullptr );

    known_magic km;
    avatar av;
    CHECK( sp::select_known_spell_ptr( km, av ) == nullptr );
    CHECK( !sp::choose_teleport_location( {} ).has_value() );
    std::map<std::string, std::string> gdata;
    int score = 0;
    CHECK( !sp::play_videogame_ui( "snake", gdata, score ) );
    CHECK( !sp::show_medical_menu( av ) );
    options_manager opts;
    CHECK( sp::show_options_ui( opts ).empty() );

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

    game g_inst;
    auto dctx = sp::create_turn_input_context( true );
    CHECK( dctx != nullptr && sp::get_turn_input_category( *dctx ) == "DEATHCAM" );
    sp::set_turn_input_timeout( *dctx, 30 );
    CHECK( dctx->timeout_ms == 30 );
    sp::reset_turn_input_timeout( *dctx );
    CHECK( dctx->timeout_ms == -1 );
    CHECK( sp::get_turn_input_desc( *dctx, "QUIT" ) == "KEY_QUIT" );
    CHECK( sp::display_turn_keybindings_menu( *dctx, true ) == ACTION_TEST_KB );
    const auto mpos = sp::get_turn_terrain_mouse_coord( g_inst, *dctx, 2, 3, true );
    CHECK( mpos.has_value() && mpos->x == 3 && mpos->y == 5 );
    sp::log_turn_unknown_command( *dctx );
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

    auto dwin = sp::create_mp_dialogue_window( true, false, "guest" );
    CHECK( dwin != nullptr && dwin->is_computer );
    avatar av;
    const auto style = sp::query_martial_style_choice_dto( av );
    CHECK( style.has_value() && style->style_id == "style_crane" );
    const auto tp = sp::choose_teleport_location( { { world_coord{ 50, 60, 0 }, "Base" } } );
    CHECK( tp.has_value() && tp->x == 50 && tp->y == 60 );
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
    CHECK( ss::create_computer_terminal_window() == nullptr );
    CHECK( ss::computer_terminal_window_width( nullptr ) == 78 );
    CHECK( ss::computer_terminal_window_height( nullptr ) == 22 );
    CHECK( !ss::opt_save( *static_cast<options_manager *>( nullptr ) ) );
    CHECK( ss::opt_copt_check_prerequisite( nullptr ) );
    CHECK( !ss::is_debug_character() );

    MockViewportPresentationPort vp;
    ss::register_viewport_presentation_port( &vp );
    CHECK( ss::get_zoom() == 32 );
    ss::zoom_in();
    CHECK( ss::get_zoom() == 36 );
    CHECK( ss::is_tileset_isometric() );
    const ss::RgbaColor4 rgba = ss::curses_color_to_rgba( ss::PresentationColorAttr{ 12, true, false } );
    CHECK( rgba.r == 12 && rgba.g == 128 );
    computer_terminal_window *term = ss::create_computer_terminal_window();
    CHECK( ss::computer_terminal_window_width( term ) == 80 );
    CHECK( ss::computer_terminal_window_height( term ) == 25 );
    ss::destroy_computer_terminal_window( term );
    ss::register_viewport_presentation_port( nullptr );
    CHECK( ss::viewport_presentation_port() == nullptr );

    MockLegacyRuntimeBridge bridge;
    ss::register_legacy_runtime_bridge_port( &bridge );
    worldfactory wf;
    ss::wf_init( wf );
    CHECK( ss::wf_make_new_world_named( wf, "w", { "dda" } ) == &bridge.dummy_world );
    options_manager opts;
    CHECK( ss::opt_save( opts ) );
    CHECK( !ss::opt_copt_check_prerequisite( &opts ) );
    CHECK( ss::opt_copt_get_group_name( &opts ) == "debug_group" );
    widget w;
    ss::widget_append_sidebar_children( w, "lua", { "c1" } );
    avatar av;
    CHECK( ss::get_bodygraph_lines_bridged( av, {} ).size() == 2 );
    CHECK( ss::is_debug_character() );
    ss::export_save_archive_and_game_report();
    CHECK( bridge.calls == 4 );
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
