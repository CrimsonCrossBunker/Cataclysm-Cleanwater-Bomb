#include "widget_test_helpers.h"
#include "domains/character/char_health_ops.h"

using namespace widget_test_helpers;


TEST_CASE( "active_technique_cooldown_widget_reads_native_remaining_time",
           "[widget][active_technique][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    clear_avatar();
    avatar &player = get_avatar();
    player.progression().martial_arts_data->add_martialart( test_style_cooldown );
    player.progression().martial_arts_data->set_style( test_style_cooldown );
    player.set_wielded_item( item( itype_test_weapon1 ) );
    widget cooldowns = widget_technique_cooldowns.obj();
    CHECK( ccb::domains::character::active_technique_cooldowns_text( player ).empty() );
    player.progression().martial_arts_data->start_technique_cooldown( test_active_cooldown_strike,
            8_seconds, calendar::turn );
    CHECK( cooldowns.layout( player ).find( test_active_cooldown_strike->name.translated() ) !=
           std::string::npos );
    CHECK( cooldowns.layout( player ).find( to_string( 8_seconds ) ) != std::string::npos );
    calendar::turn += 8_seconds;
    CHECK( ccb::domains::character::active_technique_cooldowns_text( player ).empty() );
}


TEST_CASE( "row_layout_skips_disabled_empty_cooldown_widgets", "[widget][layout][cooldown]" )
{
    restore_on_out_of_scope restore_time( calendar::turn );
    clear_avatar();
    avatar &player = get_avatar();
    player.progression().martial_arts_data->add_martialart( test_style_cooldown );
    player.progression().martial_arts_data->set_style( test_style_cooldown );
    player.set_wielded_item( item( itype_test_weapon1 ) );
    const int cooldown_position = GENERATE( 0, 1, 2 );
    CAPTURE( cooldown_position );
    widget rows = widget_weapon_style_layout.obj();
    rows._widgets = { widget_wielding_desc, widget_style_desc };
    rows._widgets.insert( rows._widgets.begin() + cooldown_position, widget_technique_cooldowns );

    const std::string empty = rows.layout( player, 80 );
    REQUIRE_FALSE( empty.empty() );
    CHECK( empty.front() != '\n' );
    CHECK( empty.back() != '\n' );
    CHECK( string_split( empty, '\n' ).size() == 2 );

    player.progression().martial_arts_data->start_technique_cooldown( test_active_cooldown_strike,
            8_seconds, calendar::turn );
    const std::string active = rows.layout( player, 80 );
    CHECK( string_split( active, '\n' ).size() == 3 );
    CHECK( active.find( test_active_cooldown_strike->name.translated() ) != std::string::npos );
    calendar::turn += 8_seconds;
    CHECK( rows.layout( player, 80 ) == empty );
}


TEST_CASE( "widget_value_strings", "[widget][value][string]" )
{
    SECTION( "numeric values" ) {
        widget focus = widget_test_focus_num.obj();
        REQUIRE( focus._style == "number" );
        CHECK( focus.value_string( 0 ) == "0" );
        CHECK( focus.value_string( 50 ) == "50" );
        CHECK( focus.value_string( 100 ) == "100" );
    }

    SECTION( "graph values with bucket fill" ) {
        widget head = widget_test_hp_head_graph.obj();
        head._var_min = 0;
        head._var_max = 10;
        REQUIRE( head._style == "graph" );
        REQUIRE( head._fill == "bucket" );
        // Buckets of width 5 with 2 nonzero symbols can show 10 values
        REQUIRE( head._width == 5 );
        // Uses comma instead of period to avoid clang-tidy complaining about ellipses
        REQUIRE( head._symbols == ",\\|" );
        // Each integer step cycles the graph symbol by one
        CHECK( head.value_string( 0 ) == ",,,,," );
        CHECK( head.value_string( 1 ) == "\\,,,," );
        CHECK( head.value_string( 2 ) == "|,,,," );
        CHECK( head.value_string( 3 ) == "|\\,,," );
        CHECK( head.value_string( 4 ) == "||,,," );
        CHECK( head.value_string( 5 ) == "||\\,," );
        CHECK( head.value_string( 6 ) == "|||,," );
        CHECK( head.value_string( 7 ) == "|||\\," );
        CHECK( head.value_string( 8 ) == "||||," );
        CHECK( head.value_string( 9 ) == "||||\\" );
        CHECK( head.value_string( 10 ) == "|||||" );
        // Above max displayable value, show max
        CHECK( head.value_string( 11 ) == "|||||" );
        CHECK( head.value_string( 12 ) == "|||||" );
        // Below minimum, show min
        CHECK( head.value_string( -1 ) == ",,,,," );
        CHECK( head.value_string( -2 ) == ",,,,," );
    }

    SECTION( "graph values with pool fill" ) {
        widget stamina = widget_test_stamina_graph.obj();
        stamina._var_min = 0;
        stamina._var_max = 20;
        REQUIRE( stamina._style == "graph" );
        REQUIRE( stamina._fill == "pool" );
        // Pool of width 20 with 2 nonzero symbols can show 20 values
        REQUIRE( stamina._width == 10 );
        REQUIRE( stamina._symbols == "-=#" );
        // Each integer step increases the graph symbol by one
        CHECK( stamina.value_string( 0 ) == "----------" );
        CHECK( stamina.value_string( 1 ) == "=---------" );
        CHECK( stamina.value_string( 2 ) == "==--------" );
        CHECK( stamina.value_string( 3 ) == "===-------" );
        CHECK( stamina.value_string( 4 ) == "====------" );
        CHECK( stamina.value_string( 6 ) == "======----" );
        CHECK( stamina.value_string( 8 ) == "========--" );
        CHECK( stamina.value_string( 10 ) == "==========" );
        CHECK( stamina.value_string( 12 ) == "##========" );
        CHECK( stamina.value_string( 14 ) == "####======" );
        CHECK( stamina.value_string( 16 ) == "######====" );
        CHECK( stamina.value_string( 18 ) == "########==" );
        CHECK( stamina.value_string( 20 ) == "##########" );
        // Above max displayable value, show max
        CHECK( stamina.value_string( 21 ) == "##########" );
        CHECK( stamina.value_string( 22 ) == "##########" );
        // Below minimum, show min
        CHECK( stamina.value_string( -1 ) == "----------" );
        CHECK( stamina.value_string( -2 ) == "----------" );
    }
}


TEST_CASE( "text_widgets", "[widget][text]" )
{
    SECTION( "words Zero-Ten for values 0-10" ) {
        widget words = widget_test_text_widget.obj();
        words._var_min = 0;
        words._var_max = 10;
        REQUIRE( words._style == "text" );

        CHECK( words.text( false, 0 ) == "Zero" );
    }
}


TEST_CASE( "number_widgets_with_color", "[widget][number][color]" )
{
    SECTION( "numbers 0-2 with 3 colors" ) {
        widget colornum = widget_test_color_number_widget.obj();
        colornum._var_min = 0;
        colornum._var_max = 2;
        REQUIRE( colornum._style == "number" );
        REQUIRE( colornum._colors.size() == 3 );

        CHECK( colornum.color_value_string( 0 ) == "<color_c_red>0</color>" );
        CHECK( colornum.color_value_string( 1 ) == "<color_c_yellow>1</color>" );
        CHECK( colornum.color_value_string( 2 ) == "<color_c_green>2</color>" );
        // Beyond var_max, stays at max color
        CHECK( colornum.color_value_string( 3 ) == "<color_c_green>3</color>" );
    }
}


TEST_CASE( "graph_widgets", "[widget][graph]" )
{
    SECTION( "graph widgets" ) {
        SECTION( "bucket fill with 12 states" ) {
            widget wid = widget_test_bucket_graph.obj();
            wid._var_min = 0;
            wid._var_max = 12;
            REQUIRE( wid._style == "graph" );
            REQUIRE( wid._fill == "bucket" );

            CHECK( wid.graph( 0 ) == "0000" );
            CHECK( wid.graph( 1 ) == "1000" );
            CHECK( wid.graph( 2 ) == "2000" );
            CHECK( wid.graph( 3 ) == "3000" );
            CHECK( wid.graph( 4 ) == "3100" );
            CHECK( wid.graph( 5 ) == "3200" );
            CHECK( wid.graph( 6 ) == "3300" );
            CHECK( wid.graph( 7 ) == "3310" );
            CHECK( wid.graph( 8 ) == "3320" );
            CHECK( wid.graph( 9 ) == "3330" );
            CHECK( wid.graph( 10 ) == "3331" );
            CHECK( wid.graph( 11 ) == "3332" );
            CHECK( wid.graph( 12 ) == "3333" );
        }
        SECTION( "pool fill with 12 states" ) {
            widget wid = widget_test_pool_graph.obj();
            wid._var_min = 0;
            wid._var_max = 12;
            REQUIRE( wid._style == "graph" );
            REQUIRE( wid._fill == "pool" );

            CHECK( wid.graph( 0 ) == "0000" );
            CHECK( wid.graph( 1 ) == "1000" );
            CHECK( wid.graph( 2 ) == "1100" );
            CHECK( wid.graph( 3 ) == "1110" );
            CHECK( wid.graph( 4 ) == "1111" );
            CHECK( wid.graph( 5 ) == "2111" );
            CHECK( wid.graph( 6 ) == "2211" );
            CHECK( wid.graph( 7 ) == "2221" );
            CHECK( wid.graph( 8 ) == "2222" );
            CHECK( wid.graph( 9 ) == "3222" );
            CHECK( wid.graph( 10 ) == "3322" );
            CHECK( wid.graph( 11 ) == "3332" );
            CHECK( wid.graph( 12 ) == "3333" );
        }
    }

    SECTION( "graph hit points with 10 states" ) {
        widget wid = widget_test_hp_head_graph.obj();
        wid._var_min = 0;
        wid._var_max = 10;
        REQUIRE( wid._fill == "bucket" );

        CHECK( wid._label.translated() == "HEAD" );
        CHECK( wid.graph( 0 ) == ",,,,," );
        CHECK( wid.graph( 1 ) == "\\,,,," );
        CHECK( wid.graph( 2 ) == "|,,,," );
        CHECK( wid.graph( 3 ) == "|\\,,," );
        CHECK( wid.graph( 4 ) == "||,,," );
        CHECK( wid.graph( 5 ) == "||\\,," );
        CHECK( wid.graph( 6 ) == "|||,," );
        CHECK( wid.graph( 7 ) == "|||\\," );
        CHECK( wid.graph( 8 ) == "||||," );
        CHECK( wid.graph( 9 ) == "||||\\" );
        CHECK( wid.graph( 10 ) == "|||||" );
    }
}


TEST_CASE( "graph_widgets_with_color", "[widget][graph][color]" )
{
    SECTION( "graph widget with 4 colors and 10 states" ) {
        widget colornum = widget_test_color_graph_widget.obj();
        colornum._var_min = 0;
        colornum._var_max = 10;
        REQUIRE( colornum._style == "graph" );
        REQUIRE( colornum._colors.size() == 4 );

        // with +0.5: 2r, 3y, 4lg, 2g
        CHECK( colornum.color_value_string( 0 ) == "<color_c_red>-----</color>" );
        CHECK( colornum.color_value_string( 1 ) == "<color_c_red>=----</color>" );
        CHECK( colornum.color_value_string( 2 ) == "<color_c_yellow>#----</color>" );
        CHECK( colornum.color_value_string( 3 ) == "<color_c_yellow>#=---</color>" );
        CHECK( colornum.color_value_string( 4 ) == "<color_c_yellow>##---</color>" );
        CHECK( colornum.color_value_string( 5 ) == "<color_c_light_green>##=--</color>" );
        CHECK( colornum.color_value_string( 6 ) == "<color_c_light_green>###--</color>" );
        CHECK( colornum.color_value_string( 7 ) == "<color_c_light_green>###=-</color>" );
        CHECK( colornum.color_value_string( 8 ) == "<color_c_light_green>####-</color>" );
        CHECK( colornum.color_value_string( 9 ) == "<color_c_green>####=</color>" );
        CHECK( colornum.color_value_string( 10 ) == "<color_c_green>#####</color>" );
        // Beyond var_max, stays at max color
        CHECK( colornum.color_value_string( 11 ) == "<color_c_green>#####</color>" );
    }

    SECTION( "graph showing variable range 0-10000 with 5 colors and 20 states" ) {
        // Long / large var graph
        widget graph10k = widget_test_color_graph_10k_widget.obj();
        graph10k._var_min = 0;
        graph10k._var_max = 10000;
        // 2 nonzero symbols x 10 width == 20 possible graph states
        REQUIRE( graph10k._style == "graph" );
        REQUIRE( graph10k._symbols == "-=#" );
        REQUIRE( graph10k._width == 10 );
        // 10000 values / 20 states == 500 values for each state
        int tick = 500;
        // 20 states / 5 colors == 4 states in each color
        REQUIRE( graph10k._colors.size() == 5 );

        // At each tick, the graph should be in a new state
        CHECK( graph10k.color_value_string( 0 * tick ) == "<color_c_red>----------</color>" );
        CHECK( graph10k.color_value_string( 1 * tick ) == "<color_c_red>=---------</color>" );
        CHECK( graph10k.color_value_string( 2 * tick ) == "<color_c_red>==--------</color>" );

        CHECK( graph10k.color_value_string( 3 * tick ) == "<color_c_light_red>===-------</color>" );
        CHECK( graph10k.color_value_string( 4 * tick ) == "<color_c_light_red>====------</color>" );
        CHECK( graph10k.color_value_string( 5 * tick ) == "<color_c_light_red>=====-----</color>" );
        CHECK( graph10k.color_value_string( 6 * tick ) == "<color_c_light_red>======----</color>" );
        CHECK( graph10k.color_value_string( 7 * tick ) == "<color_c_light_red>=======---</color>" );

        CHECK( graph10k.color_value_string( 8 * tick ) == "<color_c_yellow>========--</color>" );
        CHECK( graph10k.color_value_string( 9 * tick ) == "<color_c_yellow>=========-</color>" );
        CHECK( graph10k.color_value_string( 10 * tick ) == "<color_c_yellow>==========</color>" );
        CHECK( graph10k.color_value_string( 11 * tick ) == "<color_c_yellow>#=========</color>" );
        CHECK( graph10k.color_value_string( 12 * tick ) == "<color_c_yellow>##========</color>" );

        CHECK( graph10k.color_value_string( 13 * tick ) == "<color_c_light_green>###=======</color>" );
        CHECK( graph10k.color_value_string( 14 * tick ) == "<color_c_light_green>####======</color>" );
        CHECK( graph10k.color_value_string( 15 * tick ) == "<color_c_light_green>#####=====</color>" );
        CHECK( graph10k.color_value_string( 16 * tick ) == "<color_c_light_green>######====</color>" );
        CHECK( graph10k.color_value_string( 17 * tick ) == "<color_c_light_green>#######===</color>" );

        CHECK( graph10k.color_value_string( 18 * tick ) == "<color_c_green>########==</color>" );
        CHECK( graph10k.color_value_string( 19 * tick ) == "<color_c_green>#########=</color>" );
        CHECK( graph10k.color_value_string( 20 * tick ) == "<color_c_green>##########</color>" );
    }
}


TEST_CASE( "widgets_showing_avatar_stats_with_color_for_normal_value", "[widget][stats][color]" )
{
    widget str_w = widget_test_str_color_num.obj();
    widget dex_w = widget_test_dex_color_num.obj();
    widget int_w = widget_test_int_color_num.obj();
    widget per_w = widget_test_per_color_num.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "base stats str / dex / int / per" ) {
        ava.set_str_base( 8 );
        ava.set_dex_base( 8 );
        ava.set_int_base( 8 );
        ava.set_per_base( 8 );

        CHECK( str_w.layout( ava ) == "STR: <color_c_white>8</color>" );
        CHECK( dex_w.layout( ava ) == "DEX: <color_c_white>8</color>" );
        CHECK( int_w.layout( ava ) == "INT: <color_c_white>8</color>" );
        CHECK( per_w.layout( ava ) == "PER: <color_c_white>8</color>" );
    }

    SECTION( "stats above or below their normal level" ) {
        // Normal base STR is 8, always shown in white
        ava.set_str_base( 8 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_white>8</color>" );
        // Reduced STR, due to pain or something
        ava.set_str_bonus( -1 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_yellow>7</color>" );
        ava.set_str_bonus( -2 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_light_red>6</color>" );
        ava.set_str_bonus( -3 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_red>5</color>" );
        // Increased STR, due to magic or something
        ava.set_str_bonus( 1 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_light_cyan>9</color>" );
        ava.set_str_bonus( 2 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_light_green>10</color>" );
        ava.set_str_bonus( 3 );
        CHECK( str_w.layout( ava ) == "STR: <color_c_green>11</color>" );

        // STR mod has no effect on other stats
        CHECK( dex_w.layout( ava ) == "DEX: <color_c_white>8</color>" );
        CHECK( int_w.layout( ava ) == "INT: <color_c_white>8</color>" );
        CHECK( per_w.layout( ava ) == "PER: <color_c_white>8</color>" );
    }
}


TEST_CASE( "widget_showing_character_sleepiness_status", "[widget]" )
{
    widget sleepiness_w = widget_test_sleepiness_clause.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    ava.set_sleepiness( 0 );
    CHECK( sleepiness_w.layout( ava ) == "Rest: " );
    ava.set_sleepiness( 192 );
    CHECK( sleepiness_w.layout( ava ) == "Rest: <color_c_yellow>Tired</color>" );
    ava.set_sleepiness( 384 );
    CHECK( sleepiness_w.layout( ava ) == "Rest: <color_c_light_red>Dead Tired</color>" );
    ava.set_sleepiness( 576 );
    CHECK( sleepiness_w.layout( ava ) == "Rest: <color_c_red>Exhausted</color>" );
}


TEST_CASE( "widgets_showing_avatar_health_with_color_for_normal_value", "[widget][health][color]" )
{
    widget health_w = widget_test_health_color_num.obj();
    widget health_clause_w = widget_test_health_clause.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    ccb::domains::character::set_lifestyle( ava,  -200 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_red>-200</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_red>Horrible</color>" );
    ccb::domains::character::set_lifestyle( ava,  -99 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_light_red>-99</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_light_red>Very bad</color>" );
    ccb::domains::character::set_lifestyle( ava,  -49 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_light_red>-49</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_yellow>Bad</color>" );
    ccb::domains::character::set_lifestyle( ava,  0 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_white>0</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_light_gray>OK</color>" );
    ccb::domains::character::set_lifestyle( ava,  49 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_light_green>49</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_white>Good</color>" );
    ccb::domains::character::set_lifestyle( ava,  99 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_light_green>99</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_green>Very good</color>" );
    ccb::domains::character::set_lifestyle( ava,  200 );
    CHECK( health_w.layout( ava ) == "Health: <color_c_green>200</color>" );
    CHECK( health_clause_w.layout( ava ) == "Health: <color_c_light_green>Excellent</color>" );
}


TEST_CASE( "widgets_showing_body_temperature_and_delta", "[widget]" )
{
    widget w_temp = widget_test_body_temp_clause.obj();
    widget w_dtxt = widget_test_body_temp_delta_text.obj();
    widget w_dsym = widget_test_body_temp_delta_sym.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    ava.set_all_parts_temp_cur( 27.99_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_blue>Freezing!</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_red>(Rising!!)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_red>↑↑↑</color>" );

    ava.set_all_parts_temp_cur( 30.99_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_cyan>Very cold!</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_light_red>(Rising!)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_light_red>↑↑</color>" );

    ava.set_all_parts_temp_cur( 33.99_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_light_blue>Chilly</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_yellow>(Rising)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_yellow>↑</color>" );

    ava.set_all_parts_temp_cur( 37_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_green>Comfortable</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: " );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_green>-</color>" );

    ava.set_all_parts_temp_cur( 40.01_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_yellow>warm</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_light_blue>(Falling)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_light_blue>↓</color>" );

    ava.set_all_parts_temp_cur( 43.01_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_light_red>Very hot!</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_cyan>(Falling!)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_cyan>↓↓</color>" );

    ava.set_all_parts_temp_cur( 46.01_C );
    ava.set_all_parts_temp_conv( 37_C );
    CHECK( w_temp.layout( ava ) == "Heat: <color_c_red>Scorching!</color>" );
    CHECK( w_dtxt.layout( ava ) == "Temp change: <color_c_blue>(Falling!!)</color>" );
    CHECK( w_dsym.layout( ava ) == "Temp change: <color_c_blue>↓↓↓</color>" );
}


TEST_CASE( "widgets_showing_avatar_stamina", "[widget][avatar][stamina]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    // Calculate 25%, 50%, 75%, and 100% of maximum stamina
    const int stamina_max = ava.get_stamina_max();
    const int stamina_25 = std::ceil( 0.25 * stamina_max );
    const int stamina_50 = std::ceil( 0.5 * stamina_max );
    const int stamina_75 = std::ceil( 0.75 * stamina_max );

    // Test widgets showing stamina as a number, and as a 10-character graph
    widget stamina_num_w = widget_test_stamina_num.obj();
    widget stamina_graph_w = widget_test_stamina_graph.obj();
    // Ensure graph is configured as expected
    REQUIRE( stamina_graph_w._fill == "pool" );
    REQUIRE( stamina_graph_w._symbols == "-=#" );
    REQUIRE( stamina_graph_w._width == 10 );

    ava.set_stamina( 0 );
    CHECK( stamina_num_w.layout( ava ) == "STAMINA: 0" );
    CHECK( stamina_graph_w.layout( ava ) == "STAMINA: ----------" );

    ava.set_stamina( stamina_25 );
    CHECK( stamina_num_w.layout( ava ) == string_format( "STAMINA: %d", stamina_25 ) );
    CHECK( stamina_graph_w.layout( ava ) == "STAMINA: =====-----" );

    ava.set_stamina( stamina_50 );
    CHECK( stamina_num_w.layout( ava ) == string_format( "STAMINA: %d", stamina_50 ) );
    CHECK( stamina_graph_w.layout( ava ) == "STAMINA: ==========" );

    ava.set_stamina( stamina_75 );
    CHECK( stamina_num_w.layout( ava ) == string_format( "STAMINA: %d", stamina_75 ) );
    CHECK( stamina_graph_w.layout( ava ) == "STAMINA: #####=====" );

    ava.set_stamina( stamina_max );
    CHECK( stamina_num_w.layout( ava ) == string_format( "STAMINA: %d", stamina_max ) );
    CHECK( stamina_graph_w.layout( ava ) == "STAMINA: ##########" );
}


TEST_CASE( "widgets_showing_avatar_weight", "[widget][weight]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    // Classic weight widget, modeled after the one shown in-game
    widget weight_clause_w = widget_test_weight_clauses_normal.obj();

    set_avatar_bmi( ava, 0.5 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Skeletal</color>" );
    set_avatar_bmi( ava, 1.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Skeletal</color>" );

    set_avatar_bmi( ava, 1.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_red>Emaciated</color>" );
    set_avatar_bmi( ava, 2.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_red>Emaciated</color>" );

    set_avatar_bmi( ava, 2.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_yellow>Underweight</color>" );
    set_avatar_bmi( ava, 2.9 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_yellow>Underweight</color>" );

    set_avatar_bmi( ava, 3.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_gray>Normal</color>" );
    set_avatar_bmi( ava, 5.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_gray>Normal</color>" );

    set_avatar_bmi( ava, 5.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_yellow>Overweight</color>" );
    set_avatar_bmi( ava, 10.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_yellow>Overweight</color>" );

    set_avatar_bmi( ava, 10.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_red>Obese</color>" );
    set_avatar_bmi( ava, 15.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_light_red>Obese</color>" );

    set_avatar_bmi( ava, 15.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Very Obese</color>" );
    set_avatar_bmi( ava, 20.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Very Obese</color>" );

    set_avatar_bmi( ava, 20.1 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Morbidly Obese</color>" );
    set_avatar_bmi( ava, 25.0 );
    CHECK( weight_clause_w.layout( ava ) == "Weight: <color_c_red>Morbidly Obese</color>" );

    // "Fun" version with customized thresholds, text, and color
    widget weight_clause_fun_w = widget_test_weight_clauses_fun.obj();

    set_avatar_bmi( ava, 2.0 );
    CHECK( weight_clause_fun_w.layout( ava ) == "Thiccness: <color_c_yellow>Skin and Bones</color>" );
    set_avatar_bmi( ava, 3.6 );
    CHECK( weight_clause_fun_w.layout( ava ) == "Thiccness: <color_c_white>Boring</color>" );
    set_avatar_bmi( ava, 10.0 );
    CHECK( weight_clause_fun_w.layout( ava ) == "Thiccness: <color_c_white>Boring</color>" );
    set_avatar_bmi( ava, 20.1 );
    CHECK( weight_clause_fun_w.layout( ava ) == "Thiccness: <color_c_pink>C H O N K</color>" );

}


TEST_CASE( "widgets_showing_avatar_attributes", "[widget][avatar]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "speed pool" ) {
        widget speed_w = widget_test_speed_num.obj();

        ava.set_speed_base( 90 );
        CHECK( speed_w.layout( ava ) == "SPEED: 90" );
        ava.set_speed_base( 240 );
        CHECK( speed_w.layout( ava ) == "SPEED: 240" );
    }

    SECTION( "focus pool" ) {
        widget focus_w = widget_test_focus_num.obj();

        ccb::domains::character::set_focus( ava,  75 );
        CHECK( focus_w.layout( ava ) == "FOCUS: 75" );
        ccb::domains::character::set_focus( ava,  120 );
        CHECK( focus_w.layout( ava ) == "FOCUS: 120" );
    }

    SECTION( "mana pool" ) {
        widget mana_w = widget_test_mana_num.obj();

        ava.progression().magic->set_mana( 150 );
        CHECK( mana_w.layout( ava ) == "MANA: 150" );
        ava.progression().magic->set_mana( 450 );
        CHECK( mana_w.layout( ava ) == "MANA: 450" );
    }

    SECTION( "morale" ) {
        widget morale_w = widget_test_morale_num.obj();

        ava.clear_morale();
        CHECK( morale_w.layout( ava ) == "MORALE: 0" );
        ava.add_morale( morale_food_good, 20 );
        CHECK( morale_w.layout( ava ) == "MORALE: 20" );

        ava.clear_morale();
        ava.add_morale( morale_killed_innocent, -100 );
        CHECK( morale_w.layout( ava ) == "MORALE: -100" );
    }

    SECTION( "hit points" ) {
        bodypart_id head( "head" );
        widget head_num_w = widget_test_hp_head_num.obj();
        widget head_graph_w = widget_test_hp_head_graph.obj();
        REQUIRE( ava.get_part_hp_max( head ) == 85 );
        REQUIRE( ava.get_part_hp_cur( head ) == 85 );

        ava.set_part_hp_cur( head, 84 );
        CHECK( head_num_w.layout( ava ) == "HEAD: 84" );
        CHECK( head_graph_w.layout( ava ) == "HEAD: ||||\\" );
        ava.set_part_hp_cur( head, 42 );
        CHECK( head_num_w.layout( ava ) == "HEAD: 42" );
        CHECK( head_graph_w.layout( ava ) == "HEAD: ||,,," );
        ava.set_part_hp_cur( head, 17 );
        CHECK( head_num_w.layout( ava ) == "HEAD: 17" );
        CHECK( head_graph_w.layout( ava ) == "HEAD: |,,,," );
        ava.set_part_hp_cur( head, 0 );
        CHECK( head_num_w.layout( ava ) == "HEAD: 0" );
        // NOLINTNEXTLINE(cata-text-style): suppress "unnecessary space" warning before commas
        CHECK( head_graph_w.layout( ava ) == "HEAD: ,,,,," );
    }

    SECTION( "weariness" ) {
        widget weariness_w = widget_test_weariness_num.obj();

        CHECK( weariness_w.layout( ava ) == "WEARINESS: 0" );
        // TODO: Check weariness set to other levels
    }

    SECTION( "wetness" ) {
        widget head_wetness_w = widget_test_bp_wetness_head_num.obj();
        widget torso_wetness_w = widget_test_bp_wetness_torso_num.obj();

        CHECK( head_wetness_w.layout( ava ) == "HEAD WET: 0" );
        CHECK( torso_wetness_w.layout( ava ) == "TORSO WET: 0" );
        ccb::domains::character::drench( ava,  100, { body_part_head, body_part_torso }, false );
        CHECK( head_wetness_w.layout( ava ) == "HEAD WET: 200" );
        CHECK( torso_wetness_w.layout( ava ) == "TORSO WET: 200" );
    }
}


TEST_CASE( "widgets_showing_activity_level", "[widget][activity]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    widget activity_w = widget_test_activity_clauses.obj();

    ccb::domains::character::reset_activity_level( ava );
    activity_tracker &tracker = ava.metabolism().activity_history;

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, NO_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_light_gray>None</color>" );

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, LIGHT_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_yellow>Light</color>" );

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, MODERATE_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_yellow>Moderate</color>" );

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, BRISK_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_light_red>Brisk</color>" );

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, ACTIVE_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_light_red>Active</color>" );

    tracker.new_turn( calendar::turn );
    tracker.log_activity( calendar::turn, EXTRA_EXERCISE );
    CHECK( activity_w.layout( ava ) == "Activity: <color_c_red>Extreme</color>" );
}


TEST_CASE( "widgets_showing_move_counter_and_mode", "[widget][move_mode]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "move counter" ) {
        widget move_w = widget_test_move_num.obj();

        ccb::domains::character::movecounter( ava ) = 80;
        CHECK( move_w.layout( ava ) == "MOVE: 80" );
        ccb::domains::character::movecounter( ava ) = 150;
        CHECK( move_w.layout( ava ) == "MOVE: 150" );
    }

    SECTION( "move counter and mode letter" ) {
        widget move_count_mode_w = widget_test_move_count_mode_text.obj();

        ccb::domains::character::movecounter( ava ) = 90;
        ava.set_movement_mode( move_mode_walk );
        CHECK( move_count_mode_w.layout( ava ) == "MOVE/MODE: <color_c_white>90(W)</color>" );
        ava.set_movement_mode( move_mode_run );
        CHECK( move_count_mode_w.layout( ava ) == "MOVE/MODE: <color_c_red>90(R)</color>" );
        ava.set_movement_mode( move_mode_crouch );
        CHECK( move_count_mode_w.layout( ava ) == "MOVE/MODE: <color_c_light_blue>90(C)</color>" );
        ava.set_movement_mode( move_mode_prone );
        CHECK( move_count_mode_w.layout( ava ) == "MOVE/MODE: <color_c_green>90(P)</color>" );
    }

    SECTION( "movement mode text and letter" ) {
        widget mode_letter_w = widget_test_move_mode_letter.obj();
        widget mode_text_w = widget_test_move_mode_text.obj();

        ava.set_movement_mode( move_mode_walk );
        CHECK( mode_letter_w.layout( ava ) == "MODE: <color_c_white>W</color>" );
        CHECK( mode_text_w.layout( ava ) == "MODE: <color_c_white>walking</color>" );
        ava.set_movement_mode( move_mode_run );
        CHECK( mode_letter_w.layout( ava ) == "MODE: <color_c_red>R</color>" );
        CHECK( mode_text_w.layout( ava ) == "MODE: <color_c_red>running</color>" );
        ava.set_movement_mode( move_mode_crouch );
        CHECK( mode_letter_w.layout( ava ) == "MODE: <color_c_light_blue>C</color>" );
        CHECK( mode_text_w.layout( ava ) == "MODE: <color_c_light_blue>crouching</color>" );
        ava.set_movement_mode( move_mode_prone );
        CHECK( mode_letter_w.layout( ava ) == "MODE: <color_c_green>P</color>" );
        CHECK( mode_text_w.layout( ava ) == "MODE: <color_c_green>prone</color>" );
    }
}


TEST_CASE( "thirst_and_hunger_widgets", "[widget]" )
{
    widget wt = widget_test_thirst_clause.obj();
    widget wh = widget_test_hunger_clause.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    ava.clear_effects();
    ava.add_effect( effect_hunger_famished, 1_minutes );
    ava.set_thirst( -61 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_green>Turgid</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_light_red>Famished</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_starving, 1_minutes );
    ava.set_thirst( -21 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_green>Hydrated</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_red>Starving!</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_near_starving, 1_minutes );
    ava.set_thirst( -1 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_green>Slaked</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_red>Near starving</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_very_hungry, 1_minutes );
    ava.set_thirst( 0 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_white></color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_yellow>Very hungry</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_hungry, 1_minutes );
    ava.set_thirst( 41 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_yellow>Thirsty</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_yellow>Hungry</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_blank, 1_minutes );
    ava.set_thirst( 81 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_yellow>Very thirsty</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_white></color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_satisfied, 1_minutes );
    ava.set_thirst( 241 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_light_red>Dehydrated</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_green>Satisfied</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_full, 1_minutes );
    ava.set_thirst( 521 );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_light_red>Parched</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_yellow>Full</color>" );

    ava.clear_effects();
    ava.add_effect( effect_hunger_engorged, 1_minutes );
    CHECK( wt.layout( ava ) == "THIRST: <color_c_light_red>Parched</color>" );
    CHECK( wh.layout( ava ) == "HUNGER: <color_c_red>Engorged</color>" );
}


TEST_CASE( "widgets_showing_movement_cost", "[widget][move_cost]" )
{
    clear_map();
    widget cost_num_w = widget_test_move_cost_num.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "without shoes" ) {
        REQUIRE_FALSE( ccb::domains::character::is_wearing_shoes( ava ) );
        // Having no shoes adds +8 per foot to base run cost
        REQUIRE( ccb::domains::character::run_cost( ava,  100 ) == 116 );
        CHECK( cost_num_w.layout( ava ) == "MOVE COST: 116" );
    }
    SECTION( "wearing sneakers" ) {
        // Sneakers eliminate the no-shoes penalty
        ava.wear_item( item( itype_sneakers ) );
        REQUIRE( ccb::domains::character::is_wearing_shoes( ava ) );
        REQUIRE( ccb::domains::character::run_cost( ava,  100 ) == 100 );
        CHECK( cost_num_w.layout( ava ) == "MOVE COST: 100" );
    }
    SECTION( "wearing swim fins" ) {
        // Swim fins multiply cost by 1.5
        ava.wear_item( item( itype_swim_fins ) );
        REQUIRE( ccb::domains::character::is_wearing_shoes( ava ) );
        REQUIRE( ccb::domains::character::run_cost( ava,  100 ) == 167 );
        CHECK( cost_num_w.layout( ava ) == "MOVE COST: 167" );
    }
}


TEST_CASE( "widgets_showing_Sun_and_Moon_position", "[widget]" )
{
    widget sundial_w = widget_test_sundial_text.obj();

    avatar &ava = get_avatar();
    clear_map_without_vision();
    clear_avatar();

    SECTION( "variable widths " ) {
        scoped_weather_override forcast( weather_clear );
        sundial_w._width = 20;
        set_time( calendar::turn_zero );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ○         </color>]" );
        sundial_w._width = 15;
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>      ○      </color>]" );
        sundial_w._width = 9;
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>   ○   </color>]" );
    }

    SECTION( "time of day" ) {
        scoped_weather_override forcast( weather_clear );
        sundial_w._width = 20;
        set_time( calendar::turn_zero + 2_hours );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>          ○       </color>]" );
        set_time( calendar::turn_zero + 5_hours );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>            ○     </color>]" );
        set_time( calendar::turn_zero + 5_hours + 10_minutes );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>            ○     </color>]" );
        set_time( calendar::turn_zero + 5_hours + 20_minutes ); // Sky begins to brighten, but no sun
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>    </color><color_h_white> </color>"
               "<color_c_white>       ○     </color>]" );
        set_time( calendar::turn_zero + 5_hours + 45_minutes ); // Rising sun is a red underscore
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>    </color><color_h_red>_</color>"
               "<color_h_white>        ○  </color><color_c_white>  </color>]" );
        set_time( calendar::turn_zero + 6_hours ); // Sun has risen and has brightened the whole sky
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>    </color><color_h_yellow>☼</color>"
               "<color_h_white>        ○    </color>]" );
        set_time( calendar::turn_zero + 8_hours );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>     </color><color_h_yellow>☼</color>"
               "<color_h_white>        ○   </color>]" );
        set_time( calendar::turn_zero + 12_hours + 5_minutes );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>        </color><color_h_yellow>☼</color>"
               "<color_h_white>        ○</color>]" );
        set_time( calendar::turn_zero + 12_hours + 10_minutes ); // moon wrapped around the display
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>○        </color><color_h_yellow>☼</color>"
               "<color_h_white>        </color>]" );
        set_time( calendar::turn_zero + 58_days + 12_hours ); // White sun when illumination is max
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_h_white>○        ☼        </color>]" );
        set_time( calendar::turn_zero + 16_hours );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>   ○        </color><color_h_yellow>☼</color>"
               "<color_h_white>     </color>]" );
        set_time( calendar::turn_zero + 18_hours + 15_minutes ); // sun is still up
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_h_white>    ○        </color><color_h_yellow>☼</color>"
               "<color_h_white>    </color>]" );
        set_time( calendar::turn_zero + 18_hours + 30_minutes ); // sun is setting and some light is gone
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>   </color><color_h_white> ○        </color>"
               "<color_h_red>_</color><color_h_white>    </color>]" );
        set_time( calendar::turn_zero + 18_hours + 45_minutes ); // sun is down but still providing light
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>     ○      </color><color_h_white>  </color>"
               "<color_c_white>    </color>]" );
        set_time( calendar::turn_zero + 20_hours );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>     ○            </color>]" );
        set_time( calendar::turn_zero + 22_hours );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>       ○          </color>]" );
        set_time( calendar::turn_zero + 24_hours );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ○         </color>]" );
        set_time( calendar::turn_zero );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ○         </color>]" );
    }

    SECTION( "phases of the moon" ) {
        scoped_weather_override forcast( weather_clear );
        sundial_w._width = 20;
        set_time( calendar::turn_zero );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ○         </color>]" );
        set_time( calendar::turn_zero + 4_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ☽         </color>]" );
        set_time( calendar::turn_zero + 8_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ◑         </color>]" );
        set_time( calendar::turn_zero + 12_days );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>       </color><color_c_white_yellow> ◕ </color>"
               "<color_c_white>        </color>]" );
        set_time( calendar::turn_zero + 16_days );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>      </color><color_c_white_yellow>  ●  </color>"
               "<color_c_white>       </color>]" );
        set_time( calendar::turn_zero + 20_days ); // Waxing and waning gibbous share a symbol, sadly
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>       </color><color_c_white_yellow> ◕ </color>"
               "<color_c_white>        </color>]" );
        set_time( calendar::turn_zero + 23_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ◐         </color>]" );
        set_time( calendar::turn_zero + 27_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>         ☾        </color>]" );
        set_time( calendar::turn_zero + 28_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>         ○        </color>]" );
    }

    SECTION( "weather" ) {
        sundial_w._width = 20;
        set_time( calendar::turn_zero + 18_hours + 15_minutes ); // sun is still up

        SECTION( "sunny" ) {
            scoped_weather_override forecast( weather_sunny );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_h_white>    ○        </color><color_h_yellow>☼</color>"
                   "<color_h_white>    </color>]" );
        }

        SECTION( "cloudy" ) {
            scoped_weather_override forecast( weather_cloudy );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_h_white>    ○        </color><color_h_yellow>⛅</color>"
                   "<color_h_white>    </color>]" );
        }

        SECTION( "drizzle" ) {
            scoped_weather_override forecast( weather_drizzle );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_h_white>    ○        </color><color_h_yellow>☂</color>"
                   "<color_h_white>    </color>]" );
        }

        SECTION( "snowing" ) {
            scoped_weather_override forecast( weather_snowing );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_h_white>    ○        </color><color_h_yellow>☃</color>"
                   "<color_h_white>    </color>]" );
        }

        SECTION( "lightning" ) {
            scoped_weather_override forecast( weather_lightning );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_c_yellow>%%%%%%%</color><color_h_white>      </color>"
                   "<color_h_yellow>⛈</color><color_h_white>    </color>]" );
        }

        SECTION( "fog" ) {
            scoped_weather_override forecast( weather_fog );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_c_light_gray>~~~~~</color><color_h_white>        </color>"
                   "<color_h_yellow>⛆</color><color_h_white>    </color>]" );
        }

        SECTION( "portal_storm" ) {
            scoped_weather_override forecast( weather_portal_storm );
            CHECK( sundial_w.layout( ava ) ==
                   "SKY: [<color_h_white>    ○        </color><color_h_yellow>✺</color>"
                   "<color_h_white>    </color>]" );
        }
    }

    SECTION( "night vision" ) {
        scoped_weather_override forcast( weather_clear );
        sundial_w._width = 20;
        set_time( calendar::turn_zero + 8_days );
        CHECK( sundial_w.layout( ava ) == "SKY: [<color_c_white>        ◑         </color>]" );

        ava.set_mutation( trait_NIGHTVISION );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>        </color><color_c_white_yellow>◑</color>"
               "<color_c_white>         </color>]" );

        ava.set_mutation( trait_NIGHTVISION2 );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>       </color><color_c_white_yellow> ◑</color>"
               "<color_c_white>         </color>]" );

        ava.set_mutation( trait_NIGHTVISION3 );
        CHECK( sundial_w.layout( ava ) ==
               "SKY: [<color_c_white>       </color><color_c_white_yellow> ◑ </color>"
               "<color_c_white>        </color>]" );

        clear_avatar();
    }

    SECTION( "not outside" ) {
        sundial_w._width = 20;
        set_time( calendar::turn_zero );
        clear_map_and_put_player_underground();
        CHECK( sundial_w.layout( ava ) == "SKY: [??????????????????]" );
        clear_avatar();
    }
}
