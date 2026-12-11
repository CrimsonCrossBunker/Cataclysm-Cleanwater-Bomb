#pragma once

#include <algorithm>
#include <array>
#include <clocale>
#include <cmath>
#include <functional>
#include <list>
#include <locale>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "activities/activity_tracker.h"
#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/widget_draw.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/character/martialarts.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "options_helpers.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"

// Needed for screen scraping
#if defined(TILES)
    #include <cstddef>

    #include "legacy_frontends/curses/cursesdef.h"
    #include "legacy_frontends/curses/cursesport.h"
#endif


namespace widget_test_helpers
{

inline const efftype_id effect_bandaged( "bandaged" );

inline const efftype_id effect_bite( "bite" );

inline const efftype_id effect_bleed( "bleed" );

inline const efftype_id effect_deaf( "deaf" );

inline const efftype_id effect_disinfected( "disinfected" );

inline const efftype_id effect_hunger_blank( "hunger_blank" );

inline const efftype_id effect_hunger_engorged( "hunger_engorged" );

inline const efftype_id effect_hunger_famished( "hunger_famished" );

inline const efftype_id effect_hunger_full( "hunger_full" );

inline const efftype_id effect_hunger_hungry( "hunger_hungry" );

inline const efftype_id effect_hunger_near_starving( "hunger_near_starving" );

inline const efftype_id effect_hunger_satisfied( "hunger_satisfied" );

inline const efftype_id effect_hunger_starving( "hunger_starving" );

inline const efftype_id effect_hunger_very_hungry( "hunger_very_hungry" );

inline const efftype_id effect_infected( "infected" );


inline const flag_id json_flag_SPLINT( "SPLINT" );

inline const flag_id json_flag_W_DISABLED_WHEN_EMPTY( "W_DISABLED_WHEN_EMPTY" );


inline const itype_id itype_arm_splint( "arm_splint" );

inline const itype_id itype_blindfold( "blindfold" );

inline const itype_id itype_ear_plugs( "ear_plugs" );

inline const itype_id itype_rad_badge( "rad_badge" );

inline const itype_id itype_sneakers( "sneakers" );

inline const itype_id itype_swim_fins( "swim_fins" );

inline const itype_id itype_test_hazmat_suit( "test_hazmat_suit" );

inline const itype_id itype_test_socks( "test_socks" );

inline const itype_id itype_test_weapon1( "test_weapon1" );

inline const itype_id itype_test_zentai( "test_zentai" );


inline const matec_id test_active_cooldown_strike( "test_active_cooldown_strike" );

inline const matype_id test_style_cooldown( "test_style_cooldown" );


inline const morale_type morale_food_good( "morale_food_good" );

inline const morale_type morale_killed_innocent( "morale_killed_innocent" );


inline const move_mode_id move_mode_crouch( "crouch" );

inline const move_mode_id move_mode_prone( "prone" );

inline const move_mode_id move_mode_run( "run" );

inline const move_mode_id move_mode_walk( "walk" );


inline const trait_id trait_GOODHEARING( "GOODHEARING" );

inline const trait_id trait_NIGHTVISION( "NIGHTVISION" );

inline const trait_id trait_NIGHTVISION2( "NIGHTVISION2" );

inline const trait_id trait_NIGHTVISION3( "NIGHTVISION3" );


inline const weather_type_id weather_clear( "clear" );

inline const weather_type_id weather_cloudy( "cloudy" );

inline const weather_type_id weather_drizzle( "drizzle" );

inline const weather_type_id weather_fog( "fog" );

inline const weather_type_id weather_lightning( "lightning" );

inline const weather_type_id weather_portal_storm( "portal_storm" );

inline const weather_type_id weather_snowing( "snowing" );

inline const weather_type_id weather_sunny( "sunny" );


inline const widget_id widget_all_location_info_rows_layout( "all_location_info_rows_layout" );

inline const widget_id widget_focus_num( "focus_num" );

inline const widget_id widget_legacy_labels_sidebar( "legacy_labels_sidebar" );

inline const widget_id widget_ll_movement_layout( "ll_movement_layout" );

inline const widget_id widget_ll_place_info( "ll_place_info" );

inline const widget_id widget_ll_place_layout( "ll_place_layout" );

inline const widget_id widget_ll_place_overmap( "ll_place_overmap" );

inline const widget_id widget_mood_desc_label( "mood_desc_label" );

inline const widget_id widget_move_count_mode_desc( "move_count_mode_desc" );

inline const widget_id widget_sound_num( "sound_num" );

inline const widget_id widget_speed_num( "speed_num" );

inline const widget_id widget_stamina_graph_classic( "stamina_graph_classic" );

inline const widget_id widget_style_desc( "style_desc" );

inline const widget_id widget_technique_cooldowns( "technique_cooldowns" );


// widgets used by these tests are defined in data/json/ui/ and data/mods/TEST_DATA/widgets.json
inline const widget_id widget_test_2_column_layout( "test_2_column_layout" );

inline const widget_id widget_test_3_column_layout( "test_3_column_layout" );

inline const widget_id widget_test_4_column_layout( "test_4_column_layout" );

inline const widget_id widget_test_activity_clauses( "test_activity_clauses" );

inline const widget_id widget_test_body_temp_clause( "test_body_temp_clause" );

inline const widget_id widget_test_body_temp_delta_sym( "test_body_temp_delta_sym" );

inline const widget_id widget_test_body_temp_delta_text( "test_body_temp_delta_text" );

inline const widget_id widget_test_bp_wetness_head_num( "test_bp_wetness_head_num" );

inline const widget_id widget_test_bp_wetness_torso_num( "test_bp_wetness_torso_num" );

inline const widget_id widget_test_bucket_graph( "test_bucket_graph" );

inline const widget_id widget_test_clause_legend( "test_clause_legend" );

inline const widget_id widget_test_clause_number( "test_clause_number" );

inline const widget_id widget_test_clause_sym( "test_clause_sym" );

inline const widget_id widget_test_clause_text( "test_clause_text" );

inline const widget_id widget_test_color_graph_10k_widget( "test_color_graph_10k_widget" );

inline const widget_id widget_test_color_graph_widget( "test_color_graph_widget" );

inline const widget_id widget_test_color_number_widget( "test_color_number_widget" );

inline const widget_id widget_test_compass_N( "test_compass_N" );

inline const widget_id widget_test_compass_N_nodir_nowidth( "test_compass_N_nodir_nowidth" );

inline const widget_id widget_test_compass_N_nowidth( "test_compass_N_nowidth" );

inline const widget_id widget_test_compass_legend_1( "test_compass_legend_1" );

inline const widget_id widget_test_compass_legend_3( "test_compass_legend_3" );

inline const widget_id widget_test_compass_legend_5( "test_compass_legend_5" );

inline const widget_id widget_test_custom_var_dynamic_range( "test_custom_var_dynamic_range" );

inline const widget_id widget_test_custom_var_static_range( "test_custom_var_static_range" );

inline const widget_id widget_test_dex_color_num( "test_dex_color_num" );

inline const widget_id widget_test_disabled_when_empty( "test_disabled_when_empty" );

inline const widget_id widget_test_focus_num( "test_focus_num" );

inline const widget_id widget_test_health_clause( "test_health_clause" );

inline const widget_id widget_test_health_color_num( "test_health_color_num" );

inline const widget_id widget_test_hp_head_graph( "test_hp_head_graph" );

inline const widget_id widget_test_hp_head_num( "test_hp_head_num" );

inline const widget_id widget_test_hunger_clause( "test_hunger_clause" );

inline const widget_id widget_test_int_color_num( "test_int_color_num" );

inline const widget_id widget_test_layout_cols_in_cols( "test_layout_cols_in_cols" );

inline const widget_id widget_test_layout_nopad( "test_layout_nopad" );

inline const widget_id widget_test_layout_nopad_noflag( "test_layout_nopad_noflag" );

inline const widget_id widget_test_layout_rows1( "test_layout_rows1" );

inline const widget_id widget_test_layout_rows_in_columns( "test_layout_rows_in_columns" );

inline const widget_id widget_test_lighting_clause( "test_lighting_clause" );

inline const widget_id widget_test_mana_num( "test_mana_num" );

inline const widget_id widget_test_moon_phase_clause( "test_moon_phase_clause" );

inline const widget_id widget_test_morale_num( "test_morale_num" );

inline const widget_id widget_test_move_cost_num( "test_move_cost_num" );

inline const widget_id widget_test_move_count_mode_text( "test_move_count_mode_text" );

inline const widget_id widget_test_move_mode_letter( "test_move_mode_letter" );

inline const widget_id widget_test_move_mode_text( "test_move_mode_text" );

inline const widget_id widget_test_move_num( "test_move_num" );

inline const widget_id widget_test_overmap_3x3_text( "test_overmap_3x3_text" );

inline const widget_id widget_test_per_color_num( "test_per_color_num" );

inline const widget_id widget_test_pool_graph( "test_pool_graph" );

inline const widget_id widget_test_rad_badge_text( "test_rad_badge_text" );

inline const widget_id widget_test_sleepiness_clause( "test_sleepiness_clause" );

inline const widget_id widget_test_speed_num( "test_speed_num" );

inline const widget_id widget_test_stamina_graph( "test_stamina_graph" );

inline const widget_id widget_test_stamina_num( "test_stamina_num" );

inline const widget_id widget_test_stat_panel( "test_stat_panel" );

inline const widget_id widget_test_status_left_arm_text( "test_status_left_arm_text" );

inline const widget_id widget_test_status_legend_text( "test_status_legend_text" );

inline const widget_id widget_test_status_sym_left_arm_text( "test_status_sym_left_arm_text" );

inline const widget_id widget_test_status_sym_torso_text( "test_status_sym_torso_text" );

inline const widget_id widget_test_status_torso_text( "test_status_torso_text" );

inline const widget_id widget_test_str_color_num( "test_str_color_num" );

inline const widget_id widget_test_sundial_text( "test_sundial_text" );

inline const widget_id widget_test_text_widget( "test_text_widget" );

inline const widget_id widget_test_thirst_clause( "test_thirst_clause" );

inline const widget_id widget_test_torso_armor_outer_text( "test_torso_armor_outer_text" );

inline const widget_id widget_test_weariness_num( "test_weariness_num" );

inline const widget_id widget_test_weather_text( "test_weather_text" );

inline const widget_id widget_test_weather_text_height5( "test_weather_text_height5" );

inline const widget_id widget_test_weight_clauses_fun( "test_weight_clauses_fun" );

inline const widget_id widget_test_weight_clauses_normal( "test_weight_clauses_normal" );

inline const widget_id widget_thick_side_by_side( "thick_side_by_side" );

inline const widget_id widget_weapon_style_layout( "weapon_style_layout" );

inline const widget_id widget_wielding_desc( "wielding_desc" );

#if defined(TILES)

// dseguin 2022 - Ugly hack to scrape content from the window object.
// Scrapes the window w at origin, reading the number of cols and rows.
inline std::vector<std::string> scrape_win_at(
    catacurses::window &w, const point &origin, int cols, int rows )
{
    std::vector<std::string> lines;

    cata_cursesport::WINDOW *win = static_cast<cata_cursesport::WINDOW *>( w.get() );

    for( int i = origin.y; i < rows && static_cast<size_t>( i ) < win->line.size(); i++ ) {
        lines.emplace_back( );
        for( int j = origin.x; j < cols && static_cast<size_t>( j ) < win->line[i].chars.size(); j++ ) {
            lines[i] += win->line[i].chars[j].ch;
        }
    }

    // For curses builds, this would need something like this instead (including "curses.h"):
    //    ::WINDOW *win = static_cast<::WINDOW *>( w.get() );
    //
    //    int max_y = catacurses::getmaxy( w );
    //    for( int i = origin.y; i < rows && i < max_y; i++ ) {
    //        wchar_t *buf = static_cast<wchar_t *>( ::malloc( sizeof( *buf ) * ( cols + 1 ) ) );
    //        ::mvwinnwstr( win, i, origin.x, buf, cols );
    //        std::wstring line( buf, static_cast<size_t>( cols ), std::allocator<wchar_t>() );
    //        lines.emplace_back( std::string( line.begin(), line.end() ) );
    //        ::free( buf );
    //    }

    return lines;
}
#endif


// Set the avatar's stored kcals to reach a given BMI value
inline void set_avatar_bmi( avatar &ava, float bmi )
{
    // BMI is split into muscle, fat and other. Other is always 12 and muscle is 1:1 strength stat.
    // It is normal to have 5 BMIs of fat (this is bordering Normal and Overweight - BMI 25 for an 8 str character)
    // Normal BMI is now irrelevant for almost everything, as "fat bmis" are what determine your obesity.
    // Your natural strength trends down to 0 as you starve (below 2 fat BMIs - emaciated/skeletal) meaning you die at BMI 12.
    // (see char_biometrics_test.cpp for more BMI details)
    ava.set_stored_kcal( ava.get_healthy_kcal() * ( bmi / 5 ) );
}


// Bodypart status strings are pulled from a std::map, which is
// not guaranteed to be sorted in a deterministic way.
// Just check if the layout string contains the specified status conditions.
inline void check_bp_has_status( const std::string_view layout,
                                 const std::vector<std::string> &stat_str )
{
    for( const std::string &stat : stat_str ) {
        CHECK( layout.find( stat ) != std::string::npos );
    }
}


// Fill a 3x3 overmap area around the avatar with a given overmap terrain
inline void fill_overmap_area( const avatar &ava, const oter_id &oter )
{
    const tripoint_abs_omt &ava_pos = ava.pos_abs_omt();
    for( int x = -1; x <= 1; ++x ) {
        for( int y = -1; y <= 1; ++y ) {
            const tripoint offset( x, y, 0 );
            overmap_buffer.ter_set( ava_pos + offset, oter );
            overmap_buffer.set_seen( ava_pos + offset, om_vision_level::full );
        }
    }
    // Terrain changed, so the overmap widget cache is stale.
    display::invalidate_overmap_cache();
}


inline int get_height_from_widget_factory( const widget_id &id )
{
    for( const widget &w : widget::get_all() ) {
        if( w.getId() == id ) {
            return w._height;
        }
    }
    return -1;
}


inline void test_widget_flag_nopad( const bodypart_id &bid, int bleed_int, avatar &ava,
                                    const widget_id &wgt, bool skip_pad )
{
    const int width = 36;
    const int max_hp = ava.get_part_hp_max( bid );
    widget w = wgt.obj();

    std::string bleed_txt;
    if( bleed_int <= 0 ) {
        bleed_txt.clear();
    } else if( bleed_int < 11 ) {
        bleed_txt = "<color_c_light_red_white>│</color>";
    } else if( bleed_int < 21 ) {
        bleed_txt = "<color_c_red_white>║</color>";
    } else {
        bleed_txt = "<color_c_red_red>║</color>";
    }

    std::string broken_txt = "<color_c_dark_gray_white>‖</color>";

    GIVEN( "left arm HP full" ) {
        REQUIRE( ava.get_part_hp_cur( bid ) == max_hp );
        REQUIRE( !ava.is_limb_broken( bid ) );
        if( skip_pad ) {
            const std::string txt = "LA : " + bleed_txt + broken_txt +
                                    "<color_c_green_white>█████</color>";
            CHECK( w.layout( ava, width, 0, skip_pad ) == txt + txt + txt );
        } else {
            CHECK( w.layout( ava, width, 0, skip_pad ) ==
                   "LA…  " + broken_txt + "   <color_c_green_white>█…</color>  "
                   "LA…  " + broken_txt + "   <color_c_green_white>█…</color>  "
                   "L…  " + broken_txt + "   <color_c_green_white>█…</color>" );
        }
    }
    GIVEN( "left arm HP 3/4" ) {
        ava.set_part_hp_cur( bid, ( max_hp * 3 ) / 4 );
        REQUIRE( ava.get_part_hp_cur( bid ) == ( max_hp * 3 ) / 4 );
        REQUIRE( !ava.is_limb_broken( bid ) );
        if( skip_pad ) {
            const std::string txt = "LA : " + bleed_txt + broken_txt +
                                    "<color_c_light_green_white>███▋ </color>";
            CHECK( w.layout( ava, width, 0, skip_pad ) == txt + txt + txt );
        } else {
            CHECK( w.layout( ava, width, 0, skip_pad ) ==
                   "LA…  " + broken_txt + "   <color_c_light_green_white>█…</color>  "
                   "LA…  " + broken_txt + "   <color_c_light_green_white>█…</color>  "
                   "L…  " + broken_txt + "   <color_c_light_green_white>█…</color>" );
        }
    }
    GIVEN( "left arm HP 1/2" ) {
        ava.set_part_hp_cur( bid, max_hp / 2 );
        REQUIRE( ava.get_part_hp_cur( bid ) == max_hp / 2 );
        REQUIRE( !ava.is_limb_broken( bid ) );
        if( skip_pad ) {
            const std::string txt = "LA : " + bleed_txt + broken_txt +
                                    "<color_c_yellow_white>██▍  </color>";
            CHECK( w.layout( ava, width, 0, skip_pad ) == txt + txt + txt );
        } else {
            CHECK( w.layout( ava, width, 0, skip_pad ) ==
                   "LA…  " + broken_txt + "   <color_c_yellow_white>█…</color>  "
                   "LA…  " + broken_txt + "   <color_c_yellow_white>█…</color>  "
                   "L…  " + broken_txt + "   <color_c_yellow_white>█…</color>" );
        }
    }
    GIVEN( "left arm HP 1/4" ) {
        ava.set_part_hp_cur( bid, max_hp / 4 );
        REQUIRE( ava.get_part_hp_cur( bid ) == max_hp / 4 );
        REQUIRE( !ava.is_limb_broken( bid ) );
        if( skip_pad ) {
            const std::string txt = "LA : " + bleed_txt + broken_txt +
                                    "<color_c_light_red_white>█▎   </color>";
            CHECK( w.layout( ava, width, 0, skip_pad ) == txt + txt + txt );
        } else {
            CHECK( w.layout( ava, width, 0, skip_pad ) ==
                   "LA…  " + broken_txt + "   <color_c_light_red_white>█…</color>  "
                   "LA…  " + broken_txt + "   <color_c_light_red_white>█…</color>  "
                   "L…  " + broken_txt + "   <color_c_light_red_white>█…</color>" );
        }
    }
    GIVEN( "left arm HP 0" ) {
        broken_txt = "<color_c_red_white>ℵ</color>";
        ava.set_part_hp_cur( bid, 0 );
        REQUIRE( ava.get_part_hp_cur( bid ) == 0 );
        REQUIRE( ava.is_limb_broken( bid ) );
        if( skip_pad ) {
            const std::string txt = "LA : " + bleed_txt + broken_txt + "<color_c_red_white>     </color>";
            CHECK( w.layout( ava, width, 0, skip_pad ) == txt + txt + txt );
        } else {
            CHECK( w.layout( ava, width, 0, skip_pad ) ==
                   "LA…  " + broken_txt + "   <color_c_red_white> …</color>  "
                   "LA…  " + broken_txt + "   <color_c_red_white> …</color>  "
                   "L…  " + broken_txt + "   <color_c_red_white> …</color>" );
        }
    }
}

} // namespace widget_test_helpers
