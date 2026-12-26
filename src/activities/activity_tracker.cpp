#include "activities/activity_tracker.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"

#include "sim/world/world_runtime.h"
int activity_tracker::weariness() const
{
    if( intake > tracker ) {
        return tracker / 2000;
    }
    return ( tracker - intake * 0.5 ) / 1000;
}

// Called every 5 minutes, when activity level is logged
void activity_tracker::try_reduce_weariness( int bmr, float sleepiness_mod,
        float sleepiness_regen_mod, const time_point &now,
        const ccb::sim::WorldRuntime *world )
{
    const float recovery_mult = options_manager::get_option<float>(
                                    world != nullptr ? world->options() : nullptr,
                                    "WEARY_RECOVERY_MULT" );
    // As sleepiness_mod approaches zero, low_activity_ticks and reduction approach infinity which in turn make tracker approach - infinity before being capped at 0.
    // Cap at effective 99% sleepiness mod reduction since mod interactions can reduce sleepiness gain to 0
    if( sleepiness_mod <= 0.0f ) {
        sleepiness_mod = 0.01f;
    }
    if( average_activity( now ) < LIGHT_EXERCISE ) {
        // cata_assert( sleepiness_mod > 0.0f );
        low_activity_ticks += std::min( 1.0f,
                                        ( ( LIGHT_EXERCISE - average_activity( now ) ) / ( LIGHT_EXERCISE - NO_EXERCISE ) ) ) /
                              sleepiness_mod;
        // Recover (by default) twice as fast while sleeping
        if( average_activity( now ) < NO_EXERCISE ) {
            low_activity_ticks += ( ( NO_EXERCISE - average_activity( now ) ) / ( NO_EXERCISE -
                                    SLEEP_EXERCISE ) ) *
                                  sleepiness_regen_mod;
        }
    }

    const int bmr_cal = bmr * 1000;

    if( low_activity_ticks >= 1.0f ) {
        int reduction = tracker;
        // 1/120 of whichever's bigger
        if( bmr_cal > reduction ) {
            reduction = std::floor( bmr_cal * recovery_mult * low_activity_ticks / 6.0f );
        } else {
            reduction = std::ceil( reduction * recovery_mult * low_activity_ticks / 6.0f );
        }
        low_activity_ticks = 0.0f;

        tracker -= std::max( reduction, 1 );
    }

    // If happens to be no reduction, character is not (as) hypoglycemic
    intake = static_cast<int>( intake * std::pow( 1 - recovery_mult, ( 1.0f / 12.0f ) ) );

    // Normalize values, make sure we stay above 0
    intake = std::max( intake, 0 );
    tracker = std::max( tracker, 0 );
    low_activity_ticks = std::max( low_activity_ticks, 0.0f );
}

void activity_tracker::weary_clear()
{
    tracker = 0;
    intake = 0;
    low_activity_ticks = 0.0f;
}

int activity_tracker::debug_get_tracker() const
{
    return tracker;
}

void activity_tracker::debug_set_tracker( int new_tracker )
{
    tracker = new_tracker;
}

void activity_tracker::set_intake( int ncal )
{
    intake = ncal;
}

std::string activity_tracker::debug_weary_info() const
{
    return string_format( "Intake: %.1f Tracker: %.1f", intake / 1000.0f, tracker / 1000.0f );
}

void activity_tracker::calorie_adjust( int ncal )
{
    if( ncal > 0 ) {
        intake += ncal;
    } else {
        // ncal is negative, we need positive
        tracker -= ncal;
    }
}

float activity_tracker::activity( const time_point &now, bool sleeping ) const
{
    if( current_turn == now ) {
        return current_activity;
    } else if( sleeping ) {
        return SLEEP_EXERCISE;
    } else {
        return NO_EXERCISE;
    }
}

float activity_tracker::average_activity( const time_point &now ) const
{
    if( activity_reset && current_turn != now ) {
        return previous_activity / num_events;
    }
    return ( accumulated_activity + current_activity ) / num_events;
}

float activity_tracker::instantaneous_activity_level( const time_point &now ) const
{
    if( current_turn == now ) {
        return current_activity;
    }
    return previous_turn_activity;
}

// The idea here is the character is going about their business logging activities,
// and log_activity() handles sorting them out, it records the largest magnitude for a given turn,
// and then rolls the previous turn's value into the accumulator once a new activity is logged.
// After a reset, we have to pretend the previous values weren't logged.
void activity_tracker::log_activity( const time_point &now, float new_level )
{
    current_activity = std::max( current_activity, new_level );
    current_turn = now;
}

void activity_tracker::new_turn( const time_point &now, bool sleeping )
{
    // CTLG #26 (9f81b471d, fairyarmadillo) & #2759 (4a6bb05c, b280bd73, aattss), CC-BY-SA-3.0:
    // high-impact effort produces fatigue beyond its calorie cost.
    // These are millicalories of additional weariness settled once per active turn.
    float fatigue_per_level = 0.0f;
    if( current_activity > EXTRA_EXERCISE ) {
        fatigue_per_level = 120.0f;
    } else if( current_activity > ACTIVE_EXERCISE ) {
        fatigue_per_level = 50.0f;
    } else if( current_activity > BRISK_EXERCISE ) {
        fatigue_per_level = 25.0f;
    } else if( current_activity > MODERATE_EXERCISE ) {
        fatigue_per_level = 12.5f;
    }
    tracker += std::lround( current_activity * fatigue_per_level );
    float base_activity_level = sleeping ? SLEEP_EXERCISE : NO_EXERCISE;

    if( activity_reset ) {
        activity_reset = false;
        previous_turn_activity = current_activity;
        current_activity = base_activity_level;
        accumulated_activity = 0.0f;
        num_events = 1;
    } else {
        // This is for the last turn that had activity logged.
        accumulated_activity += current_activity;
        // Then handle the interventing turns that had no activity logged.
        int num_turns = to_turns<int>( now - current_turn );
        if( num_turns > 1 ) {
            accumulated_activity += ( num_turns - 1 ) * std::min( NO_EXERCISE, current_activity );
            num_events += num_turns - 1;
        }
        previous_turn_activity = current_activity;
        current_activity = base_activity_level;
        num_events++;
    }
}

void activity_tracker::reset_activity_level()
{
    previous_activity = accumulated_activity;
    activity_reset = true;
}

std::string activity_tracker::activity_level_str() const
{
    for( const std::pair<const float, std::string> &member : activity_levels_str_map ) {
        if( current_activity <= member.first ) {
            return member.second;
        }
    }
    return ( --activity_levels_str_map.end() )->second;
}
