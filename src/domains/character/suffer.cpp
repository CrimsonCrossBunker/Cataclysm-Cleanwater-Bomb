#include "domains/character/suffer_internal.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_small_literal_vector.h"
#include "domains/systems/coordinates.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/map/lightmap.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const bionic_id bio_gills( "bio_gills" );
static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_disabled( "disabled" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_overburdened( "overburdened" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_took_antiasthmatic( "took_antiasthmatic" );
static const efftype_id effect_took_xanax( "took_xanax" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_winded( "winded" );
static const itype_id itype_inhaler( "inhaler" );
static const itype_id itype_oxygen_tank( "oxygen_tank" );
static const itype_id itype_smoxygen_tank( "smoxygen_tank" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_NYCTOPHOBIA( "NYCTOPHOBIA" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const morale_type morale_feeling_bad( "morale_feeling_bad" );
static const morale_type morale_feeling_good( "morale_feeling_good" );
static const morale_type morale_moodswing( "morale_moodswing" );
static const trait_id trait_ASTHMA( "ASTHMA" );
static const trait_id trait_CHEMIMBALANCE( "CHEMIMBALANCE" );
static const trait_id trait_HAS_NEMESIS( "HAS_NEMESIS" );
static const trait_id trait_JITTERY( "JITTERY" );
static const trait_id trait_MOODSWINGS( "MOODSWINGS" );
static const trait_id trait_M_BLOSSOMS( "M_BLOSSOMS" );
static const trait_id trait_M_SPORES( "M_SPORES" );
static const trait_id trait_NARCOLEPTIC( "NARCOLEPTIC" );
static const trait_id trait_SHOUT1( "SHOUT1" );
static const trait_id trait_SHOUT2( "SHOUT2" );
static const trait_id trait_SHOUT3( "SHOUT3" );
static const trait_id trait_VOMITOUS( "VOMITOUS" );

void suffer::while_awake( Character &you, const int current_stim )
{
    // The purpose of reapplying the effects for 2 turns is to prevent the application message from appearing every turn.
    if( you.weight_carried() > ccb::domains::character::max_pickup_capacity( you ) ) {
        if( you.has_effect( effect_downed ) ) {
            you.add_effect( effect_downed, 1_turns, false, 0, true );
        } else {
            you.add_effect( effect_downed, 2_turns, false, 0, true );
        }
    } else if( you.weight_carried() > you.weight_capacity() ) {
        if( you.has_effect( effect_overburdened ) ) {
            you.add_effect( effect_overburdened, 1_turns, false, 0, true );
        } else {
            you.add_effect( effect_overburdened, 2_turns, false, 0, true );
        }
    }

    if( you.has_flag( json_flag_NYCTOPHOBIA ) && !you.has_effect( effect_took_xanax ) ) {
        suffer::from_nyctophobia( you );
    }

    if( you.has_trait( trait_CHEMIMBALANCE ) ) {
        suffer::from_chemimbalance( you );
    }

    if( you.has_trait( trait_NARCOLEPTIC ) ) {
        if( one_turn_in( you.world(),  8_hours ) ) {
            you.add_msg_if_player( m_bad,
                                   _( "You're suddenly overcome with the urge to sleep and you pass out." ) );
            you.fall_asleep( 20_minutes );
        }
    }

    int resonance = you.enchantment_cache->get_value_add( enchant_vals::mod::ARTIFACT_RESONANCE );
    if( resonance > 0 ) {
        suffer::from_artifact_resonance( you, resonance );
    }

    if( you.has_trait( trait_JITTERY ) && !you.has_effect( effect_shakes ) ) {
        if( current_stim > 50 &&
            ccb::sim::random::chance( you.world(),  to_turns<int>( 30_minutes ) - ( current_stim * 6 ) ) ) {
            you.add_effect( effect_shakes, 30_minutes + 1_turns * current_stim );
        } else if( ( you.get_hunger() > 80 || you.get_kcal_percent() < 1.0f ) && you.get_hunger() > 0 &&
                   ccb::sim::random::chance( you.world(),  to_turns<int>( 50_minutes ) - ( you.get_hunger() * 6 ) ) ) {
            you.add_effect( effect_shakes, 40_minutes );
        }
    }

    if( you.has_trait( trait_MOODSWINGS ) && one_turn_in( you.world(),  6_hours ) ) {
        if( ccb::sim::random::range( you.world(),  1, 20 ) > 9 ) {
            // 55% chance
            you.add_morale( morale_moodswing, -20, -100 );
        } else {
            // 45% chance
            you.add_morale( morale_moodswing, 20, 100 );
        }
    }

    if( you.has_trait( trait_VOMITOUS ) && one_turn_in( you.world(),  7_hours ) ) {
        you.vomit();
    }

    if( you.has_trait( trait_HAS_NEMESIS ) && one_turn_in( you.world(),  2_minutes ) ) {
        ccb::domains::character::signal_nemesis( you );
    }

    if( you.has_trait( trait_SHOUT1 ) && one_turn_in( you.world(),  6_hours ) ) {
        ccb::domains::character::shout( you );
    }
    if( you.has_trait( trait_SHOUT2 ) && one_turn_in( you.world(),  4_hours ) ) {
        ccb::domains::character::shout( you );
    }
    if( you.has_trait( trait_SHOUT3 ) && one_turn_in( you.world(),  3_hours ) ) {
        ccb::domains::character::shout( you );
    }
    if( you.has_trait( trait_M_SPORES ) && one_turn_in( you.world(),  4_hours ) ) {
        ccb::domains::character::spores( you );
    }
    if( you.has_trait( trait_M_BLOSSOMS ) && one_turn_in( you.world(),  3_hours ) ) {
        ccb::domains::character::blossoms( you );
    }
}

void suffer::from_chemimbalance( Character &you )
{
    if( one_turn_in( you.world(),  6_hours ) && !you.has_flag( json_flag_PAIN_IMMUNE ) ) {
        you.add_msg_if_player( m_bad, _( "You suddenly feel sharp pain for no reason." ) );
        you.mod_pain( 3 * ccb::sim::random::range( you.world(),  1, 3 ) );
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        int pkilladd = 5 * ccb::sim::random::range( you.world(),  -1, 2 );
        if( pkilladd > 0 ) {
            you.add_msg_if_player( m_bad, _( "You suddenly feel numb." ) );
        } else if( ( pkilladd < 0 ) && ( !you.has_flag( json_flag_PAIN_IMMUNE ) ) ) {
            you.add_msg_if_player( m_bad, _( "You suddenly ache." ) );
        }
        you.mod_painkiller( pkilladd );
    }
    if( one_turn_in( you.world(),  6_hours ) && !you.has_effect( effect_sleep ) ) {
        you.add_msg_if_player( m_bad, _( "You feel dizzy for a moment." ) );
        you.mod_moves( -to_moves<int>( 1_seconds ) * rng_float( you.world(),  0.1, 0.3 ) );
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        int hungadd = 5 * ccb::sim::random::range( you.world(),  -1, 3 );
        if( hungadd > 0 ) {
            you.add_msg_if_player( m_bad, _( "You suddenly feel hungry." ) );
        } else {
            you.add_msg_if_player( m_good, _( "You suddenly feel a little full." ) );
        }
        you.mod_hunger( hungadd );
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        you.add_msg_if_player( m_bad, _( "You suddenly feel thirsty." ) );
        you.mod_thirst( 5 * ccb::sim::random::range( you.world(),  1, 3 ) );
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        you.add_msg_if_player( m_bad, _( "You feel sleepy all of a sudden." ) );
        you.mod_sleepiness( 10 * ccb::sim::random::range( you.world(),  2, 4 ) );
    }
    if( one_turn_in( you.world(),  8_hours ) ) {
        if( ccb::sim::random::chance( you.world(),  3 ) ) {
            you.add_morale( morale_feeling_good, 20, 100 );
        } else {
            you.add_morale( morale_feeling_bad, -20, -100 );
        }
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        if( ccb::sim::random::chance( you.world(),  3 ) ) {
            you.add_msg_if_player( m_bad, _( "You suddenly feel very cold." ) );
            you.set_all_parts_temp_cur( BODYTEMP_VERY_COLD );
        } else {
            you.add_msg_if_player( m_bad, _( "You suddenly feel cold." ) );
            you.set_all_parts_temp_cur( BODYTEMP_COLD );
        }
    }
    if( one_turn_in( you.world(),  6_hours ) ) {
        if( ccb::sim::random::chance( you.world(),  3 ) ) {
            you.add_msg_if_player( m_bad, _( "You suddenly feel very hot." ) );
            you.set_all_parts_temp_cur( BODYTEMP_VERY_HOT );
        } else {
            you.add_msg_if_player( m_bad, _( "You suddenly feel hot." ) );
            you.set_all_parts_temp_cur( BODYTEMP_HOT );
        }
    }
}

void suffer::from_asthma( Character &you, const int current_stim )
{
    if( you.has_effect( effect_adrenaline ) ||
        you.has_effect( effect_datura ) ||
        you.has_effect( effect_took_antiasthmatic ) ) {
        return;
    }
    //cap asthma attacks to 1 per minute (or risk instantly killing players that rely on oxygen tanks)
    if( !ccb::sim::random::chance( you.world(),  std::max( to_turns<int>( 1_minutes ),
                                   ( to_turns<int>( 6_hours ) - current_stim * 300 ) ) *
                                   ( you.has_effect( effect_sleep ) ? 10 : 1 ) ) ) {
        return;
    }
    bool auto_use = you.has_charges( itype_inhaler, 1 ) || you.has_charges( itype_oxygen_tank, 1 ) ||
                    you.has_charges( itype_smoxygen_tank, 1 );
    bool oxygenator = you.has_bionic( bio_gills ) &&
                      you.get_power_level() >= ( bio_gills->power_trigger / 8 );
    if( you.underwater ) {
        you.metabolism().oxygen = you.metabolism().oxygen / 2;
        auto_use = false;
    }

    you.add_msg_player_or_npc( m_bad, _( "You have an asthma attack!" ),
                               _( "<npcname> starts wheezing and coughing." ) );

    map &here = you.active_map();
    if( you.in_sleep_state() && !you.has_effect( effect_narcosis ) ) {
        temp_crafting_inventory map_inv;
        map_inv.form_from_map( you.pos_bub(), 2, &you );
        // check if an inhaler is somewhere near
        bool nearby_use = auto_use || oxygenator || map_inv.has_charges( itype_inhaler, 1 ) ||
                          map_inv.has_charges( itype_oxygen_tank, 1 ) ||
                          map_inv.has_charges( itype_smoxygen_tank, 1 );
        // check if character has an oxygenator first
        if( oxygenator ) {
            ccb::domains::character::mod_power_level( you,  -bio_gills->power_trigger / 8 );
            you.add_msg_if_player( m_info, _( "You use your Oxygenator to clear it up, "
                                              "then go back to sleep." ) );
        } else if( auto_use  && !you.has_bionic( bio_sleep_shutdown ) ) {
            if( ccb::domains::character::use_charges_if_avail( you,  itype_inhaler, 1 ) ) {
                you.add_msg_if_player( m_info, _( "You use your inhaler and go back to sleep." ) );
                you.add_effect( effect_took_antiasthmatic, ccb::sim::random::range( you.world(),  6_hours,
                                12_hours ) );
            } else if( ccb::domains::character::use_charges_if_avail( you,  itype_oxygen_tank, 1 ) ||
                       ccb::domains::character::use_charges_if_avail( you,  itype_smoxygen_tank, 1 ) ) {
                you.add_msg_if_player( m_info, _( "You take a deep breath from your oxygen tank "
                                                  "and go back to sleep." ) );
            }
        } else if( nearby_use  && !you.has_bionic( bio_sleep_shutdown ) ) {
            // create new variable to resolve a reference issue
            int amount = 1;
            if( !here.use_charges( you.pos_bub(), 2, itype_inhaler, amount ).empty() ) {
                you.add_msg_if_player( m_info, _( "You use your inhaler and go back to sleep." ) );
                you.add_effect( effect_took_antiasthmatic, ccb::sim::random::range( you.world(),  6_hours,
                                12_hours ) );
            } else if( !here.use_charges( you.pos_bub(), 2, itype_oxygen_tank, amount ).empty() ||
                       !here.use_charges( you.pos_bub(), 2, itype_smoxygen_tank, amount ).empty() ) {
                you.add_msg_if_player( m_info, _( "You take a deep breath from your oxygen tank "
                                                  "and go back to sleep." ) );
            }
        } else {
            you.add_effect( effect_asthma, ccb::sim::random::range( you.world(),  5_minutes, 20_minutes ) );
            if( you.has_effect( effect_sleep ) ) {
                if( !you.has_bionic( bio_sleep_shutdown ) ) {
                    you.wake_up();
                }
            } else {
                if( you.world() != nullptr && &you == &you.world()->u() &&
                    you.world()->distractions().distraction_asthma ) {
                    ccb::domains::game::cancel_activity_or_ignore_query( *you.world(), distraction_type::asthma,
                            _( "You can't focus while choking!" ) );
                }
            }
        }
    } else if( auto_use ) {
        int charges = 0;
        if( ccb::domains::character::use_charges_if_avail( you,  itype_inhaler, 1 ) ) {
            you.mod_moves( -to_moves<int>( 1_seconds ) * 0.4 );
            charges = you.charges_of( itype_inhaler );
            if( charges == 0 ) {
                you.add_msg_if_player( m_bad, _( "You use your last inhaler charge." ) );
            } else {
                you.add_msg_if_player( m_info, n_gettext( "You use your inhaler; "
                                       "only %d charge left.",
                                       "You use your inhaler; "
                                       "only %d charges left.", charges ),
                                       charges );
            }
            you.add_effect( effect_took_antiasthmatic, ccb::sim::random::range( you.world(),  6_hours,
                            12_hours ) );
        } else if( ccb::domains::character::use_charges_if_avail( you,  itype_oxygen_tank, 1 ) ||
                   ccb::domains::character::use_charges_if_avail( you,  itype_smoxygen_tank, 1 ) ) {
            you.mod_moves( -to_moves<int>( 5_seconds ) ); // synched with use action
            charges = you.charges_of( itype_oxygen_tank ) + you.charges_of( itype_smoxygen_tank );
            if( charges == 0 ) {
                you.add_msg_if_player( m_bad, _( "You breathe in the last bit of oxygen "
                                                 "from the tank." ) );
            } else {
                you.add_msg_if_player( m_info, n_gettext( "You take a deep breath from your oxygen "
                                       "tank; only %d charge left.",
                                       "You take a deep breath from your oxygen "
                                       "tank; only %d charges left.", charges ),
                                       charges );
            }
        }
    } else {
        you.add_effect( effect_asthma, ccb::sim::random::range( you.world(),  5_minutes, 20_minutes ) );
        if( you.world() != nullptr && &you == &you.world()->u() &&
            you.world()->distractions().distraction_asthma ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *you.world(), distraction_type::asthma,
                    _( "You can't focus while choking!" ) );
        }
    }
}

void suffer::from_stimulants( Character &you, const int current_stim )
{
    // Stim +250 kills
    if( current_stim > 210 ) {
        if( one_turn_in( you.world(),  2_minutes ) && !you.is_on_ground() ) {
            you.add_msg_if_player( m_bad, _( "Your muscles spasm!" ) );
            if( !you.is_on_ground() ) {
                you.add_msg_if_player( m_bad, _( "You fall to the ground!" ) );
                you.add_effect( effect_downed, ccb::sim::random::range( you.world(),  6_turns, 20_turns ) );
            }
        }
    }
    if( current_stim > 170 ) {
        if( !you.has_effect( effect_winded ) && calendar::once_every( you.world(), 10_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "You feel short of breath." ) );
            you.add_effect( effect_winded, 10_minutes + 1_turns );
        }
    }
    if( current_stim > 110 ) {
        if( !you.has_effect( effect_shakes ) && calendar::once_every( you.world(), 10_minutes ) ) {
            you.add_msg_if_player( _( "You shake uncontrollably." ) );
            you.add_effect( effect_shakes, 15_minutes + 1_turns );
        }
    }
    if( current_stim > 75 ) {
        if( !one_turn_in( you.world(),  2_minutes ) && !you.has_effect( effect_nausea ) ) {
            you.add_msg_if_player( _( "You feel nauseous…" ) );
            you.add_effect( effect_nausea, 5_minutes );
        }
    }

    //stim -200 or painkillers 240 kills
    if( current_stim < -160 || you.get_painkiller() > 200 ) {
        if( one_turn_in( you.world(),  3_minutes ) && !you.in_sleep_state() ) {
            you.add_msg_if_player( m_bad, _( "You black out!" ) );
            const time_duration dur = ccb::sim::random::range( you.world(),  30_minutes, 60_minutes );
            if( !you.is_on_ground() ) {
                you.add_effect( effect_downed, dur );
            }
            you.add_effect( effect_blind, dur );
            you.fall_asleep( dur );
        }
    }
    if( current_stim < -120 || you.get_painkiller() > 160 ) {
        if( !you.has_effect( effect_winded ) && calendar::once_every( you.world(), 10_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "Your breathing slows down." ) );
            you.add_effect( effect_winded, 10_minutes + 1_turns );
        }
    }
    if( current_stim < -85 || you.get_painkiller() > 145 ) {
        if( one_turn_in( you.world(),  15_seconds ) && !you.has_effect( effect_sleep ) ) {
            you.add_msg_if_player( m_bad, _( "You feel dizzy for a moment." ) );
            you.mod_moves( -ccb::sim::random::range( you.world(),  10, 30 ) );
            if( ccb::sim::random::chance( you.world(),  3 ) && !you.is_on_ground() ) {
                you.add_msg_if_player( m_bad, _( "You stumble and fall over!" ) );
                you.add_effect( effect_downed, ccb::sim::random::range( you.world(),  3_turns, 10_turns ) );
            }
        }
    }
    if( current_stim < -60 || you.get_painkiller() > 130 ) {
        if( calendar::once_every( you.world(), 10_minutes ) ) {
            you.add_msg_if_player( m_warning, _( "You feel tired…" ) );
            you.mod_sleepiness( ccb::sim::random::range( you.world(),  1, 2 ) );
        }
    }
}

void suffer::from_nyctophobia( Character &you )
{
    const float nyctophobia_threshold = LIGHT_AMBIENT_LIT - 3.0f;
    const map &here = you.active_map();

    const bool in_darkness = here.ambient_light_at( you.pos_bub() ) < nyctophobia_threshold;
    if( in_darkness ) {
        if( ccb::sim::random::chance( you.world(),  80 ) && !you.has_effect( effect_shakes ) ) {
            you.add_msg_if_player( m_bad,
                                   _( "Your fear of the dark is so intense that your hands start shaking uncontrollably." ) );
            you.add_effect( effect_shakes, ccb::sim::random::range( you.world(),  1_minutes, 3_minutes ) );

            return;
        }

        if( ccb::sim::random::chance( you.world(),  80 ) ) {
            you.add_msg_if_player( m_bad,
                                   _( "Your fear of the dark is so intense that you start breathing rapidly, and you feel like your heart is ready to jump out of your chest." ) );
            you.mod_stamina( -500 * ccb::sim::random::range( you.world(),  1, 3 ) );

            return;
        }

        if( one_turn_in( you.world(),  5_minutes ) ) {
            you.add_msg_if_player( m_bad, _( "You feel a twinge of panic as darkness engulfs you." ) );
        }

    }
}

void suffer::from_artifact_resonance( Character &you, int amt )
{
    if( ccb::sim::random::range( you.world(), 0, 3600 + std::floor( amt / 2000 ) ) <= 3600 ) {
        return;
    }
    const int rng_outcome = ccb::sim::random::range( you.world(), 1, 3 );
    if( amt > 12500 && ccb::sim::random::chance( you.world(), 2 ) ) {
        //deadly effects from way too high resonance
        if( rng_outcome == 1 ) {
            you.add_msg_player_or_npc( m_bad, _( "You attract the attention of something horrible." ),
                                       _( "<npcname> attracts the attention of something horrible." ) );
            map &here = you.active_map();
            for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 12 ) ) {
                if( ccb::domains::maps::is_cornerfloor( here, dest ) ) {
                    here.add_field( dest, fd_tindalos_rift, 3 );
                    ccb::sim::messages::push( you.world(), m_info, _( "You hear a low-pitched echoing howl." ) );
                }
            }
        } else if( rng_outcome == 2 ) {
            you.add_msg_player_or_npc( m_bad, _( "Reality gives way under your feet like rotten scaffolding." ),
                                       _( "Reality gives way under <npcname>'s feet like rotten scaffolding." ) );
            map &here = you.active_map();
            here.add_field( you.pos_bub(), fd_fatigue, 1 );
        } else if( rng_outcome == 3 ) {
            you.add_msg_player_or_npc( m_bad, _( "You suddenly lose all substance and corporeality." ),
                                       _( "<npcname> suddenly loses all substance and corporeality." ) );
            you.add_effect( effect_incorporeal, 1_minutes );
        }
    } else if( amt > 7500 && ccb::sim::random::chance( you.world(), 2 ) ) {
        //severe effects from very high resonance
        if( rng_outcome == 1 ) {
            you.add_msg_player_or_npc( m_bad, _( "You are suddenly beset with agonizing, unbearable pain." ),
                                       _( "<npcname> suddenly cries out in agony." ) );
            you.mod_pain( 100 );
            ccb::domains::character::shout( you );
        } else if( rng_outcome == 2 ) {
            you.add_msg_player_or_npc( m_bad, _( "The air folds and distorts around you." ),
                                       _( "The air folds and distorts around <npcname>." ) );
            teleport::teleport_creature( you );
        } else if( rng_outcome == 3 ) {
            you.add_msg_player_or_npc( m_bad, _( "You're bombarded with radioactive energy!" ),
                                       _( "<npcname> is bombarded with radioactive energy!" ) );
            ccb::domains::character::irradiate( you, 5, true );
            ccb::domains::character::irradiate( you, 45, false );
        }
    } else if( amt > 4500 && ccb::sim::random::chance( you.world(), 2 ) ) {
        //bad effects from moderately high resonance
        if( rng_outcome == 1 && !you.body_state().in_vehicle ) {
            you.add_msg_player_or_npc( m_bad, _( "You suddenly shift slightly." ),
                                       _( "<npcname> suddenly shifts slightly." ) );
            teleport::teleport_creature( you, 1, 1, true, false );
        } else if( rng_outcome == 2 ) {
            you.add_msg_player_or_npc( m_bad,
                                       _( "You hear a painfully loud grinding noise from your location." ),
                                       _( "A painfully loud grinding noise suddenly blares from the location of <npcname>." ) );
            sounds::sound( you.world(), you.pos_bub(), 5000, sounds::sound_t::movement,
                           _( "A horribly loud grinding sound!" ),
                           true, "misc", "scraping" );
        } else if( rng_outcome == 3 ) {
            you.add_msg_player_or_npc( m_bad,
                                       _( "The air suddenly crackles around you." ),
                                       _( "The air suddenly crackles around <npcname>." ) );
            ccb::domains::character::irradiate( you, 10, false );
        }
    } else {
        //mild effects from somewhat high resonance
        if( rng_outcome == 1 ) {
            you.add_msg_if_player( m_bad,
                                   _( "You suddenly feel a sharp, stabbing pain with no apparent source." ) );
            you.mod_pain( 5 );
        } else if( rng_outcome == 2 ) {
            you.add_msg_if_player( m_bad,
                                   _( "Your vision becomes blurry and you suddenly feel like you're falling." ) );
            you.add_effect( effect_visuals, 5_minutes );
        } else if( rng_outcome == 3 ) {
            you.add_msg_if_player( m_bad, _( "You suddenly feel very queasy." ) );
            you.add_effect( effect_nausea, 5_minutes );
        }
    }
}

static void process_suffer_mutations( Character &char_self )
{
    const auto &mutations = char_self.body_state().cached_mutations;
    if( mutations.empty() ) {
        return;
    }
    const bool water_weak =
        calendar::once_every( char_self.world(), 1_seconds ) &&
        char_self.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER, 0 ) != 0;
    bool needs_loop = water_weak;
    if( !needs_loop ) {
        for( const std::pair<const trait_id, Character::trait_data> &entry : mutations ) {
            if( entry.second.corrupted != 0 ) {
                continue;
            }
            const mutation_branch &mut_obj = entry.first.obj();
            if( entry.second.powered || ( !mut_obj.activated && mut_obj.platform_on_process ) ) {
                needs_loop = true;
                break;
            }
        }
    }
    if( !needs_loop ) {
        return;
    }
    for( const trait_id &mut_id : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( water_weak ) {
            suffer::water_damage( char_self );
        }
        if( char_self.has_active_mutation( mut_id ) ||
            ( !mut_id->activated && mut_id->platform_on_process ) ) {
            suffer::mutation_power( char_self, mut_id );
        }
    }
}

bool ccb::domains::character::suffer( Character &char_self )
{
    const int current_stim = char_self.get_stim();

    for( const auto &[bp_id, part] : char_self.get_body() ) {
        if( bp_id.obj().main_part == bp_id && part.get_hp_cur() == 0 ) {
            char_self.add_effect( effect_disabled, 1_turns, bodypart_id( bp_id ), true );
        }
    }

    units::energy trickle = char_self.enchantment_cache->modify_value( enchant_vals::mod::POWER_TRICKLE,
                            0_J );
    if( trickle != 0_J ) {
        ccb::domains::character::mod_power_level( char_self,  trickle );
    }

    bionic_collection &bionics = *char_self.body_state().my_bionics;
    if( !bionics.empty() ) {
        const character_action_guard self( char_self );
        small_literal_vector<bionic_uid, 8, size_t> pending;
        pending.ensure_capacity_for( bionics.size() );
        for( const bionic &bio : bionics ) {
            pending.push_back( bio.get_uid() );
        }
        size_t next = 0;
        for( const bionic_uid uid : pending ) {
            if( next < bionics.size() && bionics[next].get_uid() == uid ) {
                ccb::domains::character::process_bionic( char_self,  bionics[next] );
            } else if( const auto installed = char_self.find_bionic_by_uid( uid ) ) {
                ccb::domains::character::process_bionic( char_self,  **installed );
            }
            if( !self ) {
                return false;
            }
            ++next;
        }
    }

    process_suffer_mutations( char_self );

    if( char_self.has_flag( json_flag_GRAB ) ) {
        suffer::while_grabbed( char_self );
    }

    if( char_self.underwater ) {
        suffer::while_underwater( char_self );
    }

    suffer::from_addictions( char_self );

    if( !char_self.in_sleep_state() ) {
        suffer::while_awake( char_self, current_stim );
    } // Done with while-awake-only effects

    if( char_self.has_trait( trait_ASTHMA ) ) {
        suffer::from_asthma( char_self, current_stim );
    }

    suffer::in_sunlight( char_self );
    suffer::from_exertion( char_self );
    suffer::from_item_dropping( char_self );
    suffer::from_other_mutations( char_self );
    suffer::from_radiation( char_self );
    suffer::from_bad_bionics( char_self );
    suffer::from_stimulants( char_self, current_stim );
    int sleep_deprivation = char_self.in_sleep_state() ? 0 : char_self.get_sleep_deprivation();
    // Stimulants can lessen the PERCEIVED effects of sleep deprivation, but
    // they do nothing to cure it. As such, abuse is even more dangerous now.
    if( current_stim > 0 ) {
        // 100% of blacking out = 20160sd ; Max. stim modifier = 12500sd @ 250stim
        // Note: Very high stim already has its own slew of bad effects,
        // so the "useful" part of this bonus is actually lower.
        sleep_deprivation -= current_stim * 50;
    }

    suffer::without_sleep( char_self, sleep_deprivation );
    suffer::from_tourniquet( char_self );
    //Suffer from enchantments
    char_self.enchantment_cache->activate_passive( char_self );
    if( calendar::once_every( char_self.world(), 30_minutes ) ) {
        int healthy_mod = char_self.enchantment_cache->modify_value( enchant_vals::mod::MOD_HEALTH, 0 );
        int healthy_mod_cap = char_self.enchantment_cache->modify_value( enchant_vals::mod::MOD_HEALTH_CAP,
                              0 );
        char_self.mod_daily_health( healthy_mod, healthy_mod_cap );
    }
    return true;
}
