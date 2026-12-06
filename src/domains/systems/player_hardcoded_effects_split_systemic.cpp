#include <algorithm>
#include "sim/session/viewport_presentation_port.h"
#include <array>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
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
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/map/map_destruction_ops.h"

#include "domains/systems/player_hardcoded_effects_split_internal.h"

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_hypovolemia( "hypovolemia" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_melatonin_sleep( "melatonin_sleep" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tindrift( "tindrift" );
static const efftype_id effect_valium( "valium" );
static const efftype_id effect_visuals( "visuals" );
static const efftype_id effect_winded( "winded" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );
static const mongroup_id GROUP_NETHER( "GROUP_NETHER" );
static const mutation_category_id mutation_category_MYCUS( "MYCUS" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_HEAVYSLEEPER2( "HEAVYSLEEPER2" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );
static const vitamin_id vitamin_blood( "blood" );
static const vitamin_id vitamin_calcium( "calcium" );
static const vitamin_id vitamin_iron( "iron" );
static const vitamin_id vitamin_redcells( "redcells" );

namespace ccb::internal::hardcoded_effects_split
{
void eff_fun_teleglow( Character &u, effect &it )
{
    map &here = u.active_map();
    const tripoint_bub_ms pos = u.pos_bub( here );

    // Default we get around 300 duration points per teleport (possibly more
    // depending on the source).
    // TODO: Include a chance to teleport to the nether realm.
    // TODO: This with regards to NPCS
    if( u.world() == nullptr || &u != &u.world()->u() ) {
        // NO, no teleporting around the player because an NPC has teleglow!
        return;
    }
    const time_duration dur = it.get_duration();
    Character &player_character = u.world()->player();
    if( dur > 10_hours ) {
        // 20 teleports (no decay; in practice at least 21)
        if( ccb::sim::random::chance( u.world(),  6000 - ( ( dur - 600_minutes ) / 1_minutes ) ) ) {
            u.add_msg_if_player( _( "Glowing lights surround you, and you teleport." ) );
            teleport::teleport_creature( u );
            if( u.world()->events() != nullptr ) {
                u.world()->events()->send<event_type::teleglow_teleports>( u.getID() );
            }
            if( ccb::sim::random::chance( u.world(),  10 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( ccb::sim::random::chance( u.world(),  7200 - ( dur - 360_minutes ) / 4_turns ) ) {
        //Spawn a tindalos rift via effect_tindrift rather than it being hard-coded to teleglow
        u.add_effect( effect_tindrift, 5_turns );

        if( ccb::sim::random::chance( u.world(),  2 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( ccb::sim::random::chance( u.world(),  7200 - ( ( dur - 600_minutes ) / 30_seconds ) ) &&
        ccb::sim::random::chance( u.world(),  20 ) ) {
        u.add_msg_if_player( m_bad, _( "You pass out." ) );
        u.fall_asleep( 2_hours );
        if( ccb::sim::random::chance( u.world(),  6 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( dur > 6_hours ) {
        // 12 teleports
        if( ccb::sim::random::chance( u.world(),  24000 - ( dur - 360_minutes ) / 4_turns ) &&
            u.world()->creatures() != nullptr ) {
            creature_tracker &creatures = *u.world()->creatures();
            tripoint_bub_ms dest( 0, 0, pos.z() );
            int &x = dest.x();
            int &y = dest.y();
            int tries = 0;
            do {
                x = pos.x() + ccb::sim::random::range( u.world(),  -4, 4 );
                y = pos.y() + ccb::sim::random::range( u.world(),  -4, 4 );
                tries++;
                if( tries >= 10 ) {
                    break;
                }
            } while( creatures.creature_at( dest ) );
            if( tries < 10 ) {
                if( here.impassable( dest ) ) {
                    here.make_rubble( dest, furn_f_rubble_rock, true );
                }
                std::vector<MonsterGroupResult> spawn_details =
                    MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr, nullptr, false, nullptr, false,
                            u.world() );
                for( const MonsterGroupResult &mgr : spawn_details ) {
                    ccb::domains::game::place_critter_at( *u.world(), mgr.id, dest );
                }
                if( u.world() != nullptr && u.world()->distractions().distraction_hostile_spotted &&
                    player_character.sees( here, dest ) ) {
                    ccb::domains::game::cancel_activity_or_ignore_query( *u.world(),
                            distraction_type::hostile_spotted_far,
                            _( "A monster appears nearby!" ) );
                    ccb::sim::messages::push( u.world(),  m_warning,
                                              _( "A portal opens nearby, and a monster crawls through!" ) );
                }
                if( ccb::sim::random::chance( u.world(),  2 ) ) {
                    // Set ourselves up for removal
                    it.set_duration( 0_turns );
                }
            }
        }
        if( ccb::sim::random::chance( u.world(),  21000 - ( dur - 360_minutes ) / 4_turns ) ) {
            u.add_msg_if_player( m_bad, _( "You shudder suddenly." ) );
            u.mutate();
            if( ccb::sim::random::chance( u.world(),  4 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( dur > 4_hours ) {
        // 8 teleports
        if( one_turn_in( u.world(),  1000_minutes - dur ) && !u.has_effect( effect_valium ) ) {
            u.add_effect( effect_shakes, ccb::sim::random::range( u.world(),  4_minutes, 8_minutes ) );
        }
        if( one_turn_in( u.world(),  1200_minutes - dur ) ) {
            u.add_msg_if_player( m_bad, _( "Your vision is filled with bright lights…" ) );
            u.add_effect( effect_blind, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
            if( ccb::sim::random::chance( u.world(),  8 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
        if( ccb::sim::random::chance( u.world(),  5000 ) && !u.has_effect( effect_hallu ) ) {
            u.add_effect( effect_hallu, 6_hours );
            if( ccb::sim::random::chance( u.world(),  5 ) ) {
                // Set ourselves up for removal
                it.set_duration( 0_turns );
            }
        }
    }
    if( ccb::sim::random::chance( u.world(),  4000 ) ) {
        u.add_msg_if_player( m_bad, _( "You're suddenly covered in ectoplasm." ) );
        u.add_effect( effect_boomered, 10_minutes );
        if( ccb::sim::random::chance( u.world(),  4 ) ) {
            // Set ourselves up for removal
            it.set_duration( 0_turns );
        }
    }
    if( ccb::sim::random::chance( u.world(),  10000 ) ) {
        if( !u.has_trait( trait_M_IMMUNE ) ) {
            u.add_effect( effect_fungus, 1_turns, true );
        } else {
            u.add_msg_if_player( m_info, _( "We have many colonists awaiting passage." ) );
        }
        // Set ourselves up for removal
        it.set_duration( 0_turns );
    }
}

void eff_fun_datura( Character &u, effect &it )
{
    const time_duration dur = it.get_duration();
    if( dur > 100_minutes && u.get_focus() >= 1 && ccb::sim::random::chance( u.world(),  24 ) ) {
        u.mod_focus( -1 );
    }
    if( dur > 200_minutes && ccb::sim::random::chance( u.world(),  48 ) && u.get_stim() < 20 ) {
        u.mod_stim( 1 );
    }
    if( dur > 300_minutes && u.get_focus() >= 1 && ccb::sim::random::chance( u.world(),  12 ) ) {
        u.mod_focus( -1 );
    }
    if( dur > 400_minutes && ccb::sim::random::chance( u.world(),  384 ) ) {
        u.mod_pain( ccb::sim::random::range( u.world(),  -1, -8 ) );
    }
    if( ( !u.has_effect( effect_hallu ) ) && ( dur > 500_minutes &&
            ccb::sim::random::chance( u.world(),  24 ) ) ) {
        u.add_effect( effect_hallu, 6_hours );
    }
    if( dur > 600_minutes && ccb::sim::random::chance( u.world(),  768 ) ) {
        u.mod_pain( ccb::sim::random::range( u.world(),  -3, -24 ) );
        if( dur > 800_minutes && ccb::sim::random::chance( u.world(),  16 ) && !u.is_on_ground() ) {
            u.add_msg_if_player( m_bad,
                                 _( "You're experiencing loss of basic motor skills and blurred vision.  Your mind recoils in horror, unable to communicate with your spinal column." ) );
            u.add_msg_if_player( m_bad, _( "You stagger and fall!" ) );
            u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_turns, 4_turns ), false, 0,
                          true );
            if( ccb::sim::random::chance( u.world(),  8 ) ||
                ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ), 10 ) ) {
                u.vomit();
            }
        }
    }
    if( dur > 700_minutes && u.get_focus() >= 1 ) {
        u.mod_focus( -1 );
    }
    if( dur > 800_minutes && ccb::sim::random::chance( u.world(),  1536 ) ) {
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  4_minutes, 20_minutes ) );
        u.mod_pain( ccb::sim::random::range( u.world(),  -8, -40 ) );
    }
    if( dur > 1200_minutes && ccb::sim::random::chance( u.world(),  1536 ) ) {
        u.add_msg_if_player( m_bad, _( "There's some kind of big machine in the sky." ) );
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  8_minutes, 40_minutes ) );
        if( ccb::sim::random::chance( u.world(),  32 ) ) {
            u.add_msg_if_player( m_bad, _( "It's some kind of electric snake, coming right at you!" ) );
            u.mod_pain( ccb::sim::random::range( u.world(),  4, 40 ) );
            u.vomit();
        }
    }
    if( dur > 1400_minutes && ccb::sim::random::chance( u.world(),  768 ) ) {
        u.add_msg_if_player( m_bad,
                             _( "Order us some golf shoes, otherwise we'll never get out of this place alive." ) );
        u.add_effect( effect_visuals, ccb::sim::random::range( u.world(),  40_minutes, 200_minutes ) );
        if( ccb::sim::random::chance( u.world(),  8 ) ) {
            u.add_msg_if_player( m_bad,
                                 _( "The possibility of physical and mental collapse is now very real." ) );
            if( ccb::sim::random::chance( u.world(),  2 ) ||
                ccb::sim::random::ratio( u.world(),  ccb::domains::character::vomit_mod( u ), 10 ) ) {
                u.add_msg_if_player( m_bad, _( "No one should be asked to handle this trip." ) );
                u.vomit();
                u.mod_pain( ccb::sim::random::range( u.world(),  8, 40 ) );
            }
        }
    }

    if( dur > 1800_minutes && ccb::sim::random::chance( u.world(),  300 * 512 ) ) {
        if( !u.has_flag( json_flag_PAIN_IMMUNE ) ) {
            u.add_msg_if_player( m_bad,
                                 _( "Your heart spasms painfully and stops, dragging you back to reality as you die." ) );
        } else {
            u.add_msg_if_player(
                _( "You dissolve into beautiful paroxysms of energy.  Life fades from your nebulae and you are no more." ) );
        }
        if( u.world() != nullptr && u.world()->events() != nullptr ) {
            u.world()->events()->send<event_type::dies_from_drug_overdose>( u.getID(), it.get_id() );
        }
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    }
}

void eff_fun_hypovolemia( Character &u, effect &it )
{
    // hypovolemia and dehydration are closely related so it will pull water
    // from your system to replenish blood quantity
    int intense = it.get_intensity();

    if( calendar::once_every( u.world(), -u.vitamin_rate( vitamin_blood ) ) &&
        ccb::sim::random::chance( u.world(),  5 ) &&
        u.get_thirst() <= 240 ) {
        u.mod_thirst( ccb::sim::random::range( u.world(),  0, intense ) );
    }
    // bleed out lambda
    auto bleed_out = [&] {
        if( u.has_effect( effect_bleed ) )
    {
        u.add_msg_player_or_npc( m_bad,
                                 _( "You bleed to death!" ),
                                 _( "<npcname> bleeds to death!" ) );
            if( u.world() != nullptr && u.world()->events() != nullptr ) {
                u.world()->events()->send<event_type::dies_from_bleeding>( u.getID() );
            }
        } else
        {
            u.add_msg_player_or_npc( m_bad,
                                     _( "Your heart can't keep up the pace and fails!" ),
                                     _( "<npcname> has a sudden heart attack!" ) );
            if( u.world() != nullptr && u.world()->events() != nullptr ) {
                u.world()->events()->send<event_type::dies_from_hypovolemia>( u.getID() );
            }
        }
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    };
    // this goes first because beyond minimum threshold you just die without delay,
    // while stage 4 is on a timer check with an rng grace period

    if( u.vitamin_get( vitamin_blood ) == vitamin_blood->min() ) {
        bleed_out();
    }

    // Hypovolemic shock
    // stage 1 - early symptoms include headache, sleepiness, weakness, thirst, and dizziness.
    // stage 2 - person may begin sweating and feeling more anxious and restless.
    // stage 3 - heart rate will increase to over 120 bpm; rapid breathing
    // mental distress, including anxiety and agitation; skin is pale and cold + cyanosis, sweating
    // stage 4 is a life threatening condition; extremely rapid heart rate, breathing very fast and difficult
    // drifting in and out of consciousness, sweating heavily, feeling cool to the touch, looking extremely pale

    if( ccb::sim::random::chance( u.world(),  1200 / intense ) && !u.in_sleep_state() ) {
        std::string warning;

        if( ccb::sim::random::chance( u.world(),  5 ) ) {
            // no-effect message block
            if( intense == 1 ) {
                warning = _( "Your skin looks pale and you feel anxious and thirsty.  Blood loss?" );
            } else if( intense == 2 ) {
                warning = _( "Your pale skin is sweating, your heart is beating fast, and you feel restless.  Maybe you lost too much blood?" );
            } else if( intense == 3 ) {
                warning = _( "You're unsettlingly white, but your fingertips are bluish.  You are agitated and your heart is racing.  Your blood loss must be serious." );
            } else { //intense == 4
                warning = _( "You are pale as a ghost, dripping wet from the sweat, and sluggish - despite your heart racing like a train.  You are on the brink of collapse from the effects of blood loss." );
            }
            u.add_msg_if_player( m_bad, warning );
        } else {
            // effect dice, with progression of effects, 3 possible effects per tier
            int dice_roll = ccb::sim::random::range( u.world(),  0, 2 ) + intense;
            switch( dice_roll ) {
                case 1:
                    warning = _( "You feel dizzy and lightheaded." );
                    u.add_effect( effect_stunned, ccb::sim::random::range( u.world(),  5_seconds * intense,
                                  2_minutes * intense ) );
                    break;
                case 2:
                    warning = _( "You feel tired and you breathe heavily." );
                    u.mod_sleepiness( 3 * intense );
                    break;
                case 3:
                    warning = _( "You are anxious and cannot collect your thoughts." );
                    u.mod_focus( -ccb::sim::random::range( u.world(),  1,
                                                           u.get_focus() * intense / it.get_max_intensity() ) );
                    break;
                case 4: {
                    warning = _( "You are sweating profusely, but you feel cold." );
                    const units::temperature_delta delta = -2_C_delta * intense;
                    u.mod_part_temp_conv( bodypart_id( "hand_l" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "hand_r" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "foot_l" ), delta );
                    u.mod_part_temp_conv( bodypart_id( "foot_r" ), delta );
                    break;
                }
                case 5:
                    warning = _( "You huff and puff.  Your breath is rapid and shallow." );
                    u.mod_stamina( -500 * intense );
                    break;
                case 6:
                    if( ccb::sim::random::chance( u.world(),  2 ) && !u.is_on_ground() ) {
                        warning = _( "You drop to the ground, fighting to keep yourself conscious." );
                        u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                        break;
                    } else {
                        warning = _( "Your mind slips away." );
                        u.fall_asleep( ccb::sim::random::range( u.world(),  2_minutes, 5_minutes ) );
                        break;
                    }
            }
            u.add_msg_if_player( m_bad, warning );
        }
    }
    // this goes last because we don't want in_sleep_state to prevent you from dying
    if( intense == 4 && ccb::sim::random::chance( u.world(),  900 ) &&
        ccb::sim::random::range( u.world(),  1,
                                 -vitamin_blood->min() * 3 / 5 ) > ( -vitamin_blood->min() + u.vitamin_get(
                                         vitamin_blood ) ) ) {
        bleed_out();
    }
}

void eff_fun_redcells_anemia( Character &u, effect &it )
{
    // Lack of iron impairs production of hemoglobin and therefore ability to carry
    // oxygen by red blood cells. Alternatively hemorrhage causes physical loss of red blood cells.
    // This triggers variety of symptoms, focusing on weakness,
    // sleepiness, cold limbs, later in dizziness, soreness, breathlessness,
    // and severe malaise and lethargy.
    // Base anemia symptoms: sleepiness, loss of stamina, loss of strength, impact on health
    // are placed in effect JSON

    int intense = it.get_intensity();

    // you can only lose as much red blood cells before your body fails to function
    if( u.vitamin_get( vitamin_redcells ) <= vitamin_redcells->min() + 5 ) {
        u.add_msg_player_or_npc( m_bad,
                                 _( "You cannot breathe and your body gives out!" ),
                                 _( "<npcname> gasps for air and dies!" ) );
        if( u.world() != nullptr && u.world()->events() != nullptr ) {
            u.world()->events()->send<event_type::dies_from_redcells_loss>( u.getID() );
        }
        u.set_part_hp_cur( bodypart_id( "torso" ), 0 );
    }
    if( ccb::sim::random::chance( u.world(),  900 / intense ) && !u.in_sleep_state() ) {
        // level 1 symptoms are cold limbs, pale skin, and weakness
        switch( dice( u.world(),  1, 9 ) ) {
            case 1:
                u.add_msg_if_player( m_bad, _( "Your hands feel unusually cold." ) );
                u.mod_part_temp_conv( bodypart_id( "hand_l" ), -4_C_delta );
                u.mod_part_temp_conv( bodypart_id( "hand_r" ), -4_C_delta );
                break;
            case 2:
                u.add_msg_if_player( m_bad, _( "Your feet feel unusually cold." ) );
                u.mod_part_temp_conv( bodypart_id( "foot_l" ), -4_C_delta );
                u.mod_part_temp_conv( bodypart_id( "foot_r" ), -4_C_delta );
                break;
            case 3:
                u.add_msg_if_player( m_bad, _( "Your skin looks very pale." ) );
                break;
            case 4:
                u.add_msg_if_player( m_bad, _( "You feel weak.  Where has your strength gone?" ) );
                break;
            case 5:
                u.add_msg_if_player( m_bad, _( "You feel feeble.  A gust of wind could make you stumble." ) );
                break;
            case 6:
                u.add_msg_if_player( m_bad, _( "There is an overwhelming aura of tiredness inside of you." ) );
                u.mod_sleepiness( intense * 3 );
                break;
            case 7: // 7-9 empty for variability, as messages stack on higher intensity
            case 8:
            case 9:
                break;
        }
        // level 2 anemia introduces dizziness, shakes, headaches, cravings for non-comestibles,
        // mouth and tongue soreness
        if( intense > 1 ) {
            switch( dice( u.world(),  1, 9 ) ) {
                case 1:
                    u.add_msg_if_player( m_bad, _( "Rest is what you want.  Rest is what you need." ) );
                    break;
                case 2:
                    u.add_msg_if_player( m_bad, _( "You feel dizzy and can't coordinate the movement of your feet." ) );
                    u.add_effect( effect_stunned, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                    break;
                case 3:
                    u.add_msg_if_player( m_bad, _( "Your muscles are quivering." ) );
                    u.add_effect( effect_shakes, ccb::sim::random::range( u.world(),  4_minutes, 8_minutes ) );
                    break;
                case 4:
                    u.add_msg_if_player( m_bad, _( "You crave for ice.  The dirt under your feet looks tasty too." ) );
                    break;
                case 5:
                    u.add_msg_if_player( m_bad, _( "Your whole mouth is sore, and your tongue is swollen." ) );
                    break;
                case 6:
                    u.add_msg_if_player( m_bad, _( "You feel lightheaded.  A migraine follows." ) );
                    u.mod_pain( intense * 9 );
                    break;
                case 7: // 7-9 empty for variability, as messages stack on higher intensity
                case 8:
                case 9:
                    break;
            }
        }
        // level 3 anemia introduces restless legs, severe tiredness, breathlessness
        if( intense > 2 ) {
            switch( dice( u.world(),  1, 9 ) ) {
                case 1:
                    u.add_msg_if_player( m_bad, _( "Your legs are restless.  The urge to move them is so strong." ) );
                    break;
                case 2:
                    u.add_msg_if_player( m_bad, _( "You feel like you could sleep on a rock." ) );
                    u.mod_sleepiness( intense * 3 );
                    break;
                case 3:
                    u.add_msg_if_player( m_bad, _( "You gasp for air!" ) );
                    u.set_stamina( 0 );
                    u.add_effect( effect_winded, ccb::sim::random::range( u.world(),  30_seconds, 3_minutes ) );
                    break;
                case 4:
                    u.add_msg_if_player( m_bad, _( "Can't breathe.  Must rest." ) );
                    u.set_stamina( 0 );
                    break;
                case 5:
                    u.add_msg_if_player( m_bad,
                                         _( "You can't take it any more.  Rest first; everything else later." ) );
                    u.add_effect( effect_lying_down, ccb::sim::random::range( u.world(),  2_minutes, 5_minutes ) );
                    break;
                case 6:
                    if( !u.is_on_ground() ) {
                        u.add_msg_if_player( m_bad, _( "You must sit down for a moment.  Just a moment." ) );
                        u.add_effect( effect_downed, ccb::sim::random::range( u.world(),  1_minutes, 2_minutes ) );
                    }
                    break;
                case 7: // 7-9 empty for variability, as messages stack on higher intensity
                case 8:
                case 9:
                    break;
            }
        }
    }
}

static void sleep_outdoor_trait_effects( Character &u, map &here )
{
    if( !calendar::once_every( u.world(), 10_minutes ) ||
        !( u.has_trait( trait_CHLOROMORPH ) || u.has_trait( trait_M_SKIN3 ) ||
           u.has_trait( trait_WATERSLEEP ) ) ||
        !here.is_outside( u.pos_bub() ) ) {
        return;
    }
    if( u.has_trait( trait_CHLOROMORPH ) ) {
        if( u.world() != nullptr && u.world()->weather() != nullptr &&
            incident_sun_irradiance( u.world(), u.world()->weather()->weather_id,
                                     calendar::now( u.world() ) ) > irradiance::low ) {
            if( u.has_active_mutation( trait_CHLOROMORPH ) && u.get_sleepiness() <= 25 ) {
                u.set_sleepiness( 25 );
            }
            if( u.get_hunger() >= -30 ) {
                u.mod_hunger( -5 );
                u.mod_stored_kcal( 43 );
            }
        }
        if( u.get_thirst() >= -40 ) {
            u.mod_thirst( -5 );
        }
        u.vitamin_mod( vitamin_iron, 2 );
        u.vitamin_mod( vitamin_calcium, 2 );
    }
    if( u.has_trait( trait_M_SKIN3 ) &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, u.pos_bub() ) ) {
        if( u.get_sleepiness() >= 0 ) {
            u.mod_sleepiness( -5 );
        }
        if( calendar::once_every( u.world(), 1_hours ) ) {
            ccb::domains::character::spores( u );
        }
    }
    if( u.has_trait( trait_WATERSLEEP ) || u.has_trait( trait_UNDINE_SLEEP_WATER ) ) {
        u.mod_sleepiness( -3 );
    }
}

static void sleep_try_dream( Character &u, int &current_sleepiness )
{
    mutation_category_id cat = ccb::domains::character::get_threshold_category( u );
    weighted_int_list<mutation_category_id> cat_list =
        ccb::domains::character::get_vitamin_weighted_categories( u );
    if( cat.is_null() && cat_list.get_weight() > 0 ) {
        cat = *cat_list.pick( ccb::sim::random::bits( u.world() ) );
    }
    const int cat_strength = u.body_state().mutation_category_level[cat];
    const int strength = ccb::sim::effects::PeriodicEffectMath::compute_dream_strength(
                             u.crossed_threshold(), cat_strength );

    if( calendar::once_every( u.world(), 1_hours ) && strength != 0 &&
        calendar::once_every( u.world(), 6_hours / strength ) &&
        ccb::sim::random::chance( u.world(),  6 ) ) {
        const std::string dream = ccb::domains::character::get_category_dream( u, cat, strength );
        if( !dream.empty() ) {
            u.add_msg_if_player( dream );
        }
        if( u.has_trait( trait_THRESH_MYCUS ) && ccb::sim::random::chance( u.world(),  8 ) ) {
            u.mutate_category( mutation_category_MYCUS, false, true );
            u.mod_stored_kcal( -87 );
            u.mod_thirst( 10 );
            u.mod_sleepiness( 5 );
            current_sleepiness += 5;
        }
    }
}

static bool sleep_check_light_wake( Character &u, effect &it, map &here,
                                    const int current_sleepiness, const int tiredness_val )
{
    if( !calendar::once_every( u.world(), 465_seconds ) ||
        current_sleepiness >= sleepiness_levels::MASSIVE_SLEEPINESS ||
        u.is_blind() || u.has_active_mutation( trait_CHLOROMORPH ) ||
        u.has_bionic( bio_sleep_shutdown ) ) {
        return false;
    }
    if( !u.has_flag( json_flag_SEESLEEP ) ) {
        double threshold = tiredness_val;
        if( u.has_trait( trait_HEAVYSLEEPER2 ) && !u.has_trait( trait_HIBERNATE ) ) {
            threshold = tiredness_val * 1.25;
        } else if( u.has_trait( trait_HIBERNATE ) ) {
            threshold = tiredness_val * 5.0;
        }
        if( threshold < here.ambient_light_at( u.pos_bub() ) &&
            ( current_sleepiness < 10 || ccb::sim::random::chance( u.world(),  current_sleepiness / 2 ) ) ) {
            u.add_msg_if_player( _( "It's too bright to sleep." ) );
            it.set_duration( 0_turns );
            return true;
        }
    } else if( Creature *hostile_critter = u.world() != nullptr ?
                                          ccb::domains::game::is_hostile_very_close( *u.world() ) : nullptr ) {
        u.add_msg_if_player( _( "You see %s approaching!" ), hostile_critter->disp_name() );
        it.set_duration( 0_turns );
        return true;
    }
    return false;
}

static bool sleep_check_temp_and_thirst_wake( Character &u, effect &it,
        const int current_sleepiness )
{
    if( !calendar::once_every( u.world(), 180_seconds ) ||
        ccb::domains::character::has_active_bionic( u, bio_sleep_shutdown ) ) {
        return false;
    }
    const units::temperature_delta sleepiness_modifier =
        units::from_celsius_delta( current_sleepiness / 1000.0 );
    for( const bodypart_id &bp : u.get_all_body_parts() ) {
        const units::temperature curr_temp = u.get_part_temp_cur( bp );
        if( curr_temp < BODYTEMP_VERY_COLD - sleepiness_modifier ) {
            if( ccb::sim::random::chance( u.world(),  30000 ) ) {
                u.add_msg_if_player( _( "You toss and turn trying to keep warm." ) );
            }
            if( curr_temp < BODYTEMP_FREEZING - sleepiness_modifier ||
                ccb::sim::random::chance( u.world(),  units::to_celsius( curr_temp ) * 3000 + 16500 ) ) {
                u.add_msg_if_player( m_bad, _( "It's too cold to sleep." ) );
                it.set_duration( 0_turns );
                return true;
            }
        } else if( curr_temp > BODYTEMP_VERY_HOT + sleepiness_modifier ) {
            if( ccb::sim::random::chance( u.world(),  30000 ) ) {
                u.add_msg_if_player( _( "You toss and turn in the heat." ) );
            }
            if( curr_temp > BODYTEMP_SCORCHING + sleepiness_modifier ||
                ccb::sim::random::chance( u.world(),  76500 - units::to_celsius( curr_temp ) * 500 ) ) {
                u.add_msg_if_player( m_bad, _( "It's too hot to sleep." ) );
                it.set_duration( 0_turns );
                return true;
            }
        }
    }
    if( u.get_thirst() > 240 && current_sleepiness < sleepiness_levels::MASSIVE_SLEEPINESS &&
        u.get_effect_int( effect_hypovolemia ) < 3 ) {
        u.add_msg_if_player( m_bad, _( "You can't sleep, you are in desperate need of water!" ) );
        it.set_duration( 0_turns );
        return true;
    }
    return false;
}

void eff_fun_sleep( Character &u, effect &it )
{
    const int intense = it.get_intensity();
    map &here = u.active_map();

    u.set_moves( 0 );
    if( u.world() != nullptr && &u == &u.world()->u() ) {
        ccb::sim::session::pump_input_events();
    }

    if( intense < 1 ) {
        it.set_intensity( 1 );
    } else if( intense < 24 ) {
        it.mod_intensity( 1 );
    }

    int current_sleepiness = u.get_sleepiness();
    const bool anesthetized = u.has_effect( effect_narcosis );
    const bool melatonin_sleep = u.get_effect_dur( effect_melatonin_sleep ) > 0_turns &&
                                 calendar::now( u.world() ) - it.get_start_time() < 30_minutes;

    if( anesthetized && u.get_sleepiness() <= 25 ) {
        u.set_sleepiness( 25 );
    }
    if( u.get_sleepiness() < -25 && it.get_duration() > 3_minutes &&
        !anesthetized && !melatonin_sleep ) {
        it.set_duration( 1_turns * dice( u.world(),  3, 10 ) );
    }
    if( u.get_sleepiness() <= 0 && u.get_sleepiness() > -20 && !anesthetized && !melatonin_sleep ) {
        u.mod_sleepiness( -25 );
        if( u.get_sleep_deprivation() < SLEEP_DEPRIVATION_HARMLESS ) {
            u.add_msg_if_player( m_good, _( "You feel well rested." ) );
        } else {
            u.add_msg_if_player( m_warning,
                                 _( "You feel physically rested, but you haven't been able to catch up on your missed sleep yet." ) );
        }
        it.set_duration( 1_turns * dice( u.world(),  3, 100 ) );
    }

    sleep_outdoor_trait_effects( u, here );

    bool woke_up = false;
    const int tiredness_val = ccb::sim::random::range( u.world(),  5,
                              200 ) + ccb::sim::random::range( u.world(),  0, std::abs( u.get_sleepiness() * 2 * 5 ) );
    if( !anesthetized ) {
        sleep_try_dream( u, current_sleepiness );
        woke_up = sleep_check_light_wake( u, it, here, current_sleepiness, tiredness_val );
        if( !woke_up ) {
            woke_up = sleep_check_temp_and_thirst_wake( u, it, current_sleepiness );
        }
    }
    if( it.get_duration() == 1_turns || woke_up ) {
        u.wake_up();
    }
}

} // namespace ccb::internal::hardcoded_effects_split
