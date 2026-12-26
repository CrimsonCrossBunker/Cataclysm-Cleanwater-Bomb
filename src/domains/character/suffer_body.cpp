#include "domains/character/suffer_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const addiction_id addiction_alcohol( "alcohol" );
static const addiction_id addiction_nicotine( "nicotine" );
static const efftype_id effect_cig( "cig" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_masked_scent( "masked_scent" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_weary_0( "weary_0" );
static const efftype_id effect_weary_1( "weary_1" );
static const efftype_id effect_weary_2( "weary_2" );
static const efftype_id effect_weary_3( "weary_3" );
static const efftype_id effect_weary_4( "weary_4" );
static const efftype_id effect_weary_5( "weary_5" );
static const efftype_id effect_weary_6( "weary_6" );
static const efftype_id effect_weary_7( "weary_7" );
static const efftype_id effect_weary_8( "weary_8" );
static const json_character_flag json_flag_MEND_ALL( "MEND_ALL" );
static const json_character_flag json_flag_MEND_LIMB( "MEND_LIMB" );
static const morale_type morale_wet( "morale_wet" );
static const trait_id trait_ADDICTIVE( "ADDICTIVE" );
static const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
static const trait_id trait_NONADDICTIVE( "NONADDICTIVE" );
static const trait_id trait_RADIOGENIC( "RADIOGENIC" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

static float addiction_scaling( float at_min, float at_max, float add_lvl )
{
    // Not addicted
    if( add_lvl < MIN_ADDICTION_LEVEL ) {
        return 1.0f;
    }

    return lerp( at_min, at_max, ( add_lvl - MIN_ADDICTION_LEVEL ) / MAX_ADDICTION_LEVEL );
}

void suffer::from_addictions( Character &you )
{
    time_duration timer = -6_hours;
    if( you.has_trait( trait_ADDICTIVE ) ) {
        timer = -10_hours;
    } else if( you.has_trait( trait_NONADDICTIVE ) ) {
        timer = -3_hours;
    }
    for( addiction &cur_addiction : you.metabolism().addictions ) {
        for( const efftype_id &effect : cur_addiction.type->get_satisfying_effects() ) {
            if( you.has_effect( effect ) ) {
                cur_addiction.sated = cur_addiction.type->get_default_sated();
                break;
            }
        }
        if( cur_addiction.sated <= 0_turns &&
            cur_addiction.intensity >= MIN_ADDICTION_LEVEL ) {
            if( you.world() != nullptr && &you == &you.world()->u() &&
                you.world()->distractions().distraction_withdrawal ) {
                ccb::domains::game::cancel_activity_or_ignore_query( *you.world(), distraction_type::withdrawal,
                        _( "You start having withdrawals!" ) );
            }
            cur_addiction.run_effect( you );
        }
        cur_addiction.sated -= 1_turns;
        // Higher intensity addictions heal faster
        if( cur_addiction.sated - 10_minutes * cur_addiction.intensity < timer ) {
            if( cur_addiction.intensity <= 2 ) {
                ccb::domains::character::rem_addiction( you,  cur_addiction.type );
                break;
            } else {
                cur_addiction.intensity--;
                cur_addiction.sated = 0_turns;
            }
        }
    }
}

static void apply_weary_message( const Character &you, int level, int old )
{
    if( level - old > 0 ) {
        std::string msg;
        switch( level ) {
            case 1:
                msg = _( "You're beginning to feel like you've exerted yourself a bit." );
                break;
            case 2:
                msg = _( "You're tiring out mildly, and slowing down as a result." );
                break;
            case 3:
                msg = _( "The day's labors are taking their toll, and slowing you down." );
                break;
            case 4:
                msg = _( "You're getting very tired from all this hard work." );
                break;
            case 5:
            default:
                msg = _( "You're exhausted." );
                break;
        }
        you.add_msg_if_player( m_info, msg );
    } else {
        you.add_msg_if_player( m_good, _( "You're feeling a bit better rested from your exertions." ) );
    }
}

static void apply_weariness( Character &you, int level, int old )
{
    // Exertion cannot be negative!
    if( level < 0 || old < 0 ) {
        debugmsg( "Attempted to apply weariness to character with negative ( new: %d old: %d ) weariness",
                  level, old );
    }
    // A mapping of weariness level to the effect to be applied
    static const std::array<efftype_id, 9> weary_effects { {
            effect_weary_0,
            effect_weary_1,
            effect_weary_2,
            effect_weary_3,
            effect_weary_4,
            effect_weary_5,
            effect_weary_6,
            effect_weary_7,
            effect_weary_8,
        }};

    // If we're going above level 8, we're seriously messed up
    // So just stick to level 8
    if( level > 8 ) {
        level = 8;
    }
    if( old > 8 ) {
        old = 8;
    }

    /*
     * It's possible that old == level, but we need to make sure we're removing
     * the old effect when that's not true It's simple enough to just remove
     * the old effect then apply the new, effect, because no change will happen
     * if they're equal
     */
    you.remove_effect( weary_effects[old] );
    you.add_effect( weary_effects[level], 1_turns, true );
    apply_weary_message( you, level, old );
}

void suffer::from_exertion( Character &you )
{
    int new_weary_level = ccb::domains::character::weariness_level( you );
    float max_activity = ccb::domains::character::maximum_exertion_level( you );

    // Only if there are changes (duh)
    if( new_weary_level != you.metabolism().old_weary_level ) {
        apply_weariness( you, new_weary_level, you.metabolism().old_weary_level );
    }

    // Significantly slow the rate of messaging when in an activity
    const int chance = you.mind().activity ? to_turns<int>( 48_minutes ) : to_turns<int>( 5_minutes );
    if( !you.in_sleep_state() &&
        you.metabolism().activity_history.activity( calendar::now( you.world() ), false ) > max_activity &&
        ccb::sim::random::chance( you.world(),  chance ) ) {
        you.add_msg_if_player( m_bad,
                               _( "You're tiring out; continuing to work at this rate will be slower." ) );
    }

    // This must happen at the end, for hopefully obvious reasons
    you.metabolism().old_weary_level = new_weary_level;
}

void suffer::without_sleep( Character &you, const int sleep_deprivation )
{
    // redo as a snippet?
    if( sleep_deprivation >= SLEEP_DEPRIVATION_HARMLESS ) {
        if( one_turn_in( you.world(),  50_minutes ) ) {
            switch( dice( you.world(),  1, 4 ) ) {
                default:
                case 1:
                    you.add_msg_player_or_npc( m_warning, _( "You tiredly rub your eyes." ),
                                               _( "<npcname> tiredly rubs their eyes." ) );
                    break;
                case 2:
                    you.add_msg_player_or_npc( m_warning, _( "You let out a small yawn." ),
                                               _( "<npcname> lets out a small yawn." ) );
                    break;
                case 3:
                    you.add_msg_player_or_npc( m_warning, _( "You stretch your back." ),
                                               _( "<npcname> stretches their back." ) );
                    break;
                case 4:
                    you.add_msg_player_or_npc( m_warning, _( "You feel mentally tired." ),
                                               _( "<npcname> lets out a huge yawn." ) );
                    break;
            }
        }
    }
    // Minor discomfort
    if( sleep_deprivation >= SLEEP_DEPRIVATION_MINOR ) {
        if( one_turn_in( you.world(),  75_minutes ) ) {
            you.add_msg_if_player( m_warning, _( "You feel lightheaded for a moment." ) );
            you.mod_moves( -to_moves<int>( 1_seconds ) * 0.1 );
        }
        if( one_turn_in( you.world(),  100_minutes ) ) {
            you.add_msg_if_player( m_warning, _( "Your muscles spasm uncomfortably." ) );
            you.mod_pain( 2 );
        }
        if( !you.has_effect( effect_visuals ) && one_turn_in( you.world(),  150_minutes ) ) {
            you.add_msg_if_player( m_warning, _( "Your vision blurs a little." ) );
            you.add_effect( effect_visuals, ccb::sim::random::range( you.world(),  1_minutes, 5_minutes ) );
        }
    }
    // Slight disability
    if( sleep_deprivation >= SLEEP_DEPRIVATION_SERIOUS ) {
        if( one_turn_in( you.world(),  75_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "Your mind lapses into unawareness briefly." ) );
            you.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( you.world(),  0.2, 0.8 ) );
        }
        if( one_turn_in( you.world(),  125_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "Your muscles ache in stressfully unpredictable ways." ) );
            you.mod_pain( ccb::sim::random::range( you.world(),  2, 10 ) );
        }
        if( one_turn_in( you.world(),  5_hours ) ) {
            you.add_msg_if_player( m_bad, _( "You have a distractingly painful headache." ) );
            you.mod_pain( ccb::sim::random::range( you.world(),  10, 25 ) );
        }
    }
    // Major disability, high chance of passing out also relevant
    if( sleep_deprivation >= SLEEP_DEPRIVATION_MAJOR ) {
        if( !you.has_effect( effect_nausea ) && one_turn_in( you.world(),  500_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "You feel heartburn and an acid taste in your mouth." ) );
            you.mod_pain( 5 );
            you.add_effect( effect_nausea, ccb::sim::random::range( you.world(),  5_minutes, 30_minutes ) );
        }
        if( one_turn_in( you.world(),  5_hours ) ) {
            you.add_msg_if_player( m_bad, _( "Your mind is so tired that you feel you can't trust "
                                             "your eyes anymore." ) );
            you.add_effect( effect_hallu, ccb::sim::random::range( you.world(),  5_minutes, 60_minutes ) );
        }
        if( !you.has_effect( effect_shakes ) && one_turn_in( you.world(),  425_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "Your muscles spasm uncontrollably, and you have "
                                             "trouble keeping your balance." ) );
            you.add_effect( effect_shakes, 15_minutes );
        } else if( you.has_effect( effect_shakes ) && one_turn_in( you.world(),  75_seconds ) ) {
            you.mod_moves( -to_moves<int>( 1_seconds ) * 0.1 );
            you.add_msg_player_or_npc( m_warning, _( "Your shaking legs make you stumble." ),
                                       _( "<npcname> stumbles." ) );
            if( !you.is_on_ground() && ccb::sim::random::chance( you.world(),  10 ) ) {
                you.add_msg_player_or_npc( m_bad, _( "You fall over!" ), _( "<npcname> falls over!" ) );
                you.add_effect( effect_downed, ccb::sim::random::range( you.world(),  3_turns, 10_turns ) );
            }
        }
    }
}

void ccb::domains::character::mend( Character &char_self,  int rate_multiplier )
{
    // Wearing splints can slowly mend a broken limb back to 1 hp.
    bool any_broken = false;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        if( char_self.is_limb_broken( bp ) ) {
            any_broken = true;
            break;
        }
    }

    if( !any_broken ) {
        return;
    }

    double healing_factor = 1.0;
    // Studies have shown that alcohol and tobacco use delay fracture healing time
    // Being under effect is 50% slowdown
    // Being addicted but not under effect scales from 25% slowdown to 75% slowdown
    // The improvement from being intoxicated over withdrawal is intended
    if( char_self.has_effect( effect_cig ) ) {
        healing_factor *= 0.5;
    } else {
        healing_factor *= addiction_scaling( 0.25f, 0.75f,
                                             ccb::domains::character::addiction_level( char_self,  addiction_nicotine ) );
    }

    if( char_self.has_effect( effect_drunk ) ) {
        healing_factor *= 0.5;
    } else {
        healing_factor *= addiction_scaling( 0.25f, 0.75f,
                                             ccb::domains::character::addiction_level( char_self,  addiction_alcohol ) );
    }

    if( char_self.get_rad() > 0 && !char_self.has_trait( trait_RADIOGENIC ) ) {
        healing_factor *= clamp( ( 1000.0f - char_self.get_rad() ) / 1000.0f, 0.0f, 1.0f );
    }

    // Bed rest speeds up mending
    if( char_self.has_effect( effect_sleep ) ) {
        healing_factor *= 4.0;
    } else if( char_self.get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
        // but being dead tired does not...
        healing_factor *= 0.75;
    } else {
        // If not dead tired, resting without sleep also helps
        healing_factor *= 1.0f + ccb::domains::character::rest_quality( char_self );
    }

    // Being healthy helps.
    healing_factor *= 1.0f + char_self.get_lifestyle() / 200.0f;

    // Very hungry starts lowering the chance
    // square rooting the value makes the numbers drop off faster when below 1
    healing_factor *= std::sqrt( static_cast<float>( char_self.get_stored_kcal() ) / static_cast<float>
                                 ( char_self.get_healthy_kcal() ) );
    // Similar for thirst - starts at very thirsty, drops to 0 ~halfway between two last statuses
    healing_factor *= 1.0f - clamp( ( char_self.get_thirst() - 80.0f ) / 300.0f, 0.0f, 1.0f );

    // Mutagenic healing factor!
    bool needs_splint = true;

    healing_factor = char_self.enchantment_cache->modify_value( enchant_vals::mod::MENDING_MODIFIER,
                     healing_factor );

    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Limb mend healing factor: %.2f", healing_factor );
    if( healing_factor <= 0.0f ) {
        // The section below assumes positive healing rate
        return;
    }

    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        const bool broken = char_self.is_limb_broken( bp );
        needs_splint = !char_self.has_flag( json_flag_MEND_ALL );
        if( !broken ) {
            continue;
        }

        if( bp->has_flag( json_flag_MEND_LIMB ) ) {
            needs_splint = false;
        }

        if( needs_splint && !char_self.worn_with_flag( flag_SPLINT,  bp ) ) {
            continue;
        }

        healing_factor *= bp->mend_rate;

        const time_duration dur_inc = 1_turns * roll_remainder( char_self.world(),
                                      rate_multiplier * healing_factor );
        effect &eff = char_self.get_effect( effect_mending, bp );
        if( eff.is_null() ) {
            char_self.add_effect( effect_mending, dur_inc, bp, true );
            continue;
        }

        eff.set_duration( eff.get_duration() + dur_inc );

        if( eff.get_duration() >= eff.get_max_duration() ) {
            char_self.set_part_hp_cur( bp, 1 );
            char_self.remove_effect( effect_mending, bp );
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::broken_bone_mends>( char_self.getID(), bp );
            }
            //~ %s is bodypart
            char_self.add_msg_if_player( m_good, _( "Your %s has started to mend!" ),
                                         body_part_name( bp ) );
        }
    }
}

void ccb::domains::character::drench( Character &char_self,  int saturation,
                                      const body_part_set &flags, bool ignore_waterproof )
{
    bool in_shell = char_self.has_active_mutation( trait_SHELL2 ) ||
                    char_self.has_active_mutation( trait_SHELL3 );
    if( saturation < 1 ) {
        return;
    }

    // OK, water gets in your AEP suit or whatever.  It wasn't built to keep you dry.
    if( char_self.has_trait( trait_DEBUG_NOTEMP ) || in_shell ||
        ( !ignore_waterproof && ccb::domains::character::is_waterproof( char_self,  flags ) ) ) {
        return;
    }

    // Make the body wet
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        // Different body parts have different size, they can only store so much water
        int bp_wetness_max = 0;
        if( flags.test( bp.id() ) ) {
            bp_wetness_max = char_self.get_part_drench_capacity( bp );
        }

        if( bp_wetness_max == 0 ) {
            continue;
        }
        // Different sources will only make the bodypart wet to a limit
        int source_wet_max = saturation * bp_wetness_max / 100;
        int wetness_increment = ignore_waterproof ? 100 : bp->drench_increment;
        // Respect maximums
        const int wetness_max = std::min( source_wet_max, bp_wetness_max );
        const int curr_wetness = char_self.get_part_wetness( bp );
        if( curr_wetness < wetness_max ) {
            char_self.set_part_wetness( bp, std::min( wetness_max, curr_wetness + wetness_increment * 100 ) );
        }
    }
    const int torso_wetness = char_self.get_part_wetness( bodypart_id( "torso" ) );
    if( torso_wetness >= char_self.get_part_drench_capacity( bodypart_id( "torso" ) ) / 2.0 &&
        char_self.has_effect( effect_masked_scent ) &&
        !char_self.maybe_get_value( "waterproof_scent" ) ) {
        char_self.add_msg_if_player( m_info, _( "The water washes away the scent." ) );
        ccb::domains::character::restore_scent( char_self );
    }

    if( char_self.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER, 0 ) > 0 ) {
        char_self.add_msg_if_player( m_bad, _( "You feel the water burning your skin." ) );
    } else if( char_self.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER,
               0 ) < 0 &&
               ccb::sim::random::chance( char_self.world(),  300 ) ) {
        char_self.add_msg_if_player( m_good,
                                     _( "You feel the water runs on your skin, making you feel better." ) );
    }

    // Remove onfire effect
    if( saturation > 10 || ccb::sim::random::ratio( char_self.world(),  saturation, 10 ) ) {
        char_self.remove_effect( effect_onfire );
    }
}

void ccb::domains::character::apply_wetness_morale( Character &char_self,
        units::temperature temperature )
{
    // First, a quick check if we have any wetness to calculate morale from
    // Faster than checking all worn items for friendliness
    if( !char_self.has_atleast_one_wet_part() ) {
        return;
    }

    // Normalize temperature to [-1.0,1.0]
    float temperature_f = units::to_fahrenheit( temperature );
    temperature_f = std::max( 0.f, std::min( 100.f, temperature_f ) );
    const double global_temperature_mod = -1.0 + ( 2.0 * temperature_f / 100.0 );

    int total_morale = 0;
    const body_part_set wet_friendliness = ccb::domains::character::exclusive_flag_coverage( char_self,
                                           flag_WATER_FRIENDLY );
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        // Sum of body wetness can go up to 103
        const int part_drench = char_self.get_part_wetness( bp ) / 100;
        if( part_drench == 0 ) {
            continue;
        }

        const std::array<int, NUM_WATER_TOLERANCE> &part_arr = char_self.get_part_mut_drench( bp );
        const int part_ignored = part_arr[WT_IGNORED];
        const int part_neutral = part_arr[WT_NEUTRAL];
        const int part_good    = part_arr[WT_GOOD];

        if( part_ignored >= part_drench ) {
            continue;
        }

        int bp_morale = 0;
        const bool is_friendly = wet_friendliness.test( bp.id() );
        const int effective_drench = part_drench - part_ignored;
        if( is_friendly ) {
            // Using entire bonus from mutations and then some "human" bonus
            bp_morale = std::min( part_good, effective_drench ) + effective_drench / 2;
        } else if( effective_drench < part_good ) {
            // Positive or 0
            // Won't go higher than part_good / 2
            // Wet slime/scale doesn't feel as good when covered by wet rags/fur/kevlar
            bp_morale = std::min( effective_drench, part_good - effective_drench );
        } else if( effective_drench > part_good + part_neutral ) {
            // This one will be negative
            bp_morale = part_good + part_neutral - effective_drench;
        }

        // Clamp to [COLD,HOT]
        const units::temperature part_temperature =
            std::min( BODYTEMP_HOT, std::max( BODYTEMP_COLD, char_self.get_part_temp_cur( bp ) ) );
        // 0.0 at COLD, 1.0 at HOT
        const double part_mod = ( part_temperature - BODYTEMP_COLD ) /
                                ( BODYTEMP_HOT - BODYTEMP_COLD );
        // Average of global and part temperature modifiers, each in range [-1.0, 1.0]
        double scaled_temperature = ( global_temperature_mod + part_mod ) / 2;

        bp_morale += bp->wet_morale;
        if( bp_morale < 0 ) {
            // Damp, hot clothing on hot skin feels bad
            scaled_temperature = std::fabs( scaled_temperature );
        }

        // For an unmutated human swimming in deep water, this will add up to:
        // +12 when hot in 100% water friendly clothing
        // -26 when cold/hot in 100% unfriendly clothing
        total_morale += static_cast<int>( bp_morale * ( 1.0 + scaled_temperature ) / 8.0 );
    }

    if( total_morale == 0 ) {
        return;
    }

    int morale_effect = total_morale / 8;
    if( morale_effect == 0 ) {
        if( total_morale > 0 ) {
            morale_effect = 1;
        } else {
            morale_effect = -1;
        }
    }

    // Sensitivity scales how much being wet affects morale, ±50% across 0..500.
    const double sens_mult = clamp( 1.0 + 0.5 * std::log( std::clamp(
                                        ccb::domains::character::get_sensitive( char_self ), 1,
                                        500 ) / 100.0 ) / std::log( 5.0 ), 0.5, 1.5 );
    const int scaled_effect = round( morale_effect * sens_mult );
    if( scaled_effect != 0 || morale_effect == 0 ) {
        morale_effect = scaled_effect;
    }

    // 61_seconds because decay is applied in 1_minutes increments
    char_self.add_morale( morale_wet, morale_effect, total_morale, 61_seconds, 61_seconds, true );
}

void ccb::domains::character::add_addiction( Character &char_self,  const addiction_id &type,
        int strength )
{
    if( type.is_null() ) {
        return;
    }
    time_duration timer = 2_hours;
    if( char_self.has_trait( trait_ADDICTIVE ) ) {
        strength *= 2;
        timer = 1_hours;
    } else if( char_self.has_trait( trait_NONADDICTIVE ) ) {
        strength /= 2;
        timer = 6_hours;
    }
    //Update existing addiction
    for( addiction &i : char_self.metabolism().addictions ) {
        if( i.type != type ) {
            continue;
        }

        if( i.sated < 0_turns ) {
            i.sated = timer;
        } else if( i.sated < 10_minutes ) {
            // TODO: Make this variable?
            i.sated += timer;
        } else {
            i.sated += timer / 2;
        }
        if( i.intensity < MAX_ADDICTION_LEVEL &&
            strength > i.intensity * ccb::sim::random::range( char_self.world(),  2, 5 ) ) {
            i.intensity++;
        }

        add_msg_debug( debugmode::DF_CHAR_HEALTH, "Updating addiction: %d intensity, %d sated",
                       i.intensity, to_turns<int>( i.sated ) );

        return;
    }

    // Add a new addiction
    const int roll = ccb::sim::random::range( char_self.world(),  0, 100 );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Addiction: roll %d vs strength %d", roll, strength );
    if( roll < strength ) {
        const std::string type_name = type->get_type_name().translated();
        add_msg_debug( debugmode::DF_CHAR_HEALTH, "%s got addicted to %s", char_self.disp_name(),
                       type_name );
        char_self.metabolism().addictions.emplace_back( type, 1 );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::gains_addiction>( char_self.getID(), type );
        }
    }
}

bool ccb::domains::character::has_addiction( const Character &char_self,  const addiction_id &type )
{
    return std::any_of( char_self.metabolism().addictions.begin(),
                        char_self.metabolism().addictions.end(),
    [type]( const addiction & ad ) {
        return ad.type == type && ad.intensity >= MIN_ADDICTION_LEVEL;
    } );
}

void ccb::domains::character::rem_addiction( Character &char_self,  const addiction_id &type )
{
    auto iter = std::find_if( char_self.metabolism().addictions.begin(),
                              char_self.metabolism().addictions.end(),
    [type]( const addiction & ad ) {
        return ad.type == type;
    } );

    if( iter != char_self.metabolism().addictions.end() ) {
        char_self.metabolism().addictions.erase( iter );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::loses_addiction>( char_self.getID(), type );
        }
    }
}

int ccb::domains::character::addiction_level( const Character &char_self,
        const addiction_id &type )
{
    auto iter = std::find_if( char_self.metabolism().addictions.begin(),
                              char_self.metabolism().addictions.end(),
    [type]( const addiction & ad ) {
        return ad.type == type;
    } );
    return iter != char_self.metabolism().addictions.end() ? iter->intensity : 0;
}
