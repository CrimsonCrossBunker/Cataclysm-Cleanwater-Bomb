#include "domains/character/player_session_state.h"

#include <cmath>
#include <iterator>
#include <list>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"

static const bionic_id bio_cloak( "bio_cloak" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stunned( "stunned" );
static const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

namespace ccb::domains::character
{

PlayerSessionState::daily_calories::daily_calories()
{
    activity_levels.emplace( NO_EXERCISE, 0 );
    activity_levels.emplace( LIGHT_EXERCISE, 0 );
    activity_levels.emplace( MODERATE_EXERCISE, 0 );
    activity_levels.emplace( BRISK_EXERCISE, 0 );
    activity_levels.emplace( ACTIVE_EXERCISE, 0 );
    activity_levels.emplace( EXTRA_EXERCISE, 0 );
    activity_levels.emplace( EXPLOSIVE_EXERCISE, 0 );
}

void PlayerSessionState::daily_calories::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "spent", spent );
    json.member( "gained", gained );
    json.member( "ingested", ingested );
    save_activity( json );
    json.end_object();
}

void PlayerSessionState::daily_calories::deserialize( const JsonObject &data )
{
    data.read( "spent", spent );
    data.read( "gained", gained );
    data.read( "ingested", ingested );
    if( data.has_member( "activity" ) ) {
        read_activity( data );
    }
}

void PlayerSessionState::daily_calories::save_activity( JsonOut &json ) const
{
    json.member( "activity" );
    json.start_array();
    for( const std::pair<const float, int> &level : activity_levels ) {
        if( level.second > 0 ) {
            json.start_array();
            json.write( level.first );
            json.write( level.second );
            json.end_array();
        }
    }
    json.end_array();
}

void PlayerSessionState::daily_calories::read_activity( const JsonObject &data )
{
    float temp_activity = 0.0f;
    bool is_current_activity = false;
    for( const JsonArray ja : data.get_array( "activity" ) ) {
        if( ja.has_float( 0 ) ) {
            temp_activity = ja.get_float( 0 );
            is_current_activity = true;
        } else if( ja.has_string( 0 ) ) {
            is_current_activity = false;
            const std::string &activity_name = ja.get_string( 0 );
            if( activity_name == "NO_EXERCISE" ) {
                temp_activity = NO_EXERCISE;
            } else if( activity_name == "LIGHT_EXERCISE" ) {
                temp_activity = LIGHT_EXERCISE;
            } else if( activity_name == "MODERATE_EXERCISE" ) {
                temp_activity = MODERATE_EXERCISE;
            } else if( activity_name == "BRISK_EXERCISE" ) {
                temp_activity = BRISK_EXERCISE;
            } else if( activity_name == "ACTIVE_EXERCISE" ) {
                temp_activity = ACTIVE_EXERCISE;
            } else if( activity_name == "EXTRA_EXERCISE" ) {
                temp_activity = EXTRA_EXERCISE;
            } else {
                temp_activity = NO_EXERCISE;
            }
        }
        const auto activity_itr = activity_levels.find( temp_activity );
        if( activity_itr != activity_levels.end() ) {
            activity_itr->second += ja.get_int( 1 );
        } else if( is_current_activity ) {
            activity_levels.emplace( temp_activity, ja.get_int( 1 ) );
        } else {
            activity_levels[NO_EXERCISE] += ja.get_int( 1 );
        }
    }
}

void add_ingested_kcal( Character &who, const int kcal )
{
    player_session( who ).calorie_diary.front().ingested += kcal;
}

std::string total_daily_calories_string( const Character &who )
{
    const std::string header_string =
        colorize( "       Minutes at each exercise level                  Calories per day",
                  c_white ) + "\n" +
        colorize( "  Day  Sleep None Light Moderate Brisk Active Extra Explosive    Gained  Spent  Total",
                  c_yellow ) + "\n";
    const std::string format_string =
        " %4d  %4d   %4d  %4d     %4d  %4d   %4d  %4d  %8d    %6d %6d";

    const float no_ex_thresh = ( SLEEP_EXERCISE + NO_EXERCISE ) / 2.0f;
    const float light_ex_thresh = ( NO_EXERCISE + LIGHT_EXERCISE ) / 2.0f;
    const float mod_ex_thresh = ( LIGHT_EXERCISE + MODERATE_EXERCISE ) / 2.0f;
    const float brisk_ex_thresh = ( MODERATE_EXERCISE + BRISK_EXERCISE ) / 2.0f;
    const float active_ex_thresh = ( BRISK_EXERCISE + ACTIVE_EXERCISE ) / 2.0f;
    const float extra_ex_thresh = ( ACTIVE_EXERCISE + EXTRA_EXERCISE ) / 2.0f;
    const float explosive_ex_thresh = ( EXTRA_EXERCISE + EXPLOSIVE_EXERCISE ) / 2.0f;

    std::string ret = header_string;
    const int today = day_of_season<int>( who.world(), calendar::now( who.world() ) ) + 1;
    int day_offset = 0;
    const PlayerSessionState *const ps = player_session_ptr( who );
    if( ps == nullptr ) {
        return ret;
    }
    for( const PlayerSessionState::daily_calories &day : ps->calorie_diary ) {
        int sleep_exercise = 0;
        int no_exercise = 0;
        int light_exercise = 0;
        int moderate_exercise = 0;
        int brisk_exercise = 0;
        int active_exercise = 0;
        int extra_exercise = 0;
        int explosive_exercise = 0;
        for( const std::pair<const float, int> &level : day.activity_levels ) {
            if( level.second > 0 ) {
                if( level.first < no_ex_thresh ) {
                    sleep_exercise += level.second;
                } else if( level.first < light_ex_thresh ) {
                    no_exercise += level.second;
                } else if( level.first < mod_ex_thresh ) {
                    light_exercise += level.second;
                } else if( level.first < brisk_ex_thresh ) {
                    moderate_exercise += level.second;
                } else if( level.first < active_ex_thresh ) {
                    brisk_exercise += level.second;
                } else if( level.first < extra_ex_thresh ) {
                    active_exercise += level.second;
                } else if( level.first < explosive_ex_thresh ) {
                    extra_exercise += level.second;
                } else {
                    explosive_exercise += level.second;
                }
            }
        }
        const std::string row_data = string_format( format_string, today + day_offset--,
                                     5 * sleep_exercise,
                                     5 * no_exercise,
                                     5 * light_exercise,
                                     5 * moderate_exercise,
                                     5 * brisk_exercise,
                                     5 * active_exercise,
                                     5 * extra_exercise,
                                     5 * explosive_exercise,
                                     day.gained, day.spent );
        if( day_offset % 2 == 0 ) {
            ret += colorize( row_data, c_white );
        } else {
            ret += colorize( row_data, c_light_gray );
        }

        const std::string total_kcals = string_format( " %6d", day.total() );
        if( day.total() > 4000 ) {
            ret += colorize( total_kcals, c_light_cyan );
        } else if( day.total() > 2000 ) {
            ret += colorize( total_kcals, c_cyan );
        } else if( day.total() > 250 ) {
            ret += colorize( total_kcals, c_light_blue );
        } else if( day.total() < -4000 ) {
            ret += colorize( total_kcals, c_pink );
        } else if( day.total() < -2000 ) {
            ret += colorize( total_kcals, c_red );
        } else if( day.total() < -250 ) {
            ret += colorize( total_kcals, c_light_red );
        } else {
            ret += colorize( total_kcals, c_light_gray );
        }
        ret += "\n";
    }
    return ret;
}

} // namespace ccb::domains::character

nc_color Character::basic_symbol_color() const
{
    const bool in_shell = has_active_mutation( trait_SHELL2 ) ||
                          has_active_mutation( trait_SHELL3 );
    if( has_effect( effect_onfire ) ) {
        return c_red;
    }
    if( has_effect( effect_stunned ) ) {
        return c_light_blue;
    }
    if( has_effect( effect_psi_stunned ) ) {
        return c_light_blue;
    }
    if( has_effect( effect_boomered ) ) {
        return c_pink;
    }
    if( in_shell ) {
        return c_magenta;
    }
    if( underwater ) {
        return c_blue;
    }
    if( ccb::domains::character::has_active_bionic( *this, bio_cloak ) ||
        ccb::domains::character::is_wearing_active_optcloak( *this ) || has_trait( trait_DEBUG_CLOAK ) ) {
        return c_dark_gray;
    }
    return body_state_.move_mode->symbol_color();
}

void Character::update_cardio_acc()
{
    const auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return;
    }
    const int bmr = ccb::domains::character::get_bmr( *this );
    if( bmr == 0 ) {
        ccb::domains::character::set_cardio_acc( *this,
                clamp( ccb::domains::character::get_cardio_acc( *this ),
                       ccb::domains::character::get_cardio_acc_base( *this ),
                       ccb::domains::character::get_cardio_acc_base( *this ) * 3 ) );
        return;
    }
    const int last_24h_kcal = ps->calorie_diary.front().spent;
    const int cardio_goal = ( last_24h_kcal * ccb::domains::character::get_cardio_acc_base( *this ) ) /
                            bmr;
    const int cardio_accum = ccb::domains::character::get_cardio_acc( *this );
    int adjustment = 0;
    if( cardio_accum > cardio_goal ) {
        adjustment = -std::sqrt( cardio_accum - cardio_goal );
    } else if( cardio_goal > cardio_accum ) {
        adjustment = std::sqrt( cardio_goal - cardio_accum );
    }
    ccb::domains::character::set_cardio_acc( *this, clamp( cardio_accum + adjustment,
            ccb::domains::character::get_cardio_acc_base( *this ),
            ccb::domains::character::get_cardio_acc_base( *this ) * 3 ) );
}

void Character::advance_daily_calories()
{
    auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return;
    }
    ps->calorie_diary.emplace_front();
    if( ps->calorie_diary.size() > 30 ) {
        ps->calorie_diary.pop_back();
    }
}

int Character::get_daily_spent_kcal( const bool yesterday ) const
{
    const auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return 0;
    }
    if( yesterday ) {
        if( ps->calorie_diary.size() < 2 ) {
            return 0;
        }
        auto it = ps->calorie_diary.begin();
        ++it;
        return it->spent;
    }
    return ps->calorie_diary.front().spent;
}

int Character::get_daily_ingested_kcal( const bool yesterday ) const
{
    const auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return 0;
    }
    if( yesterday ) {
        if( ps->calorie_diary.size() < 2 ) {
            return 0;
        }
        auto it = ps->calorie_diary.begin();
        ++it;
        return it->ingested;
    }
    return ps->calorie_diary.front().ingested;
}

void Character::add_spent_calories( const int cal )
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->calorie_diary.front().spent += cal;
    }
}

void Character::add_gained_calories( const int cal )
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->calorie_diary.front().gained += cal;
    }
}

int Character::get_daily_calories( const unsigned days_ago, std::string const &type ) const
{
    const auto *const ps = mind_.player_session_ptr();
    if( ps == nullptr ) {
        return 0;
    }
    auto iterator = ps->calorie_diary.begin();
    if( days_ago >= ps->calorie_diary.size() ) {
        debugmsg(
            "trying to access calorie diary from %d days ago, but the diary only contains %d days",
            days_ago, ps->calorie_diary.size() );
        return 0;
    }
    std::advance( iterator, days_ago );

    int result{};
    if( type == "spent" ) {
        result = iterator->spent;
    } else if( type == "gained" ) {
        result = iterator->gained;
    } else if( type == "ingested" ) {
        result = iterator->ingested;
    } else if( type == "total" ) {
        result = iterator->total();
    }
    return result;
}

bool Character::has_calorie_diary() const
{
    return mind_.player_session != nullptr;
}

void Character::log_activity_level( const float level )
{
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->calorie_diary.front().activity_levels[level]++;
    }
}

void Character::invalidate_mood_face_cache() const
{
    if( mind_.player_session != nullptr ) {
        ccb::domains::character::character_mood_face( *this, true );
    }
}
