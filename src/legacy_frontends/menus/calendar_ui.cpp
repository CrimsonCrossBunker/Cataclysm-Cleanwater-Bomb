#include "legacy_frontends/menus/calendar_ui.h"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/options.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/uilist.h"

namespace
{
time_point max_selectable_time_point()
{
    return calendar::turn_zero + time_duration::from_turns( std::numeric_limits<int>::max() / 2 );
}

int month_start( int month_index )
{
    static constexpr std::array<int, 13> days{ 0, 31, 61, 91, 122, 152, 182, 213,
            243, 273, 304, 334, 364 };
    return days[month_index];
}

int month_length_days( int month_index )
{
    return std::max( 1, month_start( month_index + 1 ) - month_start( month_index ) );
}

std::pair<int, int> civil_month_day( time_point date )
{
    const int day = to_days<int>( ( time_past_new_year( date ) + calendar::year_length() ) %
                                  calendar::year_length() );
    int month_index = 0;
    while( month_index < 11 && day >= month_start( month_index + 1 ) ) {
        ++month_index;
    }
    return { month_index, day - month_start( month_index ) + 1 };
}

time_point clamp_preserving_time_of_day( time_point candidate, time_point current,
        time_point min_value )
{
    const time_point effective_min = std::max( calendar::turn_zero, min_value );
    const time_point max_tp = max_selectable_time_point();
    if( candidate > max_tp ) {
        return max_tp;
    }
    if( candidate < effective_min ) {
        const time_point min_day_start = effective_min - time_past_midnight( effective_min );
        const time_point same_time = min_day_start + time_past_midnight( current );
        return same_time >= effective_min ? same_time : effective_min;
    }
    return candidate;
}

std::optional<int> prompt_int( int initial_value, const std::string &title )
{
    number_input_popup<int> query( 0, initial_value, title );
    const int result = query.query();
    if( query.cancelled() ) {
        return std::nullopt;
    }
    return result;
}

time_point apply_granularity_edit( time_point current, int selection, int step,
                                   time_point min_value, bool ignore_eternal_season )
{
    const bool civil = calendar_ui::uses_civil_months();
    switch( static_cast<calendar_ui::granularity>( selection ) ) {
        case calendar_ui::granularity::year: {
            const int cur = calendar::years_since_cataclysm( current ) + 1;
            if( step != 0 ) {
                return calendar_ui::set_year_value( current, cur, step, min_value );
            }
            const std::optional<int> val = prompt_int( cur, _( "Set year to?" ) );
            return val ? calendar_ui::set_year_value( current, *val, 0, min_value ) : current;
        }
        case calendar_ui::granularity::month: {
            const int cur = civil ? civil_month_day( current ).first + 1
                            : static_cast<int>( season_of_year( current, ignore_eternal_season ) ) + 1;
            if( step != 0 ) {
                return calendar_ui::set_month_or_season_value(
                           current, cur, step, min_value, ignore_eternal_season );
            }
            const std::string prompt = civil ? _( "Set month (1–12) to?" )
                                       : _( "Set season (1–4) to?" );
            const std::optional<int> val = prompt_int( cur, prompt );
            return val ? calendar_ui::set_month_or_season_value(
                       current, *val, 0, min_value, ignore_eternal_season ) : current;
        }
        case calendar_ui::granularity::day: {
            const int cur = civil ? civil_month_day( current ).second
                            : day_of_season<int>( current ) + 1;
            const int max_day = civil ? month_length_days( civil_month_day( current ).first )
                                : std::max( 1, to_days<int>( calendar::season_length() ) );
            if( step != 0 ) {
                return calendar_ui::set_day_value( current, cur, step, min_value );
            }
            const std::string prompt = civil ?
                                       string_format( _( "Set day of month (1–%d) to?" ), max_day ) :
                                       string_format( _( "Set day of season (1–%d) to?" ), max_day );
            const std::optional<int> val = prompt_int( cur, prompt );
            return val ? calendar_ui::set_day_value( current, *val, 0, min_value ) : current;
        }
        case calendar_ui::granularity::hour: {
            const int cur = hour_of_day<int>( current );
            if( step != 0 ) {
                return calendar_ui::set_hour_value( current, cur, step, min_value );
            }
            const std::optional<int> val = prompt_int( cur, _( "Set hour (0–23) to?" ) );
            return val ? calendar_ui::set_hour_value( current, *val, 0, min_value ) : current;
        }
        case calendar_ui::granularity::minute: {
            const int cur = minute_of_hour<int>( current );
            if( step != 0 ) {
                return calendar_ui::set_minute_value( current, cur, step, min_value );
            }
            const std::optional<int> val = prompt_int( cur, _( "Set minute (0–59) to?" ) );
            return val ? calendar_ui::set_minute_value( current, *val, 0, min_value ) : current;
        }
        case calendar_ui::granularity::turn: {
            const int cur = to_turns<int>( current - calendar::turn_zero );
            if( step != 0 ) {
                return calendar_ui::set_turn_value( current, cur, step, min_value );
            }
            const std::string prompt = string_format(
                                           _( "Set turn to?  (One day is %i turns)" ),
                                           to_turns<int>( 1_days ) );
            const std::optional<int> val = prompt_int( cur, prompt );
            return val ? calendar_ui::set_turn_value( current, *val, 0, min_value ) : current;
        }
        default:
            return current;
    }
}
} // namespace

bool calendar_ui::uses_civil_months()
{
    return get_option<bool>( "SHOW_MONTHS" ) && calendar::year_length() == 364_days;
}

time_point calendar_ui::clamp_time_point( time_point candidate, time_point min_value )
{
    const time_point effective_min = std::max( calendar::turn_zero, min_value );
    return std::clamp( candidate, effective_min, max_selectable_time_point() );
}

time_point calendar_ui::set_year_value( time_point current, int target_year_one_based, int step,
                                        time_point min_value )
{
    const int current_year = calendar::years_since_cataclysm( current ) + 1;
    const int new_year = step != 0 ? current_year + step : std::max( 1, target_year_one_based );
    const time_point candidate = current + ( new_year - current_year ) * calendar::year_length();
    return clamp_preserving_time_of_day( candidate, current, min_value );
}

time_point calendar_ui::set_month_or_season_value( time_point current, int target_one_based,
        int step, time_point min_value, bool ignore_eternal_season )
{
    if( !uses_civil_months() ) {
        const int cur_season = static_cast<int>( season_of_year( current, ignore_eternal_season ) );
        const int selected = step != 0 ? cur_season + 1 + step
                             : std::clamp( target_one_based, 1, 4 );
        const int delta_seasons = selected - ( cur_season + 1 );
        const time_point candidate = current + delta_seasons * calendar::season_length();
        return clamp_preserving_time_of_day( candidate, current, min_value );
    }
    const auto [month_index, day] = civil_month_day( current );
    const int selected = step != 0 ? month_index + 1 + step
                         : std::clamp( target_one_based, 1, 12 );
    const int target = ( selected + 11 ) % 12;
    const int limit = month_length_days( target );
    const int wrap_year = selected == 0 ? -364 : selected == 13 ? 364 : 0;
    const int delta = wrap_year + month_start( target ) - month_start( month_index ) +
                      std::min( day, limit ) - day;
    return clamp_preserving_time_of_day( current + delta * 1_days, current, min_value );
}

time_point calendar_ui::set_day_value( time_point current, int target_day_one_based, int step,
                                       time_point min_value )
{
    if( uses_civil_months() ) {
        const auto [month_index, day] = civil_month_day( current );
        const int max_day = month_length_days( month_index );
        const int new_day = step != 0 ? day + step : std::clamp( target_day_one_based, 1, max_day );
        return clamp_preserving_time_of_day( current + ( new_day - day ) * 1_days,
                                             current, min_value );
    }
    const int season_days = std::max( 1, to_days<int>( calendar::season_length() ) );
    const int current_day = day_of_season<int>( current ) + 1;
    const int new_day = step != 0 ? current_day + step
                        : std::clamp( target_day_one_based, 1, season_days );
    return clamp_preserving_time_of_day( current + ( new_day - current_day ) * 1_days,
                                         current, min_value );
}

time_point calendar_ui::set_hour_value( time_point current, int target_hour, int step,
                                        time_point min_value )
{
    const int current_hour = hour_of_day<int>( current );
    const int new_hour = step != 0 ? current_hour + step : std::clamp( target_hour, 0, 23 );
    return clamp_time_point( current + ( new_hour - current_hour ) * 1_hours, min_value );
}

time_point calendar_ui::set_minute_value( time_point current, int target_minute, int step,
        time_point min_value )
{
    const int current_minute = minute_of_hour<int>( current );
    const int new_minute = step != 0 ? current_minute + step : std::clamp( target_minute, 0, 59 );
    return clamp_time_point( current + ( new_minute - current_minute ) * 1_minutes, min_value );
}

time_point calendar_ui::set_turn_value( time_point current, int target_turn, int step,
                                        time_point min_value )
{
    const int new_turn = step != 0 ? to_turns<int>( current - calendar::turn_zero ) + step
                         : target_turn;
    return clamp_time_point( calendar::turn_zero + time_duration::from_turns( new_turn ), min_value );
}

time_point calendar_ui::select_time_point( time_point initial_value, std::string_view title,
        calendar_ui::granularity granularity_level, bool ignore_eternal_season,
        time_point min_value )
{
    const time_point effective_min = std::max( calendar::turn_zero, min_value );
    time_point return_value = clamp_time_point( initial_value, effective_min );
    uilist smenu;
    int iSel = smenu.ret;
    do {
        smenu.reset();
        smenu.title = title;
        smenu.text += string_format( _( "Old date: %1$s\nNew date: %2$s" ),
                                     colorize( to_string( initial_value, ignore_eternal_season ), c_light_red ),
                                     colorize( to_string( return_value, ignore_eternal_season ), c_light_cyan ) );
        if( effective_min > calendar::turn_zero ) {
            smenu.text += string_format( _( "\nEarliest allowed: %s" ),
                                         colorize( to_string( effective_min, ignore_eternal_season ), c_yellow ) );
        }
        smenu.desc_enabled = true;
        smenu.allow_additional = true;
        smenu.input_category = "CALENDAR_UI";
        smenu.additional_actions = {
            { "LEFT", to_translation( "Decrease value" ) },
            { "RIGHT", to_translation( "Increase value" ) },
            { "RESET", to_translation( "Reset value" ) }
        };
        smenu.footer_text += string_format( _( "Press <color_light_green>%s</color> to decrease value.\n" ),
                                            input_context( smenu.input_category ).get_desc( "LEFT" ) );
        smenu.footer_text += string_format( _( "Press <color_light_green>%s</color> to increase value.\n" ),
                                            input_context( smenu.input_category ).get_desc( "RIGHT" ) );
        smenu.footer_text += string_format( _( "Press <color_light_green>%s</color> to reset value.\n" ),
                                            input_context( smenu.input_category ).get_desc( "RESET" ) );
        smenu.footer_text += string_format(
                                 _( "Press <color_light_green>%s</color> when done selecting time point." ),
                                 input_context( smenu.input_category ).get_desc( "UILIST.QUIT" ) );

        smenu.addentry( static_cast<int>( calendar_ui::granularity::year ), true,
                        'y', "%s: %d", _( "year" ), calendar::years_since_cataclysm( return_value ) + 1 );
        if( uses_civil_months() ) {
            const auto [month_index, day] = civil_month_day( return_value );
            smenu.addentry( static_cast<int>( calendar_ui::granularity::month ), true,
                            'o', "%s: %s", _( "month" ), to_string( static_cast<month>( month_index ) ) );
            smenu.addentry( static_cast<int>( calendar_ui::granularity::day ), true,
                            'd', "%s: %d", _( "day" ), day );
        } else {
            smenu.addentry( static_cast<int>( calendar_ui::granularity::month ), true,
                            'o', "%s: %s", _( "season" ),
                            calendar::name_season( season_of_year( return_value, ignore_eternal_season ) ) );
            smenu.addentry( static_cast<int>( calendar_ui::granularity::day ), true,
                            'd', "%s: %d", _( "day" ), day_of_season<int>( return_value ) + 1 );
        }
        smenu.addentry( static_cast<int>( calendar_ui::granularity::hour ), true,
                        'h', "%s: %d", _( "hour" ), hour_of_day<int>( return_value ) );
        smenu.addentry( static_cast<int>( calendar_ui::granularity::minute ), true,
                        'm', "%s: %d", _( "minute" ), minute_of_hour<int>( return_value ) );
        smenu.addentry( static_cast<int>( calendar_ui::granularity::turn ), true,
                        't', "%s: %d", _( "turn" ), to_turns<int>( return_value - calendar::turn_zero ) );

        for( uilist_entry &entry : smenu.entries ) {
            if( entry.retval > static_cast<int>( granularity_level ) ) {
                entry.enabled = false;
            }
        }
        smenu.selected = iSel;
        smenu.query();

        if( smenu.ret >= 0 ) {
            return_value = apply_granularity_edit(
                               return_value, smenu.ret, 0, effective_min, ignore_eternal_season );
        } else if( smenu.ret == UILIST_ADDITIONAL ) {
            if( smenu.ret_act == "LEFT" ) {
                return_value = apply_granularity_edit(
                                   return_value, smenu.selected, -1, effective_min, ignore_eternal_season );
            } else if( smenu.ret_act == "RIGHT" ) {
                return_value = apply_granularity_edit(
                                   return_value, smenu.selected, 1, effective_min, ignore_eternal_season );
            } else if( smenu.ret_act == "RESET" ) {
                return_value = clamp_time_point( initial_value, effective_min );
            }
        }
        iSel = smenu.selected;
    } while( smenu.ret != UILIST_CANCEL );
    return return_value;
}
