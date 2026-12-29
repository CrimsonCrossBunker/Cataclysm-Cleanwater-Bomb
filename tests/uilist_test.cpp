#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <imgui/imgui.h>

#include "catch/catch.hpp"

#include "domains/systems/catacharset.h"
#include "domains/systems/output_text.h"
#include "domains/systems/wcwidth.h"
#include "legacy_frontends/imgui/cata_imgui.h"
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

namespace
{
float measure_cjk_16_ascii_12( std::string_view text )
{
    // Each full-width CJK code point (width 2) renders at 16px, ASCII (width 1) at 12px.
    float px = 0.0F;
    const char *p = text.data();
    int remaining = static_cast<int>( text.size() );
    while( remaining > 0 ) {
        const uint32_t cp = UTF8_getch( &p, &remaining );
        px += mk_wcwidth( cp ) >= 2 ? 16.0F : 12.0F;
    }
    return px;
}
} // namespace

TEST_CASE( "fold_text_to_width_does_not_prematurely_wrap_cjk_prompt", "[ui][uilist]" )
{
    const std::string prompt = "对窗帘做什么？";
    // 7 CJK chars * 16px = 112px <= 145px (old space_width=12px gave 145/12 = 12 < utf8_width 14).
    const std::vector<std::string> lines = cataimgui::fold_text_to_width(
            prompt, 145.0F, measure_cjk_16_ascii_12 );

    REQUIRE( lines.size() == 1 );
    CHECK( lines[0] == prompt );
}

TEST_CASE( "fold_text_to_width_wraps_long_cjk_text_to_pixel_budget", "[ui][uilist]" )
{
    std::string long_text;
    for( int i = 0; i < 24; ++i ) {
        long_text += "窗";
    }
    const std::vector<std::string> lines = cataimgui::fold_text_to_width(
            long_text, 160.0F, measure_cjk_16_ascii_12 );

    REQUIRE( lines.size() == 3 );
    for( const std::string &line : lines ) {
        CHECK( measure_cjk_16_ascii_12( remove_color_tags( line ) ) <= 160.5F );
    }
}

TEST_CASE( "fold_text_to_width_preserves_color_tags_and_explicit_newlines", "[ui][uilist]" )
{
    const std::string colored = "<color_yellow>line1\nline2</color>";
    const std::vector<std::string> lines = cataimgui::fold_text_to_width(
            colored, 200.0F, measure_cjk_16_ascii_12 );

    REQUIRE( lines.size() == 2 );
    CHECK( remove_color_tags( lines[0] ) == "line1" );
    CHECK( remove_color_tags( lines[1] ) == "line2" );
    CHECK( lines[0].find( "<color_yellow>" ) != std::string::npos );
    CHECK( lines[1].find( "<color_yellow>" ) != std::string::npos );

    const std::vector<std::string> unwrapped = cataimgui::fold_text_to_width(
                colored, 0.0F, measure_cjk_16_ascii_12 );
    REQUIRE( unwrapped.size() == 2 );
    CHECK( remove_color_tags( unwrapped[0] ) == "line1" );
    CHECK( remove_color_tags( unwrapped[1] ) == "line2" );
}

TEST_CASE( "android_native_ui_skips_positioned_or_interactive_uilists",
           "[ui][uilist][android]" )
{
    using android_native_ui::can_use_native_single_choice_list;
    using android_native_ui::native_list_eligibility;

    native_list_eligibility cfg;
    cfg.native_ui_enabled = true;
    cfg.has_entries = true;
    CHECK( can_use_native_single_choice_list( cfg ) );

    native_list_eligibility disabled = cfg;
    disabled.native_ui_enabled = false;
    CHECK_FALSE( can_use_native_single_choice_list( disabled ) );

    native_list_eligibility empty = cfg;
    empty.has_entries = false;
    CHECK_FALSE( can_use_native_single_choice_list( empty ) );

    native_list_eligibility bounded = cfg;
    bounded.has_desired_bounds = true;
    CHECK_FALSE( can_use_native_single_choice_list( bounded ) );

    native_list_eligibility with_cb = cfg;
    with_cb.has_callback = true;
    CHECK_FALSE( can_use_native_single_choice_list( with_cb ) );

    native_list_eligibility with_actions = cfg;
    with_actions.has_additional_actions = true;
    CHECK_FALSE( can_use_native_single_choice_list( with_actions ) );

    native_list_eligibility anykey = cfg;
    anykey.allow_anykey = true;
    CHECK_FALSE( can_use_native_single_choice_list( anykey ) );

    native_list_eligibility additional = cfg;
    additional.allow_additional = true;
    CHECK_FALSE( can_use_native_single_choice_list( additional ) );

    native_list_eligibility tabbed = cfg;
    tabbed.has_categories = true;
    CHECK_FALSE( can_use_native_single_choice_list( tabbed ) );

    native_list_eligibility inv_menu = cfg;
    inv_menu.has_desired_bounds = true;
    inv_menu.has_additional_actions = true;
    inv_menu.allow_anykey = true;
    CHECK_FALSE( can_use_native_single_choice_list( inv_menu ) );

    native_list_eligibility allow_disabled = cfg;
    allow_disabled.allow_disabled = true;
    CHECK_FALSE( can_use_native_single_choice_list( allow_disabled ) );

    native_list_eligibility no_cancel = cfg;
    no_cancel.allow_cancel = false;
    CHECK_FALSE( can_use_native_single_choice_list( no_cancel ) );

    native_list_eligibility with_footer = cfg;
    with_footer.has_footer_text = true;
    CHECK_FALSE( can_use_native_single_choice_list( with_footer ) );
}

TEST_CASE( "android_native_ui_strips_semantic_markup_tags", "[ui][uilist][android]" )
{
    const std::string tech_desc =
        "<bold>类型：</bold>进攻类\n"
        "* 行动点消耗：<stat>50%</stat>\n"
        "<bold>所需伤害类型：</bold>bash: <stat>12</stat>\n"
        "* <info>只能</info>在<info>装备武器</info>时使用\n"
        "<header>H</header><dark>D</dark><good>G</good><bad>B</bad><neutral>N</neutral>\n"
        "未满足招式要求。\n";
    const std::string expected_desc =
        "类型：进攻类\n"
        "* 行动点消耗：50%\n"
        "所需伤害类型：bash: 12\n"
        "* 只能在装备武器时使用\n"
        "HDGBN\n"
        "未满足招式要求。";
    CHECK( android_native_ui::sanitize_dialog_text( tech_desc ) == expected_desc + "\n" );
    CHECK( android_native_ui::format_list_header( "<bold>要使用哪个主动技能？</bold>",
            "<info>说明</info>\n" ) == "要使用哪个主动技能？\n说明" );
    CHECK( android_native_ui::format_list_entry(
               "震慑打击 [未满足招式要求。]", "", tech_desc, true ) ==
           "震慑打击 [未满足招式要求。]\n" + expected_desc );
}
