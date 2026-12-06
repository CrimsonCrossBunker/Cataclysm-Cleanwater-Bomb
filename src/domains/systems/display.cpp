#include "domains/systems/display.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <tuple>
#include <type_traits>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/systems/game_constants.h"
#include "domains/game/init.h"
#include "domains/systems/display_split_internal.h"
#include "domains/character/mood_face.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/vehicle_map_prompt_port.h"


static const flag_id json_flag_THERMOMETER( "THERMOMETER" );

// Get remotely controlled vehicle, or vehicle character is inside of
vehicle *display::vehicle_driven( const Character &u )
{
    ccb::sim::WorldRuntime *const wr = u.world();
    vehicle *veh = wr != nullptr ? ccb::domains::game::remoteveh( *wr ) : nullptr;
    if( veh == nullptr && u.body_state().in_vehicle ) {
        if( wr != nullptr && wr->active_map_context() != nullptr ) {
            const map &here = wr->current_map();
            veh = veh_pointer_or_null( here.veh_at( u.pos_bub() ) );
        }
    }
    return veh;
}

std::string display::get_temp( const Character &u )
{
    std::string temp;
    if( u.cache_has_item_with( json_flag_THERMOMETER ) ||
        u.has_flag( json_flag_THERMOMETER ) ) {
        ccb::sim::WorldRuntime *const wr = u.world();
        if( wr != nullptr && wr->weather() != nullptr ) {
            temp = print_temperature( wr->weather()->get_temperature( u.pos_bub() ) );
        }
    }
    if( temp.empty() ) {
        return "-";
    }
    return temp;
}

std::string display::time_approx( const ccb::sim::WorldRuntime *const world, const time_point &turn )
{
    const int iHour = hour_of_day<int>( turn );
    if( iHour >= 23 || iHour == 0 ) {
        return _( "Around midnight" );
    } else if( is_dawn( world, turn ) ) {
        return _( "Around dawn" );
    } else if( is_dusk( world, turn ) ) {
        return _( "Around dusk" );
    } else if( iHour <= 3 && is_night( world, turn ) ) {
        return _( "Dead of night" );
    } else if( is_night( world, turn ) ) {
        return _( "Night" );
    } else if( iHour <= 7 ) {
        return _( "Early morning" );
    } else if( iHour <= 10 ) {
        return _( "Morning" );
    } else if( iHour <= 12 ) {
        return _( "Around noon" );
    } else if( iHour <= 16 ) {
        return _( "Afternoon" );
    } else if( iHour <= 18 ) {
        return _( "Early evening" );
    } else if( iHour <= 20 ) {
        return _( "Evening" );
    }
    return _( "Night" );
}

std::string display::time_approx( const ccb::sim::WorldRuntime &world, const time_point &turn )
{
    return display::time_approx( &world, turn );
}

std::string display::date_string( const ccb::sim::WorldRuntime *const world, const time_point &now )
{
    if( calendar::year_length( world ) != 364_days ||
        !options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                            "SHOW_MONTHS" ) ) {
        const std::string season = calendar::name_season( season_of_year( world, now ) );
        const int day_num = day_of_season<int>( world, now ) + 1;
        return string_format( _( "%s, day %d" ), season, day_num );
    }
    const std::pair<month, int> month_day = month_and_day( world, now );
    const weekdays day = day_of_week( world, now );
    //~ 1: day (Monday,Tuesday,etc) 2: Month, 3: day of Month .e.g. Thursday, March 8
    return string_format( _( "%1$s, %2$s %3$d" ), to_string( day ), to_string( month_day.first ),
                          month_day.second );
}

std::string display::date_string( const ccb::sim::WorldRuntime &world, const time_point &now )
{
    return display::date_string( &world, now );
}

std::string display::time_string( const Character &u )
{
    // Return exact time if character has a watch, or approximate time if can see the sky
    if( u.has_watch() ) {
        return to_string_time_of_day( calendar::now( u.world() ) );
    } else if( can_creature_see_sky( u ) ) {
        return display::time_approx( u.world(), calendar::now( u.world() ) );
    } else {
        // NOLINTNEXTLINE(cata-text-style): the question mark does not end a sentence
        return _( "???" );
    }
}

std::string display::sundial_time_text_color( const Character &u, int width )
{
    // Return exact time if character has a watch, or approximate time if can see the sky
    if( u.has_watch() ) {
        return to_string_time_of_day( calendar::now( u.world() ) );
    } else if( can_creature_see_sky( u ) ) {
        return display::sundial_text_color( u, width );
    } else {
        // NOLINTNEXTLINE(cata-text-style): the question mark does not end a sentence
        return _( "???" );
    }
}

std::string display::sundial_text_color( const Character &u, int width )
{
    // Not using "correct" symbols, 🌖 and so forth, because they're not in unifont.
    const std::vector<std::string > moon_phases { "○", "☽", "◑", "◕", "●", "◕", "◐", "☾" };
    auto left_right_highlight_index = []( int azm_idx, int covers, int width ) {
        // Indexes to cover `covers` places centered around `azm_idx` but slide the cover indexes
        // so that they stay within 0 to `width`. Use this to color the sky proportional to how much
        // illumination it's providing to the player.
        const int max_index = width - 1;
        if( covers <= 0 ) {
            return std::make_pair( -1, -1 );
        } else if( covers >= width ) {
            return std::make_pair( 0, max_index );
        }
        int left = azm_idx - covers / 2;
        int right = left + covers - 1;
        if( left < 0 ) {
            right -= left;
            left = 0;
        }
        if( right > max_index ) {
            left -= right - max_index;
            right = max_index;
        }
        return std::make_pair( left, right );
    };

    width -= 2;

    std::string ret = "[";
    const int range_day = std::min( u.sight_range( default_daylight_level() ), u.unimpaired_range() );
    if( !can_creature_see_sky( u ) || range_day <= 0 ) {
        ret += ( width > 0 ? std::string( width, '?' ) : "" );
        return ret + "]";
    }

    std::pair<units::angle, units::angle> sun_pos = sun_azimuth_altitude( u.world(),
            calendar::now( u.world() ) );
    float azm_sun = to_degrees( sun_pos.first );
    azm_sun += 180.f; // Show south, i.e. midday, as center of the sundial.
    if( azm_sun >= 360.f ) {
        azm_sun -= 360.f;
    }
    const units::angle alt_sun = sun_pos.second;
    // TODO: moonrise and moonset. It seems that the moon magically stays overhead currently.
    float azm_moon = azm_sun + 180.0f;
    if( azm_moon >= 360.f ) {
        azm_moon -= 360.f;
    }

    const float scale = 360.f / ( width - 1 );
    const int sun_pos_idx = static_cast<int>( std::round( azm_sun / scale ) );
    const int moon_pos_idx = static_cast<int>( std::round( azm_moon / scale ) );

    ccb::sim::WorldRuntime *const wr = u.world();
    const weather_manager *const weather_ptr = wr != nullptr ? wr->weather() : nullptr;
    const float incident_sun_light = weather_ptr != nullptr ?
                                     incident_sunlight( wr, weather_ptr->weather_id,
                                             calendar::now( wr ) ) : 0.0f;
    const int sun_highlight = u.sight_range( incident_sun_light ) * width / range_day;
    int sun_left_highlight_idx;
    int sun_right_highlight_idx;
    std::tie( sun_left_highlight_idx,
              sun_right_highlight_idx ) = left_right_highlight_index( sun_pos_idx,
                                          sun_highlight, width );

    // Sunlight ignoring the weather will be covered by weather symbols to show the light reduction
    const float ideal_sun_light = sun_light_at( u.world(), calendar::now( u.world() ) );
    const int sun_weather_highlight = u.sight_range( ideal_sun_light ) * width / range_day;
    int sun_left_idx;
    int sun_right_idx;
    std::tie( sun_left_idx, sun_right_idx ) = left_right_highlight_index( sun_pos_idx,
            sun_weather_highlight, width );

    // Same for moonlight; illumination after weather is highlighted yellow
    const float incident_moon_light = weather_ptr != nullptr ?
                                      incident_moonlight( wr, weather_ptr->weather_id,
                                              calendar::now( wr ) ) : 0.0f;
    const int moon_highlight = u.sight_range( incident_moon_light ) * width / range_day;
    int moon_left_highlight_idx;
    int moon_right_highlight_idx;
    std::tie( moon_left_highlight_idx,
              moon_right_highlight_idx ) = left_right_highlight_index( moon_pos_idx, moon_highlight,
                                           width );

    // Moonlight ignoring weather shows weather glyphs to hint at the cloud cover
    const float ideal_moon_light = moon_light_at( u.world(), calendar::now( u.world() ) );
    const int moon_weather_highlight = u.sight_range( ideal_moon_light ) * width / range_day;
    int moon_left_idx;
    int moon_right_idx;
    std::tie( moon_left_idx, moon_right_idx ) = left_right_highlight_index( moon_pos_idx,
            moon_weather_highlight, width );

    nc_color current_clr = c_white;
    std::string chars;
    for( int i = 0; i < width; i++ ) {
        std::string ch = " ";
        nc_color clr = c_white;

        if( i == sun_pos_idx ) {
            if( is_twilight( u.world(), calendar::now( u.world() ) ) ) {
                ch = "_";
                clr = c_red;
            } else if( alt_sun >= -6_degrees && alt_sun <= 60_degrees ) {
                ch = weather_ptr != nullptr ? weather_ptr->weather_id->get_sun_symbol() : " ";
                clr = c_yellow;
            } else if( alt_sun > 60_degrees ) {
                ch = weather_ptr != nullptr ? weather_ptr->weather_id->get_sun_symbol() : " ";
            }
        } else if( i == moon_pos_idx ) {
            ch = moon_phases[get_moon_phase( u.world(), calendar::now( u.world() ) )];
        }

        if( i >= sun_left_highlight_idx && i <= sun_right_highlight_idx ) {
            clr = hilite( clr );
        } else if( i >= moon_left_highlight_idx && i <= moon_right_highlight_idx ) {
            clr = yellow_background( clr );
        } else if( ( i >= sun_left_idx && i <= sun_right_idx ) ||
                   ( i >= moon_left_idx && i <= moon_right_idx ) ) {
            if( weather_ptr != nullptr ) {
                ch = weather_ptr->weather_id->get_symbol();
                clr = weather_ptr->weather_id->color;
            }
        }

        if( clr != current_clr ) {
            if( !chars.empty() ) {
                ret += colorize( chars, current_clr );
            }
            current_clr = clr;
            chars = "";
        }
        chars += ch;
    }
    if( !chars.empty() ) {
        ret += colorize( chars, current_clr );
    }
    return ret + "]";
}

std::pair<std::string, nc_color> display::morale_face_color( const Character &u )
{
    const mood_face_id &face = ccb::domains::character::character_mood_face( u );
    if( face.is_null() ) {
        return std::make_pair( "ERR", c_white );
    }

    const int morale_int = u.get_morale_level();
    return morale_emotion( morale_int, face.obj() );
}

static std::pair<bodypart_id, bodypart_id> temp_delta( const Character &u )
{
    bodypart_id current_bp_extreme = u.get_all_body_parts().front();
    bodypart_id conv_bp_extreme = current_bp_extreme;
    for( const bodypart_id &bp : u.get_all_body_parts() ) {
        if( units::abs( u.get_part_temp_cur( bp ) - BODYTEMP_NORM ) >
            units::abs( u.get_part_temp_cur( current_bp_extreme ) - BODYTEMP_NORM ) ) {
            current_bp_extreme = bp;
        }
        if( units::abs( u.get_part_temp_conv( bp ) - BODYTEMP_NORM ) >
            units::abs( u.get_part_temp_conv( conv_bp_extreme ) - BODYTEMP_NORM ) ) {
            conv_bp_extreme = bp;
        }
    }
    return std::make_pair( current_bp_extreme, conv_bp_extreme );
}

std::pair<std::string, nc_color> display::temp_text_color( const Character &u,
        const bodypart_str_id &bp )
{
    /// Find hottest/coldest bodypart
    // Calculate the most extreme body temperatures
    const bodypart_id current_bp_extreme = bp.is_null() ? temp_delta( u ).first : bp;

    // printCur the hottest/coldest bodypart
    std::string temp_string;
    nc_color temp_color = c_yellow;
    if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_SCORCHING ) {
        temp_color = c_red;
        temp_string = _( "Scorching!" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_VERY_HOT ) {
        temp_color = c_light_red;
        temp_string = _( "Very hot!" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_HOT ) {
        temp_color = c_yellow;
        temp_string = _( "Warm" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_COLD ) {
        temp_color = c_green;
        temp_string = _( "Comfortable" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_VERY_COLD ) {
        temp_color = c_light_blue;
        temp_string = _( "Chilly" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) > BODYTEMP_FREEZING ) {
        temp_color = c_cyan;
        temp_string = _( "Very cold!" );
    } else if( u.get_part_temp_cur( current_bp_extreme ) <= BODYTEMP_FREEZING ) {
        temp_color = c_blue;
        temp_string = _( "Freezing!" );
    }
    return std::make_pair( temp_string, temp_color );
}

std::pair<std::string, nc_color> display::morale_emotion( const int morale_cur,
        const mood_face &face )
{
    std::string current_face;
    nc_color current_color;

    for( const mood_face_value &face_value : face.values() ) {
        current_face = remove_color_tags( face_value.face() );
        current_color = get_color_from_tag( face_value.face() ).color;
        if( face_value.value() <= morale_cur ) {
            return std::make_pair( current_face, current_color );
        }
    }

    // Return the last value found
    if( !current_face.empty() ) {
        return std::make_pair( current_face, current_color );
    }

    debugmsg( "morale_emotion no matching face found for: %s", face.getId().str() );
    return std::make_pair( "ERR", c_light_gray );
}

std::pair<std::string, nc_color> display::power_text_color( const Character &u )
{
    nc_color c_pwr = c_red;
    std::string s_pwr;
    if( !u.has_max_power() ) {
        s_pwr = "--";
        c_pwr = c_light_gray;
    } else {
        if( u.get_power_level() >= u.get_max_power_level() / 2 ) {
            c_pwr = c_light_blue;
        } else if( u.get_power_level() >= u.get_max_power_level() / 3 ) {
            c_pwr = c_yellow;
        } else if( u.get_power_level() >= u.get_max_power_level() / 4 ) {
            c_pwr = c_light_red;
        }

        if( u.get_power_level() < 1_J ) {
            s_pwr = std::to_string( units::to_millijoule( u.get_power_level() ) ) +
                    pgettext( "energy unit: millijoule", "mJ" );
        } else if( u.get_power_level() < 1_kJ ) {
            s_pwr = std::to_string( units::to_joule( u.get_power_level() ) ) +
                    pgettext( "energy unit: joule", "J" );
        } else {
            s_pwr = std::to_string( units::to_kilojoule( u.get_power_level() ) ) +
                    pgettext( "energy unit: kilojoule", "kJ" );
        }
    }
    return std::make_pair( s_pwr, c_pwr );
}

std::pair<std::string, nc_color> display::power_balance_text_color( const Character &u )
{
    nc_color c_pwr = c_red;
    std::string s_pwr;

    units::energy balance = ccb::domains::character::power_balance( u );
    units::energy abs_balance = units::from_millijoule( std::abs( balance.value() ) );

    if( balance < -1_kJ ) {
        c_pwr = c_red;
    } else if( balance <= -10_J ) {
        c_pwr = c_light_red;
    } else if( balance <= -1_mJ ) {
        c_pwr = c_yellow;
    } else if( balance <= 1_mJ ) {
        c_pwr = c_white;
    } else if( balance < 10_J ) {
        c_pwr = c_light_green;
    } else if( balance < 1_kJ ) {
        c_pwr = c_green;
    } else {
        c_pwr = c_light_blue;
    }

    std::string suffix;
    if( balance > 0_kJ ) {
        suffix = "+";
    }

    if( abs_balance < 1_J ) {
        s_pwr = suffix + std::to_string( units::to_millijoule( balance ) ) +
                pgettext( "energy unit: millijoule", "mJ" );
    } else if( abs_balance < 1_kJ ) {
        s_pwr = suffix + std::to_string( units::to_joule( balance ) ) +
                pgettext( "energy unit: joule", "J" );
    } else {
        s_pwr = suffix + std::to_string( units::to_kilojoule( balance ) ) +
                pgettext( "energy unit: kilojoule", "kJ" );
    }

    return std::make_pair( s_pwr, c_pwr );
}

std::pair<std::string, nc_color> display::safe_mode_text_color( const ccb::sim::WorldRuntime &rt,
        const bool classic_mode )
{
    // "classic" mode used by draw_limb2 and draw_health_classic are "SAFE" or (empty)
    // draw_stat_narrow and draw_stat_wide display "On" or "Off" value
    const ccb::sim::SimWorld *const sw = rt.sim_world();
    const options_manager *const opts = rt.options() != nullptr ? rt.options() :
                                        DynamicDataLoader::get_instance().options();
    const safe_mode_type safe_mode = sw != nullptr ? sw->safe_mode : SAFE_MODE_OFF;
    const time_duration turnssincelastmon = sw != nullptr ? sw->turnssincelastmon : 0_turns;
    std::string s_text;
    if( classic_mode ) {
        if( safe_mode || options_manager::get_option<bool>( opts, "AUTOSAFEMODE" ) ) {
            s_text = _( "SAFE" );
        }
    } else {
        s_text = safe_mode ? _( "On" ) : _( "Off" );
    }

    // By default, color is green if safe, red otherwise
    nc_color s_color = safe_mode ? c_green : c_red;
    // If auto-safe-mode is enabled, go to light red, yellow, and green as the turn limit approaches
    if( safe_mode == SAFE_MODE_OFF &&
        options_manager::get_option<bool>( opts, "AUTOSAFEMODE" ) ) {
        time_duration s_return = time_duration::from_turns(
                                     options_manager::get_option<int>( opts, "AUTOSAFEMODETURNS" ) );
        int iPercent = turnssincelastmon * 100 / s_return;
        if( iPercent >= 100 ) {
            s_color = c_green;
        } else if( iPercent >= 75 ) {
            s_color = c_yellow;
        } else if( iPercent >= 50 ) {
            s_color = c_light_red;
        } else if( iPercent >= 25 ) {
            s_color = c_red;
        }
    }

    return std::make_pair( s_text, s_color );
}

std::pair<std::string, nc_color> display::weariness_text_color( const Character &u )
{
    std::pair<translation, nc_color> trans_color = display::weariness_text_color( ccb::domains::character::weariness_level( u ) );
    return std::make_pair( trans_color.first.translated(), trans_color.second );
}

std::pair<translation, nc_color> display::weariness_text_color( size_t weariness )
{
    static const std::array<std::pair<translation, nc_color>, 6> weary_descriptions { {
            {to_translation( "weariness description", "Fresh" ), c_green},
            {to_translation( "weariness description", "Light" ), c_yellow },
            {to_translation( "weariness description", "Moderate" ), c_light_red},
            {to_translation( "weariness description", "Weary" ), c_light_red },
            {to_translation( "weariness description", "Very" ), c_red },
            {to_translation( "weariness description", "Extreme" ), c_red }
        } };
    // We can have more than level 5, but we don't really care about it
    if( weariness >= weary_descriptions.size() ) {
        weariness = 5;
    }
    return weary_descriptions[weariness];
}

std::pair<std::string, nc_color> display::weary_malus_text_color( const Character &u )
{
    const float act_level = ccb::domains::character::instantaneous_activity_level( u );
    nc_color act_color;
    if( ccb::domains::character::exertion_adjusted_move_multiplier( u,  act_level ) < 1.0 ) {
        act_color = c_red;
    } else {
        act_color = c_light_gray;
    }
    return std::make_pair( display::activity_malus_str( u ), act_color );
}

std::string display::activity_level_str( float level )
{
    static const std::array<translation, 6> activity_descriptions { {
            to_translation( "activity description", "None" ),
            to_translation( "activity description", "Light" ),
            to_translation( "activity description", "Moderate" ),
            to_translation( "activity description", "Brisk" ),
            to_translation( "activity description", "Active" ),
            to_translation( "activity description", "Extreme" ),
        } };
    // Activity levels are 1, 2, 4, 6, 8, 10
    // So we can easily cut them in half and round down for an index
    int idx = std::floor( level / 2 );

    return activity_descriptions[idx].translated();
}

std::string display::activity_malus_str( const Character &u )
{
    const float act_level = ccb::domains::character::instantaneous_activity_level( u );
    const float exertion_mult = ccb::domains::character::exertion_adjusted_move_multiplier( u,  act_level ) ;
    const int malus_value = ( 1 / exertion_mult ) * 100 - 100;
    return string_format( "+%3d%%", malus_value );
}

std::pair<std::string, nc_color> display::activity_text_color( const Character &u )
{
    const float act_level = ccb::domains::character::instantaneous_activity_level( u );
    const std::string act_text = display::activity_level_str( act_level );

    nc_color act_color;
    if( ccb::domains::character::exertion_adjusted_move_multiplier( u,  act_level ) < 1.0 ) {
        act_color = c_red;
    } else {
        act_color = c_light_gray;
    }

    return std::make_pair( _( act_text ), act_color );
}

