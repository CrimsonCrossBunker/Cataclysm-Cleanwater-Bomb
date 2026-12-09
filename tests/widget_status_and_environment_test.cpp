#include "widget_test_helpers.h"

using namespace widget_test_helpers;


TEST_CASE( "widget_showing_body_part_status_text", "[widget][bp_status]" )
{
    avatar &ava = get_avatar();
    clear_avatar();

    bodypart_id arm( "arm_l" );
    bodypart_id torso( "torso" );
    widget arm_status_w = widget_test_status_left_arm_text.obj();
    widget torso_status_w = widget_test_status_torso_text.obj();

    // No ailments
    CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: --" );
    CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );

    // Add various ailments and/or treatments to the left arm, and ensure status is displayed
    // correctly, while torso status display is unaffected

    WHEN( "bitten" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_yellow>bitten</color>" );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bleeding" ) {
        // low-intensity
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.get_effect( effect_bleed, arm ).set_intensity( 5 );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_light_red>bleeding</color>" );
        // medium-intensity
        ava.get_effect( effect_bleed, arm ).set_intensity( 15 );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_red>bleeding</color>" );
        // high-intensity
        ava.get_effect( effect_bleed, arm ).set_intensity( 25 );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_red_red>bleeding</color>" );
        // torso still fine
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bandaged" ) {
        ava.add_effect( effect_bandaged, 1_minutes, arm );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_white>bandaged</color>" );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "broken" ) {
        ava.set_part_hp_cur( arm, 0 );
        REQUIRE( ava.is_limb_broken( arm ) );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_magenta>broken</color>" );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "broken and splinted" ) {
        ava.set_part_hp_cur( arm, 0 );
        ava.wear_item( item( itype_arm_splint ) );
        REQUIRE( ava.is_limb_broken( arm ) );
        REQUIRE( ava.worn_with_flag( json_flag_SPLINT, arm ) );
        check_bp_has_status( arm_status_w.layout( ava ),
        { "LEFT ARM STATUS:", "<color_c_magenta>broken</color>", "<color_c_light_gray>splinted</color>" } );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "infected" ) {
        ava.add_effect( effect_infected, 1_minutes, arm );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_pink>infected</color>" );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "disinfected" ) {
        ava.add_effect( effect_disinfected, 1_minutes, arm );
        CHECK( arm_status_w.layout( ava ) == "LEFT ARM STATUS: <color_c_light_green>disinfected</color>" );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bitten and bleeding" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_bleed, 1_minutes, arm );
        check_bp_has_status( arm_status_w.layout( ava ),
        { "LEFT ARM STATUS:", "<color_c_yellow>bitten</color>", "<color_c_light_red>bleeding</color>" } );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bitten and infected" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_status_w.layout( ava ),
        { "LEFT ARM STATUS:", "<color_c_yellow>bitten</color>", "<color_c_pink>infected</color>" } );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bleeding and infected" ) {
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_status_w.layout( ava ),
        { "LEFT ARM STATUS:", "<color_c_light_red>bleeding</color>", "<color_c_pink>infected</color>" } );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }

    WHEN( "bitten, bleeding, and infected" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_status_w.layout( ava ),
        { "LEFT ARM STATUS:", "<color_c_yellow>bitten</color>", "<color_c_light_red>bleeding</color>", "<color_c_pink>infected</color>" } );
        CHECK( torso_status_w.layout( ava ) == "TORSO STATUS: --" );
    }
}


TEST_CASE( "compact_bodypart_status_widgets_+_legend", "[widget][bp_status]" )
{
    const int sidebar_width = 36;
    avatar &ava = get_avatar();
    clear_avatar();

    bodypart_id arm( "arm_l" );
    bodypart_id torso( "torso" );
    widget bp_legend = widget_test_status_legend_text.obj();
    widget arm_stat = widget_test_status_sym_left_arm_text.obj();
    widget torso_stat = widget_test_status_sym_torso_text.obj();

    CHECK( arm_stat.layout( ava, sidebar_width ) == "L ARM:                              " );
    CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
    CHECK( bp_legend.layout( ava, sidebar_width ).empty() );

    WHEN( "bitten" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_yellow>B</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_yellow>B</color> bitten                            " );
    }

    WHEN( "bleeding" ) {
        // low-intensity
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.get_effect( effect_bleed, arm ).set_intensity( 5 );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_light_red>b</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_light_red>b</color> bleeding                          " );
        // medium-intensity
        ava.get_effect( effect_bleed, arm ).set_intensity( 15 );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_red>b</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_red>b</color> bleeding                          " );
        // high-intensity
        ava.get_effect( effect_bleed, arm ).set_intensity( 25 );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_red_red>b</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_red_red>b</color> bleeding                          " );
    }

    WHEN( "bandaged" ) {
        ava.add_effect( effect_bandaged, 1_minutes, arm );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_white>+</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_white>+</color> bandaged                          " );
    }

    WHEN( "broken" ) {
        ava.set_part_hp_cur( arm, 0 );
        REQUIRE( ava.is_limb_broken( arm ) );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_magenta>%</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_magenta>%</color> broken                            " );
    }

    WHEN( "broken and splinted" ) {
        ava.set_part_hp_cur( arm, 0 );
        ava.wear_item( item( itype_arm_splint ) );
        REQUIRE( ava.is_limb_broken( arm ) );
        REQUIRE( ava.worn_with_flag( json_flag_SPLINT, arm ) );
        check_bp_has_status( arm_stat.layout( ava, sidebar_width ),
        { "L ARM:", "<color_c_magenta>%</color>", "<color_c_light_gray>=</color>" } );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        check_bp_has_status( bp_legend.layout( ava, sidebar_width ),
        { "<color_c_magenta>%</color> broken", "<color_c_light_gray>=</color> splinted" } );
    }

    WHEN( "infected" ) {
        ava.add_effect( effect_infected, 1_minutes, arm );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_pink>I</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_pink>I</color> infected                          " );
    }

    WHEN( "disinfected" ) {
        ava.add_effect( effect_disinfected, 1_minutes, arm );
        CHECK( arm_stat.layout( ava, sidebar_width ) ==
               "L ARM: <color_c_light_green>$</color>                            " );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "<color_c_light_green>$</color> disinfected                       " );
    }

    WHEN( "bitten and bleeding" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_bleed, 1_minutes, arm );
        check_bp_has_status( arm_stat.layout( ava, sidebar_width ),
        { "L ARM:", "<color_c_yellow>B</color>", "<color_c_light_red>b</color>" } );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        check_bp_has_status( bp_legend.layout( ava, sidebar_width ),
        { "<color_c_yellow>B</color> bitten", "<color_c_light_red>b</color> bleeding" } );
    }

    WHEN( "bitten and infected" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_stat.layout( ava, sidebar_width ),
        { "L ARM:", "<color_c_yellow>B</color>", "<color_c_pink>I</color>" } );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        check_bp_has_status( bp_legend.layout( ava, sidebar_width ),
        { "<color_c_yellow>B</color> bitten", "<color_c_pink>I</color> infected" } );
    }

    WHEN( "bleeding and infected" ) {
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_stat.layout( ava, sidebar_width ),
        { "L ARM:", "<color_c_pink>I</color>", "<color_c_light_red>b</color>" } );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        check_bp_has_status( bp_legend.layout( ava, sidebar_width ),
        { "<color_c_pink>I</color> infected", "<color_c_light_red>b</color> bleeding" } );
    }

    WHEN( "bitten, bleeding, and infected" ) {
        ava.add_effect( effect_bite, 1_minutes, arm );
        ava.add_effect( effect_bleed, 1_minutes, arm );
        ava.add_effect( effect_infected, 1_minutes, arm );
        check_bp_has_status( arm_stat.layout( ava, sidebar_width ),
        { "L ARM:", "<color_c_yellow>B</color>", "<color_c_pink>I</color>", "<color_c_light_red>b</color>" } );
        CHECK( torso_stat.layout( ava, sidebar_width ) == "TORSO:                              " );
        check_bp_has_status( bp_legend.layout( ava, sidebar_width ),
        { "<color_c_yellow>B</color> bitten", "<color_c_pink>I</color> infected", "<color_c_light_red>b</color> bleeding" } );
    }
}


TEST_CASE( "outer_armor_widget", "[widget][armor]" )
{
    widget torso_armor_w = widget_test_torso_armor_outer_text.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    // Empty when no armor is worn
    CHECK( torso_armor_w.layout( ava ) == "Torso Armor: -" );

    // Wearing something covering torso
    ava.inventory_state().worn.wear_item( ava, item( itype_test_zentai ), false, false );
    CHECK( torso_armor_w.layout( ava ) ==
           "Torso Armor: <color_c_green>++</color>\u00A0test zentai (poor fit)" );

    // Wearing socks doesn't affect the torso
    ava.inventory_state().worn.wear_item( ava, item( itype_test_socks ), false, false );
    CHECK( torso_armor_w.layout( ava ) ==
           "Torso Armor: <color_c_green>++</color>\u00A0test zentai (poor fit)" );

    // Wearing something else on the torso
    ava.inventory_state().worn.wear_item( ava, item( itype_test_hazmat_suit ), false, false );
    CHECK( torso_armor_w.layout( ava ) ==
           "Torso Armor: <color_c_green>++</color>\u00A0TEST hazmat suit (poor fit)" );
}


TEST_CASE( "radiation_badge_widget", "[widget][radiation]" )
{
    widget rads_w = widget_test_rad_badge_text.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    // No indicator when character has no radiation badge
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_c_light_gray>Unknown</color>" );

    // Acquire and wear a radiation badge
    item rad_badge( itype_rad_badge );
    auto rad_badge_iter = *ava.inventory_state().worn.wear_item( ava, rad_badge, false, false );
    item *rad_badge_worn = & *rad_badge_iter;

    // Color indicator is shown when character has radiation badge
    rad_badge_worn->irradiation = 0;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_c_white_green> green </color>" );
    // Any positive value turns it blue
    rad_badge_worn->irradiation = 1;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_h_white> blue </color>" );
    rad_badge_worn->irradiation = 29;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_h_white> blue </color>" );
    rad_badge_worn->irradiation = 31;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_i_yellow> yellow </color>" );
    rad_badge_worn->irradiation = 61;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_c_red_yellow> orange </color>" );
    rad_badge_worn->irradiation = 121;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_c_red_red> red </color>" );
    rad_badge_worn->irradiation = 241;
    CHECK( rads_w.layout( ava ) == "RADIATION: <color_c_pink> black </color>" );
}


TEST_CASE( "moon_and_lighting_widgets", "[widget]" )
{
    // The CI tests have inconsistent lighting values for the same
    // time/day/weather/sun azimuth/etc, so just validate extreme lighting
    // conditions to check that the lighting widget updates properly.
    widget w_light = widget_test_lighting_clause.obj();
    widget w_moon = widget_test_moon_phase_clause.obj();

    avatar &ava = get_avatar();
    clear_avatar();
    clear_map_without_vision();

    set_time( calendar::turn_zero );
    CHECK( w_light.layout( ava ) == "LIGHTING: <color_c_black_white>very dark</color>" );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>New moon</color>" );
    set_time( calendar::turn_zero + 3_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Waxing crescent</color>" );
    set_time( calendar::turn_zero + 7_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Half moon</color>" );
    set_time( calendar::turn_zero + 10_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Waxing gibbous</color>" );
    set_time( calendar::turn_zero + 15_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Full moon</color>" );
    set_time( calendar::turn_zero + 18_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Waning gibbous</color>" );
    set_time( calendar::turn_zero + 21_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Half moon</color>" );
    set_time( calendar::turn_zero + 24_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>Waning crescent</color>" );
    set_time( calendar::turn_zero + 28_days );
    CHECK( w_moon.layout( ava ) == "MOON: <color_c_white>New moon</color>" );
    set_time( calendar::turn + 12_hours );
    CHECK( w_light.layout( ava ) == "LIGHTING: <color_c_yellow>bright</color>" );
}


TEST_CASE( "compass_widget", "[widget][compass]" )
{
    const map &here = get_map();

    const int sidebar_width = 36;
    widget c5s_N = widget_test_compass_N.obj();
    widget c5s_N_nowidth = widget_test_compass_N_nowidth.obj();
    widget c5s_N_nodir_nowidth = widget_test_compass_N_nodir_nowidth.obj();
    widget c5s_legend1 = widget_test_compass_legend_1.obj();
    widget c5s_legend3 = widget_test_compass_legend_3.obj();
    widget c5s_legend5 = widget_test_compass_legend_5.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    const tripoint_bub_ms northeast = ava.pos_bub() + tripoint( 10, -10, 0 );
    const tripoint_bub_ms north = ava.pos_bub() + tripoint( 0, -15, 0 );

    SECTION( "No monsters" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        g->mon_info_update();
        CHECK( c5s_N.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_N_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_N_nodir_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_legend1.layout( ava, sidebar_width ).empty() );
        CHECK( c5s_legend3.layout( ava, sidebar_width ).empty() );
        CHECK( c5s_legend5.layout( ava, sidebar_width ).empty() );
    }

    SECTION( "1 monster NE" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", northeast );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTHEAST )].size()
                 == 1 );
        CHECK( c5s_N.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_N_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_N_nodir_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_legend1.layout( ava, sidebar_width + 3 ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when disse…</color>" );
        CHECK( c5s_legend5.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when disse…</color>" );
    }

    SECTION( "1 monster N" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        g->mon_info_update();
        REQUIRE( ava.sees( here,  mon1 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 1 );
        CHECK( c5s_N.layout( ava, sidebar_width ) ==
               "N: <color_c_white>B</color>                                " );
        CHECK( c5s_N_nowidth.layout( ava, sidebar_width ) ==
               "N: <color_c_white>+</color>                                " );
        CHECK( c5s_N_nodir_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_legend1.layout( ava, sidebar_width + 3 ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when disse…</color>" );
        CHECK( c5s_legend5.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when disse…</color>" );
    }

    SECTION( "3 same monsters N" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        //NOLINTNEXTLINE(cata-use-named-point-constants)
        monster &mon2 = spawn_test_monster( "mon_test_CBM", north + tripoint( 0, -1, 0 ) );
        monster &mon3 = spawn_test_monster( "mon_test_CBM", north + tripoint( 0, -2, 0 ) );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ava.sees( here, mon2 ) );
        REQUIRE( ava.sees( here,  mon3 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 1 );
        CHECK( c5s_N.layout( ava, sidebar_width ) ==
               "N: <color_c_white>B</color>                                " );
        CHECK( c5s_N_nowidth.layout( ava, sidebar_width ) ==
               "N: <color_c_white>+</color>                                " );
        CHECK( c5s_N_nodir_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_legend1.layout( ava, sidebar_width + 5 ) ==
               "<color_c_white>B</color> <color_c_dark_gray>3 monster producing CBMs when dissected</color>" );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>3 monster producing CBMs when dis…</color>" );
        CHECK( c5s_legend5.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>3 monster producing CBMs when dis…</color>" );
    }

    SECTION( "3 different monsters N" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        //NOLINTNEXTLINE(cata-use-named-point-constants)
        monster &mon2 = spawn_test_monster( "mon_test_bovine", north + tripoint( 0, -1, 0 ) );
        monster &mon3 = spawn_test_monster( "mon_test_shearable", north + tripoint( 0, -2, 0 ) );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ava.sees( here,  mon2 ) );
        REQUIRE( ava.sees( here,  mon3 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 3 );
        CHECK( c5s_N.layout( ava, sidebar_width ) ==
               "N: <color_c_white>B</color><color_c_white>B</color>"
               "<color_c_white>S</color>                              " );
        CHECK( c5s_N_nowidth.layout( ava, sidebar_width ) ==
               "N: <color_c_white>+</color>                                " );
        CHECK( c5s_N_nodir_nowidth.layout( ava, sidebar_width ) ==
               "N:                                  " );
        CHECK( c5s_legend1.layout( ava, sidebar_width ) ==
               "<color_c_white>S</color> <color_c_dark_gray>shearable monster</color>                 " );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>S</color> <color_c_dark_gray>shearable monster</color>                 \n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing cattle samples when dissected</color>\n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
        CHECK( c5s_legend5.layout( ava, sidebar_width ) ==
               "<color_c_white>S</color> <color_c_dark_gray>shearable monster</color>                 \n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing cattle samples when dissected</color>\n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
    }
}


// Widgets with "layout" style can combine other widgets in columns or rows.
//
// Using "arrange": "columns", width is divided as equally as possible among widgets.
// With C columns, (C-1)*2 characters are allotted for space between columns (__):
//
//     C=2: FIRST__SECOND
//     C=3: FIRST__SECOND__THIRD
//     C=4: FIRST__SECOND__THIRD__FOURTH
//
// So total width available to each column is:
//
//     (W - (C-1)*2) / C
//
// At 24 width, 2 columns, each column gets (24 - (2-1)*2) / 2 == 11 characters.
// At 36 width, 2 columns, each column gets (36 - (2-1)*2) / 2 == 17 characters.
// At 36 width, 3 columns, each column gets (36 - (3-1)*2) / 3 == 10 characters.
//
// This test case calls layout() at different widths for 2-, 3-, and 4-column layouts,
// to verify and demonstrate how the space is distributed among widgets in columns.
//
TEST_CASE( "layout_widgets_in_columns", "[widget][layout][columns]" )
{
    widget stat_w = widget_test_stat_panel.obj();
    widget two_w = widget_test_2_column_layout.obj();
    widget three_w = widget_test_3_column_layout.obj();
    widget four_w = widget_test_4_column_layout.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    ava.set_str_base( 8 );
    ava.set_dex_base( 8 );
    ava.set_int_base( 8 );
    ava.set_per_base( 8 );
    ccb::domains::character::movecounter( ava ) = 50;
    ccb::domains::character::set_focus( ava,  120 );
    ava.set_speed_base( 100 );
    ava.progression().magic->set_mana( 1000 );

    // Two columns
    // string ruler:                   123456789012345678901234567890123456
    CHECK( two_w.layout( ava, 24 ) == "MOVE: 50     SPEED: 100 " );
    CHECK( two_w.layout( ava, 25 ) == "MOVE: 50      SPEED: 100 " );
    CHECK( two_w.layout( ava, 26 ) == "MOVE: 50      SPEED: 100  " );
    CHECK( two_w.layout( ava, 27 ) == "MOVE: 50       SPEED: 100  " );
    CHECK( two_w.layout( ava, 28 ) == "MOVE: 50       SPEED: 100   " );
    CHECK( two_w.layout( ava, 29 ) == "MOVE: 50        SPEED: 100   " );
    CHECK( two_w.layout( ava, 30 ) == "MOVE: 50        SPEED: 100    " );
    CHECK( two_w.layout( ava, 31 ) == "MOVE: 50         SPEED: 100    " );
    CHECK( two_w.layout( ava, 32 ) == "MOVE: 50         SPEED: 100     " );
    CHECK( two_w.layout( ava, 33 ) == "MOVE: 50          SPEED: 100     " );
    CHECK( two_w.layout( ava, 34 ) == "MOVE: 50          SPEED: 100      " );
    CHECK( two_w.layout( ava, 35 ) == "MOVE: 50           SPEED: 100      " );
    CHECK( two_w.layout( ava, 36 ) == "MOVE: 50           SPEED: 100       " );
    // string ruler:                   123456789012345678901234567890123456

    // Three columns
    // string ruler:                     1234567890123456789012345678901234567890
    CHECK( three_w.layout( ava, 36 ) == "MOVE: 50     SPEED: 100   FOCUS: 120" );
    CHECK( three_w.layout( ava, 37 ) == "MOVE: 50     SPEED: 100   FOCUS: 120 " );
    CHECK( three_w.layout( ava, 38 ) == "MOVE: 50      SPEED: 100   FOCUS: 120 " );
    CHECK( three_w.layout( ava, 39 ) == "MOVE: 50      SPEED: 100    FOCUS: 120 " );
    CHECK( three_w.layout( ava, 40 ) == "MOVE: 50      SPEED: 100    FOCUS: 120  " );
    CHECK( three_w.layout( ava, 41 ) == "MOVE: 50       SPEED: 100    FOCUS: 120  " );
    CHECK( three_w.layout( ava, 42 ) == "MOVE: 50       SPEED: 100     FOCUS: 120  " );
    CHECK( three_w.layout( ava, 43 ) == "MOVE: 50       SPEED: 100     FOCUS: 120   " );
    CHECK( three_w.layout( ava, 44 ) == "MOVE: 50        SPEED: 100     FOCUS: 120   " );
    CHECK( three_w.layout( ava, 45 ) == "MOVE: 50        SPEED: 100      FOCUS: 120   " );
    CHECK( three_w.layout( ava, 46 ) == "MOVE: 50        SPEED: 100      FOCUS: 120    " );
    // string ruler:                     1234567890123456789012345678901234567890123456

    // Four columns
    // string ruler:                    123456789012345678901234567890123456789012
    CHECK( stat_w.layout( ava, 32 ) == "STR: 8   DEX: 8   INT: 8  PER: 8" );
    CHECK( stat_w.layout( ava, 33 ) == "STR: 8   DEX: 8   INT: 8   PER: 8" );
    CHECK( stat_w.layout( ava, 34 ) == "STR: 8   DEX: 8   INT: 8   PER: 8 " );
    CHECK( stat_w.layout( ava, 35 ) == "STR: 8    DEX: 8   INT: 8   PER: 8 " );
    CHECK( stat_w.layout( ava, 36 ) == "STR: 8    DEX: 8    INT: 8   PER: 8 " );
    CHECK( stat_w.layout( ava, 37 ) == "STR: 8    DEX: 8    INT: 8    PER: 8 " );
    CHECK( stat_w.layout( ava, 38 ) == "STR: 8    DEX: 8    INT: 8    PER: 8  " );
    CHECK( stat_w.layout( ava, 39 ) == "STR: 8     DEX: 8    INT: 8    PER: 8  " );
    CHECK( stat_w.layout( ava, 40 ) == "STR: 8     DEX: 8     INT: 8    PER: 8  " );
    CHECK( stat_w.layout( ava, 41 ) == "STR: 8     DEX: 8     INT: 8     PER: 8  " );
    CHECK( stat_w.layout( ava, 42 ) == "STR: 8     DEX: 8     INT: 8     PER: 8   " );
    CHECK( stat_w.layout( ava, 43 ) == "STR: 8      DEX: 8     INT: 8     PER: 8   " );
    CHECK( stat_w.layout( ava, 44 ) == "STR: 8      DEX: 8      INT: 8     PER: 8   " );
    CHECK( stat_w.layout( ava, 45 ) == "STR: 8      DEX: 8      INT: 8      PER: 8   " );
    CHECK( stat_w.layout( ava, 46 ) == "STR: 8      DEX: 8      INT: 8      PER: 8    " );
    // string ruler:                    1234567890123456789012345678901234567890123456

    // Column alignment
    // Layout keeps labels vertically aligned for layouts with the same number of widgets
    // string ruler:                    123456789012345678901234567890123456789012345678
    CHECK( stat_w.layout( ava, 48 ) == "STR: 8       DEX: 8       INT: 8      PER: 8    " );
    CHECK( four_w.layout( ava, 48 ) == "MOVE: 50     SPEED: 100   FOCUS: 120  MANA: 1000" );

    // string ruler:                    1234567890123456789012345678901234567890123456789012
    CHECK( stat_w.layout( ava, 52 ) == "STR: 8        DEX: 8        INT: 8       PER: 8     " );
    CHECK( four_w.layout( ava, 52 ) == "MOVE: 50      SPEED: 100    FOCUS: 120   MANA: 1000 " );

    // string ruler:                    12345678901234567890123456789012345678901234567890123456
    CHECK( stat_w.layout( ava, 56 ) == "STR: 8         DEX: 8         INT: 8        PER: 8      " );
    CHECK( four_w.layout( ava, 56 ) == "MOVE: 50       SPEED: 100     FOCUS: 120    MANA: 1000  " );

    // string ruler:                    123456789012345678901234567890123456789012345678901234567890
    CHECK( stat_w.layout( ava, 60 ) == "STR: 8          DEX: 8          INT: 8         PER: 8       " );
    CHECK( four_w.layout( ava, 60 ) == "MOVE: 50        SPEED: 100      FOCUS: 120     MANA: 1000   " );
}


TEST_CASE( "widgets_showing_weather_conditions", "[widget][weather]" )
{
    map &here = get_map();
    widget weather_w = widget_test_weather_text.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    SECTION( "weather conditions" ) {
        SECTION( "sunny" ) {
            scoped_weather_override forecast( weather_sunny );
            REQUIRE( get_weather().weather_id->name.translated() == "Sunny" );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_light_cyan>Sunny</color>" );
        }

        SECTION( "cloudy" ) {
            scoped_weather_override forecast( weather_cloudy );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_light_gray>Cloudy</color>" );
        }

        SECTION( "drizzle" ) {
            scoped_weather_override forecast( weather_drizzle );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_light_blue>Drizzle</color>" );
        }

        SECTION( "snowing" ) {
            scoped_weather_override forecast( weather_snowing );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_white>Snowing</color>" );
        }

        SECTION( "portal storm" ) {
            scoped_weather_override forecast( weather_portal_storm );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_red>Portal Storm</color>" );
        }

        SECTION( "cannot see weather when underground" ) {
            ava.setpos( here, tripoint_bub_ms::zero + tripoint::below );
            CHECK( weather_w.layout( ava ) == "Weather: <color_c_light_gray>Underground</color>" );
        }
    }
}


TEST_CASE( "multi-line_overmap_text_widget", "[widget][overmap]" )
{
    widget overmap_w = widget_test_overmap_3x3_text.obj();
    avatar &ava = get_avatar();
    mission msn;
    // Use mission target to invalidate the om cache
    msn.set_target( ava.pos_abs_omt() + tripoint( 5, 0, 0 ) );
    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::on_mission_assignment( ava,  msn );

    // Mission marker is a red asterisk when it's along the border
    const std::string red_star = "<color_c_red>*</color>";

    SECTION( "field" ) {
        const std::string brown_dot = "<color_c_brown>.</color>";
        const std::string h_brown_dot = "<color_h_brown>.</color>";
        fill_overmap_area( ava, oter_id( "field" ) );
        // Mission marker to the north of avatar position (y - 2)
        msn.set_target( ava.pos_abs_omt() + tripoint( 0, -2, 0 ) );
        // (red star in top center of the map)
        const std::vector<std::string> field_3x3 = {
            brown_dot, red_star, brown_dot, "\n",
            brown_dot, h_brown_dot, brown_dot, "\n",
            brown_dot, brown_dot, brown_dot
        };
        CHECK( overmap_w.layout( ava ) == string_join( field_3x3, "" ) );
    }

    SECTION( "forest" ) {
        const std::string green_F = "<color_c_green>F</color>";
        const std::string h_green_F = "<color_h_green>F</color>";
        fill_overmap_area( ava, oter_id( "forest" ) );
        // Mission marker to the east of avatar position (x + 2)
        msn.set_target( ava.pos_abs_omt() + tripoint( 2, 0, 0 ) );
        // (red star on the right edge of the map)
        const std::vector<std::string> forest_3x3 = {
            green_F, green_F, green_F, "\n",
            green_F, h_green_F, red_star, "\n",
            green_F, green_F, green_F
        };
        CHECK( overmap_w.layout( ava ) == string_join( forest_3x3, "" ) );
    }

    SECTION( "swamp" ) {
        const std::string cyan_F = "<color_c_cyan>F</color>";
        const std::string h_cyan_F = "<color_h_cyan>F</color>";
        fill_overmap_area( ava, oter_id( "forest_water" ) );
        // Mission marker southwest of avatar position (x-2, y+2)
        msn.set_target( ava.pos_abs_omt() + tripoint( -2, 2, 0 ) );
        // (red star on lower left corner of map)
        const std::vector<std::string> swamp_3x3 = {
            cyan_F, cyan_F, cyan_F, "\n",
            cyan_F, h_cyan_F, cyan_F, "\n",
            red_star, cyan_F, cyan_F
        };
        CHECK( overmap_w.layout( ava ) == string_join( swamp_3x3, "" ) );
    }

    // TODO: Horde indicators
}


TEST_CASE( "Custom_widget_height_and_multiline_formatting", "[widget]" )
{
    widget height1 = widget_test_weather_text.obj();
    widget height5 = widget_test_weather_text_height5.obj();

    avatar &ava = get_avatar();
    clear_avatar();
    scoped_weather_override forcast( weather_sunny );

    SECTION( "Height field does not impact text content" ) {
        std::string layout1 = height1.layout( ava );
        std::string layout5 = height5.layout( ava );
        CHECK( height1._height == 1 );
        CHECK( height5._height == 5 );
        CHECK( layout1 == "Weather: <color_c_light_cyan>Sunny</color>" );
        CHECK( layout5 == "Weather: <color_c_light_cyan>Sunny</color>" );
    }

#if (defined(TILES))
    SECTION( "Multiline drawing splits newlines correctly" ) {
        const int cols = 32;
        const int rows = 5;
        catacurses::window w = catacurses::newwin( rows, cols, point::zero );

        werase( w );
        SECTION( "Single-line layout" ) {
            std::string layout1 = "abcd efgh ijkl mnop qrst";
            CHECK( widget_custom_draw_multiline( layout1, w, 1, 30, 0 ) == 1 );
            std::vector<std::string> lines = scrape_win_at( w, point::zero, cols, rows );
            CHECK( lines[0] == " abcd efgh ijkl mnop qrst       " );
            CHECK( lines[1] == "                                " );
            CHECK( lines[2] == "                                " );
            CHECK( lines[3] == "                                " );
            CHECK( lines[4] == "                                " );
        }

        werase( w );
        SECTION( "Single-line layout" ) {
            std::string layout5 = "abcd\nefgh\nijkl\nmnop\nqrst";
            CHECK( widget_custom_draw_multiline( layout5, w, 1, 30, 0 ) == 5 );
            std::vector<std::string> lines = scrape_win_at( w, point::zero, cols, rows );
            CHECK( lines[0] == " abcd                           " );
            CHECK( lines[1] == " efgh                           " );
            CHECK( lines[2] == " ijkl                           " );
            CHECK( lines[3] == " mnop                           " );
            CHECK( lines[4] == " qrst                           " );
        }
    }
#endif
}


// Use the compass legend as a proof-of-concept
TEST_CASE( "Dynamic_height_for_multiline_widgets", "[widget]" )
{
    const map &here = get_map();
    const int sidebar_width = 36;
    widget c5s_legend3 = widget_test_compass_legend_3.obj();

    avatar &ava = get_avatar();
    clear_avatar();

    const tripoint_bub_ms north = ava.pos_bub() + tripoint( 0, -15, 0 );

    SECTION( "No monsters (0 lines, bumped to 1 line when drawing)" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        g->mon_info_update();
        CHECK( c5s_legend3.layout( ava, sidebar_width ).empty() );
        CHECK( get_height_from_widget_factory( c5s_legend3.getId() ) == 0 );
    }

    SECTION( "1 monster N (1 line)" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 1 );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when disse…</color>" );
        CHECK( get_height_from_widget_factory( c5s_legend3.getId() ) == 1 );
    }

    SECTION( "2 different monsters N (2 lines)" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        //NOLINTNEXTLINE(cata-use-named-point-constants)
        monster &mon2 = spawn_test_monster( "mon_test_bovine", north + tripoint( 0, -1, 0 ) );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ava.sees( here, mon2 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 2 );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>B</color> <color_c_dark_gray>monster producing cattle samples when dissected</color>\n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
        CHECK( get_height_from_widget_factory( c5s_legend3.getId() ) == 2 );
    }

    SECTION( "3 different monsters N (3 lines)" ) {
        clear_map_without_vision();
        set_time( calendar::turn_zero + 12_hours );
        monster &mon1 = spawn_test_monster( "mon_test_CBM", north );
        //NOLINTNEXTLINE(cata-use-named-point-constants)
        monster &mon2 = spawn_test_monster( "mon_test_bovine", north + tripoint( 0, -1, 0 ) );
        monster &mon3 = spawn_test_monster( "mon_test_shearable", north + tripoint( 0, -2, 0 ) );
        g->mon_info_update();
        REQUIRE( ava.sees( here, mon1 ) );
        REQUIRE( ava.sees( here, mon2 ) );
        REQUIRE( ava.sees( here, mon3 ) );
        REQUIRE( ccb::domains::character::get_mon_visible( ava ).unique_mons[static_cast<int>( cardinal_direction::NORTH )].size() ==
                 3 );
        CHECK( c5s_legend3.layout( ava, sidebar_width ) ==
               "<color_c_white>S</color> <color_c_dark_gray>shearable monster</color>                 \n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing cattle samples when dissected</color>\n"
               "<color_c_white>B</color> <color_c_dark_gray>monster producing CBMs when dissected</color>" );
        CHECK( get_height_from_widget_factory( c5s_legend3.getId() ) == 3 );
    }
}


/**
 * Alignments
 * ----------
 *
 * Label left, text right (default):
 * ------------------------------------
 * LEFT ARM STATUS:         disinfected
 * TORSO STATUS:                 bitten
 * L ARM:                             $
 * TORSO:                             B
 *
 * Label left, text left:
 * ------------------------------------
 * LEFT ARM STATUS: disinfected
 * TORSO STATUS:    bitten
 * L ARM:           $
 * TORSO:           B
 *
 * Label right, text left:
 * ------------------------------------
 * LEFT ARM STATUS: disinfected
 *    TORSO STATUS: bitten
 *           L ARM: $
 *           TORSO: B
 *
 * Label right, text right:
 * ------------------------------------
 *         LEFT ARM STATUS: disinfected
 *                 TORSO STATUS: bitten
 *                             L ARM: $
 *                             TORSO: B
 *
 * Label center, text left:
 * ------------------------------------
 * LEFT ARM STATUS: disinfected
 *   TORSO STATUS:  bitten
 *      L ARM:      $
 *      TORSO:      B
 *
 * Label center, text right:
 * ------------------------------------
 * LEFT ARM STATUS:         disinfected
 *   TORSO STATUS:               bitten
 *      L ARM:                        $
 *      TORSO:                        B
 *
 * Label center, text center:
 * ------------------------------------
 * LEFT ARM STATUS:     disinfected
 *   TORSO STATUS:         bitten
 *      L ARM:               $
 *      TORSO:               B
 *
 * Label left, text center:
 * ------------------------------------
 * LEFT ARM STATUS:     disinfected
 * TORSO STATUS:           bitten
 * L ARM:                    $
 * TORSO:                    B
 *
 * Label right, text center:
 * ------------------------------------
 * LEFT ARM STATUS:     disinfected
 *    TORSO STATUS:        bitten
 *           L ARM:          $
 *           TORSO:          B
 */
TEST_CASE( "Widget_alignment", "[widget]" )
{
    const int sidebar_width = 36;
    const int row_label_width = 15;
    avatar &ava = get_avatar();
    clear_avatar();

    bodypart_id arm( "arm_l" );
    bodypart_id torso( "torso" );
    widget arm_stat_sc = widget_test_status_left_arm_text.obj();
    widget torso_stat_sc = widget_test_status_torso_text.obj();
    widget arm_stat_mc = widget_test_status_sym_left_arm_text.obj();
    widget torso_stat_mc = widget_test_status_sym_torso_text.obj();

    ava.add_effect( effect_bite, 1_minutes, torso );
    ava.add_effect( effect_disinfected, 1_minutes, arm );

    SECTION( "Label left, text right (default)" ) {
        arm_stat_sc._label_align = widget_alignment::LEFT;
        arm_stat_mc._label_align = widget_alignment::LEFT;
        torso_stat_sc._label_align = widget_alignment::LEFT;
        torso_stat_mc._label_align = widget_alignment::LEFT;

        arm_stat_sc._text_align = widget_alignment::RIGHT;
        arm_stat_mc._text_align = widget_alignment::RIGHT;
        torso_stat_sc._text_align = widget_alignment::RIGHT;
        torso_stat_mc._text_align = widget_alignment::RIGHT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS:         <color_c_light_green>disinfected</color>" );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO STATUS:                 <color_c_yellow>bitten</color>" );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "L ARM:                             <color_c_light_green>$</color>" );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO:                             <color_c_yellow>B</color>" );
    }

    SECTION( "Label left, text left" ) {
        arm_stat_sc._label_align = widget_alignment::LEFT;
        arm_stat_mc._label_align = widget_alignment::LEFT;
        torso_stat_sc._label_align = widget_alignment::LEFT;
        torso_stat_mc._label_align = widget_alignment::LEFT;

        arm_stat_sc._text_align = widget_alignment::LEFT;
        arm_stat_mc._text_align = widget_alignment::LEFT;
        torso_stat_sc._text_align = widget_alignment::LEFT;
        torso_stat_mc._text_align = widget_alignment::LEFT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS: <color_c_light_green>disinfected</color>        " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO STATUS:    <color_c_yellow>bitten</color>             " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "L ARM:           <color_c_light_green>$</color>                  " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO:           <color_c_yellow>B</color>                  " );
    }

    SECTION( "Label right, text left" ) {
        arm_stat_sc._label_align = widget_alignment::RIGHT;
        arm_stat_mc._label_align = widget_alignment::RIGHT;
        torso_stat_sc._label_align = widget_alignment::RIGHT;
        torso_stat_mc._label_align = widget_alignment::RIGHT;

        arm_stat_sc._text_align = widget_alignment::LEFT;
        arm_stat_mc._text_align = widget_alignment::LEFT;
        torso_stat_sc._text_align = widget_alignment::LEFT;
        torso_stat_mc._text_align = widget_alignment::LEFT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS: <color_c_light_green>disinfected</color>        " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "   TORSO STATUS: <color_c_yellow>bitten</color>             " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "          L ARM: <color_c_light_green>$</color>                  " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "          TORSO: <color_c_yellow>B</color>                  " );
    }

    SECTION( "Label right, text right" ) {
        arm_stat_sc._label_align = widget_alignment::RIGHT;
        arm_stat_mc._label_align = widget_alignment::RIGHT;
        torso_stat_sc._label_align = widget_alignment::RIGHT;
        torso_stat_mc._label_align = widget_alignment::RIGHT;

        arm_stat_sc._text_align = widget_alignment::RIGHT;
        arm_stat_mc._text_align = widget_alignment::RIGHT;
        torso_stat_sc._text_align = widget_alignment::RIGHT;
        torso_stat_mc._text_align = widget_alignment::RIGHT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "        LEFT ARM STATUS: <color_c_light_green>disinfected</color>" );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "                TORSO STATUS: <color_c_yellow>bitten</color>" );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "                            L ARM: <color_c_light_green>$</color>" );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "                            TORSO: <color_c_yellow>B</color>" );
    }

    SECTION( "Label center, text left" ) {
        arm_stat_sc._label_align = widget_alignment::CENTER;
        arm_stat_mc._label_align = widget_alignment::CENTER;
        torso_stat_sc._label_align = widget_alignment::CENTER;
        torso_stat_mc._label_align = widget_alignment::CENTER;

        arm_stat_sc._text_align = widget_alignment::LEFT;
        arm_stat_mc._text_align = widget_alignment::LEFT;
        torso_stat_sc._text_align = widget_alignment::LEFT;
        torso_stat_mc._text_align = widget_alignment::LEFT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS: <color_c_light_green>disinfected</color>        " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "  TORSO STATUS:  <color_c_yellow>bitten</color>             " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     L ARM:      <color_c_light_green>$</color>                  " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     TORSO:      <color_c_yellow>B</color>                  " );
    }

    SECTION( "Label center, text right" ) {
        arm_stat_sc._label_align = widget_alignment::CENTER;
        arm_stat_mc._label_align = widget_alignment::CENTER;
        torso_stat_sc._label_align = widget_alignment::CENTER;
        torso_stat_mc._label_align = widget_alignment::CENTER;

        arm_stat_sc._text_align = widget_alignment::RIGHT;
        arm_stat_mc._text_align = widget_alignment::RIGHT;
        torso_stat_sc._text_align = widget_alignment::RIGHT;
        torso_stat_mc._text_align = widget_alignment::RIGHT;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS:         <color_c_light_green>disinfected</color>" );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "  TORSO STATUS:               <color_c_yellow>bitten</color>" );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     L ARM:                        <color_c_light_green>$</color>" );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     TORSO:                        <color_c_yellow>B</color>" );
    }

    SECTION( "Label center, text center" ) {
        arm_stat_sc._label_align = widget_alignment::CENTER;
        arm_stat_mc._label_align = widget_alignment::CENTER;
        torso_stat_sc._label_align = widget_alignment::CENTER;
        torso_stat_mc._label_align = widget_alignment::CENTER;

        arm_stat_sc._text_align = widget_alignment::CENTER;
        arm_stat_mc._text_align = widget_alignment::CENTER;
        torso_stat_sc._text_align = widget_alignment::CENTER;
        torso_stat_mc._text_align = widget_alignment::CENTER;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS:     <color_c_light_green>disinfected</color>    " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "  TORSO STATUS:         <color_c_yellow>bitten</color>      " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     L ARM:               <color_c_light_green>$</color>         " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "     TORSO:               <color_c_yellow>B</color>         " );
    }

    SECTION( "Label left, text center" ) {
        arm_stat_sc._label_align = widget_alignment::LEFT;
        arm_stat_mc._label_align = widget_alignment::LEFT;
        torso_stat_sc._label_align = widget_alignment::LEFT;
        torso_stat_mc._label_align = widget_alignment::LEFT;

        arm_stat_sc._text_align = widget_alignment::CENTER;
        arm_stat_mc._text_align = widget_alignment::CENTER;
        torso_stat_sc._text_align = widget_alignment::CENTER;
        torso_stat_mc._text_align = widget_alignment::CENTER;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS:     <color_c_light_green>disinfected</color>    " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO STATUS:           <color_c_yellow>bitten</color>      " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "L ARM:                    <color_c_light_green>$</color>         " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "TORSO:                    <color_c_yellow>B</color>         " );
    }

    SECTION( "Label right, text center" ) {
        arm_stat_sc._label_align = widget_alignment::RIGHT;
        arm_stat_mc._label_align = widget_alignment::RIGHT;
        torso_stat_sc._label_align = widget_alignment::RIGHT;
        torso_stat_mc._label_align = widget_alignment::RIGHT;

        arm_stat_sc._text_align = widget_alignment::CENTER;
        arm_stat_mc._text_align = widget_alignment::CENTER;
        torso_stat_sc._text_align = widget_alignment::CENTER;
        torso_stat_mc._text_align = widget_alignment::CENTER;

        CHECK( arm_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "LEFT ARM STATUS:     <color_c_light_green>disinfected</color>    " );
        CHECK( torso_stat_sc.layout( ava, sidebar_width, row_label_width ) ==
               "   TORSO STATUS:        <color_c_yellow>bitten</color>      " );
        CHECK( arm_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "          L ARM:          <color_c_light_green>$</color>         " );
        CHECK( torso_stat_mc.layout( ava, sidebar_width, row_label_width ) ==
               "          TORSO:          <color_c_yellow>B</color>         " );
    }

    SECTION( "Multiline text" ) {
        widget bp_legend = widget_test_status_legend_text.obj();

        const std::string line1 =
            "<color_c_yellow>B</color> bitten  <color_c_pink>I</color> infected  <color_c_magenta>%</color> broken";
        const std::string line2 =
            "<color_c_light_gray>=</color> splinted  <color_c_white>+</color> bandaged";
        const std::string line3 =
            "<color_c_light_green>$</color> disinfected  <color_c_light_red>b</color> bleeding";

        ava.add_effect( effect_infected, 1_minutes, torso );
        ava.add_effect( effect_bleed, 1_minutes, torso );
        ava.get_effect( effect_bleed, torso ).set_intensity( 5 );
        ava.set_part_hp_cur( arm, 0 );
        ava.wear_item( item( itype_arm_splint ) );
        ava.add_effect( effect_bandaged, 1_minutes, arm );

        bp_legend._label_align = widget_alignment::LEFT;
        bp_legend._text_align = widget_alignment::RIGHT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "      " + line1 + "\n" +
               "            " + line2 + "  \n" +
               "           " + line3 );

        bp_legend._label_align = widget_alignment::RIGHT;
        bp_legend._text_align = widget_alignment::RIGHT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "      " + line1 + "\n" +
               "            " + line2 + "  \n" +
               "           " + line3 );

        bp_legend._label_align = widget_alignment::CENTER;
        bp_legend._text_align = widget_alignment::RIGHT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "      " + line1 + "\n" +
               "            " + line2 + "  \n" +
               "           " + line3 );

        bp_legend._label_align = widget_alignment::LEFT;
        bp_legend._text_align = widget_alignment::LEFT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               line1 + "      \n" +
               line2 + "              \n" +
               line3 + "           " );

        bp_legend._label_align = widget_alignment::RIGHT;
        bp_legend._text_align = widget_alignment::LEFT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               line1 + "      \n" +
               line2 + "              \n" +
               line3 + "           " );

        bp_legend._label_align = widget_alignment::CENTER;
        bp_legend._text_align = widget_alignment::LEFT;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               line1 + "      \n" +
               line2 + "              \n" +
               line3 + "           " );

        bp_legend._label_align = widget_alignment::LEFT;
        bp_legend._text_align = widget_alignment::CENTER;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "   " + line1 + "   \n" +
               "      " + line2 + "        \n" +
               "      " + line3 + "     " );

        bp_legend._label_align = widget_alignment::RIGHT;
        bp_legend._text_align = widget_alignment::CENTER;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "   " + line1 + "   \n" +
               "      " + line2 + "        \n" +
               "      " + line3 + "     " );

        bp_legend._label_align = widget_alignment::CENTER;
        bp_legend._text_align = widget_alignment::CENTER;

        CHECK( bp_legend.layout( ava, sidebar_width ) ==
               "   " + line1 + "   \n" +
               "      " + line2 + "        \n" +
               "      " + line3 + "     " );
    }
}
