#include <imgui/imgui.h>

#include "catch/catch.hpp"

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

TEST_CASE( "uilist_wrap_chars_per_line_handles_edge_widths", "[ui][uilist]" )
{
    CHECK( uilist_wrap_chars_per_line( 0.0F, 8.0F ) == 0 );
    CHECK( uilist_wrap_chars_per_line( 800.0F, 8.0F ) == 100 );
    CHECK( uilist_wrap_chars_per_line( 4.0F, 8.0F ) == 1 );
    CHECK( uilist_wrap_chars_per_line( 10.0F, 0.0F ) == 10 );
}
