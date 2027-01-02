#include "catch/catch.hpp"

#include "legacy_frontends/input/android_imgui_touch.h"

#include <cmath>
#include <cstdint>

using android_imgui_touch::gesture;
using android_imgui_touch::gesture_mode;

TEST_CASE( "android_imgui_touch_preserves_direction_prompts", "[android][imgui][touch]" )
{
    CHECK_FALSE( android_imgui_touch::should_capture( true, true, "gameplay.choose_direction" ) );
    CHECK( android_imgui_touch::should_capture( true, true, "inventory.main" ) );
    CHECK( android_imgui_touch::should_capture( true, true, "UILIST" ) );
    CHECK( android_imgui_touch::should_capture( true, true, "DEFAULTMODE" ) );
    CHECK_FALSE( android_imgui_touch::should_capture( true, false, "inventory.main" ) );
    CHECK_FALSE( android_imgui_touch::should_capture( false, true, "inventory.main" ) );
}

TEST_CASE( "android_imgui_touch_capture_legacy_scrollable_windows", "[android][imgui][touch]" )
{
    CHECK( android_imgui_touch::should_capture_touch( true, true, false, false, "inventory.main" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( true, true, false, true,
                 "gameplay.choose_direction" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, true, false, true,
                 "inventory.main" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, true, true, true,
                 "inventory.main" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, true, false, false,
                 "inventory.main" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, true, false, true,
                 "gameplay.choose_direction" ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, false, false, true,
                 "inventory.main" ) );
    CHECK( android_imgui_touch::should_capture_touch( false, true, false, true,
            "inventory.main", true ) );
    CHECK_FALSE( android_imgui_touch::should_capture_touch( false, true, false, true,
                 "inventory.main", false ) );
    CHECK( android_imgui_touch::should_capture_touch( true, true, false, false,
            "inventory.main", false ) );
}

TEST_CASE( "android_imgui_touch_tap_waits_for_release", "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );

    CHECK( input.mode() == gesture_mode::pending );
    CHECK( input.touching() );

    const android_imgui_touch::release_result released =
        input.release( 104.0F, 203.0F, 40, 12.0F, true );
    CHECK( released.tap );
    CHECK_FALSE( released.release_pointer );
    CHECK( input.mode() == gesture_mode::idle );
}

TEST_CASE( "android_imgui_touch_vertical_drag_becomes_scroll", "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );

    const android_imgui_touch::motion_result below_slop =
        input.move( 103.0F, 207.0F, 8, 12.0F, true );
    CHECK_FALSE( below_slop.begin_vertical_scroll );
    CHECK( below_slop.scroll_delta_y == 0.0F );

    const android_imgui_touch::motion_result scrolling =
        input.move( 104.0F, 220.0F, 16, 12.0F, true );
    CHECK( scrolling.begin_vertical_scroll );
    CHECK( scrolling.scroll_delta_y == 13.0F );
    CHECK( input.mode() == gesture_mode::vertical_scroll );

    const android_imgui_touch::release_result released =
        input.release( 104.0F, 228.0F, 24, 12.0F, true );
    CHECK_FALSE( released.tap );
    CHECK( input.animating() );
}

TEST_CASE( "android_imgui_touch_preserves_pointer_drags", "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );

    const android_imgui_touch::motion_result horizontal =
        input.move( 120.0F, 203.0F, 16, 12.0F, true );
    CHECK( horizontal.begin_pointer_drag );
    CHECK( input.pointer_is_down() );

    const android_imgui_touch::release_result released =
        input.release( 126.0F, 204.0F, 32, 12.0F, true );
    CHECK( released.release_pointer );
    CHECK_FALSE( released.tap );
}

TEST_CASE( "android_imgui_touch_does_not_scroll_non_scrollable_window",
           "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );

    const android_imgui_touch::motion_result motion =
        input.move( 102.0F, 224.0F, 16, 12.0F, false );
    CHECK( motion.begin_pointer_drag );
    CHECK_FALSE( motion.begin_vertical_scroll );
}

TEST_CASE( "android_imgui_touch_inertia_decelerates", "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );
    input.move( 100.0F, 220.0F, 16, 12.0F, true );
    input.move( 100.0F, 240.0F, 32, 12.0F, true );
    input.release( 100.0F, 248.0F, 40, 12.0F, true );
    REQUIRE( input.animating() );

    const android_imgui_touch::animation_result first = input.animate( 56 );
    const android_imgui_touch::animation_result second = input.animate( 72 );
    CHECK( first.active );
    CHECK( second.active );
    CHECK( std::abs( second.scroll_delta_y ) < std::abs( first.scroll_delta_y ) );

    std::uint32_t now = 72;
    for( int frame = 0; frame < 180 && input.animating(); ++frame ) {
        now += 16;
        input.animate( now );
    }
    CHECK_FALSE( input.animating() );
}

TEST_CASE( "android_imgui_touch_does_not_fling_after_a_pause",
           "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );
    input.move( 100.0F, 220.0F, 16, 12.0F, true );
    input.move( 100.0F, 240.0F, 32, 12.0F, true );

    const android_imgui_touch::release_result released =
        input.release( 100.0F, 240.0F, 200, 12.0F, true );
    CHECK_FALSE( released.tap );
    CHECK_FALSE( input.animating() );
}

TEST_CASE( "android_imgui_touch_can_change_from_control_drag_to_scroll",
           "[android][imgui][touch]" )
{
    gesture input;
    input.press( 100.0F, 200.0F, 0 );

    const android_imgui_touch::motion_result horizontal =
        input.move( 120.0F, 204.0F, 16, 12.0F, true );
    REQUIRE( horizontal.begin_pointer_drag );

    const android_imgui_touch::motion_result vertical =
        input.move( 122.0F, 232.0F, 32, 12.0F, true );
    CHECK( vertical.cancel_pointer_drag );
    CHECK( vertical.begin_vertical_scroll );
    CHECK( input.mode() == gesture_mode::vertical_scroll );
}

TEST_CASE( "android_imgui_touch_double_tap_escape_skips_interactive_widgets",
           "[android][imgui][touch]" )
{
    CHECK( android_imgui_touch::should_emit_double_tap_escape( true, false, 100, 320, 500 ) );
    CHECK_FALSE( android_imgui_touch::should_emit_double_tap_escape( true, true, 100, 320, 500 ) );
    CHECK_FALSE( android_imgui_touch::should_emit_double_tap_escape( true, false, 0, 320, 500 ) );
    CHECK_FALSE( android_imgui_touch::should_emit_double_tap_escape( true, false, 100, 650, 500 ) );
    CHECK_FALSE( android_imgui_touch::should_emit_double_tap_escape( false, false, 100, 320, 500 ) );
}

TEST_CASE( "android_virtual_joystick_delay_and_activity_tap_interrupt_rules",
           "[android][imgui][touch]" )
{
    CHECK( android_imgui_touch::virtual_joystick_show_delay( 250 ) == 333 );
    CHECK( android_imgui_touch::virtual_joystick_show_delay( 150 ) == 230 );
    CHECK( android_imgui_touch::virtual_joystick_show_delay( 1000 ) == 1200 );

    // Same monotonic clock base: single/double tap durations (<= 250 ms) never show the joystick,
    // including across uint32_t wraparound.
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100080, 250, false, false, false, false ) );
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100333, 250, false, false, false, false ) );
    CHECK( android_imgui_touch::is_virtual_joystick_hold_active(
               100000, 100334, 250, false, false, false, false ) );
    CHECK( android_imgui_touch::is_virtual_joystick_hold_active(
               0xFFFFFF00U, 0x00000060U, 250, false, false, false, false ) );

    // Suppressed during ongoing activities/auto-move, ImGui direct touch, shortcuts, or multi-touch.
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100500, 250, true, false, false, false ) );
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100500, 250, false, true, false, false ) );
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100500, 250, false, false, true, false ) );
    CHECK_FALSE( android_imgui_touch::is_virtual_joystick_hold_active(
                     100000, 100500, 250, false, false, false, true ) );

    CHECK( android_imgui_touch::should_force_tap_interrupt( true, false, false ) );
    CHECK_FALSE( android_imgui_touch::should_force_tap_interrupt( false, false, false ) );
    CHECK_FALSE( android_imgui_touch::should_force_tap_interrupt( true, true, false ) );
    CHECK_FALSE( android_imgui_touch::should_force_tap_interrupt( true, false, true ) );

    // Classic legacy UI hides QUIT (double-tap = Esc), while direct ImGui touch exposes QUIT on bar.
    CHECK( android_imgui_touch::should_ignore_quit_for_quick_shortcuts( false, false ) );
    CHECK_FALSE( android_imgui_touch::should_ignore_quit_for_quick_shortcuts( false, true ) );

    float down_x = 100.0F;
    float down_y = 200.0F;
    android_imgui_touch::apply_virtual_joystick_follow( down_x, down_y, 250.0F, 200.0F, 100.0F );
    CHECK( down_x == Approx( 150.0F ) );
    CHECK( down_y == Approx( 200.0F ) );
    // Fast swipe (> 2 * max_dist) keeps origin trailing behind finger at max_dist without overshooting.
    android_imgui_touch::apply_virtual_joystick_follow( down_x, down_y, 500.0F, 200.0F, 100.0F );
    CHECK( down_x == Approx( 400.0F ) );
    CHECK( down_y == Approx( 200.0F ) );
}
