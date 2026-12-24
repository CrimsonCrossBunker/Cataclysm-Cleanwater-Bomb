#include <functional>
#include <string>

#include "cata_catch.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_scope_helpers.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "legacy_frontends/menus/ui_manager.h"

#if defined(TILES)
    #include <atomic>
    #include <chrono>
    #include <initializer_list>
    #include <memory>
    #include <thread>

    #include "domains/map/point.h"
    #include "domains/systems/cached_options.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdl_renderer_recovery.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "session/sim_thread_runner.h"
    #include "sim/session/sim_ui_marshal_port.h"
#endif

namespace
{
class mouse_test_window : public cataimgui::window
{
    public:
        mouse_test_window() : window( "mouse_lifetime_test" ) {}

    protected:
        void draw_controls() override {}
};
} // namespace

TEST_CASE( "closing_last_imgui_window_releases_mouse", "[imgui][input][mouse_capture]" )
{
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGuiContext *context = ImGui::CreateContext();
    on_out_of_scope cleanup( [&]() {
        ImGui::DestroyContext( context );
        ImGui::SetCurrentContext( previous );
    } );
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2( 800, 600 );
    io.DeltaTime = 1.0F / 60.0F;
    unsigned char *pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32( &pixels, &width, &height );
    REQUIRE_FALSE( ui_adaptor::has_imgui() );
    {
        mouse_test_window menu;
        ImGui::NewFrame();
        ImGui::Begin( "held_mouse" );
        ImGui::SetActiveID( ImGui::GetID( "held_button" ), ImGui::GetCurrentWindow() );
        ImGui::End();
        ImGui::Render();
        // Model a menu destroyed before its queued mouse-up is processed.
        io.MouseDown[0] = true;
        io.WantCaptureMouse = true;
        io.AddMouseButtonEvent( 0, false );
        REQUIRE( cataimgui::client::want_capture_mouse() );
    }
    CHECK_FALSE( io.MouseDown[0] );
    CHECK( context->ActiveId == 0 );
    CHECK( context->InputEventsQueue.empty() );
    CHECK_FALSE( cataimgui::client::want_capture_mouse() );

    // ImGui's previous-frame capture flag can stay set until NewFrame.
    // It must not suppress input while no live GUI adaptor remains.
    io.WantCaptureMouse = true;
    CHECK_FALSE( cataimgui::client::want_capture_mouse() );
}

TEST_CASE( "closing_last_imgui_window_releases_keyboard_and_text_input",
           "[imgui][input][keyboard_capture]" )
{
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGuiContext *context = ImGui::CreateContext();
    on_out_of_scope cleanup( [&]() {
        ImGui::DestroyContext( context );
        ImGui::SetCurrentContext( previous );
    } );
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2( 800, 600 );
    io.DeltaTime = 1.0F / 60.0F;
    unsigned char *pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32( &pixels, &width, &height );
    REQUIRE_FALSE( ui_adaptor::has_imgui() );
    {
        mouse_test_window menu;
        ImGui::NewFrame();
        ImGui::Begin( "held_keyboard" );
        ImGui::End();
        ImGui::Render();
        io.WantCaptureMouse = true;
        io.WantCaptureKeyboard = true;
        io.WantTextInput = true;
        REQUIRE( cataimgui::client::want_capture_keyboard() );
        REQUIRE( cataimgui::client::want_text_input() );
    }
    CHECK_FALSE( io.WantCaptureMouse );
    CHECK_FALSE( io.WantCaptureKeyboard );
    CHECK_FALSE( io.WantTextInput );
    CHECK_FALSE( cataimgui::client::want_capture_keyboard() );
    CHECK_FALSE( cataimgui::client::want_text_input() );

    io.WantCaptureKeyboard = true;
    io.WantTextInput = true;
    CHECK_FALSE( cataimgui::client::want_capture_keyboard() );
    CHECK_FALSE( cataimgui::client::want_text_input() );
}

#if defined(TILES)
TEST_CASE( "imgui_consumes_display_buffer_mouse_coordinates_once",
           "[imgui][input][sdl3]" )
{
    software_render_fixture fx;
    REQUIRE( fx.available() );
    ImGuiContext *previous = ImGui::GetCurrentContext();
    on_out_of_scope restore_context( [previous]() {
        ImGui::SetCurrentContext( previous );
    } );
    std::unique_ptr<cataimgui::client> client = renderer_recovery_test_support::make_imgui_client();
    mouse_test_window menu;
    REQUIRE( ui_adaptor::has_imgui() );
    ImGuiContext *context = ImGui::GetCurrentContext();
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2( 2880, 1800 );
    io.DeltaTime = 1.0F / 60.0F;
    unsigned char *pixels = nullptr;
    point font_atlas;
    io.Fonts->GetTexDataAsRGBA32( &pixels, &font_atlas.x, &font_atlas.y );
    for( int frame = 0; frame < 2; ++frame ) {
        ImGui::NewFrame();
        ImGui::Begin( "pointer_target" );
        ImGui::End();
        ImGui::Render();
    }
    REQUIRE( client->any_window_shown() );

    for( const int scale : {
             1, 2, 4
         } ) {
        renderer_recovery_test_support::set_scaling_and_resize_window( scale, 1440, 900 );
        renderer_recovery_test_support::override_drawable_pixels( 2880, 1800 );
        renderer_coordinator.drain_pending();
        REQUIRE( renderer_coordinator.is_render_allowed() );
        context->InputEventsQueue.clear();
        SDL_Event event{};
        event.type = CATA_MOUSEMOTION;
        event.motion.windowID = SDL_GetWindowID( get_sdl_window() );
        event.motion.x = 700;
        event.motion.y = 400;
        convert_event_to_display_buffer_coords( &event );
        CHECK( event.motion.x == 1400.0F / scale );
        CHECK( event.motion.y == 800.0F / scale );
        client->process_input( &event );
        bool found_position = false;
        for( const ImGuiInputEvent &queued : context->InputEventsQueue ) {
            if( queued.Type == ImGuiInputEventType_MousePos ) {
                CAPTURE( scale );
                CHECK( queued.MousePos.PosX == event.motion.x );
                CHECK( queued.MousePos.PosY == event.motion.y );
                found_position = true;
            }
        }
        REQUIRE( found_position );
    }
}

TEST_CASE( "sim_thread_top_level_input_ignores_stale_imgui_keyboard_capture",
           "[imgui][input][sim_thread]" )
{
    software_render_fixture fx;
    REQUIRE( fx.available() );
    REQUIRE( renderer_recovery_test_support::install_character_preview_targets() );
    on_out_of_scope release_context( [] {
        tilecontext.reset();
    } );
    restore_on_out_of_scope restore_use_tiles( use_tiles );
    restore_on_out_of_scope restore_test_mode( test_mode );
    use_tiles = true;
    test_mode = false;

    SDL_Event drain;
    while( SDL_PollEvent( &drain ) ) {
    }

    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGuiContext *context = ImGui::CreateContext();
    on_out_of_scope cleanup( [&]() {
        ImGui::DestroyContext( context );
        ImGui::SetCurrentContext( previous );
    } );
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2( 800, 600 );
    io.DeltaTime = 1.0F / 60.0F;
    unsigned char *pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32( &pixels, &width, &height );

    REQUIRE_FALSE( ui_adaptor::has_imgui() );
    REQUIRE( ui_adaptor::ui_stack_size() <= 1 );
    io.WantCaptureKeyboard = true;
    io.WantTextInput = true;

    std::atomic<int> ui_pumps{ 0 };
    bool got_fallback = false;
    bool ready_after_pumps = false;
    ccb::sim::session::QueuedGameplayInput item;

    ( void )ccb::session::run_with_sim_thread(
    [&]() {
        ccb::sim::session::set_top_level_input_state( true, false );
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 2 );
        while( ui_pumps.load( std::memory_order_acquire ) < 3 &&
               ccb::sim::session::is_top_level_input_ready() &&
               std::chrono::steady_clock::now() < deadline ) {
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }
        got_fallback = ccb::sim::session::try_pop_gameplay_input_from_sim( item );
        ready_after_pumps = ccb::sim::session::is_top_level_input_ready();
        ccb::sim::session::set_top_level_input_state( false, false );
    },
    [&]( bool & rendered ) {
        rendered = false;
    },
    std::chrono::microseconds( 4000 ),
    [&]() {
        const bool was_ready = ccb::sim::session::is_top_level_input_ready();
        pump_top_level_gameplay_input_from_ui_loop();
        if( was_ready ) {
            ui_pumps.fetch_add( 1, std::memory_order_release );
        }
    } );

    CHECK( ui_pumps.load( std::memory_order_acquire ) >= 3 );
    CHECK_FALSE( got_fallback );
    CHECK( ready_after_pumps );

    // Positive control: a live ImGui window capturing keyboard must still fall back to UI thread.
    {
        mouse_test_window live_window;
        REQUIRE( ui_adaptor::has_imgui() );
        io.WantCaptureKeyboard = true;

        bool got_live_item = false;
        bool ready_after_live_fallback = true;
        ccb::sim::session::QueuedGameplayInput live_item;

        ( void )ccb::session::run_with_sim_thread(
        [&]() {
            ccb::sim::session::set_top_level_input_state( true, false );
            got_live_item = ccb::sim::session::wait_for_gameplay_input_from_sim(
                                live_item, std::chrono::milliseconds( 2000 ) );
            ready_after_live_fallback = ccb::sim::session::is_top_level_input_ready();
            ccb::sim::session::set_top_level_input_state( false, false );
        },
        [&]( bool & rendered ) {
            rendered = false;
        },
        std::chrono::microseconds( 4000 ),
        [&]() {
            pump_top_level_gameplay_input_from_ui_loop();
        } );

        CHECK( got_live_item );
        CHECK( live_item.action == "__UI_FALLBACK__" );
        CHECK_FALSE( ready_after_live_fallback );
    }
}
#endif // TILES
