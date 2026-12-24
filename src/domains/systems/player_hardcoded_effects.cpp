#include "sim/session/viewport_presentation_port.h"
#include <array>
#include <list>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_destruction_ops.h"

#include "domains/systems/player_hardcoded_effects_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_antibiotic( "antibiotic" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_formication( "formication" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_motor_seizure( "motor_seizure" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_panacea( "panacea" );
static const efftype_id effect_recover( "recover" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_slept_through_alarm( "slept_through_alarm" );
static const efftype_id effect_strong_antibiotic( "strong_antibiotic" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_valium( "valium" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_weak_antibiotic( "weak_antibiotic" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_INFECTION_RECOVERY( "INFECTION_RECOVERY" );
static const json_character_flag json_flag_PAUSE_BODYPART_INFECTION( "PAUSE_BODYPART_INFECTION" );
static const json_character_flag json_flag_PAUSE_INFECTIONS( "PAUSE_INFECTIONS" );
static const mongroup_id GROUP_NETHER( "GROUP_NETHER" );
static const trait_id trait_HEAVYSLEEPER( "HEAVYSLEEPER" );
static const trait_id trait_HEAVYSLEEPER2( "HEAVYSLEEPER2" );
static const trait_id trait_INFRESIST( "INFRESIST" );
static const vitamin_id vitamin_redcells( "redcells" );

namespace
{

struct hardcoded_effect_ctx {
    Character &ch;
    effect &it;
};

void eff_fun_formication( Character &char_self, effect &it )
{
    const bodypart_id &bp = it.get_bp();
    if( ccb::sim::random::ratio( char_self.world(),  it.get_intensity(),
                                 600 + 300 * char_self.get_int() ) &&
        !char_self.has_effect( effect_narcosis ) ) {
        if( char_self.world() != nullptr && char_self.world()->primary_avatar() != nullptr &&
            &char_self == &char_self.world()->u() ) {
            ccb::sim::messages::push( char_self.world(),  m_warning, _( "You start scratching your %s!" ),
                                      body_part_name_accusative( bp ) );
        } else if( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr ) {
            add_msg_if_player_sees( char_self.world(), char_self.pos_bub(),
                                    _( "%1$s starts scratching their %2$s!" ),
                                    char_self.get_name(), body_part_name_accusative( bp ) );
        }
        char_self.mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
        char_self.mod_pain( 1 );
        char_self.apply_damage( nullptr, bp, 1 );
    }
}

void eff_fun_evil( Character &char_self, effect &it )
{
    const auto pen = ccb::sim::effects::PeriodicEffectMath::compute_evil_penalties(
                         to_minutes<double>( it.get_duration() ) );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::str,
            "hardcoded_effect:evil", "Evil", pen.str_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::dex,
            "hardcoded_effect:evil", "Evil", pen.dex_mod );
    ccb::domains::character::add_miss_reason( char_self,
            _( "Why waste your time on that insignificant speck?" ), -pen.dex_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::intel,
            "hardcoded_effect:evil", "Evil", pen.int_mod );
    ccb::domains::character::set_stat_modifier( char_self, ccb::sim::StatId::per,
            "hardcoded_effect:evil", "Evil", pen.per_mod );
}

void eff_fun_attention( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    if( to_turns<int>( dur ) == 0 ||
        !ccb::sim::random::chance( char_self.world(),  100000 / to_turns<int>( dur ) ) ||
        !ccb::sim::random::chance( char_self.world(),  100000 / to_turns<int>( dur ) ) ||
        !ccb::sim::random::chance( char_self.world(),  250 ) ) {
        return;
    }
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = char_self.active_map();
    const tripoint_bub_ms pos = char_self.pos_bub( here );
    creature_tracker *creatures = char_self.world() != nullptr ? char_self.world()->creatures() :
                                  nullptr;
    if( creatures == nullptr ) {
        return;
    }
    tripoint_bub_ms dest( 0, 0, pos.z() );
    int tries = 0;
    do {
        dest.x() = pos.x() + ccb::sim::random::range( char_self.world(),  -4, 4 );
        dest.y() = pos.y() + ccb::sim::random::range( char_self.world(),  -4, 4 );
        tries++;
    } while( creatures->creature_at( dest ) && tries < 10 );
    if( tries < 10 ) {
        if( here.impassable( dest ) ) {
            here.make_rubble( dest, furn_f_rubble_rock, true );
        }
        for( const MonsterGroupResult &mgr : MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr,
                nullptr, false, nullptr, false, char_self.world() ) ) {
            ccb::domains::game::place_critter_at( *char_self.world(), mgr.id, dest );
        }
        if( char_self.world() != nullptr &&
            char_self.world()->distractions().distraction_hostile_spotted &&
            char_self.world()->player().sees( here, dest ) ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *char_self.world(),
                    distraction_type::hostile_spotted_far,
                    _( "A monster appears nearby!" ) );
            char_self.add_msg_if_player( m_warning,
                                         _( "A portal opens nearby, and a monster crawls through!" ) );
        }
        it.mult_duration( .25 );
    }
}

void eff_fun_meth( Character &char_self, effect &it )
{
    if( it.get_intensity() != 1 ) {
        return;
    }
    ccb::domains::character::add_miss_reason( char_self,
            _( "The bees have started escaping your teeth." ), 2 );
    if( ccb::sim::random::chance( char_self.world(),  900 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You feel paranoid.  They're watching you." ) );
        char_self.mod_pain( 1 );
        char_self.mod_sleepiness( dice( char_self.world(),  1, 6 ) );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "You feel like you need less teeth.  You pull one out, and it is rotten to the core." ) );
        char_self.mod_pain( 1 );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You notice a large abscess.  You pick at it." ) );
        char_self.schedule_effect( effect_formication, 60_minutes, char_self.random_body_part( true ) );
        char_self.mod_pain( 1 );
    } else if( ccb::sim::random::chance( char_self.world(),  3000 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "You feel so sick, like you've been poisoned, but you need more.  So much more." ) );
        char_self.vomit();
        char_self.mod_sleepiness( dice( char_self.world(),  1, 6 ) );
    }
}

void eff_fun_tindrift( Character &char_self, effect &it )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = char_self.active_map();
    const tripoint_bub_ms pos = char_self.pos_bub( here );
    char_self.add_msg_if_player( m_bad, _( "You are beset with a vision of a prowling beast." ) );
    for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 6 ) ) {
        if( ccb::domains::maps::is_cornerfloor( here, dest ) ) {
            here.add_field( dest, fd_tindalos_rift, 3 );
            char_self.add_msg_if_player( m_info, _( "Your surroundings are permeated with a foul scent." ) );
            it.set_duration( 0_turns );
        }
    }
}

void eff_fun_asthma( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    if( char_self.has_effect( effect_adrenaline ) || char_self.has_effect( effect_datura ) ) {
        char_self.add_msg_if_player( m_good, _( "Your asthma attack stops." ) );
        it.set_duration( 0_turns );
    } else if( dur > 2_hours ) {
        char_self.add_msg_if_player( m_bad, _( "Your asthma overcomes you.\nYou asphyxiate." ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_from_asthma_attack>( char_self.getID() );
        }
        char_self.hurtall( 500, nullptr );
    } else if( dur > 70_minutes && ccb::sim::random::chance( char_self.world(),  120 ) ) {
        char_self.add_msg_if_player( m_bad, _( "You wheeze and gasp for air." ) );
    }
}

void eff_fun_brainworms( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  1536 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your head aches faintly." ) );
    }
    if( ccb::sim::random::chance( char_self.world(),  6144 ) ) {
        char_self.mod_daily_health( -10, -100 );
        char_self.apply_damage( nullptr, bodypart_id( "head" ), ccb::sim::random::range( char_self.world(),
                                0, 1 ) );
        if( !char_self.has_effect( effect_visuals ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your vision is getting fuzzy." ) );
            char_self.schedule_effect( effect_visuals, ccb::sim::random::range( char_self.world(),  1_minutes,
                                       60_minutes ) );
        }
    }
    if( ccb::sim::random::chance( char_self.world(),  24576 ) ) {
        char_self.mod_daily_health( -10, -100 );
        char_self.apply_damage( nullptr, bodypart_id( "head" ), ccb::sim::random::range( char_self.world(),
                                1, 2 ) );
        if( !char_self.is_blind() && !char_self.has_effect( effect_sleep ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your vision goes black!" ) );
            char_self.schedule_effect( effect_blind, ccb::sim::random::range( char_self.world(),  5_turns,
                                       20_turns ) );
        }
    }
}

void eff_fun_tapeworm( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your bowels ache." ) );
    }
}

void eff_fun_bloodworms( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your veins itch." ) );
    }
}

void eff_fun_paincysts( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your muscles feel like they're knotted and tired." ) );
    }
}

void eff_fun_tetanus( Character &char_self, effect & )
{
    if( ccb::sim::random::chance( char_self.world(),  1536 ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your muscles are tight and sore." ) );
    }
    if( !char_self.has_effect( effect_valium ) ) {
        ccb::domains::character::add_miss_reason(
            char_self, _( "Your muscles are locking up and you can't fight effectively." ), 4 );
        if( ccb::sim::random::chance( char_self.world(),  3072 ) ) {
            char_self.add_msg_if_player( m_bad, _( "Your muscles spasm." ) );
            if( !char_self.is_on_ground() ) {
                char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  1_turns,
                                           4_turns ), false, 0, true );
            }
            char_self.schedule_effect( effect_stunned, ccb::sim::random::range( char_self.world(),  1_turns,
                                       4_turns ) );
            if( ccb::sim::random::chance( char_self.world(),  10 ) ) {
                char_self.mod_pain( ccb::sim::random::range( char_self.world(),  1, 10 ) );
            }
        }
    }
}

void eff_fun_anemia( Character &char_self, effect &it )
{
    if( calendar::once_every( char_self.world(), ccb::domains::character::vitamin_rate( char_self,
                              vitamin_redcells ) ) ) {
        char_self.vitamin_mod( vitamin_redcells, -ccb::sim::random::range( char_self.world(),  0,
                               it.get_intensity() ) );
    }
}

ccb::sim::effects::InfectionRecoveryInput build_infection_recovery_input(
    const Character &char_self, const bool check_recovery_flag, const int denominator )
{
    ccb::sim::effects::InfectionRecoveryInput in;
    if( char_self.has_effect( effect_recover ) ) {
        in.recover_effect_hours = char_self.get_effect_dur( effect_recover ) / 1_hours;
    }
    in.has_infresist = char_self.has_trait( trait_INFRESIST );
    in.has_infection_recovery_flag = check_recovery_flag &&
                                     char_self.has_flag( json_flag_INFECTION_RECOVERY );
    in.has_panacea = char_self.has_effect( effect_panacea );
    in.has_strong_antibiotic = char_self.has_effect( effect_strong_antibiotic );
    in.has_antibiotic = char_self.has_effect( effect_antibiotic );
    in.has_weak_antibiotic = char_self.has_effect( effect_weak_antibiotic );
    in.lifestyle = char_self.get_lifestyle();
    in.denominator = denominator;
    return in;
}

void advance_antibiotic_duration( const Character &char_self, effect &it )
{
    if( char_self.has_effect( effect_strong_antibiotic ) ) {
        it.mod_duration( -1_turns );
    } else if( char_self.has_effect( effect_antibiotic ) ) {
        if( calendar::once_every( char_self.world(), 8_turns ) ) {
            it.mod_duration( 1_turns );
        }
    } else if( char_self.has_effect( effect_weak_antibiotic ) ) {
        if( calendar::once_every( char_self.world(), 2_turns ) ) {
            it.mod_duration( 1_turns );
        }
    } else {
        it.mod_duration( 1_turns );
    }
}

void eff_fun_bite( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const bodypart_id &bp = it.get_bp();
    if( dur % 10_turns == 0_turns ) {
        const int recover_factor = ccb::sim::effects::PeriodicEffectMath::compute_infection_recovery_factor(
                                       build_infection_recovery_input( char_self, false, 648000 ) );
        if( ccb::sim::random::ratio( char_self.world(),  recover_factor, 648000 ) ) {
            char_self.add_msg_if_player( m_good, _( "Your %s wound begins to feel better!" ),
                                         body_part_name( bp ) );
            it.set_duration( 0_turns );
            return;
        }
    }
    if( dur > 6_hours ) {
        char_self.schedule_effect( effect_infected, 1_turns, bp, true );
        it.set_duration( 0_turns );
    } else {
        advance_antibiotic_duration( char_self, it );
    }
}

void eff_fun_infected( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const bodypart_id &bp = it.get_bp();
    if( dur % 10_turns == 0_turns ) {
        const int recover_factor = ccb::sim::effects::PeriodicEffectMath::compute_infection_recovery_factor(
                                       build_infection_recovery_input( char_self, true, 5184000 ) );
        if( ccb::sim::random::ratio( char_self.world(),  recover_factor, 5184000 ) ) {
            char_self.add_msg_if_player( m_good, _( "Your %s wound begins to feel better!" ),
                                         body_part_name( bp ) );
            char_self.schedule_effect( effect_recover, 4 * dur );
            it.set_duration( 0_turns );
            return;
        }
    }
    bool paused_infections = char_self.has_flag( json_flag_PAUSE_INFECTIONS );
    if( !paused_infections && bp != bodypart_str_id::NULL_ID() ) {
        for( const effect &eff : char_self.get_effects_from_bp( bp ) ) {
            if( eff.has_flag( json_flag_PAUSE_BODYPART_INFECTION ) ) {
                paused_infections = true;
                break;
            }
        }
    }
    if( paused_infections ) {
        if( dur > 6_hours ) {
            it.mod_duration( -1_turns );
        }
    } else if( dur > 1_days ) {
        char_self.add_msg_if_player( m_bad, _( "You succumb to the infection." ) );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::dies_of_infection>( char_self.getID() );
        }
        char_self.set_all_parts_hp_cur( 0 );
    } else {
        advance_antibiotic_duration( char_self, it );
    }
}

void eff_fun_lying_down( Character &char_self, effect &it )
{
    char_self.set_moves( 0 );
    if( ccb::domains::character::can_sleep( char_self ) ) {
        char_self.fall_asleep();
        it.set_duration( 0_turns );
    }
    if( it.get_duration() == 1_turns && !char_self.has_effect( effect_sleep ) ) {
        char_self.add_msg_if_player( _( "You try to sleep, but can't…" ) );
    }
}

void eff_fun_alarm_clock( Character &char_self, effect &it )
{
    const time_duration dur = it.get_duration();
    const tripoint_bub_ms pos =
        ( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr )
        ? char_self.pos_bub() : tripoint_bub_ms::zero;
    if( char_self.in_sleep_state() ) {
        const bool asleep = char_self.has_effect( effect_sleep );
        if( char_self.has_flag( json_flag_ALARMCLOCK ) ) {
            if( dur != 1_turns ) {
                return;
            }
            const int volume = 20;
            if( !asleep ) {
                char_self.add_msg_if_player(
                    _( "Your internal chronometer went off and you haven't slept a wink." ) );
                char_self.mind().activity.set_to_null();
            } else if( ( !( char_self.has_trait( trait_HEAVYSLEEPER ) ||
                            char_self.has_trait( trait_HEAVYSLEEPER2 ) ||
                            char_self.has_bionic( bio_sleep_shutdown ) ) &&
                         dice( char_self.world(),  2, 15 ) < volume ) ||
                       ( char_self.has_trait( trait_HEAVYSLEEPER ) && dice( char_self.world(),  3, 15 ) < volume ) ||
                       ( char_self.has_trait( trait_HEAVYSLEEPER2 ) && dice( char_self.world(),  6, 15 ) < volume ) ||
                       char_self.has_bionic( bio_sleep_shutdown ) ) {
                const bool slept_through = char_self.has_effect( effect_slept_through_alarm );
                char_self.wake_up();
                char_self.add_msg_if_player( slept_through ?
                                             _( "Your internal chronometer finally wakes you up." ) :
                                             _( "Your internal chronometer wakes you up." ) );
            } else {
                if( !char_self.has_effect( effect_slept_through_alarm ) ) {
                    char_self.schedule_effect( effect_slept_through_alarm, 1_turns, true );
                }
                it.mod_duration( 10_minutes );
            }
        } else if( asleep && dur == 1_turns ) {
            if( !char_self.has_effect( effect_slept_through_alarm ) ) {
                char_self.schedule_effect( effect_slept_through_alarm, 1_turns, true );
            }
            it.mod_duration( 10_minutes );
        } else if( dur == 2_turns ) {
            sounds::sound( char_self.world(), pos, 16, sounds::sound_t::alarm,
                           _( "beep-beep-beep!" ), false, "tool", "alarm_clock" );
        }
    } else if( dur == 2_turns && ccb::domains::character::has_alarm_clock( char_self ) ) {
        sounds::sound( char_self.world(), pos, 16, sounds::sound_t::alarm, _( "beep-beep-beep!" ),
                       false, "tool", "alarm_clock" );
        if( char_self.world() != nullptr && char_self.world()->primary_avatar() != nullptr &&
            &char_self == &char_self.world()->u() ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *char_self.world(),
                    distraction_type::noise, _( "Your alarm is going off." ) );
        }
        char_self.add_msg_if_player( _( "Your alarm went off." ) );
    }
}

void eff_fun_mending( Character &char_self, effect &it )
{
    if( !char_self.is_limb_broken( it.get_bp() ) ) {
        it.set_duration( 0_turns );
    }
}

void eff_fun_disabled( Character &char_self, effect &it )
{
    if( !char_self.is_limb_broken( it.get_bp() ) ) {
        it.unpause_effect();
    }
}

void eff_fun_toxin_buildup( Character &char_self, effect &it )
{
    if( char_self.in_sleep_state() ) {
        return;
    }
    int mod = 1;
    switch( it.get_intensity() ) {
        case 3:
            if( one_turn_in( char_self.world(),  3_days ) && !char_self.has_effect( effect_valium ) ) {
                char_self.add_msg_if_player( m_bad,
                                             _( "You lose control of your body as it begins to convulse!" ) );
                const time_duration td = ccb::sim::random::range( char_self.world(),  30_seconds, 4_minutes );
                char_self.schedule_effect( effect_motor_seizure, td );
                if( !char_self.is_on_ground() ) {
                    char_self.schedule_effect( effect_downed, td );
                }
                char_self.schedule_effect( effect_stunned, td );
                if( ccb::sim::random::chance( char_self.world(),  3 ) ) {
                    char_self.add_msg_if_player( m_bad, _( "You lose consciousness!" ) );
                    char_self.fall_asleep( td );
                }
            }
            mod *= 2;
            [[fallthrough]];
        case 2:
            if( one_turn_in( char_self.world(),  2_hours / mod ) && !char_self.has_effect( effect_valium ) ) {
                const std::string limb = random_entry<std::vector<std::string>>( char_self.world(), {
                    translate_marker( "arm" ), translate_marker( "hand" ), translate_marker( "leg" )
                } );
                char_self.add_msg_if_player( m_bad, string_format(
                                                 _( "Your %s suddenly jerks in an unexpected direction!" ), _( limb ) ) );
                if( limb == "arm" ) {
                    ccb::domains::character::add_stat_modifier( char_self, ccb::sim::StatId::dex,
                            "hardcoded_effect:teleglow_seizure", "Seizure", -8 );
                    char_self.body_state().recoil = MAX_RECOIL;
                } else if( limb == "hand" ) {
                    if( char_self.is_armed() && char_self.can_drop( *char_self.get_wielded_item() ).success() ) {
                        if( dice( char_self.world(),  4, 4 ) > char_self.get_dex() ) {
                            char_self.cancel_activity();
                            put_into_vehicle_or_drop( char_self, item_drop_reason::tumbling, { char_self.remove_weapon() } );
                        } else {
                            char_self.add_msg_if_player( m_neutral, _( "However, you manage to keep hold of your weapon." ) );
                        }
                    }
                } else if( limb == "leg" ) {
                    if( dice( char_self.world(),  4, 4 ) > char_self.get_dex() && !char_self.is_on_ground() ) {
                        char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  5_seconds,
                                                   10_seconds ) );
                    } else {
                        char_self.add_msg_if_player( m_neutral, _( "However, you manage to keep your footing." ) );
                    }
                }
            }
            if( one_turn_in( char_self.world(),  2_days / mod ) && !char_self.has_effect( effect_valium ) ) {
                char_self.add_msg_if_player( m_bad,
                                             _( "You suddenly lose all muscle tone, and can't support your own weight!" ) );
                char_self.schedule_effect( effect_motor_seizure, ccb::sim::random::range( char_self.world(),
                                           1_seconds, 2_seconds ) );
                if( !char_self.is_on_ground() ) {
                    char_self.schedule_effect( effect_downed, ccb::sim::random::range( char_self.world(),  5_seconds,
                                               10_seconds ) );
                }
            }
            mod *= 2;
            [[fallthrough]];
        case 1:
            if( one_turn_in( char_self.world(),  2_days / mod ) ) {
                char_self.add_msg_if_player( m_bad, _( "You have a splitting headache." ) );
                char_self.mod_pain( 12 );
            }
            break;
    }
}

const ccb::sim::effects::PeriodicEffectEngine &hardcoded_effect_engine()
{
    static const ccb::sim::effects::PeriodicEffectEngine engine = []() {
        using char_eff_fn = void ( * )( Character &, effect & );
        static constexpr std::array<std::pair<const char *, char_eff_fn>, 35> rows = {{
                { "spores", &ccb::internal::hardcoded_effects_split::eff_fun_spores },
                { "fungus", &ccb::internal::hardcoded_effects_split::eff_fun_fungus },
                { "antifungal", &ccb::internal::hardcoded_effects_split::eff_fun_antifungal },
                { "rat", &ccb::internal::hardcoded_effects_split::eff_fun_rat },
                { "bleed", &ccb::internal::hardcoded_effects_split::eff_fun_bleed },
                { "hallu", &ccb::internal::hardcoded_effects_split::eff_fun_hallu },
                { "cold", &ccb::internal::hardcoded_effects_split::eff_fun_cold },
                { "hot", &ccb::internal::hardcoded_effects_split::eff_fun_hot },
                { "frostbite", &ccb::internal::hardcoded_effects_split::eff_fun_frostbite },
                { "teleglow", &ccb::internal::hardcoded_effects_split::eff_fun_teleglow },
                { "datura", &ccb::internal::hardcoded_effects_split::eff_fun_datura },
                { "hypovolemia", &ccb::internal::hardcoded_effects_split::eff_fun_hypovolemia },
                { "redcells_anemia", &ccb::internal::hardcoded_effects_split::eff_fun_redcells_anemia },
                { "sleep", &ccb::internal::hardcoded_effects_split::eff_fun_sleep },
                { "fake_common_cold", &ccb::internal::hardcoded_effects_split::eff_fun_fake_common_cold },
                { "fake_flu", &ccb::internal::hardcoded_effects_split::eff_fun_fake_flu },
                { "formication", &eff_fun_formication },
                { "evil", &eff_fun_evil },
                { "attention", &eff_fun_attention },
                { "meth", &eff_fun_meth },
                { "tindrift", &eff_fun_tindrift },
                { "asthma", &eff_fun_asthma },
                { "brainworms", &eff_fun_brainworms },
                { "tapeworm", &eff_fun_tapeworm },
                { "bloodworms", &eff_fun_bloodworms },
                { "paincysts", &eff_fun_paincysts },
                { "tetanus", &eff_fun_tetanus },
                { "anemia", &eff_fun_anemia },
                { "bite", &eff_fun_bite },
                { "infected", &eff_fun_infected },
                { "lying_down", &eff_fun_lying_down },
                { "alarm_clock", &eff_fun_alarm_clock },
                { "mending", &eff_fun_mending },
                { "disabled", &eff_fun_disabled },
                { "toxin_buildup", &eff_fun_toxin_buildup },
            }
        };
        ccb::sim::effects::PeriodicEffectEngine e;
        for( const auto &row : rows ) {
            e.register_rule( row.first, [fn = row.second]( void *raw ) {
                auto &ctx = *static_cast<hardcoded_effect_ctx *>( raw );
                fn( ctx.ch, ctx.it );
            } );
        }
        return e;
    }
    ();
    return engine;
}

} // namespace

void ccb::domains::character::hardcoded_effects( Character &char_self, effect &it, bodypart_id bp )
{
    if( const ma_buff *buff = ma_buff::from_effect( it ) ) {
        if( buff->is_valid_character( char_self ) ) {
            buff->apply_character( char_self );
        } else {
            it.set_duration( 0_turns );
        }
        return;
    }
    if( it.get_id().str() == "onfire" ) {
        ccb::internal::hardcoded_effects_split::eff_fun_onfire( char_self, it, bp );
        return;
    }
    hardcoded_effect_ctx ctx{ char_self, it };
    hardcoded_effect_engine().dispatch( it.get_id().str(), &ctx );
}
