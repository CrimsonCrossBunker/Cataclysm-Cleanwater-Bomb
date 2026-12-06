#include "domains/character/character_body_split_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/map/mapdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"

static const addiction_id addiction_nicotine( "nicotine" );
static const character_modifier_id
character_modifier_stamina_recovery_breathing_mod( "stamina_recovery_breathing_mod" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_betablock( "betablock" );
static const efftype_id effect_caffeine_eff( "caffeine_eff" );
static const efftype_id effect_cig( "cig" );
static const efftype_id effect_hypovolemia( "hypovolemia" );
static const efftype_id effect_wet( "wet" );
static const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
static const json_character_flag json_flag_COLDBLOOD( "COLDBLOOD" );
static const json_character_flag json_flag_COLDBLOOD2( "COLDBLOOD2" );
static const json_character_flag json_flag_COLDBLOOD3( "COLDBLOOD3" );
static const json_character_flag json_flag_ECTOTHERM( "ECTOTHERM" );
static const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );
static const trait_id trait_CHITIN_FUR( "CHITIN_FUR" );
static const trait_id trait_CHITIN_FUR2( "CHITIN_FUR2" );
static const trait_id trait_CHITIN_FUR3( "CHITIN_FUR3" );
static const trait_id trait_FELINE_FUR( "FELINE_FUR" );
static const trait_id trait_FUR( "FUR" );
static const trait_id trait_LIGHTFUR( "LIGHTFUR" );
static const trait_id trait_LUPINE_FUR( "LUPINE_FUR" );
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
            char_self.mod_part_wetness( bp, roll_remainder( char_self.world(),  dry_per_turn ) * -1 );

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
    update_body( calendar::now( world() ) - 1_turns, calendar::now( world() ) );
    last_updated = calendar::now( world() );
}

namespace
{

void update_body_sleep_tracking( Character &ch, const time_point &from, const time_point &to )
{
    const bool was_sleeping = ch.get_value( "was_sleeping" ).str() == "true";
    if( ch.in_sleep_state() && was_sleeping ) {
        needs_rates tmp_rates;
        ccb::domains::character::calc_sleep_recovery_rate( ch, tmp_rates );
        const int sleepiness_regen_rate = tmp_rates.recovery;
        const time_duration effective_time_slept = ( to - from ) * sleepiness_regen_rate;
        ch.mod_daily_sleep( effective_time_slept );
        ch.mod_continuous_sleep( effective_time_slept );
    }
    if( was_sleeping && !ch.in_sleep_state() ) {
        if( ch.get_continuous_sleep() >= 6_hours ) {
            ch.set_value( "sleep_health_mult", 2 );
        }
        ch.reset_continuous_sleep();
    }
    if( calendar::once_every( ch.world(), 12_hours ) ) {
        const int sleep_health_mult = ch.get_value( "sleep_health_mult" ).dbl();
        ch.mod_daily_health( sleep_health_mult * to_hours<int>( ch.get_daily_sleep() ), 10 );
        ch.set_value( "sleep_health_mult", 1 );
    }
    if( calendar::once_every( ch.world(), 1_days ) ) {
        ch.reset_daily_sleep();
    }
    ch.set_value( "was_sleeping", ch.in_sleep_state() ? "true" : "false" );
}

void update_body_daily_cardio_health( Character &ch )
{
    // not getting below half stamina even once in a whole day is not healthy
    if( ch.get_value( "got_to_half_stam" ).is_empty() ) {
        ch.mod_daily_health( -4, -200 );
    } else {
        ch.remove_value( "got_to_half_stam" );
    }
    // reset counter for number of time going below quarter stamina
    ch.set_value( "quarter_stam_counter", 0 );

    const int cardio_accumultor = ccb::domains::character::get_cardio_acc( ch );
    if( cardio_accumultor > 0 ) {
        ch.mod_daily_health( 1, 200 );
        if( cardio_accumultor >= 10 ) {
            ch.mod_daily_health( 1, 200 );
        }
    }
    if( cardio_accumultor < 0 ) {
        ch.mod_daily_health( -1, -200 );
        if( cardio_accumultor <= -10 ) {
            ch.mod_daily_health( -1, -200 );
        }
    }
    if( cardio_accumultor >= ccb::domains::character::get_cardio_acc_base( ch ) ) {
        ch.mod_daily_health( 2, 200 );
    }
}

void update_body_vitamins( Character &ch, const time_point &from, const time_point &to )
{
    for( const vitamin &v : vitamin::all() ) {
        const time_duration rate = ch.vitamin_rate( v.id );

        // No blood volume regeneration if body lacks fluids
        if( v.id == vitamin_blood && ch.has_effect( effect_hypovolemia ) && ch.get_thirst() > 240 ) {
            continue;
        }

        if( rate > 0_turns ) {
            const int qty = character_body_detail::ticks_between( from, to, rate );
            if( qty > 0 ) {
                ch.vitamin_mod( v.id, 0 - qty );
            }
        } else if( rate < 0_turns ) {
            // mutations can result in vitamins being generated (but never accumulated)
            const int qty = character_body_detail::ticks_between( from, to, -rate );
            if( qty > 0 ) {
                ch.vitamin_mod( v.id, qty );
            }
        }
        if( calendar::once_every( ch.world(), 24_hours ) && v.type() == vitamin_type::VITAMIN ) {
            const int vit_quantity = ch.get_daily_vitamin( v.id, true );
            const int RDA = ccb::domains::character::vitamin_RDA( ch, v.id, vit_quantity );
            if( RDA >= 50 ) {
                ch.mod_daily_health( 1, 200 );
            }
            if( RDA >= 90 ) {
                ch.mod_daily_health( 1, 200 );
            }

            // once we've checked daily intake we should reset it
            ch.reset_daily_vitamin( v.id );
        }
    }
}

} // namespace

void Character::update_body( const time_point &from, const time_point &to )
{
    // Early return if we already did update previously on the same turn (e.g. when loading savegame).
    if( to <= last_updated ) {
        last_updated = to;
        return;
    }
    if( simulates_stamina_and_cardio() ) {
        ccb::domains::character::update_stamina( *this,  to_turns<int>( to - from ) );
    }
    if( ccb::domains::character::can_recover_oxygen( *this ) && metabolism_.oxygen < get_oxygen_max() ) {
        metabolism_.oxygen += std::max( static_cast<int>( to_turns<int>( to - from ) * get_stamina() * 5 * ccb::domains::character::get_modifier( *this, 
                character_modifier_stamina_recovery_breathing_mod )  / get_stamina_max() ), 1 );
        metabolism_.oxygen = std::min( metabolism_.oxygen, get_oxygen_max() );
    }
    ccb::domains::character::update_stomach( *this,  from, to );
    recalculate_enchantment_cache();
    if( character_body_detail::ticks_between( from, to, 3_minutes ) > 0 ) {
        progression_.magic->update_mana( *this, to_turns<float>( 3_minutes ) );
    }
    const int five_mins = character_body_detail::ticks_between( from, to, 5_minutes );
    if( five_mins > 0 ) {
        float sleepiness_mod = enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS, 1 );
        float sleepiness_regen_mod = enchantment_cache->modify_value( enchant_vals::mod::SLEEPINESS_REGEN,
                                     1 );
        metabolism_.activity_history.try_reduce_weariness( ccb::domains::character::base_bmr( *this ),
                sleepiness_mod, sleepiness_regen_mod, calendar::now( world() ), world() );

        ccb::domains::character::check_needs_extremes( *this );
        ccb::domains::character::update_needs( *this,  five_mins );
        ccb::domains::character::regen( *this,  five_mins );
        // Note: mend ticks once per 5 minutes, but wants rate in TURNS, not 5 minute intervals
        // TODO: change @ref mend to take time_duration
        ccb::domains::character::mend( *this,  five_mins * to_turns<int>( 5_minutes ) );
        metabolism_.activity_history.reset_activity_level();
    }
    const int one_min = character_body_detail::ticks_between( from, to, 1_minutes );
    if( one_min > 0 ) {
        for( int i = 0; i < one_min; ++i ) {
            ccb::domains::character::update_sensitive( *this );
        }
    }
    update_body_sleep_tracking( *this, from, to );

    metabolism_.activity_history.new_turn( calendar::now( world() ), in_sleep_state() );

    if( calendar::once_every( world(), 1_days ) ) {
        update_body_daily_cardio_health( *this );
    }

    update_body_vitamins( *this, from, to );

    const int thirty_mins = character_body_detail::ticks_between( from, to, 30_minutes );
    if( thirty_mins > 0 ) {
        update_health();
    }

    if( calendar::once_every( world(), 1_minutes ) ) {
        ccb::domains::character::update_bloodvol_index( *this );
        ccb::domains::character::update_heartrate_index( *this );
        ccb::domains::character::update_circulation( *this );
    }

    if( character_body_detail::ticks_between( from, to, 24_hours ) > 0 ) {
        update_cardio_acc();
        advance_daily_calories();
    }

    if( calendar::once_every( world(), 24_hours ) ) {
        ccb::domains::character::do_skill_rust( *this );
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
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    const float player_local_temp =
        ( wr != nullptr && wr->weather() != nullptr )
        ? units::to_fahrenheit( wr->weather()->get_temperature( char_self.pos_bub() ) )
        : units::to_fahrenheit( BODYTEMP_NORM );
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
