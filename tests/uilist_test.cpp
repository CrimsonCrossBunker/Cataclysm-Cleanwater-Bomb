#include <imgui/imgui.h>

#include "catch/catch.hpp"

#include "legacy_frontends/menus/android_native_ui.h"
#include "legacy_frontends/menus/uilist.h"

TEST_CASE( "forced_uilist_menu_uses_the_remaining_content_region", "[ui][uilist]" )
{
    const ImVec2 available_after_tabs( 926.0F, 789.0F );
    const ImVec2 menu_size = uilist_menu_size_for_available_region(
                                 available_after_tabs, 4.0F, 4.0F );

    CHECK( menu_size.x == 918.0F );
    CHECK( menu_size.y == available_after_tabs.y );
}

TEST_CASE( "forced_uilist_menu_size_stays_positive_in_tiny_regions", "[ui][uilist]" )
{
    const ImVec2 menu_size = uilist_menu_size_for_available_region(
                                 ImVec2( 5.0F, -2.0F ), 4.0F, 4.0F );

    CHECK( menu_size.x == 1.0F );
    CHECK( menu_size.y == 1.0F );
}

TEST_CASE( "uilist_max_content_width_clamps_to_viewport_fraction", "[ui][uilist]" )
{
    CHECK( uilist_max_content_width( 1280.0F, 10.0F, 20.0F, 16.0F, 2.0F ) == 1104.0F );
    CHECK( uilist_max_content_width( 40.0F, 30.0F, 30.0F, 16.0F, 2.0F ) == 0.0F );
    CHECK( uilist_max_content_width( 0.0F, 0.0F, 0.0F, 16.0F, 2.0F ) == 0.0F );
}

TEST_CASE( "uilist_fractional_and_pixel_desired_bounds_resolve_correctly", "[ui][uilist]" )
{
    const ImVec2 viewport( 1280.0F, 720.0F );

    const cataimgui::bounds fullscreen{ -1.0F, -1.0F, 1.0F, 1.0F };
    const ImVec2 fullscreen_size = uilist_resolve_desired_size( fullscreen, viewport );
    CHECK( fullscreen_size.x == 1280.0F );
    CHECK( fullscreen_size.y == 720.0F );
    CHECK( uilist_max_avail_height( fullscreen, viewport ) == 720.0F );
    CHECK( uilist_effective_content_max_width(
               fullscreen, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 1232.0F );

    const cataimgui::bounds fractional{ -1.0F, -1.0F, 0.5F, 0.8F };
    const ImVec2 fractional_size = uilist_resolve_desired_size( fractional, viewport );
    CHECK( fractional_size.x == 640.0F );
    CHECK( fractional_size.y == 576.0F );
    CHECK( uilist_max_avail_height( fractional, viewport ) == 576.0F );
    CHECK( uilist_effective_content_max_width(
               fractional, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 592.0F );

    const cataimgui::bounds pixel_width_only{ 0.0F, 0.0F, 400.0F, -1.0F };
    const ImVec2 pixel_width_size = uilist_resolve_desired_size( pixel_width_only, viewport );
    CHECK( pixel_width_size.x == 400.0F );
    CHECK( pixel_width_size.y == -1.0F );
    CHECK( uilist_max_avail_height( pixel_width_only, viewport ) == 0.9F * 720.0F );
    CHECK( uilist_effective_content_max_width(
               pixel_width_only, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 352.0F );

    const cataimgui::bounds auto_bounds{ 0.0F, 0.0F, -1.0F, -1.0F };
    CHECK( uilist_max_avail_height( auto_bounds, viewport ) == 0.9F * 720.0F );
    CHECK( uilist_effective_content_max_width(
               auto_bounds, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 1104.0F );

    CHECK( uilist_max_avail_height( std::nullopt, viewport ) == 0.9F * 720.0F );
    CHECK( uilist_effective_content_max_width(
               std::nullopt, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 1104.0F );

    const cataimgui::bounds oversized{ 0.0F, 0.0F, 2000.0F, 1200.0F };
    CHECK( uilist_max_avail_height( oversized, viewport ) == 720.0F );
    CHECK( uilist_effective_content_max_width(
               oversized, viewport, 10.0F, 20.0F, 16.0F, 2.0F ) == 1232.0F );
}

TEST_CASE( "uilist_wrap_chars_per_line_handles_edge_widths", "[ui][uilist]" )
{
    CHECK( uilist_wrap_chars_per_line( 0.0F, 8.0F ) == 0 );
    CHECK( uilist_wrap_chars_per_line( 800.0F, 8.0F ) == 100 );
    CHECK( uilist_wrap_chars_per_line( 4.0F, 8.0F ) == 1 );
    CHECK( uilist_wrap_chars_per_line( 10.0F, 0.0F ) == 10 );
}

TEST_CASE( "android_native_ui_strips_color_tags_from_dialog_text", "[ui][uilist][android]" )
{
    CHECK( android_native_ui::sanitize_dialog_text(
               "STR: <color_white>7</color>, DEX: <color_yellow>8</color>" ) ==
           "STR: 7, DEX: 8" );
    CHECK( android_native_ui::sanitize_dialog_text( "Plain prompt?" ) == "Plain prompt?" );
}

TEST_CASE( "android_native_ui_formats_header_from_title_and_text", "[ui][uilist][android]" )
{
    CHECK( android_native_ui::format_list_header(
               "Select a style.\n",
               "STR: <color_white>7</color>, DEX: <color_white>7</color>\n"
               "Press [<color_yellow>F1</color>] for details.\n" ) ==
           "Select a style.\nSTR: 7, DEX: 7\nPress [F1] for details." );
    CHECK( android_native_ui::format_list_header( "<color_cyan>Title only</color>\n", "" ) ==
           "Title only" );
    CHECK( android_native_ui::format_list_header( "", "<color_white>Text only</color>\n\n" ) ==
           "Text only" );
    CHECK( android_native_ui::format_list_header( "", "" ).empty() );
}

TEST_CASE( "android_native_ui_formats_list_entry_with_ctxt_and_desc", "[ui][uilist][android]" )
{
    CHECK( android_native_ui::format_list_entry(
               "<color_pink>Brawling</color>",
               "<color_light_gray>Armed</color>\n",
               "Hand-to-creature <color_white>fighting</color>.\n",
               true ) ==
           "Brawling\nArmed\nHand-to-creature fighting." );
    CHECK( android_native_ui::format_list_entry(
               "<color_pink>Brawling</color>",
               "",
               "Hidden description.",
               false ) ==
           "Brawling" );
}
