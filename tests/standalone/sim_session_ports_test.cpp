#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>

#include "sim/prompts/prompt_port_registry.h"
#include "sim_session_ports_mocks.h"

namespace
{

void check_impl( const bool cond, const char *expr, const int line )
{
    if( !cond ) {
        std::fprintf( stderr, "sim_session_ports_test failed at line %d: %s\n", line, expr );
        std::abort();
    }
}

#define CHECK( expr ) check_impl( ( expr ), #expr, __LINE__ )

void test_session_port_unregistered_and_scripted()
{
    sp::reset_all_prompt_ports();
    CHECK( sp::session_prompt_port() == nullptr );
    CHECK( !sp::has_interactive_prompt_ports() );

    CHECK( !sp::handle_player_turn_action() );
    CHECK( sp::display_keybindings_menu() == ACTION_TEST_NONE );
    int fallback_w = 0;
    int fallback_h = 0;
    sp::run_computer_terminal_ui(
    [&]( const int w, const int h ) {
        fallback_w = w;
        fallback_h = h;
    }, {} );
    CHECK( fallback_w == 78 && fallback_h == 22 );
    CHECK( sp::run_target_ui( sp::TargetUiRequest{} ).empty() );
    CHECK( !sp::look_around_simple().has_value() );

    sp::LookAroundRequest lreq;
    sp::LookAroundResponse lres;
    lres.position_bub = world_coord{ 1, 2, 3 };
    sp::look_around_ext_into( lreq, lres );
    CHECK( !lres.position_bub.has_value() && !lres.peek_action.has_value() );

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
    sp::ScriptedPromptDecision d_cancel;
    d_cancel.cancelled = true;
    driver.enqueue_decision( d_cancel );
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

    CHECK( sp::handle_player_turn_action() );
    CHECK( sp::display_keybindings_menu( true ) == ACTION_TEST_KB );
    int term_w = 0;
    int term_h = 0;
    bool term_redrawn = false;
    sp::run_computer_terminal_ui(
    [&]( const int w, const int h ) {
        term_w = w;
        term_h = h;
    },
    [&]() {
        term_redrawn = true;
    } );
    CHECK( term_w == 80 && term_h == 25 && term_redrawn );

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

    avatar av;
    const auto style = sp::query_martial_style_choice_dto( av );
    CHECK( style.has_value() && style->style_id == "style_crane" );
    const auto tp = sp::choose_teleport_location( { { world_coord{ 50, 60, 0 }, "Base" } } );
    CHECK( tp.has_value() && tp->x == 50 && tp->y == 60 );
    CHECK( sp::show_options_ui() == "OPTION_SAVED" );
    sp::show_active_world_mods_ui( { "dda" } );
    CHECK( mock.calls >= 14 );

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
    ss::render_terminal_screen( 1, 1, {} );
    ss::clear_mp_dialogue_view();
    ss::release_game_windows( nullptr );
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
    ss::render_terminal_screen( 1, 1, { { 0, "hello" } } );
    ss::clear_mp_dialogue_view();
    int dummy_game = 0;
    ss::release_game_windows( &dummy_game );
    ss::sync_music_volume();
    CHECK( vp.draw_calls >= 4 );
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
