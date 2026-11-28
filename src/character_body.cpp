#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activity_tracker.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_attire.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "display.h"
#include "effect.h"
#include "enums.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "math_parser_diag_value.h"
#include "map.h"
#include "mapdata.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "rng.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const addiction_id addiction_nicotine( "nicotine" );

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );

static const character_modifier_id
character_modifier_stamina_recovery_breathing_mod( "stamina_recovery_breathing_mod" );

static const damage_type_id damage_heat( "heat" );

static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_betablock( "betablock" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_blisters( "blisters" );
static const efftype_id effect_caffeine_eff( "caffeine_eff" );
static const efftype_id effect_cig( "cig" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_frostbite( "frostbite" );
static const efftype_id effect_frostbite_recovery( "frostbite_recovery" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hot_speed( "hot_speed" );
static const efftype_id effect_hunger_blank( "hunger_blank" );
static const efftype_id effect_hunger_engorged( "hunger_engorged" );
static const efftype_id effect_hunger_famished( "hunger_famished" );
static const efftype_id effect_hunger_full( "hunger_full" );
static const efftype_id effect_hunger_hungry( "hunger_hungry" );
static const efftype_id effect_hunger_near_starving( "hunger_near_starving" );
static const efftype_id effect_hunger_satisfied( "hunger_satisfied" );
static const efftype_id effect_hunger_starving( "hunger_starving" );
static const efftype_id effect_hunger_very_hungry( "hunger_very_hungry" );
static const efftype_id effect_hypovolemia( "hypovolemia" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_wet( "wet" );

static const json_character_flag json_flag_BARKY( "BARKY" );
static const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
static const json_character_flag json_flag_COLDBLOOD( "COLDBLOOD" );
static const json_character_flag json_flag_COLDBLOOD2( "COLDBLOOD2" );
static const json_character_flag json_flag_COLDBLOOD3( "COLDBLOOD3" );
static const json_character_flag json_flag_ECTOTHERM( "ECTOTHERM" );
static const json_character_flag json_flag_HEATSINK( "HEATSINK" );
static const json_character_flag json_flag_HEAT_IMMUNE( "HEAT_IMMUNE" );
static const json_character_flag json_flag_HUNGER_DISRUPTION( "HUNGER_DISRUPTION" );
static const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );
static const json_character_flag json_flag_LIMB_LOWER( "LIMB_LOWER" );
static const json_character_flag json_flag_NO_THIRST( "NO_THIRST" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );

static const morale_type morale_comfy( "morale_comfy" );
static const morale_type morale_pyromania_nearfire( "morale_pyromania_nearfire" );
static const morale_type morale_pyromania_nofire( "morale_pyromania_nofire" );

static const trait_id trait_CHITIN_FUR( "CHITIN_FUR" );
static const trait_id trait_CHITIN_FUR2( "CHITIN_FUR2" );
static const trait_id trait_CHITIN_FUR3( "CHITIN_FUR3" );
static const trait_id trait_DEBUG_LS( "DEBUG_LS" );
static const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
static const trait_id trait_FELINE_FUR( "FELINE_FUR" );
static const trait_id trait_FUR( "FUR" );
static const trait_id trait_LIGHTFUR( "LIGHTFUR" );
static const trait_id trait_LUPINE_FUR( "LUPINE_FUR" );
static const trait_id trait_M_DEPENDENT( "M_DEPENDENT" );
static const trait_id trait_PYROMANIA( "PYROMANIA" );
static const trait_id trait_SLIMY( "SLIMY" );
static const trait_id trait_URSINE_FUR( "URSINE_FUR" );

static const vitamin_id vitamin_blood( "blood" );
static const vitamin_id vitamin_nicotine( "nicotine" );

void ccb::domains::character::update_body_wetness( Character &char_self,  const w_point &weather )
{
    // Average number of turns to go from completely soaked to fully dry
    // assuming average temperature and humidity
    constexpr time_duration average_drying = 30_minutes;

    // Fur/slime retains moisture
    float trait_mult = 1.0;
    if( char_self.has_trait( trait_LIGHTFUR ) || char_self.has_trait( trait_FUR ) || char_self.has_trait( trait_FELINE_FUR ) ||
        char_self.has_trait( trait_LUPINE_FUR ) || char_self.has_trait( trait_CHITIN_FUR ) || char_self.has_trait( trait_CHITIN_FUR2 ) ||
        char_self.has_trait( trait_CHITIN_FUR3 ) ) {
        trait_mult = 2.0;
    }
    if( char_self.has_trait( trait_URSINE_FUR ) || char_self.has_trait( trait_SLIMY ) ) {
        trait_mult = 4.0;
    }

    // Weather slows down drying
    float weather_mult = 1.0;
    weather_mult += ( ( weather.humidity - 66.0f ) - ( units::to_fahrenheit(
            weather.temperature ) - 65.0f ) ) / 100.0f;
    weather_mult = std::max( 0.1f, weather_mult );

    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {

        const units::temperature temp_conv = char_self.get_part_temp_conv( bp );
        const int drench_cap = char_self.get_part_drench_capacity( bp );
        // do sweat related tests assuming not underwater
        if( !char_self.is_underwater() ) {
            const int wetness = char_self.get_part_wetness( bp );
            if( wetness == 0 ) {
                char_self.remove_effect( effect_wet, bp );
                continue;
            }

            // Body temperature affects duration of wetness
            // Note: Using temp_conv rather than temp_cur, to better approximate environment
            float temp_mult = 1.0;
            if( temp_conv >= BODYTEMP_SCORCHING ) {
                temp_mult = 0.5;
            } else if( temp_conv >= BODYTEMP_VERY_HOT ) {
                temp_mult = 0.67;
            } else if( temp_conv >= BODYTEMP_HOT ) {
                temp_mult = 0.75;
            } else if( temp_conv > BODYTEMP_COLD ) {
                // Comfortable, doesn't need any changes
            } else {
                // Evaporation doesn't change that much at lower temp
                temp_mult = 1.2;
            }

            // Make clothing slow down drying
            const float clothing_mult = char_self.inventory_state().worn.clothing_wetness_mult( bp );
            const float drying_rate = bp->drying_rate;
            const time_duration drying = average_drying * trait_mult * weather_mult *
                                         temp_mult / clothing_mult;
            const float turns_to_dry = to_turns<float>( drying ) / drying_rate;
            const float dry_per_turn = static_cast<float>( drench_cap ) / turns_to_dry;
            char_self.mod_part_wetness( bp, roll_remainder( dry_per_turn ) * -1 );

            // Make evaporation reduce body heat
            // if under 50 in the menu or 7500 temp_conv you should be able to regulate temperature by sweating
            // with current calcs a character moving towards 7500 heat will at most move 5 temperature points
            // down to not having a slowdown
            if( !bp->has_flag( json_flag_IGNORE_TEMP ) && !char_self.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE ) ) {
                char_self.mod_part_temp_cur( bp, -0.008_C_delta * clothing_mult );
            }
        }

        // Safety measure to keep wetness within bounds
        if( char_self.get_part_wetness( bp ) <= 0 ) {
            // if we are hot still we should always be a bit wet (still sweating), this is a small hack to make sure we don't miss cooling ticks with good breathability clothing
            if( temp_conv >= BODYTEMP_HOT && drench_cap > 0 ) {
                char_self.set_part_wetness( bp, 1 );
            } else {
                char_self.set_part_wetness( bp, 0 );
            }
        }
        if( char_self.get_part_wetness( bp ) > drench_cap ) {
            char_self.set_part_wetness( bp, drench_cap );
        }

        // Add effects to track wetness
        if( char_self.get_part_wetness( bp ) > 0 ) {
            const float wetness_pct = char_self.get_part_wetness_percentage( bp );
            const int effect_level =
                wetness_pct < BODYWET_PERCENT_WET ? 1 :
                wetness_pct < BODYWET_PERCENT_SOAKED ? 2 :
                3;

            char_self.add_effect( effect_wet, 1_turns, bp, true, effect_level );
        }
    }
}

void Character::update_body()
{
    update_body( calendar::turn - 1_turns, calendar::turn );
    last_updated = calendar::turn;
}

// Returns the number of multiples of tick_length we would "pass" on our way `from` to `to`
// For example, if `tick_length` is 1 hour, then going from 0:59 to 1:01 should return 1
static int ticks_between( const time_point &from, const time_point &to,
                          const time_duration &tick_length )
{
    return ( to_turn<int>( to ) / to_turns<int>( tick_length ) ) - ( to_turn<int>
            ( from ) / to_turns<int>( tick_length ) );
}

void Character::update_body( const time_point &from, const time_point &to )
{
    // Early return if we already did update previously on the same turn (e.g. when loading savegame).
    if( to <= last_updated ) {
        last_updated = to;
        return;
    }
    if( !is_npc() || has_native_player_control() ) {
        ccb::domains::character::update_stamina( *this,  to_turns<int>( to - from ) );
    }
    if( ccb::domains::character::can_recover_oxygen( *this ) && metabolism_.oxygen < get_oxygen_max() ) {
        metabolism_.oxygen += std::max( static_cast<int>( to_turns<int>( to - from ) * get_stamina() * 5 * ccb::domains::character::get_modifier( *this, 
                character_modifier_stamina_recovery_breathing_mod )  / get_stamina_max() ), 1 );
        metabolism_.oxygen = std::min( metabolism_.oxygen, get_oxygen_max() );
    }
    ccb::domains::character::update_stomach( *this,  from, to );
    recalculate_enchantment_cache();
    if( ticks_between( from, to, 3_minutes ) > 0 ) {
        progression_.magic->update_mana( *this, to_turns<float>( 3_minutes ) );
    }
    const int five_mins = ticks_between( from, to, 5_minutes );
    if( five_mins > 0 ) {
        float sleepiness_mod = enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS, 1 );
        float sleepiness_regen_mod = enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS_REGEN,
            1 );
        metabolism_.activity_history.try_reduce_weariness( ccb::domains::character::base_bmr( *this ), sleepiness_mod, sleepiness_regen_mod );

        ccb::domains::character::check_needs_extremes( *this );
        ccb::domains::character::update_needs( *this,  five_mins );
        ccb::domains::character::regen( *this,  five_mins );
        // Note: mend ticks once per 5 minutes, but wants rate in TURNS, not 5 minute intervals
        // TODO: change @ref mend to take time_duration
        ccb::domains::character::mend( *this,  five_mins * to_turns<int>( 5_minutes ) );
        metabolism_.activity_history.reset_activity_level();
    }
    const int one_min = ticks_between( from, to, 1_minutes );
    if( one_min > 0 ) {
        for( int i = 0; i < one_min; ++i ) {
            ccb::domains::character::update_sensitive( *this );
        }
    }
    bool was_sleeping = get_value( "was_sleeping" ).str() == "true";
    if( in_sleep_state() && was_sleeping ) {
        needs_rates tmp_rates;
        ccb::domains::character::calc_sleep_recovery_rate( *this,  tmp_rates );
        const int sleepiness_regen_rate = tmp_rates.recovery;
        const time_duration effective_time_slept = ( to - from ) * sleepiness_regen_rate;
        mod_daily_sleep( effective_time_slept );
        mod_continuous_sleep( effective_time_slept );
    }
    if( was_sleeping && !in_sleep_state() ) {
        if( get_continuous_sleep() >= 6_hours ) {
            set_value( "sleep_health_mult", 2 );
        }
        reset_continuous_sleep();
    }
    if( calendar::once_every( 12_hours ) ) {
        const int sleep_health_mult = get_value( "sleep_health_mult" ).dbl();
        mod_daily_health( sleep_health_mult * to_hours<int>( get_daily_sleep() ), 10 );
        set_value( "sleep_health_mult", 1 );
    }
    if( calendar::once_every( 1_days ) ) {
        reset_daily_sleep();
    }
    set_value( "was_sleeping", in_sleep_state() ? "true" : "false" );

    metabolism_.activity_history.new_turn( in_sleep_state() );

    // Cardio related health stuff
    if( calendar::once_every( 1_days ) ) {
        // not getting below half stamina even once in a whole day is not healthy
        if( get_value( "got_to_half_stam" ).is_empty() ) {
            mod_daily_health( -4, -200 );
        } else {
            remove_value( "got_to_half_stam" );
        }
        // reset counter for number of time going below quarter stamina
        set_value( "quarter_stam_counter", 0 );

        int cardio_accumultor = ccb::domains::character::get_cardio_acc( *this );
        if( cardio_accumultor > 0 ) {
            mod_daily_health( 1, 200 );
            if( cardio_accumultor >= 10 ) {
                mod_daily_health( 1, 200 );
            }
        }
        if( cardio_accumultor < 0 ) {
            mod_daily_health( -1, -200 );
            if( cardio_accumultor <= -10 ) {
                mod_daily_health( -1, -200 );
            }
        }
        if( cardio_accumultor >= ccb::domains::character::get_cardio_acc_base( *this ) ) {
            mod_daily_health( 2, 200 );
        }
    }

    for( const vitamin &v : vitamin::all() ) {
        const time_duration rate = vitamin_rate( v.id );

        // No blood volume regeneration if body lacks fluids
        if( v.id == vitamin_blood && has_effect( effect_hypovolemia ) && get_thirst() > 240 ) {
            continue;
        }

        if( rate > 0_turns ) {
            int qty = ticks_between( from, to, rate );
            if( qty > 0 ) {
                vitamin_mod( v.id, 0 - qty );
            }

        } else if( rate < 0_turns ) {
            // mutations can result in vitamins being generated (but never accumulated)
            int qty = ticks_between( from, to, -rate );
            if( qty > 0 ) {
                vitamin_mod( v.id, qty );
            }
        }
        if( calendar::once_every( 24_hours ) && v.type() == vitamin_type::VITAMIN ) {
            const int &vit_quantity = get_daily_vitamin( v.id, true );
            const int RDA = ccb::domains::character::vitamin_RDA( *this,  v.id, vit_quantity );
            if( RDA >= 50 ) {
                mod_daily_health( 1, 200 );
            }
            if( RDA >= 90 ) {
                mod_daily_health( 1, 200 );
            }

            // once we've checked daily intake we should reset it
            reset_daily_vitamin( v.id );
        }
    }

    const int thirty_mins = ticks_between( from, to, 30_minutes );
    if( thirty_mins > 0 ) {
        update_health();
    }

    if( calendar::once_every( 1_minutes ) ) {
        ccb::domains::character::update_bloodvol_index( *this );
        ccb::domains::character::update_heartrate_index( *this );
        ccb::domains::character::update_circulation( *this );
    }

    if( is_avatar() && ticks_between( from, to, 24_hours ) > 0 ) {
        as_avatar()->update_cardio_acc();
        as_avatar()->advance_daily_calories();
    }

    if( calendar::once_every( 24_hours ) ) {
        ccb::domains::character::do_skill_rust( *this );
    }
}

/* Here lies the intended effects of body temperature

Assumption 1 : a naked person is comfortable at 19C/66.2F (31C/87.8F at rest).
Assumption 2 : a "lightly clothed" person is comfortable at 13C/55.4F (25C/77F at rest).
Assumption 3 : the player is always running, thus generating more heat.
Assumption 4 : frostbite cannot happen above 0C temperature.*
* In the current model, a naked person can get frostbite at 1C. This isn't true, but it's a compromise with using nice whole numbers.

Here is a list of warmth values and the corresponding temperatures in which the player is comfortable, and in which the player is very cold.

Warmth  Temperature (Comfortable)    Temperature (Very cold)    Notes
  0       19C /  66.2F               -11C /  12.2F               * Naked
 10       13C /  55.4F               -17C /   1.4F               * Lightly clothed
 20        7C /  44.6F               -23C /  -9.4F
 30        1C /  33.8F               -29C / -20.2F
 40       -5C /  23.0F               -35C / -31.0F
 50      -11C /  12.2F               -41C / -41.8F
 60      -17C /   1.4F               -47C / -52.6F
 70      -23C /  -9.4F               -53C / -63.4F
 80      -29C / -20.2F               -59C / -74.2F
 90      -35C / -31.0F               -65C / -85.0F
100      -41C / -41.8F               -71C / -95.8F

WIND POWER
Except for the last entry, pressures are sort of made up...

Breeze : 5mph (1015 hPa)
Strong Breeze : 20 mph (1000 hPa)
Moderate Gale : 30 mph (990 hPa)
Storm : 50 mph (970 hPa)
Hurricane : 100 mph (920 hPa)
HURRICANE : 185 mph (880 hPa) [Ref: Hurricane Wilma]
*/

void ccb::domains::character::update_bodytemp( Character &char_self )
{
    if( char_self.has_trait( trait_DEBUG_NOTEMP ) ) {
        char_self.set_all_parts_temp_conv( BODYTEMP_NORM );
        char_self.set_all_parts_temp_cur( BODYTEMP_NORM );
        return;
    }
    if( char_self.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE ) ) {
        return;
    }
    weather_manager &weather_man = get_weather();
    /* Cache calls to g->get_temperature( player position ), used in several places in function */
    const units::temperature player_local_temp = weather_man.get_temperature( char_self.pos_bub() );
    const w_point weather = *weather_man.weather_precise;
    int vehwindspeed = 0;
    map &here = get_map();
    const optional_vpart_position vp = here.veh_at( char_self.pos_bub() );
    if( vp ) {
        vehwindspeed = std::abs( vp->vehicle().velocity / 100 ); // vehicle velocity in mph
    }
    const oter_id &cur_om_ter = overmap_buffer.ter( char_self.pos_abs_omt() );
    bool sheltered = g->is_sheltered( char_self.pos_bub() );
    const int windpower = get_local_windpower( weather_man.windspeed + vehwindspeed, cur_om_ter,
        char_self.pos_abs(), weather_man.winddirection, sheltered );
    // Let's cache this not to check it for every bodyparts
    const bool has_bark = char_self.has_flag( json_flag_BARKY );
    const bool has_sleep = char_self.has_effect( effect_sleep );
    const bool has_sleep_state = has_sleep || char_self.in_sleep_state();
    const bool heat_immune = char_self.has_flag( json_flag_HEAT_IMMUNE );
    const bool has_heatsink = char_self.has_flag( json_flag_HEATSINK ) || heat_immune;
    const bool has_common_cold = char_self.has_effect( effect_common_cold );
    const std::pair<int, int> climate_control = char_self.climate_control_strength();
    const int climate_control_heat = climate_control.first;
    const int climate_control_chill = climate_control.second;
    const bool use_floor_warmth = ccb::domains::character::can_use_floor_warmth( char_self );
    const furn_id &furn_at_pos = here.furn( char_self.pos_bub() );
    const std::optional<vpart_reference> boardable = vp.part_with_feature( "BOARDABLE", true );
    // This means which temperature is comfortable for a naked person
    // Ambient normal temperature is lower while asleep
    const units::temperature ambient_norm = has_sleep ? 31_C : 19_C;

    /**
     * Calculations that affect all body parts equally go here, not in the loop
     */
    // Hunger / Starvation
    // -2C when about to starve to death
    // -2.6666C when starving with light eater
    // -4C if you managed to get 0 metabolism rate somehow
    const float met_rate = ccb::domains::character::metabolic_rate( char_self );
    const units::temperature_delta hunger_warmth = 4_C_delta * std::min( met_rate, 1.0f ) - 4_C_delta;
    // Give SOME bonus to those living furnaces with extreme metabolism
    const units::temperature_delta metabolism_warmth = std::max( 0.0f, met_rate - 1.0f ) * 2_C_delta;
    // Sleepiness
    // -1.725C when exhausted, scaled up and capped at 900 sleepiness.
    const float scaled_sleepiness = clamp( char_self.get_sleepiness(), 0,
                                           900 ) / static_cast<float>( sleepiness_levels::EXHAUSTED );
    const units::temperature_delta sleepiness_warmth = has_sleep ? 0_C_delta : -1.725_C_delta *
        scaled_sleepiness;

    // Sunlight
    const float scaled_sun_irradiance = incident_sun_irradiance( weather_man.weather_id,
        calendar::turn ) / max_sun_irradiance();
    // Reuse the cached `sheltered` computed above instead of recomputing
    // is_sheltered() (which queries veh_at + is_outside) for the same position.
    const units::temperature_delta sunlight_warmth = !sheltered ? 3_C_delta *
        scaled_sun_irradiance :
        0_C_delta;

    const int best_fire = get_best_fire( char_self.pos_bub() );

    const units::temperature_delta lying_warmth = use_floor_warmth ? ccb::domains::character::floor_warmth( char_self, 
            char_self.pos_bub() ) : 0_C_delta;
    const units::temperature water_temperature =
        get_weather().get_cur_weather_gen().get_water_temperature();

    // Correction of body temperature due to traits and mutations
    // Lower heat is applied always
    const units::temperature_delta mutation_heat_low = ccb::domains::character::bodytemp_modifier_traits( char_self,  true );
    const units::temperature_delta mutation_heat_high = ccb::domains::character::bodytemp_modifier_traits( char_self,  false );
    // Difference between high and low is the "safe" heat - one we only apply if it's beneficial
    const units::temperature_delta mutation_heat_bonus = mutation_heat_high - mutation_heat_low;

    const units::temperature_delta h_radiation = get_heat_radiation( char_self.pos_bub() );

    // 111F (44C) is a temperature in which proteins break down: https://en.wikipedia.org/wiki/Burn
    // Blisters arbitrarily scale with the sqrt of the temperature difference in fahrenheit.
    const int radiation_blister_count = h_radiation > 44_C_delta ? static_cast<int>( std::sqrt(
            units::to_fahrenheit_delta( h_radiation - 44_C_delta ) ) ) : 0;

    // fat insulates and increases total heat production of body, but it should have a diminishing effect.
    // at 5 over healthy bmi (obese), it is ~5 warmth, at 20 over healthy bmi (morbid obesity) it is ~12 warmth
    // effects start to kick in halfway through overweightness
    const units::temperature_delta bmi_heat_bonus = 0.1_C_delta * std::sqrt( std::max( 0.0f,
        ( char_self.get_bmi_fat() - 8.0f ) ) );
    std::map<bodypart_id, int> warmth_per_bp = char_self.inventory_state().worn.warmth( char_self );
    std::map<bodypart_id, int> bonus_warmth_per_bp = ccb::domains::character::bonus_item_warmth( char_self );
    std::map<bodypart_id, int> wind_res_per_bp = ccb::domains::character::get_wind_resistance( char_self );
    // We might not use this at all, so leave it empty
    // If we do need to use it, we'll initialize it (once) there
    std::map<bodypart_id, int> fire_armor_per_bp;
    // Local humidity depends only on loop-invariant inputs (weather humidity,
    // weather type and shelter), so compute it once instead of per body part.
    const int local_humidity = get_local_humidity( weather.humidity, weather_man.weather_id,
        sheltered );

    // Current temperature and converging temperature calculations
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {

        if( bp->has_flag( json_flag_IGNORE_TEMP ) ) {
            continue;
        }

        // Represents the fact that the body generates heat when it is cold.
        // TODO: : should this increase hunger?
        const double scaled_temperature = logarithmic_range( units::to_celsius( BODYTEMP_VERY_COLD ),
            units::to_celsius( BODYTEMP_VERY_HOT ),
            units::to_celsius( char_self.get_part_temp_cur( bp ) ) );
        // Produces a smooth curve between 0.06C and 0.12C.
        const units::temperature_delta homeostasis_adjustment = 0.06_C_delta * ( 1.0 + scaled_temperature );
        const units::temperature_delta clothing_warmth_adjustment = homeostasis_adjustment *
            warmth_per_bp[bp];
        const units::temperature_delta clothing_warmth_adjusted_bonus = homeostasis_adjustment *
            bonus_warmth_per_bp[bp];
        // WINDCHILL

        const int bp_windpower = static_cast<int>( static_cast<float>( windpower ) *
            ( 1 - wind_res_per_bp[bp] / 100.0 ) );
        // Calculate windchill (local_humidity precomputed above; loop-invariant)
        units::temperature_delta windchill = get_local_windchill( player_local_temp,
            local_humidity, bp_windpower );


        static const auto is_lower = []( const bodypart_id & bp ) {
            return bp->has_flag( json_flag_LIMB_LOWER );
        };

        // Intrinsic bp warmth is always applied
        const units::temperature_delta bp_temp_min = bp->temp_min;
        const units::temperature_delta bp_temp_bonus = bp->temp_max - bp_temp_min;

        // Change the ambient temperature into a delta based on our comfortable temperature.
        units::temperature_delta adjusted_temp = player_local_temp - ambient_norm;
        // If you're standing in water, air temperature is replaced by water temperature. No wind.
        if( here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ||
            ( here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, char_self.pos_bub() ) && is_lower( bp ) ) ) {
            adjusted_temp = water_temperature - ambient_norm; // Swap out air temp for water temp.
            windchill = 0_C_delta;
        }

        // In previous versions, the contribution from ambient normal temperature was calculated in an
        // arbitrary scale where 100u = 1C, but body temperature was 500u = 1C. We need to scale the
        // delta down to preserve this bug.
        adjusted_temp /= 5.0;

        // In previous versions the body temperature calculations mixed units, which caused a lot of bugs.
        // This results in needing to preserve those bugs for game balance, which is why we are doing this
        // odd scaling of windchill.
        const units::temperature_delta bugged_windchill = units::from_celsius_delta(
                units::to_fahrenheit_delta( windchill ) * 100.0 / 500.0 );

        // Convergent temperature is affected by ambient temperature,
        // clothing warmth, and body wetness.
        const units::temperature temp = BODYTEMP_NORM + adjusted_temp + clothing_warmth_adjustment +
                                        bp_temp_min + bugged_windchill;
        char_self.set_part_temp_conv( bp, temp );
        // HUNGER / STARVATION
        char_self.mod_part_temp_conv( bp, hunger_warmth );
        // SLEEPINESS
        char_self.mod_part_temp_conv( bp, sleepiness_warmth );
        // Mutations
        char_self.mod_part_temp_conv( bp, mutation_heat_low );
        // BMI
        char_self.mod_part_temp_conv( bp, bmi_heat_bonus );
        // DIRECT HEAT SOURCES (generates body heat, helps fight frostbite)
        // Bark : lowers blister count to -5; harder to get blisters
        int blister_count = has_bark ? -5 : 0; // If the counter is high, your skin starts to burn

        if( char_self.get_part_frostbite_timer( bp ) > 0 ) {
            char_self.mod_part_frostbite_timer( bp, -std::max( 5.0f, units::to_fahrenheit_delta( h_radiation ) ) );
        }
        blister_count += radiation_blister_count;

        const bool pyromania = char_self.has_trait( trait_PYROMANIA );
        // BLISTERS : Skin gets blisters from intense heat exposure.
        // Fire protection protects from blisters.
        // Heatsinks give near-immunity.
        if( has_heatsink ) {
            blister_count -= 20;
        }
        if( fire_armor_per_bp.empty() && blister_count > 0 ) {
            fire_armor_per_bp = ccb::domains::character::get_all_armor_type( char_self,  damage_heat );
        }
        if( blister_count - fire_armor_per_bp[bp] > 0 ) {
            char_self.add_effect( effect_blisters, 1_turns, bp );
            if( pyromania ) {
                char_self.add_morale( morale_pyromania_nearfire, 10, 10, 1_hours,
                            30_minutes ); // Proximity that's close enough to harm us gives us a bit of a thrill
                char_self.rem_morale( morale_pyromania_nofire );
            }
        } else if( pyromania && best_fire >= 1 ) { // Only give us fire bonus if there's actually fire
            char_self.add_morale( morale_pyromania_nearfire, 5, 5, 30_minutes,
                        15_minutes ); // Gain a much smaller mood boost even if it doesn't hurt us
            char_self.rem_morale( morale_pyromania_nofire );
        }

        char_self.mod_part_temp_conv( bp, sunlight_warmth );
        // DISEASES
        if( bp == body_part_head && char_self.has_effect( effect_flu ) ) {
            char_self.mod_part_temp_conv( bp, 3_C_delta );
        }
        if( has_common_cold ) {
            char_self.mod_part_temp_conv( bp, -1.5_C_delta );
        }

        ccb::domains::character::temp_equalizer( char_self,  bp, bp->connected_to );
        ccb::domains::character::temp_equalizer( char_self,  bp, bp->main_part );

        // Climate Control eases the effects of high and low ambient temps
        if( climate_control_heat || climate_control_chill ) {
            char_self.set_part_temp_conv( bp, ccb::domains::character::temp_corrected_by_climate_control( char_self,  char_self.get_part_temp_conv( bp ),
                    climate_control_heat, climate_control_chill ) );
        }

        // FINAL CALCULATION : Increments current body temperature towards convergent.
        units::temperature_delta bonus_fire_warmth = 0_C_delta;
        if( !has_sleep_state && best_fire > 0 ) {
            // Warming up over a fire
            if( bp == body_part_foot_l || bp == body_part_foot_r ) {
                if( furn_at_pos != furn_str_id::NULL_ID() ) {
                    // Can sit on something to lift feet up to the fire
                    bonus_fire_warmth = best_fire * furn_at_pos.obj().bonus_fire_warmth_feet;
                } else if( boardable ) {
                    bonus_fire_warmth = best_fire * boardable->info().bonus_fire_warmth_feet;
                } else {
                    // Has to stand
                    bonus_fire_warmth = best_fire * bp->fire_warmth_bonus;
                }
            } else {
                bonus_fire_warmth = best_fire * bp->fire_warmth_bonus;
            }

        }

        // exp(-0.001) : half life of 60 minutes, exp(-0.002) : half life of 30 minutes,
        // exp(-0.003) : half life of 20 minutes, exp(-0.004) : half life of 15 minutes
        const double convergence_multiplier = 1 - std::exp( -0.002 );

        const units::temperature_delta comfortable_warmth = bonus_fire_warmth + lying_warmth;
        const units::temperature_delta bonus_warmth = comfortable_warmth + metabolism_warmth +
            mutation_heat_bonus + bp_temp_bonus;
        if( bonus_warmth > 0_C_delta ) {
            // Approximate temp_conv needed to reach comfortable temperature in this very turn
            // Basically inverted formula for temp_cur below
            const units::temperature_delta delta = ( BODYTEMP_NORM - char_self.get_part_temp_conv(
                    bp ) ) / convergence_multiplier;
            units::temperature desired = BODYTEMP_NORM + delta;
            if( units::abs( BODYTEMP_NORM - desired ) < 2_C_delta ) {
                desired = BODYTEMP_NORM; // Ensure that it converges
            } else if( desired > BODYTEMP_HOT ) {
                desired = BODYTEMP_HOT; // Cap excess at sane temperature
            }
            if( desired < char_self.get_part_temp_conv( bp ) ) {
                // Too hot, can't help here
            } else if( desired < char_self.get_part_temp_conv( bp ) + bonus_warmth ) {
                // Use some heat, but not all of it
                char_self.set_part_temp_conv( bp, desired );
            } else {
                // Use all the heat
                char_self.mod_part_temp_conv( bp, bonus_warmth );
            }

            // Morale bonus for comfiness - only if actually comfy (not too warm/cold)
            // Spread the morale bonus in time.
            if( comfortable_warmth > 0_C_delta &&
                calendar::once_every( 1_minutes ) && char_self.get_effect_int( effect_cold ) == 0 &&
                char_self.get_effect_int( effect_hot ) == 0 &&
                char_self.get_part_temp_conv( bp ) > BODYTEMP_COLD && char_self.get_part_temp_conv( bp ) <= BODYTEMP_NORM ) {
                char_self.add_morale( morale_comfy, 1, 10, 2_minutes, 1_minutes, true );
            }
        }

        const units::temperature temp_before = char_self.get_part_temp_cur( bp );
        const units::temperature cur_temp_conv = char_self.get_part_temp_conv( bp );
        units::temperature_delta temp_difference = cur_temp_conv - temp_before;

        // This statement checks if we should be wearing our bonus warmth.
        // If, after all the warmth calculations, we should be, then we have to recalculate the temperature.
        if( clothing_warmth_adjusted_bonus > 0_C_delta &&
            ( ( cur_temp_conv + clothing_warmth_adjusted_bonus ) < BODYTEMP_HOT ||
              char_self.get_part_temp_cur( bp ) < BODYTEMP_COLD ) ) {
            char_self.mod_part_temp_conv( bp, clothing_warmth_adjusted_bonus );
            const units::temperature new_temp_conv = char_self.get_part_temp_conv( bp );
            temp_difference = new_temp_conv - char_self.get_part_temp_cur( bp );
        }

        // Finally apply the temperature changes, subject to decay.
        char_self.set_part_temp_cur( bp, temp_before + temp_difference * convergence_multiplier );

        const units::temperature temp_after = char_self.get_part_temp_cur( bp );
        // PENALTIES
        if( temp_after < BODYTEMP_FREEZING ) {
            char_self.add_effect( effect_cold, 1_turns, bp, true, 3 );
        } else if( temp_after < BODYTEMP_VERY_COLD ) {
            char_self.add_effect( effect_cold, 1_turns, bp, true, 2 );
        } else if( temp_after < BODYTEMP_COLD ) {
            char_self.add_effect( effect_cold, 1_turns, bp, true, 1 );
        } else if( temp_after > BODYTEMP_SCORCHING && !heat_immune ) {
            char_self.add_effect( effect_hot, 1_turns, bp, true, 3 );
            // if a main part and past the additional threshold for heat tolerance
            if( bp->main_part == bp.id() && temp_after > BODYTEMP_SCORCHING + BODYTEMP_THRESHOLD ) {
                char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 3 );
            } else {
                char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 2 );
            }
        } else if( temp_after > BODYTEMP_VERY_HOT && !heat_immune ) {
            char_self.add_effect( effect_hot, 1_turns, bp, true, 2 );
            // if a main part and past the additional threshold for heat tolerance
            if( bp->main_part == bp.id() && temp_after > BODYTEMP_VERY_HOT + BODYTEMP_THRESHOLD ) {
                char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 2 );
            } else {
                char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 1 );
            }
        } else if( temp_after > BODYTEMP_HOT && !heat_immune ) {
            char_self.add_effect( effect_hot, 1_turns, bp, true, 1 );
            // if a main part and past the additional threshold for heat tolerance
            if( bp->main_part == bp.id() && temp_after > BODYTEMP_HOT + BODYTEMP_THRESHOLD ) {
                char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 1 );
            } else {
                char_self.remove_effect( effect_hot_speed, bp );
            }
        } else {
            char_self.remove_effect( effect_cold, bp );
            char_self.remove_effect( effect_hot, bp );
            char_self.remove_effect( effect_hot_speed, bp );
        }

        ccb::domains::character::update_frostbite( char_self,  bp, bp_windpower, warmth_per_bp );

        // Warn the player if condition worsens.
        // To avoid flooding the log when a body part's temperature hovers around a
        // threshold, these messages are throttled: a message is shown if the body part
        // reaches a dangerous tier (freezing / red hot), if it reaches a different tier
        // than the one last announced for that part (a large or new change), or if enough
        // time has passed since the last message for that part. See temp_message_record.
        const auto temp_tier = []( const units::temperature & t ) -> int {
            if( t < BODYTEMP_FREEZING )
        {
            return -3;
        } else if( t < BODYTEMP_VERY_COLD )
        {
            return -2;
        } else if( t < BODYTEMP_COLD )
        {
            return -1;
        } else if( t > BODYTEMP_SCORCHING )
        {
            return 3;
        } else if( t > BODYTEMP_VERY_HOT )
        {
            return 2;
        } else if( t > BODYTEMP_HOT )
        {
            return 1;
        }
        return 0;
    };

    const int tier_before = temp_tier( temp_before );
        const int tier_after = temp_tier( temp_after );
        // Only warn when crossing a threshold in the worsening direction (further from comfort).
        const bool worsening = ( tier_after > 0 && tier_after > tier_before ) ||
                               ( tier_after < 0 && tier_after < tier_before );
        if( worsening ) {
            constexpr time_duration temp_message_cooldown = 5_minutes;
            const auto rec = char_self.body_state().temp_message_record.find( bp );
            const bool is_danger = tier_after <= -3 || tier_after >= 3;
            const bool new_tier = rec == char_self.body_state().temp_message_record.end() || rec->second.first != tier_after;
            const bool cooled_down = rec == char_self.body_state().temp_message_record.end() ||
                                     calendar::turn - rec->second.second >= temp_message_cooldown;
            if( is_danger || new_tier || cooled_down ) {
                switch( tier_after ) {
                    case -3:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_warning, _( "You feel your %s beginning to go numb from the cold!" ),
                                           body_part_name( bp ) );
                        break;
                    case -2:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_warning, _( "You feel your %s getting very cold." ),
                                           body_part_name( bp ) );
                        break;
                    case -1:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_warning, _( "You feel your %s getting chilly." ),
                                           body_part_name( bp ) );
                        break;
                    case 3:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_bad, _( "You feel your %s getting red hot from the heat!" ),
                                           body_part_name( bp ) );
                        break;
                    case 2:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_warning, _( "You feel your %s getting very hot." ),
                                           body_part_name( bp ) );
                        break;
                    case 1:
                        //~ %s is bodypart
                        char_self.add_msg_if_player( m_warning, _( "You feel your %s getting warm." ),
                                           body_part_name( bp ) );
                        break;
                    default:
                        break;
                }
                char_self.body_state().temp_message_record[bp] = std::make_pair( tier_after, calendar::turn );
            }
        }


        // Note: Numbers are based off of BODYTEMP at the top of weather.h
        // If torso is BODYTEMP_COLD which is 34C, the early stages of hypothermia begin
        // constant shivering will prevent the player from falling asleep.
        // Lowering this threshold to BODYTEMP_VERY_COLD because currently temp_cur is added up
        // by numbers that are in different unit.
        // Otherwise, if any other body part is BODYTEMP_VERY_COLD, or 31C
        // AND you have frostbite, then that also prevents you from sleeping
        if( char_self.in_sleep_state() && !char_self.has_effect( effect_narcosis ) ) {
            if( bp == body_part_torso && temp_after <= BODYTEMP_COLD && calendar::once_every( 1_hours ) ) {
                char_self.add_msg_if_player( m_warning, _( "You feel cold and shiver." ) );
            }
            if( temp_after <= BODYTEMP_VERY_COLD &&
                char_self.get_sleepiness() <= sleepiness_levels::DEAD_TIRED && !char_self.has_bionic( bio_sleep_shutdown ) ) {
                if( bp == body_part_torso ) {
                    char_self.add_msg_if_player( m_warning, _( "Your shivering prevents you from sleeping." ) );
                    char_self.wake_up();
                } else if( char_self.has_effect( effect_frostbite ) ) {
                    char_self.add_msg_if_player( m_warning,
                                       _( "You are too cold.  Your frostbite prevents you from sleeping." ) );
                    char_self.wake_up();
                }
            }
        }

        const units::temperature conv_temp = char_self.get_part_temp_conv( bp );
        // Warn the player that wind is going to be a problem.
        // But only if it can be a problem, no need to spam player with "wind chills your scorching body"
        if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -10 ) &&
            one_in( 200 ) ) {
            char_self.add_msg_if_player( m_bad, _( "The wind is making your %s feel quite cold." ),
                               body_part_name( bp ) );
        } else if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -20 ) &&
                   one_in( 100 ) ) {
            char_self.add_msg_if_player( m_bad,
                               _( "The wind is very strong; you should find some more wind-resistant clothing for your %s." ),
                               body_part_name( bp ) );
        } else if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -30 ) &&
                   one_in( 50 ) ) {
            char_self.add_msg_if_player( m_bad,
                               _( "Your clothing is not providing enough protection from the wind for your %s!" ),
                               body_part_name( bp ) );
        }
    }
}

void ccb::domains::character::update_frostbite( Character &char_self,  const bodypart_id &bp, const int FBwindPower,
                                  const std::map<bodypart_id, int> &warmth_per_bp )
{
    // FROSTBITE - only occurs to hands, feet, face
    /**

    Source : http://www.atc.army.mil/weather/windchill.pdf

    Temperature and wind chill are main factors, mitigated by clothing warmth. Each 10 warmth protects against 2C of cold.

    1200 turns in low risk, + 3 tics
    450 turns in moderate risk, + 8 tics
    50 turns in high risk, +72 tics

    Let's say frostnip @ 1800 tics, frostbite @ 3600 tics

    >> Chunked into 8 parts (http://imgur.com/xlTPmJF)
    -- 2 hour risk --
    Between 30F and 10F
    Between 10F and -5F, less than 20mph, -4x + 3y - 20 > 0, x : F, y : mph
    -- 45 minute risk --
    Between 10F and -5F, less than 20mph, -4x + 3y - 20 < 0, x : F, y : mph
    Between 10F and -5F, greater than 20mph
    Less than -5F, less than 10 mph
    Less than -5F, more than 10 mph, -4x + 3y - 170 > 0, x : F, y : mph
    -- 5 minute risk --
    Less than -5F, more than 10 mph, -4x + 3y - 170 < 0, x : F, y : mph
    Less than -35F, more than 10 mp
    **/

    const float player_local_temp = units::to_fahrenheit( get_weather().get_temperature( char_self.pos_bub() ) );
    const units::temperature temp_after = char_self.get_part_temp_cur( bp );

    if( bp == body_part_mouth || bp == body_part_foot_r ||
        bp == body_part_foot_l || bp == body_part_hand_r || bp == body_part_hand_l ) {
        // Handle the frostbite timer
        // Need temps in F, windPower already in mph
        int wetness_percentage = 100 * char_self.get_part_wetness_percentage( bp ); // 0 - 100
        // Warmth gives a slight buff to temperature resistance
        // Wetness gives a heavy nerf to temperature resistance
        double adjusted_warmth = warmth_per_bp.at( bp ) - wetness_percentage;
        int Ftemperature = static_cast<int>( player_local_temp + 0.2 * adjusted_warmth );

        int intense = char_self.get_effect_int( effect_frostbite, bp );

        // This has been broken down into 8 zones
        // Low risk zones (stops at frostnip)
        if( temp_after < BODYTEMP_COLD && ( ( Ftemperature < 30 && Ftemperature >= 10 ) ||
                                            ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower < 20 &&
                                              -4 * Ftemperature + 3 * FBwindPower - 20 >= 0 ) ) ) {
            if( char_self.get_part_frostbite_timer( bp ) < 2000 ) {
                char_self.mod_part_frostbite_timer( bp, 3 );
            }
            if( one_in( 100 ) && !char_self.has_effect( effect_frostbite, bp.id() ) ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostnipped in the next few hours." ),
                                   body_part_name( bp ) );
            }
            // Medium risk zones
        } else if( temp_after < BODYTEMP_COLD &&
                   ( ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower < 20 &&
                       -4 * Ftemperature + 3 * FBwindPower - 20 < 0 ) ||
                     ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower >= 20 ) ||
                     ( Ftemperature < -5 && FBwindPower < 10 ) ||
                     ( Ftemperature < -5 && FBwindPower >= 10 &&
                       -4 * Ftemperature + 3 * FBwindPower - 170 >= 0 ) ) ) {
            char_self.mod_part_frostbite_timer( bp, 8 );
            if( one_in( 100 ) && intense < 2 ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostbitten within the hour!" ),
                                   body_part_name( bp ) );
            }
            // High risk zones
        } else if( temp_after < BODYTEMP_COLD &&
                   ( ( Ftemperature < -5 && FBwindPower >= 10 &&
                       -4 * Ftemperature + 3 * FBwindPower - 170 < 0 ) ||
                     ( Ftemperature < -35 && FBwindPower >= 10 ) ) ) {
            char_self.mod_part_frostbite_timer( bp, 72 );
            if( one_in( 100 ) && intense < 2 ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostbitten any minute now!" ),
                                   body_part_name( bp ) );
            }
            // Risk free, so reduce frostbite timer
        } else {
            char_self.mod_part_frostbite_timer( bp, -3 );
        }

        int frostbite_timer = char_self.get_part_frostbite_timer( bp );
        // Handle the bestowing of frostbite
        if( frostbite_timer < 0 ) {
            char_self.set_part_frostbite_timer( bp, 0 );
        } else if( frostbite_timer > 4200 ) {
            // This ensures that the player will recover in at most 3 hours.
            char_self.set_part_frostbite_timer( bp, 4200 );
        }
        frostbite_timer = char_self.get_part_frostbite_timer( bp );
        // Frostbite, no recovery possible
        if( frostbite_timer >= 3600 ) {
            char_self.add_effect( effect_frostbite, 1_turns, bp, true, 2 );
            char_self.remove_effect( effect_frostbite_recovery, bp );
            // Else frostnip, add recovery if we were frostbitten
        } else if( frostbite_timer >= 1800 ) {
            if( intense == 2 ) {
                char_self.add_effect( effect_frostbite_recovery, 1_turns, bp, true );
            }
            char_self.add_effect( effect_frostbite, 1_turns, bp, true, 1 );
            // Else fully recovered
        } else if( frostbite_timer == 0 ) {
            char_self.remove_effect( effect_frostbite, bp );
            char_self.remove_effect( effect_frostbite_recovery, bp );
        }
    }
}

void ccb::domains::character::update_stomach( Character &char_self,  const time_point &from, const time_point &to )
{
    const needs_rates rates = ccb::domains::character::calc_needs_rates( char_self );
    // No food/thirst/sleepiness clock at all
    const bool debug_ls = char_self.has_trait( trait_DEBUG_LS );
    const bool foodless = debug_ls || !ccb::domains::character::needs_food( char_self );
    const bool no_thirst = char_self.has_flag( json_flag_NO_THIRST );
    const bool mycus = char_self.has_trait( trait_M_DEPENDENT );
    const float kcal_per_time = ccb::domains::character::get_bmr( char_self ) / ( 12.0f * 24.0f );
    const int five_mins = ticks_between( from, to, 5_minutes );
    const int half_hours = ticks_between( from, to, 30_minutes );
    const units::volume stomach_capacity = char_self.metabolism().stomach.capacity( char_self );

    if( five_mins > 0 ) {
        // Digest nutrients in stomach, they are destined for the guts (except water)
        food_summary digested_to_guts = char_self.metabolism().stomach.digest( char_self, rates, five_mins, half_hours );
        // Digest nutrients in guts, they will be distributed to needs levels
        food_summary digested_to_body = char_self.metabolism().guts.digest( char_self, rates, five_mins, half_hours );
        // Water from stomach skips guts and gets absorbed by body
        char_self.mod_thirst( -units::to_milliliter<int>( digested_to_guts.water ) / 5 );
        // For vitamins, normal vitamins go through guts.
        // However, drug vitamins skip guts and get absorbed directly into the body.
        for( const auto &vitamin : digested_to_guts.nutr.vitamins() ) {
            // collect all drug vitamins in a map
            std::map<vitamin_id, int> drug_vitamins;
            const vitamin_type &vitamin_type = vitamin.first->type();
            if( vitamin_type == vitamin_type::DRUG ) {
                drug_vitamins[vitamin.first] = vitamin.second;
            }
            ccb::domains::character::vitamins_mod( char_self,  char_self.effect_vitamin_mod( drug_vitamins ) );
        }

        char_self.metabolism().guts.ingest( digested_to_guts );

        char_self.mod_stored_kcal( digested_to_body.nutr.kcal() );
        ccb::domains::character::vitamins_mod( char_self,  char_self.effect_vitamin_mod( digested_to_body.nutr.vitamins() ) );
        char_self.log_activity_level( char_self.metabolism().activity_history.average_activity() );

        if( !foodless && rates.hunger > 0.0f ) {
            char_self.mod_hunger( roll_remainder( rates.hunger * five_mins ) );
            // instead of hunger keeping track of how you're living, burn calories instead
            // Explicitly floor it here, the int cast will do so anyways
            ccb::domains::character::mod_stored_calories( char_self,  -std::floor( five_mins * kcal_per_time * 1000 ) );
        }
    }
    // if foodless no need to calc hunger, and set hunger_effect
    if( foodless ) {
        return;
    }
    if( char_self.metabolism().stomach.time_since_ate() > 10_minutes ) {
        if( char_self.metabolism().stomach.contains() >= stomach_capacity && char_self.get_hunger() > -61 ) {
            // you're engorged! your stomach is full to bursting!
            char_self.set_hunger( -61 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 2 && char_self.get_hunger() > -21 ) {
            // full
            char_self.set_hunger( -21 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 8 && char_self.get_hunger() > -1 ) {
            // that's really all the food you need to feel full
            char_self.set_hunger( -1 );
        } else if( char_self.metabolism().stomach.contains() == 0_ml ) {
            if( char_self.metabolism().guts.get_calories() == 0 && char_self.get_stored_kcal() < char_self.get_healthy_kcal() && char_self.get_hunger() < 300 ) {
                // there's no food except what you have stored in fat
                char_self.set_hunger( 300 );
            } else if( char_self.get_hunger() < 100 && ( ( char_self.metabolism().guts.get_calories() == 0 &&
                                                 char_self.get_stored_kcal() >= char_self.get_healthy_kcal() ) || char_self.get_stored_kcal() < char_self.get_healthy_kcal() ) ) {
                char_self.set_hunger( 100 );
            } else if( char_self.get_hunger() < 0 ) {
                char_self.set_hunger( 0 );
            }
        }
    } else
        // you fill up when you eat fast, but less so than if you eat slow
        // if you just ate but your stomach is still empty it will still
        // delay your filling up (drugs?)
    {
        if( char_self.metabolism().stomach.contains() >= stomach_capacity && char_self.get_hunger() > -61 ) {
            // you're engorged! your stomach is full to bursting!
            char_self.set_hunger( -61 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity * 3 / 4 && char_self.get_hunger() > -21 ) {
            // full
            char_self.set_hunger( -21 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 2 && char_self.get_hunger() > -1 ) {
            // that's really all the food you need to feel full
            char_self.set_hunger( -1 );
        } else if( char_self.metabolism().stomach.contains() > 0_ml && char_self.get_kcal_percent() > 0.95 ) {
            // usually eating something cools your hunger
            char_self.set_hunger( 0 );
        }
    }

    if( !foodless && rates.thirst > 0.0f ) {
        char_self.mod_thirst( roll_remainder( rates.thirst * five_mins ) );
    }
    // Mycus and Metabolic Rehydration makes thirst unnecessary
    // since water is not limited by intake but by absorption, we can just set thirst to zero
    if( mycus || no_thirst ) {
        char_self.set_thirst( 0 );
    }

    const bool calorie_deficit = ccb::domains::character::has_calorie_deficit( char_self );
    const units::volume contains = char_self.metabolism().stomach.contains();
    const units::volume cap = char_self.metabolism().stomach.capacity( char_self );

    efftype_id hunger_effect;
    // i ate just now!
    const bool just_ate = char_self.metabolism().stomach.time_since_ate() < 15_minutes;
    // i ate a meal recently enough that i shouldn't need another meal
    const bool recently_ate = char_self.metabolism().stomach.time_since_ate() < 3_hours;
    // Hunger effect should intensify whenever stomach contents decreases, last eaten time increases, or calorie deficit intensifies.
    if( calorie_deficit ) {
        //              just_ate    recently_ate
        //              <15 min     <3 hrs      >=3 hrs
        // >= cap       engorged    engorged    engorged
        // > 3/4 cap    full        full        full
        // > 1/2 cap    satisfied   v. hungry   famished/(near)starving
        // <= 1/2 cap   hungry      v. hungry   famished/(near)starving
        if( char_self.metabolism().stomach.would_be_engorged_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_engorged;
        } else if( char_self.metabolism().stomach.would_be_full_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_full;
        } else if( just_ate && contains > cap / 2 ) {
            hunger_effect = effect_hunger_satisfied;
        } else if( just_ate ) {
            hunger_effect = effect_hunger_hungry;
        } else if( recently_ate ) {
            hunger_effect = effect_hunger_very_hungry;
        } else if( char_self.get_bmi_fat() < character_weight_category::underweight ) {
            hunger_effect = effect_hunger_near_starving;
        } else if( char_self.get_bmi_fat() < character_weight_category::emaciated ) {
            hunger_effect = effect_hunger_starving;
        } else {
            hunger_effect = effect_hunger_famished;
        }
    } else {
        //              just_ate    recently_ate
        //              <15 min     <3 hrs      >=3 hrs
        // >= 5/6 cap   engorged    engorged    engorged
        // > 11/20 cap  full        full        full
        // >= 3/8 cap   satisfied   satisfied   blank
        // > 0          blank       blank       blank
        // 0            blank       blank       (v.) hungry
        if( char_self.metabolism().stomach.would_be_engorged_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_engorged;
        } else if( char_self.metabolism().stomach.would_be_full_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_full;
        } else if( recently_ate && contains >= cap * 3 / 8 ) {
            hunger_effect = effect_hunger_satisfied;
        } else if( recently_ate || contains > 0_ml ) {
            hunger_effect = effect_hunger_blank;
        } else if( char_self.get_bmi_fat() > character_weight_category::overweight ) {
            hunger_effect = effect_hunger_hungry;
        } else {
            hunger_effect = effect_hunger_very_hungry;
        }
    }
    if( char_self.has_effect_with_flag( json_flag_HUNGER_DISRUPTION ) ) {
        hunger_effect = effect_hunger_blank;
    }
    if( !char_self.has_effect( hunger_effect ) ) {
        char_self.remove_effect( effect_hunger_engorged );
        char_self.remove_effect( effect_hunger_full );
        char_self.remove_effect( effect_hunger_satisfied );
        char_self.remove_effect( effect_hunger_hungry );
        char_self.remove_effect( effect_hunger_very_hungry );
        char_self.remove_effect( effect_hunger_near_starving );
        char_self.remove_effect( effect_hunger_starving );
        char_self.remove_effect( effect_hunger_famished );
        char_self.remove_effect( effect_hunger_blank );
        char_self.add_effect( hunger_effect, 24_hours, true );
    }
}

bodypart_id ccb::domains::character::body_window( const Character &char_self,  const std::string &menu_header,
                                    bool show_all, bool precise,
                                    int normal_bonus, int /* head_bonus */, int /* torso_bonus */,
                                    int bleed, float bite, float infect, float bandage_power, float disinfectant_power )
{
    /* This struct establishes some kind of connection between the hp_part (which can be healed and
     * have HP) and the body_part. Note that there are more body_parts than hp_parts. For example:
     * Damage to bp_head, bp_eyes and bp_mouth is all applied on the HP of hp_head. */
    struct healable_bp {
        mutable bool allowed;
        bodypart_id bp;
        std::string name; // Translated name as it appears in the menu.
        int bonus;
    };

    std::vector<healable_bp> parts;
    for( const bodypart_id &part : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        // TODO: figure out how to do head and torso bonus?
        parts.push_back( { false, part, part->name.translated(), normal_bonus } );
    }

    int max_bp_name_len = 0;
    for( const healable_bp &e : parts ) {
        max_bp_name_len = std::max( max_bp_name_len, utf8_width( e.name ) );
    }

    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.desc_enabled = true;
    cfg.text = menu_header;
    cfg.hilight_disabled = true;
    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> menu_opts;
    menu_opts.reserve( parts.size() );
    bool is_valid_choice = false;
    int default_selection_idx = 0;
    int default_selection_treatment_rank = 0;

    // If this is an NPC, the player is the one examining them and so the fact
    // that they can't self-diagnose effectively doesn't matter
    bool no_feeling = char_self.is_avatar() && char_self.has_flag( json_flag_PAIN_IMMUNE );

    for( size_t i = 0; i < parts.size(); i++ ) {
        const healable_bp &e = parts[i];
        const bodypart_id &bp = e.bp;
        const int maximal_hp = char_self.get_part_hp_max( bp );
        const int current_hp = char_self.get_part_hp_cur( bp );
        const float cur_hp_pcnt = current_hp / static_cast<float>( maximal_hp );
        // This will c_light_gray if the part does not have any effects cured by the item/effect
        // (e.g. it cures only bites, but the part does not have a bite effect)
        const nc_color state_col = display::limb_color( char_self, bp, bleed > 0, bite > 0.0f, infect > 0.0f );
        const bool has_curable_effect = state_col != c_light_gray;
        // The same as in the main UI sidebar. Independent of the capability of the healing item/effect!
        const nc_color all_state_col = display::limb_color( char_self, bp, true, true, true );
        // Broken means no HP can be restored, it requires surgical attention.
        const bool limb_is_broken = char_self.is_limb_broken( bp );
        const bool limb_is_mending = char_self.worn_with_flag( flag_SPLINT, bp );
        // How much this treatment would help, if applied to this bodypart.
        // The value itself is just a sorting number and has no actual meaning in itself, but is roughly ranged at:
        // 0-30=bandage, 30-60=disinfectant, 60-70=bitten/infected, 70-80=bleeding
        // A high value means that this bodypart should be prioritized to get this
        // treatment, and is likely to be selected as default in the ui.
        int treatment_rank = 0;

        if( show_all || has_curable_effect ) { // NOLINT(bugprone-branch-clone)
            e.allowed = true;
        } else if( limb_is_broken ) { // NOLINT(bugprone-branch-clone)
            e.allowed = false;
        } else if( current_hp < maximal_hp && ( e.bonus != 0 || bandage_power > 0.0f  ||
                                                disinfectant_power > 0.0f ) ) {
            e.allowed = true;
        } else {
            e.allowed = false;
        }

        std::string msg;
        std::string desc;
        bool bleeding = char_self.has_effect( effect_bleed, bp.id() );
        bool bitten = char_self.has_effect( effect_bite, bp.id() );
        bool infected = char_self.has_effect( effect_infected, bp.id() );
        bool bandaged = char_self.has_effect( effect_bandaged, bp.id() );
        const int b_power = char_self.get_effect_int( effect_bandaged, bp );
        const int d_power = char_self.get_effect_int( effect_disinfected, bp );
        int new_b_power = static_cast<int>( std::floor( bandage_power ) );
        if( bandaged ) {
            const effect &eff = char_self.get_effect( effect_bandaged, bp );
            if( new_b_power > eff.get_max_intensity() ) {
                new_b_power = eff.get_max_intensity();
            }

        }
        int new_d_power = static_cast<int>( std::floor( disinfectant_power ) );

        const auto &aligned_name = std::string( max_bp_name_len - utf8_width( e.name ), ' ' ) + e.name;
        std::string hp_str;
        if( limb_is_mending ) {
            desc += colorize( _( "It is broken, but has been set, and just needs time to heal." ),
                              c_blue ) + "\n";
            if( no_feeling ) {
                hp_str = colorize( "==%==", c_blue );
            } else {
                const effect &eff = char_self.get_effect( effect_mending, bp );
                const int mend_perc = eff.is_null() ? 0.0 : 100 * eff.get_duration() / eff.get_max_duration();

                const int num = mend_perc / 20;
                hp_str = colorize( std::string( num, '#' ) + std::string( 5 - num, '=' ), c_blue );
                if( precise ) {
                    hp_str = string_format( "%s %3d%%", hp_str, mend_perc );
                }
            }
        } else if( limb_is_broken ) {
            desc += colorize( _( "It is broken.  It needs a splint or surgical attention." ), c_red ) + "\n";
            hp_str = "==%==";
        } else if( no_feeling ) {
            if( cur_hp_pcnt < 0.125f ) {
                hp_str = colorize( _( "Very Bad" ), c_red );
            } else if( cur_hp_pcnt < 0.375f ) {
                hp_str = colorize( _( "Bad" ), c_light_red );
            } else if( cur_hp_pcnt < 0.625f ) {
                hp_str = colorize( _( "So-so" ), c_yellow );
            } else if( cur_hp_pcnt < 0.875f ) {
                hp_str = colorize( _( "Okay" ), c_light_green );
            } else {
                hp_str = colorize( _( "Good" ), c_green );
            }
        } else {
            std::pair<std::string, nc_color> h_bar = get_hp_bar( current_hp, maximal_hp, false );
            hp_str = colorize( h_bar.first, h_bar.second ) +
                     colorize( std::string( 5 - utf8_width( h_bar.first ), '.' ), c_white );

            if( precise ) {
                hp_str = string_format( "%s %3d/%d", hp_str, current_hp, maximal_hp );
            }
        }
        msg += colorize( aligned_name, all_state_col ) + " " + hp_str;

        // BLEEDING block
        if( bleeding ) {
            const int bleeding_intensity = char_self.get_effect_int( effect_bleed, bp );
            desc += string_format( _( "Bleeding: %s" ),
                                   colorize( char_self.get_effect( effect_bleed, bp ).get_speed_name(),
                                             colorize_bleeding_intensity( bleeding_intensity ) ) );
            if( bleed > 0 ) {
                int percent = static_cast<int>( bleed * 100 / bleeding_intensity );
                percent = std::min( percent, 100 );
                desc += " -> " + colorize( string_format( _( "%d %% improvement" ), percent ), c_green );
                treatment_rank += 70 + bleeding_intensity;
            }
            desc += "\n";
        }

        // BANDAGE block
        if( e.allowed && ( new_b_power > 0 || b_power > 0 ) ) {
            desc += string_format( _( "Bandaged: %s" ), texitify_healing_power( b_power ) );
            if( new_b_power > 0 ) {
                desc += string_format( " -> %s", texitify_healing_power( new_b_power ) );
                if( new_b_power <= b_power ) {
                    desc += _( " (no improvement)" );
                } else {
                    treatment_rank += ( 1 - cur_hp_pcnt ) * 10; // lower hp percent -> higher rank
                    treatment_rank += new_b_power - b_power; // bandage improvement -> higher rank
                    treatment_rank += b_power == 0 ? 10 : 0; // no previous bandage -> higher rank
                }
            }
            desc += "\n";
        }

        // DISINFECTANT block
        if( e.allowed && ( d_power > 0 || new_d_power > 0 ) ) {
            desc += string_format( _( "Disinfected: %s" ), texitify_healing_power( d_power ) );
            if( new_d_power > 0 ) {
                desc += string_format( " -> %s",  texitify_healing_power( new_d_power ) );
                if( new_d_power <= d_power ) {
                    desc += _( " (no improvement)" );
                } else {
                    treatment_rank += 30 + ( 1 - cur_hp_pcnt ) * 10; // lower hp percent -> higher rank
                    treatment_rank += new_d_power - d_power; // better disinfectant -> higher rank
                    treatment_rank += d_power == 0 ? 10 : 0; // not previously disinfected -> higher rank
                }
            }
            desc += "\n";
        }

        // BITTEN block
        if( bitten ) {
            desc += string_format( "%s: ", char_self.get_effect( effect_bite, bp ).get_speed_name() );
            if( bite > 0 ) {
                desc += colorize( string_format( _( "Chance to clean and disinfect: %d %%" ),
                                                 static_cast<int>( bite * 100 ) ), c_light_green );
                treatment_rank += 60 + bite * 10;
            } else {
                desc += colorize( _( "It has a deep bite wound that needs cleaning." ), c_red );
            }
            desc += "\n";
        }

        // INFECTED block
        if( infected ) {
            desc += string_format( "%s: ", char_self.get_effect( effect_infected, bp ).get_speed_name() );
            if( infect > 0 ) {
                desc += colorize( string_format( _( "Chance to cure infection: %d %%" ),
                                                 static_cast<int>( infect * 100 ) ), c_light_green ) + "\n";
                treatment_rank += 60 + infect * 10;
            } else {
                desc += colorize(
                            _( "It has a deep wound that looks to have a septic infection.  Antibiotics might be required." ),
                            c_red );
            }
            desc += "\n";
        }
        // END of blocks

        if( ( !e.allowed && !limb_is_broken ) || ( show_all && current_hp == maximal_hp &&
                !limb_is_broken && !bitten && !infected && !bleeding ) ) {
            desc += colorize( _( "Healthy." ), c_green ) + "\n";
        }
        if( !e.allowed ) {
            desc += colorize( _( "You don't expect any effect from using this." ), c_yellow );
        } else {
            is_valid_choice = true;
            if( treatment_rank > default_selection_treatment_rank ) {
                // the bodypart with the highest rank should be selected as default
                default_selection_treatment_rank = treatment_rank;
                default_selection_idx = i;
            }
        }
        menu_opts.push_back( { static_cast<int>( i ), bp.id().str(), msg, e.allowed, -1, desc } );
    }

    if( !is_valid_choice ) { // no body part can be chosen for this item/effect
        menu_opts.clear();
        cfg.desc_enabled = false;
        cfg.text = _( "No limb would benefit from it." );
        menu_opts.push_back( {
            static_cast<int>( parts.size() ), "cancel", _( "Cancel" ), true, 'q'
        } );
    } else {
        cfg.initial_selected = default_selection_idx;
    }

    const int ret = ccb::legacy_frontends::menus::choose_gameplay_menu(
                        "character_body::body_window", cfg, menu_opts );
    if( ret >= 0 && static_cast<size_t>( ret ) < parts.size() &&
        parts[ret].allowed ) {
        return parts[ret].bp;
    } else {
        return bodypart_str_id::NULL_ID();
    }
}

float ccb::domains::character::get_heartrate_index( const Character &char_self )
{
    return char_self.body_state().heart_rate_index;
}

void ccb::domains::character::set_heartrate_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().heart_rate_effect_mod = mod;
}

void ccb::domains::character::modify_heartrate_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().heart_rate_effect_mod += mod;
}

int ccb::domains::character::get_heartrate_effect_mod( const Character &char_self )
{
    return char_self.body_state().heart_rate_effect_mod;
}

void ccb::domains::character::update_heartrate_index( Character &char_self )
{
    // The following code was adapted from the heartrate function, which will now probably need to be rewritten to be based on the heartrate index.

    //COLDBLOOD dependencies, works almost same way as temperature effect for speed.
    const float player_local_temp = units::to_fahrenheit( get_weather().get_temperature( char_self.pos_bub() ) );
    float temperature_modifier = 0.0f;
    if( char_self.has_flag( json_flag_COLDBLOOD ) ) {
        temperature_modifier = 0.002f;
    }
    if( char_self.has_flag( json_flag_COLDBLOOD2 ) ) {
        temperature_modifier = 0.00333f;
    }
    if( char_self.has_flag( json_flag_COLDBLOOD3 ) || char_self.has_flag( json_flag_ECTOTHERM ) ) {
        temperature_modifier = 0.005f;
    }
    const float hr_temp_mod = ( player_local_temp - 65 ) * temperature_modifier;
    const float stamina_level = static_cast<float>( char_self.get_stamina() ) / char_self.get_stamina_max();
    // The influence of stamina on heartrate seemeed excessive and was toned down.
    const float hr_stamina_mod = 1.6f * ( 1.0f - stamina_level );

    const int stim_level = char_self.get_stim();
    float hr_stim_mod = 0.0f;
    if( stim_level > 0 ) {
        //that's asymptotical function that is equal to 1 at around 30 stim level
        //and slows down all the time almost reaching 2.
        //Tweaking x*x multiplier will accordingly change effect accumulation
        hr_stim_mod = 2 - 2 / ( 1 + 0.001 * stim_level * stim_level );
    }
    float hr_nicotine_mod = 0.0f;
    if( char_self.has_effect( effect_cig ) ) {
        //Nicotine-induced tachycardia.  The excess effect is permanent, so compare
        //nicotine load to tolerance: 1 unit decays per vitamin rate, 10 min = 2 units.
        if( char_self.vitamin_get( vitamin_nicotine ) >
            2 * ( ccb::domains::character::addiction_level( char_self,  addiction_nicotine ) + 1 ) ) {
            hr_nicotine_mod = 0.2f;
        } else {
            hr_nicotine_mod = 0.1f;
        }
    }
    float hr_caffeine_mod = 0.0f;
    if( char_self.has_effect( effect_caffeine_eff ) ) {
        //Caffeine overdose causes palpitations; severe caffeine toxicity causes tachycardia and arrhythmia.
        const int caff_int = char_self.get_effect( effect_caffeine_eff ).get_intensity();
        if( caff_int >= 3 ) {
            hr_caffeine_mod = 0.1f;
        }
        if( caff_int >= 4 ) {
            hr_caffeine_mod = 0.3f;
        }
    }
    // ********************
    // diff ratio goes from 3.0 to 1.0. This should correspond to a natural decrease of around 20% bpm at max fitness.
    // however this ratio should also increase cardiac output, as the heart is more efficient. So lower bpm, same CO.
    //const float cardio_fit = get_cardiofit();
    //const float max_cardio_fit = get_cardio_acc_base();
    //const float diff = max_cardio_fit / cardio_fit;
    //const float hr_health_mod = ( diff - 3.0f ) * 0.1f;
    // ********************
    //  EDIT: It is a better idea to change the actual avg_nat_bpm that this index is multiplied by, rather than changing this index.
    //  This way, it won't have any direct health effects, which makes more sense.
    //  I am leaving the code above commented in case anyone thinks it should be restored.

    // Pain simply adds 1% per point after it reaches 5 (that's arbitrary)
    // this seems weird -- A character with brachycardia shouldn't be able to just hurt themselves to fix it.
    const int cur_pain = char_self.get_perceived_pain();
    float hr_pain_mod = 0.0f;
    if( cur_pain > 5 ) {
        hr_pain_mod = 0.01 * ( cur_pain - 5 );
    }
    // clamp to a reasonable 30% increase in heart rate.
    if( hr_pain_mod > 0.3f ) {
        hr_pain_mod = 0.3f;
    }

    float hr_adrenaline_mod = 0.0f;
    if( char_self.has_effect( effect_adrenaline ) ) {
        const int adrenaline_level = char_self.get_effect_int( effect_adrenaline );
        // at adrenaline level 0, do nothing.
        // at adrenaline level 1, decrease heart rate by 10% (comedown).
        // at adrenaline level 2, increase heart rate by 20% (woooo!).
        if( adrenaline_level == 1 ) {
            hr_adrenaline_mod = -0.1f;
        } else if( adrenaline_level == 2 ) {
            hr_adrenaline_mod = 0.2f;
        }
    }

    // if under the effect of a betablocker, decrease hr_adrenaline_mod and hr_pain_mod
    if( char_self.has_effect( effect_betablock ) ) {
        const int betablock_level = char_self.get_effect_int( effect_betablock );
        // at betablock level 1, reduce by 60%
        // at betablock level 2, 80%.
        // at betablock level 3, 100%.
        float betablock_mod = 1.0f;
        if( betablock_level == 1 ) {
            betablock_mod = 0.4f;
        } else if( betablock_level == 2 ) {
            betablock_mod = 0.2f;
        } else if( betablock_level == 3 ) {
            betablock_mod = 0.0f;
        }
        hr_adrenaline_mod *= betablock_mod;
        hr_pain_mod *= betablock_mod;
    }

    // activity mods are "non-direct" and should not affect heart rate that much. Clamp their effect to 70%.
    // this means you cannot actually have serious tachycardia by just working out too much while in pain.
    float hr_activity_mods = hr_adrenaline_mod + hr_pain_mod + hr_stamina_mod;
    if( hr_activity_mods > 0.7f ) {
        hr_activity_mods = 0.7f;
    }

    // TODO: implement support for HR increasing to compensate for low BP.
    // it seems that heart rate and blood pressure changes are not linear - the heart is unreasonably efficient at
    // increasing/decreasing blood pressure, as the geometry of blood vessels also changes. This means that at low
    // bp, we can consider that a rise in x in heart rate index might cause more than x blood pressure index change as
    // blood vessels constrict, but at higher bp, a rise in x in heart rate index might cause less than x blood pressure
    // index change as blood vessels dilate. In other words, your blood pressure doesn't double when you're exercising.
    const float hr_bp_loss_mod = 0.0f;

    const int effect_mod = ccb::domains::character::get_heartrate_effect_mod( char_self );
    // heartrate effect is an integer.  Div by 10000 currently.(HR mod of 200 in JSON becomes 2%).
    constexpr float HR_EFFECT_INT_TO_FLOAT_MULT = 0.0001f;
    const float hr_effect_mod = effect_mod * HR_EFFECT_INT_TO_FLOAT_MULT;

    char_self.body_state().heart_rate_index = 1.0f + hr_temp_mod + hr_activity_mods + hr_stim_mod + hr_nicotine_mod
                       + hr_caffeine_mod + hr_bp_loss_mod + hr_effect_mod;
}

float ccb::domains::character::get_bloodvol_index( const Character &char_self )
{
    return char_self.body_state().blood_vol_index;
}


void ccb::domains::character::update_bloodvol_index( Character &char_self )
{
    // vitamin_blood ranges from -50k(death) to 0(no hypovolemia).
    char_self.body_state().blood_vol_index = 1.0f - ( static_cast<float>( char_self.vitamin_get( vitamin_blood ) ) / static_cast<float>
                               ( vitamin_blood->min() ) );
}

float ccb::domains::character::get_circulation_resistance( const Character &char_self )
{
    return char_self.body_state().circulation_resistance;
}

void ccb::domains::character::set_bp_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().bp_effect_mod = mod;
}

void ccb::domains::character::modify_bp_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().bp_effect_mod += mod;
}

int ccb::domains::character::get_bp_effect_mod( const Character &char_self )
{
    return char_self.body_state().bp_effect_mod;
}

void ccb::domains::character::update_circulation_resistance( Character &char_self )
{
    const int bp_effect_mod = ccb::domains::character::get_bp_effect_mod( char_self );
    constexpr float BP_EFFECT_INT_TO_FLOAT_MULT = 0.0001f;
    const float bp_item_effect_mod = bp_effect_mod * BP_EFFECT_INT_TO_FLOAT_MULT;

    // should also be affected by stance.
    // DOI: 10.1111/j.1365-2702.2005.01494.x
    // when prone, 8% higher than standing.
    float bp_stance_mod = 0.0f;
    if( char_self.is_prone() ) {
        bp_stance_mod = 0.08f;
    }

    char_self.body_state().circulation_resistance = 1.0f + bp_item_effect_mod + bp_stance_mod;
}

void ccb::domains::character::update_circulation( Character &char_self )
{
    ccb::domains::character::update_circulation_resistance( char_self );
    char_self.body_state().circulation = ccb::domains::character::get_bloodvol_index( char_self ) * ccb::domains::character::get_heartrate_index( char_self ) * ccb::domains::character::get_circulation_resistance( char_self );
    //Incredibly annoying debug function - don't forget to comment out before merge!
    //if( circulation < 0.8 ) {
    //    debugmsg( "Low blood pressure: " + std::to_string(circulation_resistance) + " " + std::to_string(
    //                  get_bloodvol_index() ) + " " + std::to_string( get_heartrate_index() ) );
    //} else if( circulation > 2.0 ) {
    //    debugmsg( "High blood pressure" + std::to_string(circulation_resistance) + " " + std::to_string(
    //                  get_bloodvol_index() ) + " " + std::to_string( get_heartrate_index() ) );
    //}

    //debugmsg( "Blood INFO: " + std::to_string( circulation_resistance ) + " " + std::to_string(
    //              get_bloodvol_index() ) + " " + std::to_string( get_heartrate_index() ) );
}

float ccb::domains::character::get_respiration_rate( const Character &char_self )
{
    return char_self.body_state().respiration_rate;
}

int ccb::domains::character::get_respiration_effect_mod( const Character &char_self )
{
    return char_self.body_state().resp_rate_effect_mod;
}

void ccb::domains::character::modify_respiration_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().resp_rate_effect_mod += mod;
}

void ccb::domains::character::set_respiration_effect_mod( Character &char_self,  int mod )
{
    char_self.body_state().resp_rate_effect_mod = mod;
}

void ccb::domains::character::update_respiration_rate( Character &char_self )
{
    const int effect_mod = ccb::domains::character::get_respiration_effect_mod( char_self );
    constexpr float RESP_EFFECT_INT_TO_FLOAT_MULT = 0.0001f;
    char_self.body_state().respiration_rate = 1.0f + effect_mod * RESP_EFFECT_INT_TO_FLOAT_MULT;
}

bool ccb::domains::character::has_sub_bodypart( const Character &char_self,  const sub_bodypart_id &sbp )
{
    bool character_has_sub_part = false;
    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        for( const sub_bodypart_id sub_part : part->sub_parts ) {
            if( sub_part == sbp ) {
                character_has_sub_part = true;
                break;
            }
        }
    }
    return character_has_sub_part;
}
