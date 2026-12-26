#pragma once
#ifndef CATA_SRC_CALENDAR_UI_H
#define CATA_SRC_CALENDAR_UI_H

#include <string_view>

#include "domains/systems/calendar.h"

namespace calendar_ui
{

enum class granularity : int {
    year,
    month,
    day,
    hour,
    minute,
    turn,
    last,
};

bool uses_civil_months();
time_point clamp_time_point( time_point candidate,
                             time_point min_value = calendar::turn_zero );
time_point set_year_value( time_point current, int target_year_one_based, int step,
                           time_point min_value = calendar::turn_zero );
time_point set_month_or_season_value( time_point current, int target_one_based, int step,
                                      time_point min_value = calendar::turn_zero,
                                      bool ignore_eternal_season = false );
time_point set_day_value( time_point current, int target_day_one_based, int step,
                          time_point min_value = calendar::turn_zero );
time_point set_hour_value( time_point current, int target_hour, int step,
                           time_point min_value = calendar::turn_zero );
time_point set_minute_value( time_point current, int target_minute, int step,
                             time_point min_value = calendar::turn_zero );
time_point set_turn_value( time_point current, int target_turn, int step,
                           time_point min_value = calendar::turn_zero );

/**
 * Displays ui element that allows to select and return time point.
 * ignore_eternal_season edits absolute dates before the opening season is established.
 */
time_point select_time_point( time_point initial_value,
                              std::string_view title,
                              calendar_ui::granularity granularity_level = calendar_ui::granularity::turn,
                              bool ignore_eternal_season = false,
                              time_point min_value = calendar::turn_zero );
} // namespace calendar_ui

#endif // CATA_SRC_CALENDAR_UI_H
