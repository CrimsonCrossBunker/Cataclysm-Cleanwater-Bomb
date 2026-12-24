
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"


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

int ccb::domains::character::get_daily_health( const Character &char_self )
{
    return char_self.metabolism().daily_health;
}

int ccb::domains::character::get_health_tally( const Character &char_self )
{
    return char_self.metabolism().health_tally;
}

void ccb::domains::character::set_lifestyle( Character &char_self,  int nhealthy )
{
    char_self.metabolism().lifestyle = nhealthy;
}
void ccb::domains::character::mod_livestyle( Character &char_self,  int nhealthy )
{
    char_self.metabolism().lifestyle += char_self.enchantment_cache->modify_value(
                                            enchant_vals::mod::HEALTHY_RATE, nhealthy );
    // Clamp lifestyle between [-200, 200]
    char_self.metabolism().lifestyle = std::max( char_self.metabolism().lifestyle, -200 );
    char_self.metabolism().lifestyle = std::min( char_self.metabolism().lifestyle, 200 );
}
void ccb::domains::character::set_daily_health( Character &char_self,  int nhealthy_mod )
{
    char_self.metabolism().daily_health = nhealthy_mod;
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

void ccb::domains::character::mod_health_tally( Character &char_self,  int mod )
{
    char_self.metabolism().health_tally += mod;
}

int Character::get_stored_kcal() const
{
    return metabolism_.stored_calories / 1000;
}

int ccb::domains::character::kcal_speed_penalty( const Character &char_self )
{
    if( !ccb::domains::character::needs_food( char_self ) ) {
        return 0;
    }
    static const std::vector<std::pair<float, float>> starv_thresholds = { {
            std::make_pair( 0.0f, -90.0f ),
            std::make_pair( character_weight_category::emaciated, -50.0f ),
            std::make_pair( character_weight_category::underweight, -25.0f ),
            std::make_pair( character_weight_category::normal, 0.0f )
        }
    };
    if( char_self.get_kcal_percent() > 0.95f ) {
        return 0;
    } else {
        return std::round( multi_lerp( starv_thresholds, char_self.get_bmi_fat() ) );
    }
}

std::string ccb::domains::character::debug_weary_info( const Character &char_self )
{
    int amt = char_self.metabolism().activity_history.weariness();
    std::string max_act = ccb::domains::character::activity_level_str( char_self,
                          ccb::domains::character::maximum_exertion_level( char_self ) );
    float move_mult = ccb::domains::character::exertion_adjusted_move_multiplier( char_self,
                      EXTRA_EXERCISE );

    int bmr = ccb::domains::character::base_bmr( char_self );
    std::string weary_internals = char_self.metabolism().activity_history.debug_weary_info();
    int cardio_mult = ccb::domains::character::get_cardiofit( char_self );
    int thresh = ccb::domains::character::weary_threshold( char_self );
    int current = ccb::domains::character::weariness_level( char_self );
    int morale = char_self.get_morale_level();
    int weight = units::to_gram<int>( ccb::domains::character::bodyweight( char_self ) );
    float bmi = ccb::domains::character::get_bmi( char_self );

    return string_format( "Weariness: %d Max Full Exert: %s Mult: %g\n BMR: %d CARDIO FITNESS: %d\n %s Thresh: %d At: %d\n Kcal: %d/%d Sleepiness: %d Morale: %d Wgt: %d (BMI %.1f)",
                          amt, max_act, move_mult, bmr, cardio_mult, weary_internals, thresh, current,
                          char_self.get_stored_kcal(), char_self.get_healthy_kcal(), char_self.metabolism().sleepiness,
                          morale, weight, bmi );
}

void Character::mod_stored_kcal( int nkcal, const bool ignore_weariness )
{
    if( ccb::domains::character::needs_food( *this ) ) {
        ccb::domains::character::mod_stored_calories( *this,  nkcal * 1000, ignore_weariness );
    }
}

void ccb::domains::character::mod_stored_calories( Character &char_self,  int ncal,
        const bool ignore_weariness )
{
    int nkcal = ncal / 1000;
    if( nkcal > 0 ) {
        char_self.add_gained_calories( nkcal );
    } else {
        char_self.add_spent_calories( -nkcal );
    }

    if( !ignore_weariness ) {
        char_self.metabolism().activity_history.calorie_adjust( ncal );
    }
    if( ncal < 0 || std::numeric_limits<int>::max() - ncal > char_self.metabolism().stored_calories ) {
        ccb::domains::character::set_stored_calories( char_self,
                char_self.metabolism().stored_calories + ncal );
    }
}

void Character::set_stored_kcal( int kcal )
{
    ccb::domains::character::set_stored_calories( *this,  kcal * 1000 );
}

void ccb::domains::character::set_stored_calories( Character &char_self,  int cal )
{
    if( char_self.metabolism().stored_calories != cal ) {
        int cached_bmi = std::floor( char_self.get_bmi_fat() );
        char_self.metabolism().stored_calories = cal;

        //some mutant change their max_hp according to their bmi
        ccb::domains::character::recalc_hp( char_self );
        //need to check obesity penalties when this happens if BMI changed
        if( std::floor( char_self.get_bmi_fat() ) != cached_bmi ) {
            char_self.calc_encumbrance();
        }
    }
}

int Character::get_healthy_kcal() const
{
    float healthy_weight = ccb::domains::character::get_cached_organic_size( *this ) * 5.0f * std::pow(
                               height() / 100.0f, 2 );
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
    if( ccb::domains::character::needs_food( *this ) ) {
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
    if( has_flag( json_flag_NO_THIRST ) || !ccb::domains::character::needs_food( *this ) ) {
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
    if( respects_npc_needs_option() && !ccb::domains::character::needs_food( *this ) ) {
        return;
    }
    set_sleepiness( metabolism_.sleepiness + nsleepiness );
}

void ccb::domains::character::mod_sleep_deprivation( Character &char_self,  int nsleep_deprivation )
{
    char_self.set_sleep_deprivation( char_self.metabolism().sleep_deprivation + nsleep_deprivation );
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
    metabolism_.sleep_deprivation = std::min( static_cast< int >( SLEEP_DEPRIVATION_MASSIVE ),
                                    std::max( 0,
                                            nsleep_deprivation ) );
}

time_duration ccb::domains::character::get_daily_sleep( const Character &char_self )
{
    return char_self.metabolism().daily_sleep;
}

void ccb::domains::character::mod_daily_sleep( Character &char_self,  time_duration mod )
{
    char_self.metabolism().daily_sleep += mod;
}

void ccb::domains::character::reset_daily_sleep( Character &char_self )
{
    char_self.metabolism().daily_sleep = 0_turns;
}

time_duration ccb::domains::character::get_continuous_sleep( const Character &char_self )
{
    return char_self.metabolism().continuous_sleep;
}

void ccb::domains::character::mod_continuous_sleep( Character &char_self,  time_duration mod )
{
    char_self.metabolism().continuous_sleep += mod;
}

void ccb::domains::character::reset_continuous_sleep( Character &char_self )
{
    char_self.metabolism().continuous_sleep = 0_turns;
}

int Character::get_sleepiness() const
{
    return metabolism_.sleepiness;
}

int Character::get_sleep_deprivation() const
{
    return metabolism_.sleep_deprivation;
}



float ccb::domains::character::get_bmi( const Character &char_self )
{
    return ccb::domains::character::get_bmi_lean( char_self ) + char_self.get_bmi_fat();
}

float ccb::domains::character::get_bmi_lean( const Character &char_self )
{
    //strength BMIs decrease to zero as you starve (muscle atrophy)
    // CCB: scale lean BMI with a smaller strength contribution than upstream.
    if( char_self.get_bmi_fat() < character_weight_category::normal ) {
        const stat_mod wpen = ccb::domains::character::get_weight_penalty( char_self );
        return 14.0f + ( char_self.get_str_base() / 4.0f ) - wpen.strength;
    }
    return 14.0f + ( char_self.get_str_base() / 4.0f );
}

float Character::get_bmi_fat() const
{
    return ( get_stored_kcal() / KCAL_PER_KG ) / ( std::pow( height() / 100.0f,
            2 ) * ccb::domains::character::get_cached_organic_size( *this ) );
}

bool ccb::domains::character::has_calorie_deficit( const Character &char_self )
{
    return char_self.get_bmi_fat() < character_weight_category::normal;
}

units::mass ccb::domains::character::bodyweight( const Character &char_self )
{
    return std::max( 1_gram, char_self.enchantment_cache->modify_value( enchant_vals::mod::WEIGHT,
                     ccb::domains::character::bodyweight_fat( char_self ) + ccb::domains::character::bodyweight_lean(
                         char_self ) ) );
}

units::mass ccb::domains::character::bodyweight_fat( const Character &char_self )
{
    return units::from_kilogram( char_self.get_stored_kcal() / KCAL_PER_KG );
}

units::mass ccb::domains::character::bodyweight_lean( const Character &char_self )
{
    //12 plus base strength gives non fat bmi, adjusted by starvation in get_bmi_lean()
    //this is multiplied by our total hit size from mutated body parts (or lack of parts thereof)
    //for example a tail with a hit size of 10 means our lean mass is 10% greater
    //or if we chop off our arms and legs to get bionic replacements, we're down to about 42% of our original lean mass
    return ccb::domains::character::get_cached_organic_size( char_self ) * units::from_kilogram(
               ccb::domains::character::get_bmi_lean( char_self ) * std::pow(
                   char_self.height() / 100.0f,
                   2 ) );
}

float ccb::domains::character::fat_ratio( const Character &char_self )
{
    return ccb::domains::character::bodyweight_fat( char_self ) / ccb::domains::character::bodyweight(
               char_self );
}

int Character::ugliness() const
{
    int ugliness = 0;
    for( trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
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

int ccb::domains::character::get_bmr( const Character &char_self )
{
    return ccb::domains::character::base_bmr( char_self ) * std::ceil( clamp(
                char_self.metabolism().activity_history.average_activity( calendar::now( char_self.world() ) ),
                NO_EXERCISE,
                ccb::domains::character::maximum_exertion_level( char_self ) ) );
}
