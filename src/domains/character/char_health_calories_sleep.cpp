
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_tracker.h"
#include "addiction.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "lua_platform_hooks.h"
#include "character_attire.h"
#include "character_action_guard.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "disease.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field_type.h"
#include "flag.h"
#include "fungal_effects.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sleep.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "weighted_list.h"
#include "wound.h"


static const json_character_flag json_flag_NO_THIRST( "NO_THIRST" );

int Character::get_lifestyle() const
{
    // gets your health_tally variable + the factor of your bmi on your healthiness.

    // being over or underweight makes your "effective healthiness" lower.
    // for example, you have a lifestyle of 0 and a bmi_fat of 15 (border between obese and very obese)
    // 0 - 25 - 0 = -25. So your "effective lifestyle" is -25 (feel a little cruddy)
    // ex2 you have a lifestyle of 50 and a bmi_fat of 15 because you get exercise and eat well
    // 50 - 25 - 0 = 25. So your "effective lifestyle" is 25 (feel decent despite being obese)
    // ex3 you have a lifestyle of -50 and a bmi_fat of 15 because you eat candy and don't exercise
    // -50 - 25 - 0 = -75. So your "effective lifestyle" is -75 (you'd feel crappy normally but because of your weight you feel worse)

    const float bmi = get_bmi_fat();
    int over_factor = std::round( std::max( 0.0f,
                                            5 * ( bmi - character_weight_category::obese ) ) );
    int under_factor = std::round( std::max( 0.0f,
        50 * ( character_weight_category::normal - bmi ) ) );
    return std::max( metabolism_.lifestyle - ( over_factor + under_factor ), -200 );
}

int Character::get_daily_health() const
{
    return metabolism_.daily_health;
}

int Character::get_health_tally() const
{
    return metabolism_.health_tally;
}

void Character::set_lifestyle( int nhealthy )
{
    metabolism_.lifestyle = nhealthy;
}
void Character::mod_livestyle( int nhealthy )
{
    metabolism_.lifestyle += enchantment_cache->modify_value( enchant_vals::mod::HEALTHY_RATE, nhealthy );
    // Clamp lifestyle between [-200, 200]
    metabolism_.lifestyle = std::max( metabolism_.lifestyle, -200 );
    metabolism_.lifestyle = std::min( metabolism_.lifestyle, 200 );
}
void Character::set_daily_health( int nhealthy_mod )
{
    metabolism_.daily_health = nhealthy_mod;
}
void Character::mod_daily_health( int nhealthy_mod, int cap )
{
    // TODO: This really should be a full morale-like system, with per-effect caps
    //       and durations.  This version prevents any single effect from exceeding its
    //       intended ceiling, but multiple effects will overlap instead of adding.

    // Cap indicates how far the mod is allowed to shift in this direction.
    // It can have a different sign to the mod, e.g. for items that treat
    // extremely low health, but can't make you healthy.
    if( nhealthy_mod == 0 || cap == 0 ) {
        return;
    }
    int low_cap;
    int high_cap;
    if( nhealthy_mod < 0 ) {
        low_cap = cap;
        high_cap = 200;
    } else {
        low_cap = -200;
        high_cap = cap;
    }

    // If we're already out-of-bounds, we don't need to do anything.
    if( ( metabolism_.daily_health <= low_cap && nhealthy_mod < 0 ) ||
        ( metabolism_.daily_health >= high_cap && nhealthy_mod > 0 ) ) {
        return;
    }

    metabolism_.daily_health += nhealthy_mod;

    // Since we already bailed out if we were out-of-bounds, we can
    // just clamp to the boundaries here.
    metabolism_.daily_health = std::min( metabolism_.daily_health, high_cap );
    metabolism_.daily_health = std::max( metabolism_.daily_health, low_cap );
}

void Character::mod_health_tally( int mod )
{
    metabolism_.health_tally += mod;
}

int Character::get_stored_kcal() const
{
    return metabolism_.stored_calories / 1000;
}

int Character::kcal_speed_penalty() const
{
    if( !needs_food() ) {
        return 0;
    }
    static const std::vector<std::pair<float, float>> starv_thresholds = { {
            std::make_pair( 0.0f, -90.0f ),
            std::make_pair( character_weight_category::emaciated, -50.0f ),
            std::make_pair( character_weight_category::underweight, -25.0f ),
            std::make_pair( character_weight_category::normal, 0.0f )
        }
    };
    if( get_kcal_percent() > 0.95f ) {
        return 0;
    } else {
        return std::round( multi_lerp( starv_thresholds, get_bmi_fat() ) );
    }
}

std::string Character::debug_weary_info() const
{
    int amt = metabolism_.activity_history.weariness();
    std::string max_act = activity_level_str( maximum_exertion_level() );
    float move_mult = exertion_adjusted_move_multiplier( EXTRA_EXERCISE );

    int bmr = base_bmr();
    std::string weary_internals = metabolism_.activity_history.debug_weary_info();
    int cardio_mult = get_cardiofit();
    int thresh = weary_threshold();
    int current = weariness_level();
    int morale = get_morale_level();
    int weight = units::to_gram<int>( bodyweight() );
    float bmi = get_bmi();

    return string_format( "Weariness: %d Max Full Exert: %s Mult: %g\n BMR: %d CARDIO FITNESS: %d\n %s Thresh: %d At: %d\n Kcal: %d/%d Sleepiness: %d Morale: %d Wgt: %d (BMI %.1f)",
                          amt, max_act, move_mult, bmr, cardio_mult, weary_internals, thresh, current,
                          get_stored_kcal(), get_healthy_kcal(), metabolism_.sleepiness, morale, weight, bmi );
}

void Character::mod_stored_kcal( int nkcal, const bool ignore_weariness )
{
    if( needs_food() ) {
        mod_stored_calories( nkcal * 1000, ignore_weariness );
    }
}

void Character::mod_stored_calories( int ncal, const bool ignore_weariness )
{
    int nkcal = ncal / 1000;
    if( nkcal > 0 ) {
        add_gained_calories( nkcal );
    } else {
        add_spent_calories( -nkcal );
    }

    if( !ignore_weariness ) {
        metabolism_.activity_history.calorie_adjust( ncal );
    }
    if( ncal < 0 || std::numeric_limits<int>::max() - ncal > metabolism_.stored_calories ) {
        set_stored_calories( metabolism_.stored_calories + ncal );
    }
}

void Character::set_stored_kcal( int kcal )
{
    set_stored_calories( kcal * 1000 );
}

void Character::set_stored_calories( int cal )
{
    if( metabolism_.stored_calories != cal ) {
        int cached_bmi = std::floor( get_bmi_fat() );
        metabolism_.stored_calories = cal;

        //some mutant change their max_hp according to their bmi
        recalc_hp();
        //need to check obesity penalties when this happens if BMI changed
        if( std::floor( get_bmi_fat() ) != cached_bmi ) {
            calc_encumbrance();
        }
    }
}

int Character::get_healthy_kcal() const
{
    float healthy_weight = get_cached_organic_size() * 5.0f * std::pow( height() / 100.0f, 2 );
    return std::floor( KCAL_PER_KG * healthy_weight );
}

float Character::get_kcal_percent() const
{
    return static_cast<float>( get_stored_kcal() ) / static_cast<float>( get_healthy_kcal() );
}

int Character::get_hunger() const
{
    return metabolism_.hunger;
}

void Character::mod_hunger( int nhunger )
{
    if( needs_food() ) {
        set_hunger( metabolism_.hunger + nhunger );
    }
}

void Character::set_hunger( int nhunger )
{
    if( metabolism_.hunger != nhunger ) {
        // cap hunger at 300, just below famished
        metabolism_.hunger = std::min( 300, nhunger );
        on_stat_change( "hunger", metabolism_.hunger );
    }
}

// this is a translation from a legacy value
int Character::get_starvation() const
{
    static const std::vector<std::pair<float, float>> starv_thresholds = { {
            std::make_pair( 0.0f, 6000.0f ),
            std::make_pair( 0.8f, 300.0f ),
            std::make_pair( 0.95f, 100.0f )
        }
    };
    if( get_kcal_percent() < 0.95f ) {
        return std::round( multi_lerp( starv_thresholds, get_kcal_percent() ) );
    }
    return 0;
}

int Character::get_thirst() const
{
    return metabolism_.thirst;
}

int Character::get_instant_thirst() const
{
    return metabolism_.thirst - std::max( units::to_milliliter<int>
                              ( metabolism_.stomach.get_water() / 10 ), 0 );
}

void Character::mod_thirst( int nthirst )
{
    if( has_flag( json_flag_NO_THIRST ) || !needs_food() ) {
        return;
    }
    set_thirst( std::max( -100, metabolism_.thirst + nthirst ) );
}

void Character::set_thirst( int nthirst )
{
    if( metabolism_.thirst != nthirst ) {
        metabolism_.thirst = nthirst;
        on_stat_change( "thirst", metabolism_.thirst );
    }
}

void Character::mod_sleepiness( int nsleepiness )
{
    if( is_npc() && !needs_food() ) {
        return;
    }
    set_sleepiness( metabolism_.sleepiness + nsleepiness );
}

void Character::mod_sleep_deprivation( int nsleep_deprivation )
{
    set_sleep_deprivation( metabolism_.sleep_deprivation + nsleep_deprivation );
}

void Character::set_sleepiness( int nsleepiness )
{
    nsleepiness = std::max( nsleepiness, -1000 );
    if( metabolism_.sleepiness != nsleepiness ) {
        metabolism_.sleepiness = nsleepiness;
        on_stat_change( "sleepiness", metabolism_.sleepiness );
    }
}

void Character::set_sleepiness( sleepiness_levels nsleepiness )
{
    set_sleepiness( static_cast<int>( nsleepiness ) );
}

void Character::set_sleep_deprivation( int nsleep_deprivation )
{
    metabolism_.sleep_deprivation = std::min( static_cast< int >( SLEEP_DEPRIVATION_MASSIVE ), std::max( 0,
        nsleep_deprivation ) );
}

time_duration Character::get_daily_sleep() const
{
    return metabolism_.daily_sleep;
}

void Character::mod_daily_sleep( time_duration mod )
{
    metabolism_.daily_sleep += mod;
}

void Character::reset_daily_sleep()
{
    metabolism_.daily_sleep = 0_turns;
}

time_duration Character::get_continuous_sleep() const
{
    return metabolism_.continuous_sleep;
}

void Character::mod_continuous_sleep( time_duration mod )
{
    metabolism_.continuous_sleep += mod;
}

void Character::reset_continuous_sleep()
{
    metabolism_.continuous_sleep = 0_turns;
}

int Character::get_sleepiness() const
{
    return metabolism_.sleepiness;
}

int Character::get_sleep_deprivation() const
{
    return metabolism_.sleep_deprivation;
}



float Character::get_bmi() const
{
    return get_bmi_lean() + get_bmi_fat();
}

float Character::get_bmi_lean() const
{
    //strength BMIs decrease to zero as you starve (muscle atrophy)
    // CCB: scale lean BMI with a smaller strength contribution than upstream.
    if( get_bmi_fat() < character_weight_category::normal ) {
        const stat_mod wpen = get_weight_penalty();
        return 14.0f + ( get_str_base() / 4.0f ) - wpen.strength;
    }
    return 14.0f + ( get_str_base() / 4.0f );
}

float Character::get_bmi_fat() const
{
    return ( get_stored_kcal() / KCAL_PER_KG ) / ( std::pow( height() / 100.0f,
            2 ) * get_cached_organic_size() );
}

bool Character::has_calorie_deficit() const
{
    return get_bmi_fat() < character_weight_category::normal;
}

units::mass Character::bodyweight() const
{
    return std::max( 1_gram, enchantment_cache->modify_value( enchant_vals::mod::WEIGHT,
            bodyweight_fat() + bodyweight_lean() ) );
}

units::mass Character::bodyweight_fat() const
{
    return units::from_kilogram( get_stored_kcal() / KCAL_PER_KG );
}

units::mass Character::bodyweight_lean() const
{
    //12 plus base strength gives non fat bmi, adjusted by starvation in get_bmi_lean()
    //this is multiplied by our total hit size from mutated body parts (or lack of parts thereof)
    //for example a tail with a hit size of 10 means our lean mass is 10% greater
    //or if we chop off our arms and legs to get bionic replacements, we're down to about 42% of our original lean mass
    return get_cached_organic_size() * units::from_kilogram( get_bmi_lean() * std::pow(
                height() / 100.0f,
                2 ) );
}

float Character::fat_ratio() const
{
    return bodyweight_fat() / bodyweight();
}

int Character::ugliness() const
{
    int ugliness = 0;
    for( trait_id &mut : get_functioning_mutations() ) {
        ugliness += mut.obj().ugliness;
    }
    for( const bodypart_id &bp : get_all_body_parts() ) {
        if( bp->ugliness == 0 && bp->ugliness_mandatory == 0 ) {
            continue;
        }
        ugliness += bp->ugliness_mandatory;
        ugliness += bp->ugliness - ( bp->ugliness * inventory_.worn.get_coverage( bp ) / 100 );
    }
    ugliness = enchantment_cache->modify_value( enchant_vals::mod::UGLINESS, ugliness );
    return ugliness;
}

int Character::get_bmr() const
{
    return base_bmr() * std::ceil( clamp( metabolism_.activity_history.average_activity(), NO_EXERCISE,
                                          maximum_exertion_level() ) );
}
