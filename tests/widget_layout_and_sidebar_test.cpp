#include "widget_test_helpers.h"
#include "domains/character/char_progression_social_ops.h"

using namespace widget_test_helpers;


TEST_CASE( "Clause_conditions_-_pure_JSON_widgets", "[widget][clause][condition]" )
{
    const int sidebar_width = 20;

    const time_point midnight = calendar::turn_zero + 0_hours;
    const time_point midday = calendar::turn_zero + 12_hours;

    const item blindfold( itype_blindfold );
    const item earplugs( itype_ear_plugs );

    widget w_num = widget_test_clause_number.obj();
    widget w_txt = widget_test_clause_text.obj();
    widget w_sym = widget_test_clause_sym.obj();
    widget w_lgd = widget_test_clause_legend.obj();

    avatar &ava = get_avatar();
    clear_avatar();
    set_time( midnight );

    REQUIRE( !ava.has_trait( trait_GOODHEARING ) );
    REQUIRE( !ava.has_trait( trait_NIGHTVISION ) );
    REQUIRE( !is_day( calendar::turn ) );
    REQUIRE( !ava.is_deaf() );
    REQUIRE( !ava.is_blind() );

    SECTION( "Default values" ) {
        CHECK( w_num.layout( ava ) == "Num Values: <color_c_dark_gray>1</color>" );
        CHECK( w_txt.layout( ava ) == "Text Values: <color_c_dark_gray>None</color>" );
        CHECK( w_sym.layout( ava ) == "Symbol Values: <color_c_dark_gray>.</color>" );
        CHECK( w_lgd.layout( ava, sidebar_width ) == "<color_c_dark_gray>. None</color>              " );
    }

    SECTION( "GOODHEARING" ) {
        ava.toggle_trait( trait_GOODHEARING );
        CHECK( w_num.layout( ava ) == "Num Values: <color_c_white_green>10</color>" );
        CHECK( w_txt.layout( ava ) == "Text Values: <color_c_white_green>good hearing</color>" );
        CHECK( w_sym.layout( ava ) == "Symbol Values: <color_c_white_green>+</color>" );
        CHECK( w_lgd.layout( ava, sidebar_width ) == "<color_c_white_green>+</color> good hearing      " );
    }

    SECTION( "Daylight" ) {
        set_time( midday );
        CHECK( w_num.layout( ava ) == "Num Values: <color_c_yellow>0</color>" );
        CHECK( w_txt.layout( ava ) == "Text Values: <color_c_yellow>daylight</color>" );
        CHECK( w_sym.layout( ava ) == "Symbol Values: <color_c_yellow>=</color>" );
        CHECK( w_lgd.layout( ava, sidebar_width ) == "<color_c_yellow>=</color> daylight          " );
    }

    SECTION( "Daylight / Blind" ) {
        set_time( midday );
        ava.wear_item( blindfold, false );
        CHECK( w_num.layout( ava ) ==
               "Num Values: <color_c_red_red>-20</color>, <color_c_yellow>0</color>" );
        CHECK( w_txt.layout( ava ) ==
               "Text Values: <color_c_red_red>blind</color>, <color_c_yellow>daylight</color>" );
        CHECK( w_sym.layout( ava ) ==
               "Symbol Values: <color_c_red_red><</color><color_c_yellow>=</color>" );
        CHECK( w_lgd.layout( ava, sidebar_width ) ==
               "<color_c_red_red><</color> blind  <color_c_yellow>=</color> daylight " );
    }

    SECTION( "Daylight / Blind / Deaf / GOODHEARING / NIGHTVISION" ) {
        set_time( midday );
        ava.wear_item( blindfold, false );
        ava.wear_item( earplugs, false );
        ava.toggle_trait( trait_GOODHEARING );
        ava.toggle_trait( trait_NIGHTVISION );
        CHECK( w_num.layout( ava ) ==
               "Num Values: <color_c_red_red>-20</color>, <color_i_yellow>-10</color>, <color_c_yellow>0</color>, <color_c_white_green>10</color>, <color_c_light_green>20</color>" );
        CHECK( w_txt.layout( ava ) ==
               "Text Values: <color_c_red_red>blind</color>, <color_i_yellow>deaf</color>, <color_c_yellow>daylight</color>, <color_c_white_green>good hearing</color>, <color_c_light_green>good vision</color>" );
        CHECK( w_sym.layout( ava ) ==
               "Symbol Values: <color_c_red_red><</color><color_i_yellow>-</color><color_c_yellow>=</color><color_c_white_green>+</color><color_c_light_green>></color>" );
        CHECK( w_lgd.layout( ava, sidebar_width ) ==
               "<color_c_red_red><</color> blind  <color_i_yellow>-</color> deaf     \n<color_c_yellow>=</color> daylight          \n<color_c_white_green>+</color> good hearing      \n<color_c_light_green>></color> good vision       " );
    }
}


TEST_CASE( "widget_disabled_when_empty", "[widget]" )
{
    item blindfold( itype_blindfold );
    avatar &ava = get_avatar();
    clear_avatar();

    widget wgt = widget_test_disabled_when_empty.obj();
    REQUIRE( wgt.has_flag( json_flag_W_DISABLED_WHEN_EMPTY ) );

    SECTION( "test layout results" ) {
        // Show widget text when character is not blind
        REQUIRE( !ava.is_blind() );
        CHECK( wgt.layout( ava ) == "NOT EMPTY: <color_c_yellow>Text exists</color>" );

        // Hide the widget when character is blind.
        // The empty string indicates to the calling function
        // that the widget should not be rendered
        // (combined with the W_DISABLED_WHEN_EMPTY flag).
        ava.wear_item( blindfold );
        REQUIRE( ava.is_blind() );
        CHECK( wgt.layout( ava ).empty() );
    }

#if (defined(TILES))
    SECTION( "test widget rendering when disabled" ) {
        const int cols = 32;
        const int rows = 5;

        catacurses::window w = catacurses::newwin( rows, cols, point::zero );

        werase( w );
        SECTION( "Not empty" ) {
            // Show widget text when character is not blind
            REQUIRE( !ava.is_blind() );
            CHECK( widget_custom_draw_multiline( wgt.layout( ava ), w, 1, 30, 0 ) == 1 );
            std::vector<std::string> lines = scrape_win_at( w, point::zero, cols, rows );
            CHECK( lines[0] == " NOT EMPTY: Text exists         " );
            CHECK( lines[1] == "                                " );
            CHECK( lines[2] == "                                " );
            CHECK( lines[3] == "                                " );
            CHECK( lines[4] == "                                " );
        }

        werase( w );
        SECTION( "Empty" ) {
            // Hide the widget when character is blind.
            ava.wear_item( blindfold );
            REQUIRE( ava.is_blind() );
            // Shouldn't be called (height should be decremented), but check it just in case
            CHECK( widget_custom_draw_multiline( wgt.layout( ava ), w, 1, 30, 0 ) == 1 );
            std::vector<std::string> lines = scrape_win_at( w, point::zero, cols, rows );
            CHECK( lines[0] == "                                " );
            CHECK( lines[1] == "                                " );
            CHECK( lines[2] == "                                " );
            CHECK( lines[3] == "                                " );
            CHECK( lines[4] == "                                " );
        }
    }
#endif
}


TEST_CASE( "widget_rows_in_columns", "[widget]" )
{
    avatar &ava = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    // Setup overmap
    fill_overmap_area( ava, oter_id( "field" ) );
    ccb::domains::character::reset_all_missions( ava );
    ccb::domains::character::set_focus( ava,  100 );
    ccb::domains::character::movecounter( ava ) = 0;

    REQUIRE( ccb::domains::character::movecounter( ava ) == 0 );
    REQUIRE( ava.get_focus() == 100 );
    REQUIRE( ava.get_speed() == 100 );

    SECTION( "3 columns, multiline/rows/rows" ) {
        const std::string brown_dot = "<color_c_brown>.</color>";
        const std::string h_brown_dot = "<color_h_brown>.</color>";
        const std::string expected = string_join( std::vector<std::string> {
            brown_dot, brown_dot, brown_dot, "         MOVE:  0    STR: 8    \n",
            brown_dot, h_brown_dot, brown_dot, "         SPEED: 100  DEX: 8    \n",
            brown_dot, brown_dot, brown_dot, "         FOCUS: 100  INT: 8    \n",
            "            MANA: 1000  PER: 8    "
        }, "" );
        widget wgt = widget_test_layout_rows_in_columns.obj();
        widget::finalize_inherited_fields_recursive( wgt.getId(), wgt._separator, wgt._padding );
        widget::finalize_label_width_recursive( wgt.getId() );

        CHECK( wgt.layout( ava, 34 ) == expected );
    }

    SECTION( "3 columns nested in 2 columns, rows/columns, multiline/rows/rows" ) {
        const std::string brown_dot = "<color_c_brown>.</color>";
        const std::string h_brown_dot = "<color_h_brown>.</color>";
        const std::string expected = string_join( std::vector<std::string> {
            string_join( std::vector<std::string> {
                "CLAUSE: Zero                       ",
                brown_dot,
                brown_dot,
                brown_dot,
                "         MOVE:  0    STR: 8   \n"
            }, "" ),
            string_join( std::vector<std::string> {
                "POOL:   0000                       ",
                brown_dot,
                h_brown_dot,
                brown_dot,
                "         SPEED: 100  DEX: 8   \n"
            }, "" ),
            string_join( std::vector<std::string> {
                "NUM:    0                          ",
                brown_dot,
                brown_dot,
                brown_dot,
                "         FOCUS: 100  INT: 8   \n"
            }, "" ),
            "                                               MANA: 1000  PER: 8   "
        }, "" );
        widget wgt = widget_test_layout_cols_in_cols.obj();
        widget::finalize_inherited_fields_recursive( wgt.getId(), wgt._separator, wgt._padding );
        widget::finalize_label_width_recursive( wgt.getId() );

        CHECK( wgt.layout( ava, 68 ) == expected );
    }
}


TEST_CASE( "explicit_widget_label_width_reaches_nested_rows",
           "[widget][layout][label]" )
{
    avatar &ava = get_avatar();
    clear_avatar();
    ccb::domains::character::movecounter( ava ) = 0;
    ccb::domains::character::set_focus( ava,  100 );
    ava.set_speed_base( 100 );
    ava.progression().magic->set_mana( 1000 );

    widget rows = widget_test_layout_rows1.obj();
    const std::vector<std::string> lines = string_split(
            rows.layout_with_label_width( ava, 20, 8 ), '\n' );

    REQUIRE( lines.size() == 4 );
    CHECK( lines[0].substr( 0, 10 ) == "MOVE:     " );
    CHECK( lines[1].substr( 0, 10 ) == "SPEED:    " );
    CHECK( lines[2].substr( 0, 10 ) == "FOCUS:    " );
    CHECK( lines[3].substr( 0, 10 ) == "MANA:     " );
}


TEST_CASE( "legacy_labels_place_layout_uses_original_content_columns",
           "[widget][layout][sidebar]" )
{
    REQUIRE( widget_legacy_labels_sidebar.is_valid() );
    REQUIRE( widget_ll_place_info.is_valid() );
    REQUIRE( widget_ll_place_overmap.is_valid() );
    CHECK( widget_legacy_labels_sidebar->_width - 2 == 42 );
    CHECK( widget_ll_place_info->_width == 26 );
    CHECK( widget_legacy_labels_sidebar->_padding == 2 );
    CHECK( widget_ll_place_overmap->_width == 14 );
    CHECK( widget_ll_place_info->_width + widget_legacy_labels_sidebar->_padding +
           widget_ll_place_overmap->_width == widget_legacy_labels_sidebar->_width - 2 );
}


TEST_CASE( "core_sidebar_catalog_has_stable_direct_group_ids",
           "[widget][layout][sidebar][android_hud]" )
{
    int sidebar_count = 0;
    int group_count = 0;
    int disabled_count = 0;
    std::set<std::string> source_ids;
    for( const widget &sidebar : widget::get_all() ) {
        if( sidebar._style != "sidebar" ) {
            continue;
        }
        ++sidebar_count;
        std::unordered_map<std::string, int> occurrences;
        for( const widget_id &child : sidebar._widgets ) {
            REQUIRE( child.is_valid() );
            const int occurrence = occurrences[child.str()]++;
            const std::string source_id =
                "sidebar." + sidebar.getId().str() + ".group." +
                child.str() + "." + std::to_string( occurrence );
            CHECK( source_ids.insert( source_id ).second );
            disabled_count += child->has_flag(
                                  "W_DISABLED_BY_DEFAULT" ) ? 1 : 0;
            ++group_count;
        }
    }

    CHECK( sidebar_count == 13 );
    CHECK( group_count == 211 );
    CHECK( source_ids.size() == 211 );
    CHECK( disabled_count > 0 );
}


TEST_CASE( "thick_sidebar_hud_layout_preserves_original_and_custom_columns",
           "[widget][layout][sidebar][android_hud]" )
{
    avatar &ava = get_avatar();
    clear_avatar();
    ccb::domains::character::movecounter( ava ) = 0;
    ccb::domains::character::set_focus( ava,  100 );
    ava.set_speed_base( 100 );

    widget thick = widget_thick_side_by_side.obj();
    const int original_height = widget_thick_side_by_side->_height;
    widget_hud_layout original;
    original.mode = widget_hud_layout_mode::original;
    original.columns = 64;
    original.inherited_separator = ": ";
    original.inherited_padding = 2;
    const std::vector<std::string> original_lines = string_split(
            remove_color_tags( thick.layout_for_hud( ava, original ) ),
            '\n' );
    REQUIRE_FALSE( original_lines.empty() );
    for( const std::string &line : original_lines ) {
        CHECK( utf8_width( line ) == 64 );
        CHECK( utf8_wrapper( line ).substr_display( 13, 2 ).str() == "  " );
    }
    const auto movement_line = std::find_if(
                                   original_lines.begin(), original_lines.end(),
    []( const std::string_view line ) {
        return line.find( "Sound" ) != std::string::npos;
    } );
    REQUIRE( movement_line != original_lines.end() );
    CHECK( movement_line->find( "Sound" ) == 15 );
    CHECK( movement_line->find( "Mood" ) == 32 );
    CHECK( movement_line->find( "Focus" ) == 49 );

    widget_hud_layout custom = original;
    custom.mode = widget_hud_layout_mode::custom;
    custom.node_overrides[
        "thick_side_by_side@0/thick_body_graph@0"].width_columns = 10;
    const std::vector<std::string> custom_lines = string_split(
            remove_color_tags( thick.layout_for_hud( ava, custom ) ),
            '\n' );
    const auto custom_movement = std::find_if(
                                     custom_lines.begin(), custom_lines.end(),
    []( const std::string_view line ) {
        return line.find( "Sound" ) != std::string::npos;
    } );
    REQUIRE( custom_movement != custom_lines.end() );
    CHECK( custom_movement->find( "Sound" ) == 12 );
    CHECK( custom_movement->find( "Mood" ) == 30 );
    CHECK( custom_movement->find( "Focus" ) == 48 );

    widget_hud_layout loose = original;
    loose.mode = widget_hud_layout_mode::loose;
    const std::vector<std::string> loose_lines = string_split(
            remove_color_tags( thick.layout_for_hud( ava, loose ) ),
            '\n' );
    REQUIRE_FALSE( loose_lines.empty() );
    for( const std::string &line : loose_lines ) {
        CHECK( ( line.empty() || line.back() != ' ' ) );
    }
    CHECK( widget_thick_side_by_side->_height ==
           original_height );
}

#if defined(LOCALIZE)

TEST_CASE( "explicit_widget_label_width_aligns_translated_place_rows",
           "[widget][layout][label][translations]" )
{
    on_out_of_scope reset_language( []() {
        set_language( "en" );
    } );
    set_language( "zh_CN" );

    avatar &ava = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    fill_overmap_area( ava, oter_id( "field" ) );

    const bool nested_columns = GENERATE( false, true );
    widget place = nested_columns ? widget_ll_place_layout.obj() :
                   widget_all_location_info_rows_layout.obj();
    widget_hud_layout layout;
    layout.mode = widget_hud_layout_mode::custom;
    layout.columns = 80;
    layout.node_overrides["ll_place_layout@0/ll_place_info@0"].label_columns = 10;
    layout.node_overrides["ll_place_layout@0/ll_place_info@0"].width_columns = 40;
    const std::vector<std::string> lines = string_split(
            remove_color_tags( nested_columns ? place.layout_for_hud( ava, layout ) :
                               place.layout_with_label_width( ava, 80, 10 ) ), '\n' );

    REQUIRE( lines.size() == 8 );
    for( const std::string &line : lines ) {
        CHECK( utf8_width( line ) == 80 );
    }

    // Snow may have no value.  Every other translated row must begin its
    // value after the same ten-cell label plus the inherited ": " separator.
    for( const int row : {
             0, 1, 2, 3, 5, 6, 7
         } ) {
        const std::string &line = lines[row];
        const std::size_t separator = line.find( ':' );
        REQUIRE( separator != std::string::npos );
        const std::size_t value = line.find_first_not_of( ' ', separator + 1 );
        REQUIRE( value != std::string::npos );
        CAPTURE( row, line );
        CHECK( utf8_width( line.substr( 0, value ) ) == 12 );
    }
}
#endif

#if defined(LOCALIZE)

TEST_CASE( "widget_label_width_aligns_translated_movement_grid",
           "[widget][layout][label][translations]" )
{
    on_out_of_scope reset_language( []() {
        set_language( "en" );
    } );
    set_language( "zh_CN" );

    avatar &ava = get_avatar();
    clear_avatar();
    ccb::domains::character::movecounter( ava ) = 0;
    ccb::domains::character::set_focus( ava, 100 );
    ava.set_speed_base( 100 );

    widget movement = widget_ll_movement_layout.obj();
    const std::array<int, 3> starts = { 0, 15, 30 };
    const std::array<int, 3> widths = { 13, 13, 12 };
    const std::array<std::array<widget_id, 3>, 2> fields = { {
            {
                widget_sound_num, widget_mood_desc_label,
                widget_focus_num
            },
            {
                widget_stamina_graph_classic, widget_speed_num,
                widget_move_count_mode_desc
            }
        }
    };
    for( const bool derive_hud_width : {
             false, true
         } ) {
        int shared_label_width = 4;
        if( derive_hud_width ) {
            shared_label_width = 0;
            for( const auto &row : fields ) {
                for( const widget_id &field : row ) {
                    shared_label_width = std::max( shared_label_width,
                                                   utf8_width( field->_label.translated(), true ) );
                }
            }
        }
        const std::string formatted = derive_hud_width ?
                                      movement.layout_for_hud( ava, 42 ) :
                                      movement.layout_with_label_width( ava, 42, 4 );
        const std::vector<std::string> lines = string_split(
                remove_color_tags( formatted ), '\n' );

        CAPTURE( derive_hud_width );
        REQUIRE( lines.size() == 2 );
        for( const std::string &line : lines ) {
            CHECK( utf8_width( line ) == 42 );
        }

        std::array<int, 3> first_row_values = {};
        for( std::size_t row = 0; row < lines.size(); row++ ) {
            const std::string &line = lines[row];
            for( std::size_t column = 0; column < starts.size(); column++ ) {
                const std::string field = utf8_wrapper( line ).substr_display(
                                              starts[column], widths[column] ).str();
                CAPTURE( row, column, line, field );
                const widget_id &source = fields[row][column];
                const std::string separator = derive_hud_width &&
                                              !source->explicit_separator ?
                                              ": " : source->_separator;
                const std::string prefix = source->_label.translated() + separator;
                REQUIRE( field.rfind( prefix, 0 ) == 0 );
                const std::size_t value = field.find_first_not_of(
                                              ' ', prefix.size() );
                REQUIRE( value != std::string::npos );
                const int value_column = starts[column] +
                                         utf8_width( field.substr( 0, value ) );
                // Both paths reserve one shared separator slot as well as the
                // label slot, so a one-cell separator cannot shift a value
                // left of a sibling using the normal ": " separator.
                CHECK( value_column == starts[column] + shared_label_width + 2 );
                if( row == 0 ) {
                    first_row_values[column] = value_column;
                } else {
                    CHECK( value_column == first_row_values[column] );
                }
            }
        }
    }
}
#endif


TEST_CASE( "W_NO_PADDING_widget_flag", "[widget]" )
{
    avatar &ava = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::reset_all_missions( ava );
    ccb::domains::character::set_focus( ava,  100 );
    ccb::domains::character::movecounter( ava ) = 0;

    // workaround for mbstowcs to process multibyte utf-8 chars
    std::locale const &oldloc = std::locale();
    on_out_of_scope reset_loc( [&oldloc]() {
        std::locale::global( oldloc );
    } );
    char *result = setlocale( LC_ALL, "" );
    REQUIRE( result );

    SECTION( "without flag" ) {
        const widget_id &wgt = widget_test_layout_nopad_noflag;

        widget::finalize_inherited_fields_recursive( wgt, wgt->_separator, wgt->_padding );
        widget::finalize_label_width_recursive( wgt );

        REQUIRE( !wgt->has_flag( "W_NO_PADDING" ) );

        GIVEN( "left arm bleed intensity = 0" ) {
            REQUIRE( !ava.has_effect( effect_bleed, body_part_arm_l ) );
            test_widget_flag_nopad( body_part_arm_l, 0, ava, wgt, false );
        }

        GIVEN( "left arm bleed intensity = 1" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 1 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 1 );
            test_widget_flag_nopad( body_part_arm_l, 1, ava, wgt, false );
        }

        GIVEN( "left arm bleed intensity = 11" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 11 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 11 );
            test_widget_flag_nopad( body_part_arm_l, 11, ava, wgt, false );
        }

        GIVEN( "left arm bleed intensity = 21" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 21 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 21 );
            test_widget_flag_nopad( body_part_arm_l, 21, ava, wgt, false );
        }
    }

    SECTION( "with flag" ) {
        const widget_id &wgt = widget_test_layout_nopad;
        REQUIRE( wgt->has_flag( "W_NO_PADDING" ) );

        GIVEN( "left arm bleed intensity = 0" ) {
            REQUIRE( !ava.has_effect( effect_bleed, body_part_arm_l ) );
            test_widget_flag_nopad( body_part_arm_l, 0, ava, wgt, true );
        }

        GIVEN( "left arm bleed intensity = 1" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 1 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 1 );
            test_widget_flag_nopad( body_part_arm_l, 1, ava, wgt, true );
        }

        GIVEN( "left arm bleed intensity = 11" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 11 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 11 );
            test_widget_flag_nopad( body_part_arm_l, 11, ava, wgt, true );
        }

        GIVEN( "left arm bleed intensity = 21" ) {
            ava.add_effect( effect_bleed, 10_turns, body_part_arm_l );
            ava.get_effect( effect_bleed, body_part_arm_l ).set_intensity( 21 );
            REQUIRE( ava.has_effect( effect_bleed, body_part_arm_l ) );
            REQUIRE( ava.get_effect_int( effect_bleed, body_part_arm_l ) == 21 );
            test_widget_flag_nopad( body_part_arm_l, 21, ava, wgt, true );
        }
    }
}


TEST_CASE( "widgets_using_custom_vars", "[widget]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "static range" ) {
        widget static_range_w = widget_test_custom_var_static_range.obj();

        ccb::domains::character::set_focus( ava,  75 );
        CHECK( static_range_w.layout( ava ) == "FOCUS: 75" );
        ccb::domains::character::set_focus( ava,  120 );
        CHECK( static_range_w.layout( ava ) == "FOCUS: 120" );
    }

    SECTION( "dynamic range" ) {
        widget dynamic_range_w = widget_test_custom_var_dynamic_range.obj();
        ava.set_str_base( 8 );

        GIVEN( "value within normal range" ) {
            ava.set_str_bonus( 0 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_white>8</color>" );
        }

        GIVEN( "value below normal range" ) {
            ava.set_str_bonus( -1 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_yellow>7</color>" );
            ava.set_str_bonus( -2 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_light_red>6</color>" );
            ava.set_str_bonus( -3 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_red>5</color>" );
        }

        GIVEN( "value above normal range" ) {
            ava.set_str_bonus( 1 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_light_cyan>9</color>" );
            ava.set_str_bonus( 2 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_light_green>10</color>" );
            ava.set_str_bonus( 3 );
            CHECK( dynamic_range_w.layout( ava ) == "STR: <color_c_green>11</color>" );
        }
    }
}


TEST_CASE( "sound_widget_reports_deafness_and_recovers", "[widget][sound]" )
{
    clear_avatar();
    avatar &ava = get_avatar();
    widget sound = widget_sound_num.obj();
    ava.body_state().volume = 6;
    REQUIRE_FALSE( ava.is_deaf() );
    const std::string hearing = sound.show( ava, 20 );
    CHECK( remove_color_tags( hearing ) == "6" );

    SECTION( "earplugs" ) {
        ava.wear_item( item( itype_ear_plugs ), false );
    }
    SECTION( "temporary_deafness" ) {
        ava.add_effect( effect_deaf, 5_minutes, false, 3 );
    }

    REQUIRE( ava.is_deaf() );
    CHECK( sound.show( ava, 20 ) == colorize( _( "Deaf!" ), c_red ) );
    // The volume remains available to game logic while its display is overridden.
    CHECK( sound.get_var_value( ava ) == 6 );

    clear_avatar();
    ava.body_state().volume = 6;
    REQUIRE_FALSE( ava.is_deaf() );
    CHECK( sound.show( ava, 20 ) == hearing );
}
