#include <array>
#include "legacy_frontends/legacy_world_globals.h"
#include <functional>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "legacy_frontends/menus/calendar_ui.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/systems/options.h"
#include "options_helpers.h"
#include "domains/systems/string_formatter.h"

TEST_CASE( "time_duration_to_string", "[calendar]" )
{
    calendar::set_season_length( 91 );
    CHECK( to_string( 10_seconds ) == "10 seconds" );
    CHECK( to_string( 60_seconds ) == "1 minute" );
    CHECK( to_string( 70_seconds ) == "1 minute and 10 seconds" );
    CHECK( to_string( 60_minutes ) == "1 hour" );
    CHECK( to_string( 70_minutes ) == "1 hour and 10 minutes" );
    CHECK( to_string( 24_hours ) == "1 day" );
    CHECK( to_string( 24_hours + 1_seconds ) == "1 day and 1 second" );
    CHECK( to_string( 25_hours ) == "1 day and 1 hour" );
    CHECK( to_string( 25_hours + 1_seconds ) == "1 day and 1 hour" );
    CHECK( to_string( 7_days ) == "1 week" );
    CHECK( to_string( 8_days ) == "1 week and 1 day" );
    CHECK( to_string( 91_days ) == "1 season" );
    CHECK( to_string( 92_days ) == "1 season and 1 day" );
    CHECK( to_string( 99_days ) == "1 season and 1 week" );
    CHECK( to_string( 364_days ) == "1 year" );
    CHECK( to_string( 365_days ) == "1 year and 1 day" );
    CHECK( to_string( 465_days ) == "1 year and 1 season" );
    CHECK( to_string( 3650_days ) == "10 years and 1 week" );
}

TEST_CASE( "time_duration_to_string_eternal_season", "[calendar]" )
{
    calendar::set_season_length( 91 );
    calendar::set_eternal_season( true );
    CHECK( to_string( 7_days ) == "1 week" );
    CHECK( to_string( 8_days ) == "1 week and 1 day" );
    CHECK( to_string( 91_days ) == "13 weeks" );
    CHECK( to_string( 92_days ) == "13 weeks and 1 day" );
    CHECK( to_string( 99_days ) == "14 weeks and 1 day" );
    CHECK( to_string( 364_days ) == "52 weeks" );
    CHECK( to_string( 365_days ) == "52 weeks and 1 day" );
    CHECK( to_string( 465_days ) == "66 weeks and 3 days" );
    CHECK( to_string( 3650_days ) == "521 weeks and 3 days" );
    calendar::set_eternal_season( false );
    REQUIRE( calendar::season_from_default_ratio() == Approx( 1.0f ) );
}

TEST_CASE( "opening_dates_ignore_eternal_season", "[calendar]" )
{
    const bool was_eternal = calendar::eternal_season();
    const int old_length = to_days<int>( calendar::season_length() );
    on_out_of_scope restore_calendar( [was_eternal, old_length]() {
        calendar::set_eternal_season( was_eternal );
        calendar::set_season_length( old_length );
    } );
    restore_on_out_of_scope restore_initial_season( calendar::initial_season );
    const int length = GENERATE( 91, 73 );
    const season_type initial = GENERATE( SPRING, SUMMER, AUTUMN, WINTER );
    const bool show_months = GENERATE( false, true );
    override_option months( "SHOW_MONTHS", show_months ? "true" : "false" );
    calendar::set_season_length( length );
    calendar::initial_season = initial;

    const std::array<season_type, 4> seasons = {{ SPRING, SUMMER, AUTUMN, WINTER }};
    for( const season_type selected : seasons ) {
        CAPTURE( length, initial, show_months, selected );
        const time_point date = calendar::turn_zero + calendar::season_length() * selected +
                                10_days + 8_hours;
        calendar::set_eternal_season( false );
        const std::string expected_preview = to_string( date );
        calendar::set_eternal_season( true );

        CHECK( season_of_year( date ) == initial );
        CHECK( season_of_year( date, true ) == selected );
        CHECK( to_string( date, true ) == expected_preview );
        // A date preview must not change the world's lock or its opening season.
        CHECK( calendar::eternal_season() );
        CHECK( calendar::initial_season == initial );
        CHECK( season_of_year( date ) == initial );

        // At game start the chosen date establishes the lock, even if the UI
        // has just queried this exact timestamp with the previous initial season.
        calendar::initial_season = selected;
        CHECK( season_of_year( date ) == selected );
        CHECK( season_of_year( date + calendar::season_length() ) == selected );
        calendar::initial_season = initial;
    }
}

TEST_CASE( "months_and_days_over_time", "[calendar]" )
{
    std::vector<std::pair<month, int>> date;
    date.reserve( 364 );
    for( int i = 0; i < 12; ++i ) {
        for( int j = 0; j < ( ( i % 3 == 0 ) ? 31 : 30 ); ++j ) {
            date.emplace_back( static_cast<month>( i ), j + 1 );
        }
    }
    std::array<weekdays, 7> days;
    for( int i = 0; i < 7; ++i ) {
        days[i] = static_cast<weekdays>( i );
    }

    // jan, feb, first 19 days of mar
    size_t date_idx = 31 + 30 + 20;
    std::pair<month, int> month_day = month_and_day( calendar::turn_zero );
    REQUIRE( month_day.first == month::MARCH );
    REQUIRE( month_day.second == 21 );
    CAPTURE( month_and_day( calendar::start_of_game ).first );
    CAPTURE( month_and_day( calendar::start_of_game ).second );
    REQUIRE( date[date_idx] == month_and_day( calendar::start_of_game ) );

    // game starts on a thursday
    restore_on_out_of_scope restore_game_start( calendar::start_of_game );
    calendar::start_of_game = calendar::turn_zero;
    size_t day_idx = static_cast<size_t>( weekdays::THURSDAY );
    REQUIRE( day_of_week( calendar::start_of_game ) == days[day_idx] );

    time_point turn = calendar::turn_zero;
    int years_since_cataclysm = 0;
    // ensure it's correct for the next ten years
    for( int i = 0; i <= 364 * 10; ++i ) {
        date_idx = ( date_idx + 1 ) % date.size();
        day_idx = ( day_idx + 1 ) % days.size();
        turn += 1_days;

        std::pair<month, int> month_day = month_and_day( turn );
        weekdays day = day_of_week( turn );
        INFO( string_format( "Month %d, day %d (weekday %d)", month_day.first, month_day.second, day ) );
        INFO( string_format( "expect month %d day %d (weekday %d)", date[date_idx].first,
                             date[date_idx].second, days[day_idx] ) );

        REQUIRE( month_day == date[date_idx] );
        REQUIRE( day == days[day_idx] );

        if( month_day == std::make_pair( month::JANUARY, 1 ) ) {
            years_since_cataclysm += 1;
        }
        CHECK( years_since_cataclysm == calendar::years_since_cataclysm( turn ) );
    }
    CHECK( calendar::years_since_cataclysm( turn ) == 10 );
}

TEST_CASE( "seasons_over_time", "[calendar]" )
{
    regional_climate::set_calendar_location( std::nullopt );
    int season_length_days = GENERATE( 91, 73 );
    on_out_of_scope restore_season_length( []() {
        calendar::set_season_length( 91 );
    } );
    CAPTURE( season_length_days );
    calendar::set_season_length( season_length_days );
    // to match the other test
    restore_on_out_of_scope restore_game_start( calendar::start_of_game );
    calendar::start_of_game = calendar::turn_zero;

    time_point turn = calendar::turn_zero;

    REQUIRE( day_of_season<int>( turn ) == 0 );
    REQUIRE( season_of_year( turn ) == SPRING );

    int years_since_cataclysm = 0;
    // next ten years
    for( int i = 0; i <= season_length_days * 4 * 10; ++i ) {
        turn += 1_days;
        int day = day_of_season<int>( turn );
        season_type season = season_of_year( turn );

        INFO( string_format( "%s %d", calendar::name_season( season ), day ) );
        REQUIRE( day == to_days<int>( turn - calendar::turn_zero ) % season_length_days );
        REQUIRE( season == static_cast<season_type>( ( to_days<int>( turn - calendar::turn_zero ) /
                 season_length_days ) % 4 ) );

        if( season == WINTER && day == season_length_days - to_days<int>( calendar::turn_zero_offset() ) ) {
            years_since_cataclysm += 1;
        }
        INFO( string_format( "year offset: %s", to_string( calendar::turn_zero_offset() ) ) );
        CHECK( years_since_cataclysm == calendar::years_since_cataclysm( turn ) );
    }
    CHECK( calendar::years_since_cataclysm( turn ) == 10 );
}

TEST_CASE( "time_point_to_string", "[calendar]" )
{
    regional_climate::set_calendar_location( std::nullopt );
    REQUIRE( calendar::year_length() == 364_days );
    REQUIRE( get_option<bool>( "SHOW_MONTHS" ) );

    CHECK( to_string( calendar::turn_zero + 7_days ) == "Year 1, Mar 28 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 9_days ) == "Year 1, Mar 30 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 10_days ) == "Year 1, Apr 1 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 30_days + 4_days ) == "Year 1, Apr 25 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days ) == "Year 1, Jun 21 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days + 30_days ) == "Year 1, Jul 21 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days * 2 + 27_days ) == "Year 1, Oct 18 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days * 3 ) == "Year 1, Dec 21 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days - calendar::turn_zero_offset() - 1_days ) ==
           "Year 1, Dec 30 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days - calendar::turn_zero_offset() ) ==
           "Year 2, Jan 1 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days ) == "Year 2, Mar 21 12:00:00AM" );

    on_out_of_scope restore_show_months( []() {
        get_options().get_option( "SHOW_MONTHS" ).setValue( "true" );
    } );
    get_options().get_option( "SHOW_MONTHS" ).setValue( "false" );
    REQUIRE_FALSE( get_option<bool>( "SHOW_MONTHS" ) );

    CHECK( to_string( calendar::turn_zero + 7_days ) == "Year 1, Spring, day 8 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 11_days ) == "Year 1, Spring, day 12 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 12_days ) == "Year 1, Spring, day 13 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 31_days + 4_days ) == "Year 1, Spring, day 36 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days ) == "Year 1, Summer, day 1 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days + 30_days ) ==
           "Year 1, Summer, day 31 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days * 2 + 27_days ) ==
           "Year 1, Autumn, day 28 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 91_days * 3 ) == "Year 1, Winter, day 1 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days - calendar::turn_zero_offset() - 1_days ) ==
           "Year 1, Winter, day 10 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days - calendar::turn_zero_offset() ) ==
           "Year 2, Winter, day 11 12:00:00AM" );
    CHECK( to_string( calendar::turn_zero + 364_days ) == "Year 2, Spring, day 1 12:00:00AM" );
}

TEST_CASE( "calendar_ui_day_hour_and_min_bound_behavior", "[calendar]" )
{
    regional_climate::set_calendar_location( std::nullopt );
    const int old_length = to_days<int>( calendar::season_length() );
    on_out_of_scope restore_season_length( [old_length]() {
        calendar::set_season_length( old_length );
    } );
    calendar::set_season_length( 91 );
    override_option months_on( "SHOW_MONTHS", "true" );
    REQUIRE( calendar_ui::uses_civil_months() );

    // In the 364-day calendar, March has 30 days and Year 1 cannot go before turn_zero (Mar 21).
    const time_point march_21 = calendar::turn_zero + 8_hours;
    for( int day = 1; day <= 30; ++day ) {
        const time_point picked = calendar_ui::set_day_value( march_21, day, 0 );
        const auto [m, d] = month_and_day( picked );
        CHECK( m == month::MARCH );
        CHECK( d == ( day < 21 ? 21 : day ) );
        CHECK( hour_of_day<int>( picked ) == 8 );
    }
    // April has 31 days and lies entirely after turn_zero; every day keeps exact day and hour.
    const time_point april_15 = calendar::turn_zero + 24_days + 8_hours;
    REQUIRE( month_and_day( april_15 ) == std::make_pair( month::APRIL, 15 ) );
    for( int day = 1; day <= 31; ++day ) {
        const time_point picked = calendar_ui::set_day_value( april_15, day, 0 );
        const auto [m, d] = month_and_day( picked );
        CHECK( m == month::APRIL );
        CHECK( d == day );
        CHECK( hour_of_day<int>( picked ) == 8 );
    }
    for( int hour = 0; hour <= 23; ++hour ) {
        const time_point picked = calendar_ui::set_hour_value( march_21, hour, 0 );
        CHECK( month_and_day( picked ) == std::make_pair( month::MARCH, 21 ) );
        CHECK( hour_of_day<int>( picked ) == hour );
    }

    // Direct hour input clamps to [0, 23]; stepping wraps across days.
    const time_point late_day = calendar::turn_zero + 15_days + 23_hours;
    const time_point clamped_hr = calendar_ui::set_hour_value( late_day, 24, 0 );
    CHECK( month_and_day( clamped_hr ) == month_and_day( late_day ) );
    CHECK( hour_of_day<int>( clamped_hr ) == 23 );
    const time_point wrapped_hr = calendar_ui::set_hour_value( late_day, 23, 1 );
    CHECK( wrapped_hr == late_day + 1_hours );
    CHECK( hour_of_day<int>( wrapped_hr ) == 0 );

    // Clamping against min_value preserves hour when still >= min_value, and never goes below.
    const time_point min_tp = calendar::turn_zero + 10_days + 6_hours;
    const time_point later_day = calendar::turn_zero + 20_days + 14_hours;
    const time_point clamped_day = calendar_ui::set_day_value( later_day, 1, 0, min_tp );
    CHECK( clamped_day >= min_tp );
    CHECK( hour_of_day<int>( clamped_day ) == 14 );
    const time_point early_hour_day = calendar::turn_zero + 20_days + 2_hours;
    CHECK( calendar_ui::set_day_value( early_hour_day, 1, 0, min_tp ) == min_tp );
}

TEST_CASE( "calendar_ui_season_mode_non_91_day_length", "[calendar]" )
{
    regional_climate::set_calendar_location( std::nullopt );
    const int old_length = to_days<int>( calendar::season_length() );
    on_out_of_scope restore_season_length( [old_length]() {
        calendar::set_season_length( old_length );
    } );
    calendar::set_season_length( 14 );
    REQUIRE_FALSE( calendar_ui::uses_civil_months() );

    const time_point start = calendar::turn_zero + 5_days + 10_hours;
    const time_point day_14 = calendar_ui::set_day_value( start, 14, 0 );
    CHECK( season_of_year( day_14 ) == SPRING );
    CHECK( day_of_season<int>( day_14 ) + 1 == 14 );
    CHECK( hour_of_day<int>( day_14 ) == 10 );

    // Clamping day to season_length (14) and editing hour must never jump the day.
    CHECK( day_of_season<int>( calendar_ui::set_day_value( start, 30, 0 ) ) + 1 == 14 );
    for( int hour = 0; hour <= 23; ++hour ) {
        const time_point h_tp = calendar_ui::set_hour_value( day_14, hour, 0 );
        CHECK( day_of_season<int>( h_tp ) + 1 == 14 );
        CHECK( hour_of_day<int>( h_tp ) == hour );
    }

    const time_point summer = calendar_ui::set_month_or_season_value( day_14, 2, 0 );
    CHECK( season_of_year( summer ) == SUMMER );
    CHECK( day_of_season<int>( summer ) + 1 == 14 );
    CHECK( hour_of_day<int>( summer ) == 10 );
}
