#include <subbodypart.h>
#include <weakpoint.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_helpers.h"
#include "activity_tracker.h"
#include "addiction.h"
#include "avatar.h"
#include "bionics.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "effect.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/world/world_runtime.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field_type.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item.h"
#include "item_location.h"
#include "lightmap.h"
#include "lua_platform_hooks.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "sim/stats/modifier_stack.h"
#include "sounds.h"
#include "stomach.h"
#include "talker.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_world_ops.h"

static const addiction_id addiction_alcohol( "alcohol" );
static const addiction_id addiction_nicotine( "nicotine" );

static const bionic_id bio_dis_acid( "bio_dis_acid" );
static const bionic_id bio_dis_shock( "bio_dis_shock" );
static const bionic_id bio_geiger( "bio_geiger" );
static const bionic_id bio_gills( "bio_gills" );
static const bionic_id bio_power_weakness( "bio_power_weakness" );
static const bionic_id bio_radleak( "bio_radleak" );
static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const bionic_id bio_synlungs( "bio_synlungs" );

static const damage_type_id damage_bash( "bash" );

static const efftype_id effect_adrenaline( "adrenaline" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_cig( "cig" );
static const efftype_id effect_crowd_crushed( "crowd_crushed" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_disabled( "disabled" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_iodine( "iodine" );
static const efftype_id effect_masked_scent( "masked_scent" );
static const efftype_id effect_mending( "mending" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_overburdened( "overburdened" );
static const efftype_id effect_shakes( "shakes" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_sunscreen( "sunscreen" );
static const efftype_id effect_took_antiasthmatic( "took_antiasthmatic" );
static const efftype_id effect_took_xanax( "took_xanax" );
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
static const efftype_id effect_winded( "winded" );

static const itype_id itype_bone( "bone" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const itype_id itype_inhaler( "inhaler" );
static const itype_id itype_oxygen_tank( "oxygen_tank" );
static const itype_id itype_smoxygen_tank( "smoxygen_tank" );

static const json_character_flag json_flag_ALBINO( "ALBINO" );
static const json_character_flag json_flag_DAYFEAR( "DAYFEAR" );
static const json_character_flag json_flag_ETHEREAL( "ETHEREAL" );
static const json_character_flag json_flag_GILLS( "GILLS" );
static const json_character_flag json_flag_GLARE_RESIST( "GLARE_RESIST" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_MEND_ALL( "MEND_ALL" );
static const json_character_flag json_flag_MEND_LIMB( "MEND_LIMB" );
static const json_character_flag json_flag_NYCTOPHOBIA( "NYCTOPHOBIA" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const json_character_flag json_flag_RAD_DETECT( "RAD_DETECT" );
static const json_character_flag json_flag_REBREATHER_INTERNAL( "REBREATHER_INTERNAL" );
static const json_character_flag json_flag_SUFFOCATION_IMMUNE( "SUFFOCATION_IMMUNE" );
static const json_character_flag json_flag_SUNBURN( "SUNBURN" );
static const json_character_flag json_flag_SUNBURN_SUPERNATURAL( "SUNBURN_SUPERNATURAL" );
static const json_character_flag
json_flag_SUNBURN_SUPERNATURAL_REDUCTION( "SUNBURN_SUPERNATURAL_REDUCTION" );

static const morale_type morale_feeling_bad( "morale_feeling_bad" );
static const morale_type morale_feeling_good( "morale_feeling_good" );
static const morale_type morale_moodswing( "morale_moodswing" );
static const morale_type morale_pyromania_nearfire( "morale_pyromania_nearfire" );
static const morale_type morale_pyromania_nofire( "morale_pyromania_nofire" );
static const morale_type morale_pyromania_startfire( "morale_pyromania_startfire" );
static const morale_type morale_wet( "morale_wet" );

static const sub_bodypart_str_id sub_body_part_head_throat( "head_throat" );
static const sub_bodypart_str_id sub_body_part_torso_neck( "torso_neck" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );

static const trait_id trait_ADDICTIVE( "ADDICTIVE" );
static const trait_id trait_ASTHMA( "ASTHMA" );
static const trait_id trait_CHAOTIC( "CHAOTIC" );
static const trait_id trait_CHAOTIC_BAD( "CHAOTIC_BAD" );
static const trait_id trait_CHEMIMBALANCE( "CHEMIMBALANCE" );
static const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
static const trait_id trait_FRESHWATEROSMOSIS( "FRESHWATEROSMOSIS" );
static const trait_id trait_HAS_NEMESIS( "HAS_NEMESIS" );
static const trait_id trait_JITTERY( "JITTERY" );
static const trait_id trait_LEAVES( "LEAVES" );
static const trait_id trait_LEAVES2( "LEAVES2" );
static const trait_id trait_LEAVES3( "LEAVES3" );
static const trait_id trait_MOODSWINGS( "MOODSWINGS" );
static const trait_id trait_MUCUS_SECRETION( "MUCUS_SECRETION" );
static const trait_id trait_M_BLOSSOMS( "M_BLOSSOMS" );
static const trait_id trait_M_SPORES( "M_SPORES" );
static const trait_id trait_NARCOLEPTIC( "NARCOLEPTIC" );
static const trait_id trait_NONADDICTIVE( "NONADDICTIVE" );
static const trait_id trait_PER_SLIME( "PER_SLIME" );
static const trait_id trait_PYROMANIA( "PYROMANIA" );
static const trait_id trait_RADIOACTIVE1( "RADIOACTIVE1" );
static const trait_id trait_RADIOACTIVE2( "RADIOACTIVE2" );
static const trait_id trait_RADIOACTIVE3( "RADIOACTIVE3" );
static const trait_id trait_RADIOGENIC( "RADIOGENIC" );
static const trait_id trait_RADIOPHILE( "RADIOPHILE" );
static const trait_id trait_SHARKTEETH( "SHARKTEETH" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );
static const trait_id trait_SHOUT1( "SHOUT1" );
static const trait_id trait_SHOUT2( "SHOUT2" );
static const trait_id trait_SHOUT3( "SHOUT3" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );
static const trait_id trait_SORES( "SORES" );
static const trait_id trait_TROGLO( "TROGLO" );
static const trait_id trait_TROGLO2( "TROGLO2" );
static const trait_id trait_TROGLO3( "TROGLO3" );
static const trait_id trait_UNDINE_ABSORB_WATER( "UNDINE_ABSORB_WATER" );
static const trait_id trait_UNSTABLE( "UNSTABLE" );
static const trait_id trait_VOMITOUS( "VOMITOUS" );
static const trait_id trait_WEB_SPINNER( "WEB_SPINNER" );
static const trait_id trait_WEB_WEAVER( "WEB_WEAVER" );
static const trait_id trait_WINGS_INSECT_active( "WINGS_INSECT_active" );

static const vitamin_id vitamin_vitC( "vitC" );

namespace suffer
{
static void from_sunburn( Character &you, bool severe );
static void in_sunlight( Character &you );
static void water_damage( Character &you );
static void mutation_power( Character &you, const trait_id &mut_id );
static void while_underwater( Character &you );
static void while_grabbed( Character &you );
static void from_addictions( Character &you );
static void while_awake( Character &you, int current_stim );
static void from_chemimbalance( Character &you );
static void from_asthma( Character &you, int current_stim );
static void from_item_dropping( Character &you );
static void from_other_mutations( Character &you );
static void from_radiation( Character &you );
static void from_bad_bionics( Character &you );
static void from_stimulants( Character &you, int current_stim );
static void from_exertion( Character &you );
static void without_sleep( Character &you, int sleep_deprivation );
static void from_tourniquet( Character &you );
static void from_nyctophobia( Character &you );
static void from_artifact_resonance( Character &you, int amt );
} // namespace suffer

static float addiction_scaling( float at_min, float at_max, float add_lvl )
{
    // Not addicted
    if( add_lvl < MIN_ADDICTION_LEVEL ) {
        return 1.0f;
    }

    return lerp( at_min, at_max, ( add_lvl - MIN_ADDICTION_LEVEL ) / MAX_ADDICTION_LEVEL );
}

void suffer::water_damage( Character &you )
{
    for( const std::pair<const bodypart_str_id, bodypart> &elem : you.get_body() ) {
        const float wetness_percentage = elem.second.get_wetness_percentage();
        float dmg_float = you.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER,
            0 ) * wetness_percentage / 100;
        const int dmg = roll_remainder( you.world(),  dmg_float );
        if( dmg > 0 ) {
            you.apply_damage( nullptr, elem.first, dmg );
            you.add_msg_player_or_npc( m_bad, _( "Your %s is damaged by the water." ),
                                       _( "<npcname>'s %s is damaged by the water." ),
                                       body_part_name( elem.first ) );
        } else if( dmg < 0 && !elem.second.is_at_max_hp() ) {
            you.heal( elem.first, std::abs( dmg ) );
            you.add_msg_player_or_npc( m_good, _( "Your %s is healed by the water." ),
                                       _( "<npcname>'s %s is healed by the water." ),
                                       body_part_name( elem.first ) );
        }
    }
}

void suffer::mutation_power( Character &you, const trait_id &mut_id )
{
    if( you.get_cost_timer( mut_id ) > 0_turns ) {
        // Not ready to consume cost yet, the timer ticks on
        ccb::domains::character::mod_cost_timer( you,  mut_id, -1_turns );
    } else {
        // Ready to consume cost: pay the power cost and reset timer
        if( mut_id->cooldown > 0_turns ) {
            ccb::domains::character::set_cost_timer( you,  mut_id, mut_id->cooldown - 1_turns );
        }
        if( mut_id->hunger ) {
            if( you.get_bmi_fat() < character_weight_category::underweight ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too malnourished to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                // does not directly modify hunger, but burns kcal
                you.mod_stored_kcal( -mut_id->cost );
            }
        }
        if( mut_id->thirst ) {
            // Well into Dehydrated
            if( you.get_thirst() >= 260 ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too dehydrated to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_thirst( mut_id->cost );
            }
        }
        if( mut_id->sleepiness ) {
            // Exhausted
            if( you.get_sleepiness() >= sleepiness_levels::EXHAUSTED ) {
                you.add_msg_if_player( m_warning,
                                       _( "You're too exhausted to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_sleepiness( mut_id->cost );
            }
        }
        if( mut_id->mana ) {
            // no enough mana
            if( you.progression().magic->available_mana() < mut_id->cost ) {
                you.add_msg_if_player( m_warning,
                                       _( "You don't have enough mana to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.progression().magic->mod_mana( you, -mut_id->cost );
            }
        }

        if( mut_id->stamina ) {
            // no enough stamina
            if( you.get_stamina() < mut_id->cost ) {
                you.add_msg_if_player( m_warning,
                                       _( "You don't have enough stamina to keep your %s going." ),
                                       you.mutation_name( mut_id ) );
                you.deactivate_mutation( mut_id );
            } else {
                you.mod_stamina( -mut_id->cost );
            }
        }

        if( mut_id->platform_on_process ) {
            mut_id->platform_on_process( you, mut_id );
        }
        cata::lua_platform::dispatch_native_hook( "on_mutation_processed", {
            { "character", static_cast<const Character *>( &you ) },
            { "mutation", cata::lua_platform::native_callback_id{ "mutation", mut_id.str() } },
            { "activation_cost", static_cast<std::int64_t>( mut_id->cost ) },
            { "cooldown_turns", static_cast<std::int64_t>( to_turns<int>( mut_id->cooldown ) ) }
        } );
    }
}

void suffer::while_underwater( Character &you )
{
    if( !you.has_flag( json_flag_GILLS ) ) {
        you.metabolism().oxygen--;
    }
    if( you.metabolism().oxygen < 12 && ( you.worn_with_flag( flag_REBREATHER ) ||
                             you.has_flag( json_flag_REBREATHER_INTERNAL ) ||
                             ( you.worn_with_flag( flag_SCBA_ON ) &&
                               you.has_item_with_flag( flag_SCBA_TANK_ON ) ) ) ) {
        you.metabolism().oxygen += 12;
    }
    if( you.metabolism().oxygen <= 5 ) {
        if( you.has_bionic( bio_gills ) && you.get_power_level() >= bio_gills->power_trigger ) {
            you.metabolism().oxygen += 5;
            ccb::domains::character::mod_power_level( you,  -bio_gills->power_trigger );
        } else {
            you.add_msg_if_player( m_bad, _( "You're drowning!" ) );
            you.apply_damage( nullptr, bodypart_id( "torso" ), ccb::sim::random::range( you.world(),  1, 4 ) );
        }
    }
    if( you.has_trait( trait_FRESHWATEROSMOSIS ) && you.get_thirst() > -60 ) {
        const map &here = ( you.world() != nullptr &&
                            you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                          g->runtime().current_map();
        if( !here.has_flag_ter( ter_furn_flag::TFLAG_SALT_WATER, you.pos_bub() ) ) {
            you.mod_thirst( -1 );
        }
    }
    if( you.has_trait( trait_UNDINE_ABSORB_WATER ) && you.get_thirst() > -60 ) {
        you.mod_thirst( -1 );
    }
}

void suffer::while_grabbed( Character &you )
{
    // If you're grabbed you can't move around effectively, triggering the check
    // TODO: crowd crush without grabs
    // Count the number of monsters who can shove you
    // TODO: expand the search area - use the same logic as GROUP_BASH?
    map &here = ( you.world() != nullptr &&
                  you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                g->runtime().current_map();
    creature_tracker &creatures = ( *( you.world() != nullptr ? *you.world() :
                                       g->runtime() ).creatures() );
    int crowd = 0;
    float crowd_pressure = 0.0f;
    int impassable_ter = 0;
    // This looks scary, but it's really just casting the enum to an integer. So medium size characters == 3.
    int your_size = static_cast<std::underlying_type_t<creature_size>>( you.get_size() );
    int crush_grabs_req = your_size - 1;
    // minimum of 1 grabber required
    crush_grabs_req = std::max( 1, crush_grabs_req );

    for( auto&& dest : here.points_in_radius( you.pos_bub(), 1, 0 ) ) { // *NOPAD*
        const monster *const mon = creatures.creature_at<monster>( dest );
        if( mon && mon->has_flag( mon_flag_GROUP_BASH ) ) {
            crowd++;
            const float bash_damage = mon->type->melee_damage.type_damage( damage_bash ) +
                                      mon->type->melee_dice * mon->type->melee_sides;
            crowd_pressure += std::max( 0.0f, bash_damage );
            add_msg_debug( debugmode::DF_CHARACTER, "Crowd pressure check: monster %s found, crowd size %d",
                           mon->name(), crowd );
        }
        if( here.impassable( dest ) ) {
            impassable_ter++;
        }
    }

    add_msg_debug( debugmode::DF_CHARACTER,
                   "Crowd pressure sum: character size requires %d grabbers, found %d ", crush_grabs_req, crowd );

    you.remove_effect( effect_crowd_crushed );

    // if we aren't near enough monsters with GROUP_BASH we won't suffocate
    if( crowd < crush_grabs_req ) {
        return;
    }

    // if you don't need to breathe, you can't suffocate from being crushed
    if( you.has_flag( json_flag_SUFFOCATION_IMMUNE ) ) {
        return;
    }

    // Getting crushed against the wall counts as a monster
    if( impassable_ter ) {
        you.add_msg_if_player( m_bad, _( "You're crushed against the walls!" ) );
        crowd += impassable_ter;
        crowd_pressure += impassable_ter * std::max( 1.0f,
            crowd_pressure / ( crowd - impassable_ter ) );
    }

    const float pressure_per_part = crowd_pressure / 3;
    bool pressure_absorbed = true;
    const auto absorb_bodypart_pressure = [&]( const bodypart_id & bp, float pressure_amount ) {
        damage_instance pressure( damage_bash, pressure_amount );
        you.absorb_hit( weakpoint_attack(), bp, pressure, weakpoint(), false );
        if( pressure.total_damage() > 0.0f ) {
            pressure_absorbed = false;
        }
    };
    const auto absorb_sub_bodypart_pressure = [&]( const sub_bodypart_id & sbp,
    float pressure_amount ) {
        damage_instance pressure( damage_bash, pressure_amount );
        you.absorb_hit( sbp, pressure, false );
        if( pressure.total_damage() > 0.0f ) {
            if( sbp == sub_body_part_head_throat.id() ) {
                you.absorb_hit( sub_body_part_torso_neck.id(), pressure, false );
                if( pressure.total_damage() > 0.0f ) {
                    pressure_absorbed = false;
                }
            } else {
                pressure_absorbed = false;
            }
        }
    };
    absorb_sub_bodypart_pressure( sub_body_part_torso_upper.id(), pressure_per_part );
    absorb_sub_bodypart_pressure( sub_body_part_head_throat.id(), pressure_per_part );
    absorb_bodypart_pressure( body_part_mouth.id(), pressure_per_part );

    if( pressure_absorbed ) {
        return;
    }

    you.add_effect( effect_crowd_crushed, 2_turns );

    if( crowd == crush_grabs_req ) {
        // only a chance to lose breath at minimum grabs
        you.metabolism().oxygen -= ccb::sim::random::range( you.world(),  0, 1 );
    } else if( crowd <= crush_grabs_req * 2 ) {
        you.metabolism().oxygen -= 1;
    } else if( crowd <= crush_grabs_req * 3 ) {
        you.metabolism().oxygen -= ccb::sim::random::range( you.world(),  1, 2 );
    } else if( crowd <= crush_grabs_req * 4 ) {
        you.metabolism().oxygen -= 2;
    }

    // a few warnings before starting to take damage
    if( you.metabolism().oxygen <= 5 ) {
        you.add_msg_if_player( m_bad, _( "You're suffocating!" ) );
        if( uistate.distraction_oxygen &&
            &you == &( you.world() != nullptr ? you.world()->u() : g->runtime().u() ) ) {
            g->cancel_activity_or_ignore_query( distraction_type::oxygen, _( "You're suffocating!" ) );
        }
        // your characters chest is being crushed and you are dying
        you.apply_damage( nullptr, you.get_random_body_part_of_type( bp_type::torso ),
                          ccb::sim::random::range( you.world(),  1,
                                  4 ) );
    } else if( you.metabolism().oxygen <= 15 ) {
        you.add_msg_if_player( m_bad, _( "You can't breathe with all this weight!" ) );
    } else if( you.metabolism().oxygen <= 25 ) {
        you.add_msg_if_player( m_bad, _( "You're having difficulty breathing!" ) );
    }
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
            if( uistate.distraction_withdrawal &&
                &you == &( you.world() != nullptr ? you.world()->u() : g->runtime().u() ) ) {
                g->cancel_activity_or_ignore_query( distraction_type::withdrawal,
                                                    _( "You start having withdrawals!" ) );
            }
            cur_addiction.run_effect( you );
        }
        cur_addiction.sated -= 1_turns;
        // Higher intensity addictions heal faster
        if( cur_addiction.sated - 10_minutes * cur_addiction.intensity < timer ) {
            if( cur_addiction.intensity <= 2 ) {
                you.rem_addiction( cur_addiction.type );
                break;
            } else {
                cur_addiction.intensity--;
                cur_addiction.sated = 0_turns;
            }
        }
    }
}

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

    map &here = ( you.world() != nullptr &&
                  you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                g->runtime().current_map();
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
                if( uistate.distraction_asthma &&
                    &you == &( you.world() != nullptr ? you.world()->u() : g->runtime().u() ) ) {
                    g->cancel_activity_or_ignore_query( distraction_type::asthma,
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
        if( uistate.distraction_asthma &&
            &you == &( you.world() != nullptr ? you.world()->u() : g->runtime().u() ) ) {
            g->cancel_activity_or_ignore_query( distraction_type::asthma,
                                                _( "You can't focus while choking!" ) );
        }
    }
}

void suffer::in_sunlight( Character &you )
{
    const tripoint_bub_ms position = you.pos_bub();

    if( !g->is_in_sunlight( position ) ) {
        return;
    }

    const bool leafy = you.has_trait( trait_LEAVES ) ||
                       you.has_trait( trait_LEAVES2 ) ||
                       you.has_trait( trait_LEAVES3 );
    int sunlight_nutrition = 0;
    if( leafy ) {
        const bool leafier = you.has_trait( trait_LEAVES2 );
        const bool leafiest = you.has_trait( trait_LEAVES3 );
        const double sleeve_factor = ccb::domains::character::armwear_factor( you );
        const bool has_hat = ccb::domains::character::wearing_something_on( you,  bodypart_id( "head" ) );
        const float weather_factor = std::min( incident_sun_irradiance( ( *( you.world() != nullptr ?
                                               *you.world() : g->runtime() ).weather() ).weather_id,
                                               calendar::now( you.world() ) ) / irradiance::moderate, 1.f );
        const int player_local_temp = units::to_fahrenheit( ( *( you.world() != nullptr ? *you.world() :
                                      g->runtime() ).weather() ).get_temperature(
                                          position ) );
        const int flux = ( player_local_temp - 65 ) / 2;
        if( !has_hat ) {
            sunlight_nutrition += ( 100 + flux ) * weather_factor;
        }
        if( leafier || leafiest ) {
            const int rate = ( 100 * sleeve_factor + flux ) * 2;
            sunlight_nutrition += rate * ( leafiest ? 2 : 1 ) * weather_factor;
        }
        if( ccb::sim::random::ratio( you.world(),  sunlight_nutrition, 18000 ) ) {
            you.vitamin_mod( vitamin_vitC, 1 );
        }
    }
    if( you.has_flag( json_flag_SUNBURN ) && !you.has_effect( effect_sunscreen ) ) {
        suffer::from_sunburn( you, true );
    }

    // Albinism and datura have the same effects and do not stack with each other or sunburn.
    if( ( !you.has_flag( json_flag_SUNBURN ) &&
          ( you.has_flag( json_flag_ALBINO ) || you.has_effect( effect_datura ) ) ) &&
        !you.has_effect( effect_sunscreen ) ) {
        suffer::from_sunburn( you, false );
    }

    if( ( you.has_trait( trait_TROGLO ) || you.has_trait( trait_TROGLO2 ) ) &&
        incident_sun_irradiance( ( *( you.world() != nullptr ? *you.world() :
                                      g->runtime() ).weather() ).weather_id, calendar::now( you.world() ) ) > irradiance::moderate ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str, "suffer:troglo",
                "Sunlight", -1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::dex, "suffer:troglo",
                "Sunlight", -1 );
        ccb::domains::character::add_miss_reason( you,  _( "The sunlight distracts you." ), 1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::intel, "suffer:troglo",
                "Sunlight", -1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::per, "suffer:troglo",
                "Sunlight", -1 );
    }
    if( you.has_trait( trait_TROGLO2 ) &&
        incident_sun_irradiance( ( *( you.world() != nullptr ? *you.world() :
                                      g->runtime() ).weather() ).weather_id, calendar::now( you.world() ) ) > irradiance::low ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str, "suffer:troglo2",
                "Sunlight", -1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::dex, "suffer:troglo2",
                "Sunlight", -1 );
        ccb::domains::character::add_miss_reason( you,  _( "The sunlight distracts you." ), 1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::intel, "suffer:troglo2",
                "Sunlight", -1 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::per, "suffer:troglo2",
                "Sunlight", -1 );
    }
    if( you.has_flag( json_flag_DAYFEAR ) ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str, "suffer:dayfear",
                "Sunlight", -2 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::dex, "suffer:dayfear",
                "Sunlight", -2 );
        ccb::domains::character::add_miss_reason( you,  _( "You fear the sunlight!" ), 2 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::intel, "suffer:dayfear",
                "Sunlight", -2 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::per, "suffer:dayfear",
                "Sunlight", -2 );
    }
    if( you.has_trait( trait_TROGLO3 ) ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str, "suffer:troglo3",
                "Sunlight", -4 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::dex, "suffer:troglo3",
                "Sunlight", -4 );
        ccb::domains::character::add_miss_reason( you,  _( "You can't stand the sunlight!" ), 4 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::intel, "suffer:troglo3",
                "Sunlight", -4 );
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::per, "suffer:troglo3",
                "Sunlight", -4 );
    }
}

std::map<bodypart_id, float> ccb::domains::character::bodypart_exposure( Character &char_self )
{
    std::map<bodypart_id, float> bp_exposure;
    // May need to iterate over all body parts several times, so make a copy
    const std::vector<bodypart_id> all_body_parts = char_self.get_all_body_parts();

    // Initially, all parts are assumed to be fully exposed
    for( const bodypart_id &bp : all_body_parts ) {
        bp_exposure[bp] = 1.0f;
    }
    // For every item worn, for every body part, adjust coverage
    char_self.inventory_state().worn.bodypart_exposure( bp_exposure, all_body_parts );
    return bp_exposure;
}

static bool sunburn_bodypart_is_protected( const Character &you, const bodypart_id &bp,
        float &exposure )
{
    const bool supernatural = you.has_flag( json_flag_SUNBURN_SUPERNATURAL );
    if( supernatural ) {
        exposure = 1.0f;
        return false;
    }
    if( bp == bodypart_id( "eyes" ) ) {
        if( you.has_flag( json_flag_GLARE_RESIST ) ||
            you.worn_with_flag( flag_SUN_GLASSES ) ||
            you.worn_with_flag( flag_BLIND ) ) {
            return true;
        }
        exposure = 1.0f;
        return false;
    }
    return ( you.get_wielded_item() && you.get_wielded_item()->has_flag( flag_RAIN_PROTECT ) ) ||
           ( ( bp == body_part_hand_l || bp == body_part_hand_r ) &&
             you.worn_with_flag( flag_POCKETS ) && ccb::domains::character::can_use_pockets( you ) ) ||
           ( bp == body_part_head && you.worn_with_flag( flag_HOOD ) &&
             ccb::domains::character::can_use_hood( you ) ) ||
           ( bp == body_part_mouth && you.worn_with_flag( flag_COLLAR ) &&
             ccb::domains::character::can_use_collar( you ) );
}

static void apply_sunburn_effect( Character &you, const bodypart_id &bp,
                                  const ccb::sim::effects::SunburnSeverity sev )
{
    using ccb::sim::effects::SunburnSeverity;
    if( sev == SunburnSeverity::damage ) {
        you.apply_damage( nullptr, bp, bp == bodypart_id( "torso" ) ? 2 : 1 );
    } else if( sev == SunburnSeverity::pain ) {
        you.mod_pain( 1 );
    } else if( sev == SunburnSeverity::focus_loss ) {
        you.mod_focus( -1 );
    }
}

static void report_sunburn_messages(
    Character &you,
    const std::map<bodypart_id, ccb::sim::effects::SunburnSeverity> &affected_bodyparts )
{
    using ccb::sim::effects::SunburnSeverity;
    std::vector<std::string> affected_part_names;
    std::unordered_set<bodypart_id> excluded_other_parts;
    SunburnSeverity worst_effect = SunburnSeverity::none;
    bool contains_eyes = false;

    for( const auto &[bp, sev] : affected_bodyparts ) {
        if( excluded_other_parts.count( bp ) || sev < worst_effect ) {
            continue;
        }
        if( sev > worst_effect ) {
            worst_effect = sev;
            contains_eyes = false;
            excluded_other_parts.clear();
            affected_part_names.clear();
        }
        const bodypart_id &opposite_bp = bp->opposite_part;
        int count_limbs = 1;
        if( bp == bodypart_id( "eyes" ) ) {
            contains_eyes = true;
        }
        if( bp != opposite_bp ) {
            const auto found = affected_bodyparts.find( opposite_bp );
            if( found != affected_bodyparts.end() ) {
                if( found->second > sev ) {
                    continue;
                }
                if( found->second == sev ) {
                    ++count_limbs;
                }
                excluded_other_parts.insert( opposite_bp );
            }
        }
        affected_part_names.push_back( body_part_name( bp, count_limbs ) );
    }

    const std::string all_parts_list = enumerate_as_string( affected_part_names );
    const int plurality = affected_part_names.size() + contains_eyes;
    const auto warn_and_wake_up = [&]( const char *message, const game_message_type type ) {
        you.add_msg_if_player( type, message, all_parts_list );
        if( you.has_effect( effect_sleep ) ) {
            you.wake_up();
        }
    };

    switch( worst_effect ) {
        case SunburnSeverity::damage:
            warn_and_wake_up( n_gettext( "Your %s is bathed in sunlight.  It feels like it is burning up.",
                                         "Your %s are bathed in sunlight.  They feel like they are burning up.",
                                         plurality ), m_bad );
            break;
        case SunburnSeverity::pain:
            warn_and_wake_up( n_gettext( "The sunlight burns on your %s.",
                                         "The sunlight burns on your %s.", plurality ), m_bad );
            break;
        case SunburnSeverity::focus_loss:
            warn_and_wake_up( n_gettext( "The sunlight on your %s irritates you.",
                                         "The sunlight on your %s irritates you.", plurality ), m_bad );
            break;
        case SunburnSeverity::none:
            break;
    }
}

void suffer::from_sunburn( Character &you, bool severe )
{
    if( !one_turn_in( you.world(),  1_minutes ) && !you.has_flag( json_flag_SUNBURN_SUPERNATURAL ) ) {
        return;
    }
    if( !one_turn_in( you.world(),  4_seconds ) && you.has_flag( json_flag_SUNBURN_SUPERNATURAL ) &&
        you.has_flag( json_flag_SUNBURN_SUPERNATURAL_REDUCTION ) ) {
        return;
    }

    std::map<bodypart_id, float> bp_exposure = ccb::domains::character::bodypart_exposure( you );
    std::map<bodypart_id, ccb::sim::effects::SunburnSeverity> affected_bodyparts;

    for( auto &bp_exp : bp_exposure ) {
        const bodypart_id bp = bp_exp.first;
        float exposure = bp_exp.second;
        if( sunburn_bodypart_is_protected( you, bp, exposure ) ) {
            continue;
        }
        const float roll = rng_float( you.world(),  0.0, 1.0 );
        bool missed_expected = false;
        const ccb::sim::effects::SunburnSeverity eff =
            ccb::sim::effects::PeriodicEffectMath::classify_sunburn_roll(
                exposure, roll, severe, &missed_expected );
        if( missed_expected ) {
            debugmsg( "No sunburn effect was applied although the bodypart %s is sufficiently exposed at %f exposure",
                      body_part_name( bp ), exposure );
        }
        apply_sunburn_effect( you, bp, eff );
        affected_bodyparts.emplace( bp, eff );
    }

    if( !affected_bodyparts.empty() ) {
        report_sunburn_messages( you, affected_bodyparts );
    }
}

void suffer::from_item_dropping( Character &you )
{
    if( you.has_effect( effect_incorporeal ) && !you.has_flag( json_flag_ETHEREAL ) ) {
        std::vector<item *> dump = you.inv_dump();
        std::list<item> tumble_items;
        for( item *dump_item : dump ) {
            if( !dump_item->has_flag( flag_NO_UNWIELD ) && !dump_item->has_flag( flag_NO_TAKEOFF ) &&
                !dump_item->has_flag( flag_INTEGRATED ) ) {
                tumble_items.push_back( *dump_item );
            }
        }
        put_into_vehicle_or_drop( you, item_drop_reason::tumbling, tumble_items );
        for( item *i : dump ) {
            you.i_rem( i );
        }
    }
}

void suffer::from_other_mutations( Character &you )
{
    map &here = ( you.world() != nullptr &&
                  you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                g->runtime().current_map();
    const tripoint_bub_ms position = you.pos_bub();
    if( you.has_trait( trait_SHARKTEETH ) && one_turn_in( you.world(),  24_hours ) ) {
        you.add_msg_if_player( m_neutral, _( "You shed a tooth!" ) );
        here.spawn_item( position, itype_bone, 1 );
    }

    if( you.has_trait( trait_WINGS_INSECT_active ) ) {
        //~Sound of buzzing Insect Wings
        sounds::sound( position, 10, sounds::sound_t::movement, _( "BZZZZZ" ), false, "misc",
                       "insect_wings" );
    }

    if( you.has_trait( trait_SORES ) ) {
        for( const bodypart_id &bp : you.get_all_body_parts() ) {
            if( bp == bodypart_id( "head" ) ) {
                continue;
            }
            int sores_pain = 5 + 0.4 * std::abs( ccb::domains::character::encumb( you,  bp ) );
            if( you.get_pain() < sores_pain ) {
                you.set_pain( sores_pain );
            }
        }
    }
    //Web Weavers...weave web
    if( you.has_active_mutation( trait_WEB_WEAVER ) && !you.body_state().in_vehicle ) {
        // this adds intensity to if its not already there.
        here.add_field( position, fd_web, 1 );

    }

    if( you.has_active_mutation( trait_SNAIL_TRAIL ) && !you.body_state().in_vehicle ) {
        here.add_field( position, fd_sludge, 1 );

    }

    // Blind/Deaf for brief periods about once an hour,
    // and visuals about once every 30 min.
    if( you.has_trait( trait_PER_SLIME ) ) {
        if( one_turn_in( you.world(),  1_hours ) && !you.has_effect( effect_deaf ) ) {
            you.add_msg_if_player( m_bad, _( "Suddenly, you can't hear anything!" ) );
            you.add_effect( effect_deaf, ccb::sim::random::range( you.world(),  20_minutes, 60_minutes ) );
        }
        if( one_turn_in( you.world(),  1_hours ) && !you.has_effect( effect_blind ) ) {
            you.add_msg_if_player( m_bad, _( "Suddenly, your eyes stop working!" ) );
            you.add_effect( effect_blind, ccb::sim::random::range( you.world(),  2_minutes, 6_minutes ) );
        }
        // Yes, you can be blind and hallucinate at the same time.
        // Your post-human biology is truly remarkable.
        if( one_turn_in( you.world(),  30_minutes ) && !you.has_effect( effect_visuals ) ) {
            you.add_msg_if_player( m_bad, _( "Your visual centers must be acting up…" ) );
            you.add_effect( effect_visuals, ccb::sim::random::range( you.world(),  36_minutes, 72_minutes ) );
        }
    }

    if( you.has_trait( trait_WEB_SPINNER ) && !you.body_state().in_vehicle &&
        ccb::sim::random::chance( you.world(),  3 ) ) {
        // this adds intensity to if its not already there.
        here.add_field( position, fd_web, 1 );
    }

    if( you.has_trait( trait_MUCUS_SECRETION ) && !you.body_state().in_vehicle &&
        ccb::sim::random::chance( you.world(),  2033 ) ) {
        here.add_field( position, fd_sludge, 1 );
    }

    bool should_mutate = you.has_trait( trait_UNSTABLE ) && !you.has_trait( trait_CHAOTIC_BAD ) &&
                         one_turn_in( you.world(),  48_hours );
    should_mutate |= ( you.has_trait( trait_CHAOTIC ) || you.has_trait( trait_CHAOTIC_BAD ) ) &&
                     one_turn_in( you.world(),  12_hours );
    if( should_mutate ) {
        you.mutate();
    }

    const bool needs_fire = !you.has_morale( morale_pyromania_nearfire ) &&
                            !you.has_morale( morale_pyromania_startfire );
    if( you.has_trait( trait_PYROMANIA ) && needs_fire && !you.in_sleep_state() &&
        calendar::once_every( you.world(), 2_hours ) ) {
        you.add_morale( morale_pyromania_nofire, -1, -30, 24_hours, 24_hours, true );
        if( calendar::once_every( you.world(), 4_hours ) ) {
            const translation smokin_hot_fiyah =
                SNIPPET.random_from_category( "pyromania_withdrawal", you.world() ).value_or( translation() );
            you.add_msg_if_player( m_bad, "%s", smokin_hot_fiyah );
        }
    }
}

void suffer::from_radiation( Character &you )
{
    map &here = ( you.world() != nullptr &&
                  you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                g->runtime().current_map();
    // get radioactive leak level of your inventory
    float item_radiation = ccb::domains::character::get_leak_level( you );
    const int map_radiation = ccb::domains::maps::get_radiation( here,  you.pos_bub() );
    float rads = map_radiation / 100.0f + item_radiation / 10.0f;

    int rad_mut = 0;
    if( you.has_trait( trait_RADIOACTIVE3 ) ) {
        rad_mut = 3;
    } else if( you.has_trait( trait_RADIOACTIVE2 ) ) {
        rad_mut = 2;
    } else if( you.has_trait( trait_RADIOACTIVE1 ) ) {
        rad_mut = 1;
    }

    // Spread less radiation when sleeping (slower metabolism etc.)
    // Otherwise it can quickly get to the point where you simply can't sleep at all
    const bool rad_mut_proc = rad_mut > 0 &&
                              ccb::sim::random::ratio( you.world(),  rad_mut, to_turns<int>( you.in_sleep_state() ?
                                      3_hours : 30_minutes ) );

    bool has_helmet = false;
    const bool power_armored = ccb::domains::character::is_wearing_power_armor( you,  &has_helmet );
    const bool rad_resist = power_armored || you.worn_with_flag( flag_RAD_RESIST );

    if( rad_mut > 0 ) {
        const bool kept_in = ccb::domains::character::is_rad_immune( you ) || ( rad_resist &&
                             !ccb::sim::random::chance( you.world(),  4 ) );
        if( kept_in ) {
            // As if standing on a map tile with radiation level equal to rad_mut
            rads += rad_mut / 100.0f;
        }

        if( rad_mut_proc && !kept_in ) {
            // Irradiate a random nearby point
            // If you can't, irradiate the player instead
            tripoint_bub_ms rad_point = you.pos_bub() + point( ccb::sim::random::range( you.world(),  -3, 3 ),
                                        ccb::sim::random::range( you.world(),  -3, 3 ) );
            // TODO: Radioactive vehicles?
            if( ccb::domains::maps::get_radiation( here,  rad_point ) < rad_mut ) {
                ccb::domains::maps::adjust_radiation( here,  rad_point, 1 );
            } else {
                rads += rad_mut;
            }
        }
    }

    // Used to control vomiting from radiation to make it not-annoying
    bool radiation_increasing = ccb::domains::character::irradiate( you,  rads );

    if( radiation_increasing && calendar::once_every( you.world(), 3_minutes ) ) {
        if( you.has_bionic( bio_geiger ) ) {
            you.add_msg_if_player( m_warning,
                                   _( "You feel an anomalous sensation coming from "
                                      "your radiation sensors." ) );
        } else if( you.has_active_mutation( trait_RADIOPHILE ) ) {
            you.add_msg_if_player( m_warning,
                                   _( "Your flesh tingles with an air of danger, "
                                      "yet it is strangely pleasurable." ) );
        }
    }

    if( calendar::once_every( you.world(), 15_minutes ) ) {
        if( you.get_rad() < 0 ) {
            you.set_rad( 0 );
        } else if( you.get_rad() > 2000 ) {
            you.set_rad( 2000 );
        }
        // Linear increase in chance to mutate with irriadation level.
        // 100 rads = 1 / 10000
        // 110 rads = 10 / 10000 = 1 / 1000
        // 200 rads = 100 / 10000 = 1 / 100
        // 1000 rads = 900 / 10000 = 9 / 100 = 10% !!!
        // 2000 rads = 2000 / 10000 = 1 / 5 = 20% !!!
        if( options_manager::get_option<bool>( ( you.world() != nullptr ? you.world()->options() :
                ( g != nullptr ? g->runtime().options() : nullptr ) ),  "RAD_MUTATION" ) &&
            ccb::sim::random::range( you.world(),  100, 10000 ) < you.get_rad() ) {
            ( *( you.world() != nullptr ? *you.world() :
                 g->runtime() ).events() ).send<event_type::character_radioactively_mutates>( you.getID() );
        }
        if( you.get_rad() > 50 && ccb::sim::random::range( you.world(),  1, 3000 ) < you.get_rad() &&
            ( you.metabolism().stomach.contains() > 0_ml || radiation_increasing || !you.in_sleep_state() ) ) {
            you.vomit();
            you.mod_rad( -1 );
        }
    }

    const bool radiogenic = you.has_trait( trait_RADIOGENIC );
    if( radiogenic && calendar::once_every( you.world(), 30_minutes ) && you.get_rad() > 0 ) {
        // At 200 irradiation, twice as fast as REGEN
        if( ccb::sim::random::ratio( you.world(),  you.get_rad(), 200 ) ) {
            you.healall( 1 );
            if( rad_mut == 0 ) {
                // Don't heal radiation if we're generating it naturally
                // That would counter the main downside of radioactivity
                you.mod_rad( -5 );
            }
        }
    }

    if( calendar::once_every( you.world(), 1_days ) ) {
        if( !radiogenic && you.get_rad() > 0 ) {
            you.mod_daily_health( -you.get_rad(), -200 );
        }
    }

    if( you.get_rad() > 200 && calendar::once_every( you.world(), 10_minutes ) &&
        ccb::sim::random::ratio( you.world(),  you.get_rad(), 1000 ) ) {
        you.hurtall( 1, nullptr );
        you.mod_rad( -5 );
    }

    while( you.metabolism().slow_rad >= 1000 ) {
        you.mod_rad( 1 );
        you.metabolism().slow_rad -= 1000;
    }
}

void suffer::from_bad_bionics( Character &you )
{
    // Negative bionics effects
    if( you.has_bionic( bio_synlungs ) && !ccb::domains::character::has_active_bionic( you,  bio_synlungs ) &&
        !you.has_effect( effect_narcosis ) ) {
        if( you.get_power_level() >= bio_synlungs->power_trigger ) {
            std::optional<bionic *> bio_opt = you.find_bionic_by_type( bio_synlungs );
            you.activate_bionic( **bio_opt );
        } else {
            you.mod_stamina( -2000 );
            you.add_msg_if_player( m_bad, _( "Emergency!  User's lungs are not powered!" ) );
        }
    }
    if( you.has_bionic( bio_dis_shock ) && you.get_power_level() > bio_dis_shock->power_trigger &&
        one_turn_in( you.world(),  2_hours ) &&
        !you.has_effect( effect_narcosis ) ) {
        if( !you.has_flag( json_flag_PAIN_IMMUNE ) ) {
            you.add_msg_if_player( m_bad, _( "You suffer a painful electrical discharge!" ) );
            you.mod_pain( 1 );
        } else {
            you.add_msg_if_player( m_bad, _( "You experience an electrical discharge!" ) );
        }
        you.mod_moves( -to_moves<int>( 1_seconds ) * 1.5 );
        ccb::domains::character::mod_power_level( you,  -bio_dis_shock->power_trigger );

        item_location weapon = you.get_wielded_item();
        if( weapon && weapon->typeId() == itype_e_handcuffs && weapon->charges > 0 ) {
            weapon->charges -= ccb::sim::random::range( you.world(),  1, 3 ) * 50;
            if( weapon->charges < 1 ) {
                weapon->charges = 1;
            }

            you.add_msg_if_player( m_good, _( "The %s seems to be affected by the discharge." ),
                                   weapon->tname() );
        }
        sfx::play_variant_sound( "bionics", "elec_discharge", 100 );
    }
    if( you.has_bionic( bio_dis_acid ) && one_turn_in( you.world(),  150_minutes ) ) {
        if( !you.has_flag( json_flag_PAIN_IMMUNE ) ) {
            you.add_msg_if_player( m_bad, _( "You suffer a burning acidic discharge!" ) );
        } else {
            you.add_msg_if_player( m_bad, _( "You experience an acidic discharge!" ) );
        }
        you.hurtall( 1, nullptr );
        sfx::play_variant_sound( "bionics", "acid_discharge", 100 );
        sfx::do_player_death_hurt( you.world() != nullptr ? you.world()->player() : g->runtime().player(),
                                   false );
    }
    if( you.has_bionic( bio_power_weakness ) && you.has_max_power() &&
        you.get_power_level() >= you.get_max_power_level() * .75 ) {
        ccb::domains::character::add_stat_modifier( you,  ccb::sim::StatId::str, "suffer:bio_power_weakness",
                               "Power Weakness", -3 );
    }
    if( you.has_bionic( bio_radleak ) && one_turn_in( you.world(),  300_minutes ) ) {
        you.add_msg_if_player( m_bad, _( "You CBM leaks radiation." ) );
        if( you.has_effect( effect_iodine ) ) {
            you.mod_rad( 2 );
        } else {
            you.mod_rad( 5 );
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

void suffer::from_tourniquet( Character &you )
{
    // shortcut for the most common scenario.
    if( !you.worn_with_flag( flag_TOURNIQUET ) ) {
        return;
    }
    for( const bodypart_id &bp : you.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( you.worn_with_flag( flag_TOURNIQUET, bp ) && one_turn_in( you.world(),  30_seconds ) ) {
            you.mod_pain( 1 );
            you.apply_damage( nullptr, bp, 1, true );
            you.add_msg_player_or_npc( m_bad, _( "Your tourniquet hurts you." ),
                                       _( "<npcname> is hurting from the tourniquet." ) );
        }
    }
}

void suffer::from_nyctophobia( Character &you )
{
    const float nyctophobia_threshold = LIGHT_AMBIENT_LIT - 3.0f;
    const map &here = ( you.world() != nullptr &&
                        you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                      g->runtime().current_map();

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
    int rng_outcome;
    if( ccb::sim::random::range( you.world(),  0, 3600 + std::floor( amt / 2000 ) ) > 3600 ) {
        if( amt > 12500 && ccb::sim::random::chance( you.world(),  2 ) ) {
            //deadly effects from way too high resonance
            rng_outcome = ccb::sim::random::range( you.world(),  1, 3 );
            if( rng_outcome == 1 ) {
                you.add_msg_player_or_npc( m_bad, _( "You attract the attention of something horrible." ),
                                           _( "<npcname> attracts the attention of something horrible." ) );
                map &here = ( you.world() != nullptr &&
                              you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                            g->runtime().current_map();
                for( const tripoint_bub_ms &dest : here.points_in_radius( you.pos_bub(), 12 ) ) {
                    if( ccb::domains::maps::is_cornerfloor( here,  dest ) ) {
                        here.add_field( dest, fd_tindalos_rift, 3 );
                        ccb::sim::messages::push( you.world(),  m_info, _( "You hear a low-pitched echoing howl." ) );
                    }
                }
            } else if( rng_outcome == 2 ) {
                you.add_msg_player_or_npc( m_bad, _( "Reality gives way under your feet like rotten scaffolding." ),
                                           _( "Reality gives way under <npcname>'s feet like rotten scaffolding." ) );
                map &here = ( you.world() != nullptr &&
                              you.world()->active_map_context() != nullptr ) ? you.world()->current_map() :
                            g->runtime().current_map();
                here.add_field( you.pos_bub(), fd_fatigue, 1 );
            } else if( rng_outcome == 3 ) {
                you.add_msg_player_or_npc( m_bad, _( "You suddenly lose all substance and corporeality." ),
                                           _( "<npcname> suddenly loses all substance and corporeality." ) );
                you.add_effect( effect_incorporeal, 1_minutes );
            }
        } else if( amt > 7500 && ccb::sim::random::chance( you.world(),  2 ) ) {
            //severe effects from very high resonance
            rng_outcome = ccb::sim::random::range( you.world(),  1, 3 );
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
                ccb::domains::character::irradiate( you,  5, true );
                ccb::domains::character::irradiate( you,  45, false );
            }
        } else if( amt > 4500 && ccb::sim::random::chance( you.world(),  2 ) ) {
            //bad effects from moderately high resonance
            rng_outcome = ccb::sim::random::range( you.world(),  1, 3 );
            if( rng_outcome == 1  && !you.body_state().in_vehicle ) {
                you.add_msg_player_or_npc( m_bad, _( "You suddenly shift slightly." ),
                                           _( "<npcname> suddenly shifts slightly." ) );
                teleport::teleport_creature( you, 1, 1, true, false );
            } else if( rng_outcome == 2 ) {
                you.add_msg_player_or_npc( m_bad,
                                           _( "You hear a painfully loud grinding noise from your location." ),
                                           _( "A painfully loud grinding noise suddenly blares from the location of <npcname>." ) );
                sounds::sound( you.pos_bub(), 5000, sounds::sound_t::movement,
                               _( "A horribly loud grinding sound!" ),
                               true, "misc", "scraping" );
            } else if( rng_outcome == 3 ) {
                you.add_msg_player_or_npc( m_bad,
                                           _( "The air suddenly crackles around you." ),
                                           _( "The air suddenly crackles around <npcname>." ) );
                ccb::domains::character::irradiate( you,  10, false );
            }
        } else {
            //mild effects from somewhat high resonance
            rng_outcome = ccb::sim::random::range( you.world(),  1, 3 );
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
}

void ccb::domains::character::suffer( Character &char_self )
{
    const int current_stim = char_self.get_stim();

    for( const bodypart_id &bp : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( char_self.is_limb_broken( bp ) ) {
            char_self.add_effect( effect_disabled, 1_turns, bp, true );
        }
    }

    units::energy trickle = char_self.enchantment_cache->modify_value( enchant_vals::mod::POWER_TRICKLE,
        0_J );
    if( trickle != 0_J ) {
        ccb::domains::character::mod_power_level( char_self,  trickle );
    }

    for( bionic &bio : *char_self.body_state().my_bionics ) {
        char_self.process_bionic( bio );
    }

    for( const trait_id &mut_id : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( calendar::once_every( char_self.world(), 1_seconds ) &&
            char_self.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER,
                                             0 ) != 0 ) {
            suffer::water_damage( char_self );
        }
        if( char_self.has_active_mutation( mut_id ) || ( !mut_id->activated &&
                                               ( !mut_id->processed_eocs.empty() || mut_id->platform_on_process ) ) ) {
            suffer::mutation_power( char_self, mut_id );
        }
    }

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
        int healthy_mod_cap = char_self.enchantment_cache->modify_value( enchant_vals::mod::MOD_HEALTH_CAP, 0 );
        char_self.mod_daily_health( healthy_mod, healthy_mod_cap );
    }
}

bool ccb::domains::character::irradiate( Character &char_self,  float rads, bool bypass )
{
    int rad_mut = 0;
    if( char_self.has_trait( trait_RADIOACTIVE3 ) ) {
        rad_mut = 3;
    } else if( char_self.has_trait( trait_RADIOACTIVE2 ) ) {
        rad_mut = 2;
    } else if( char_self.has_trait( trait_RADIOACTIVE1 ) ) {
        rad_mut = 1;
    }

    if( rads > 0 ) {
        bool has_helmet = false;
        const bool power_armored = ccb::domains::character::is_wearing_power_armor( char_self,  &has_helmet );
        const bool rad_resist = power_armored || char_self.worn_with_flag( flag_RAD_RESIST );

        if( ccb::domains::character::is_rad_immune( char_self ) && !bypass ) {
            // Power armor and some high-tech gear protects completely from radiation
            rads = 0.0f;
        } else if( rad_resist && !bypass ) {
            rads /= 4.0f;
        }

        if( char_self.has_effect( effect_iodine ) ) {
            // Radioactive mutation makes iodine less efficient (but more useful)
            rads *= 0.3f + 0.1f * rad_mut;
        }

        int rads_max = roll_remainder( char_self.world(),  rads );
        char_self.mod_rad( ccb::sim::random::range( char_self.world(),  0, rads_max ) );

        // Apply rads to any radiation badges that are exposed (worn or wielded)
        for( item *const it : char_self.inv_dump() ) {
            if( !it->has_flag( json_flag_RAD_DETECT ) ) {
                continue;
            }

            // Actual irradiation levels of badges and the player aren't precisely matched.
            // This is intentional.
            const int before = it->irradiation;

            const int delta = ccb::sim::random::range( char_self.world(),  0, rads_max );
            if( delta == 0 ) {
                continue;
            }

            it->irradiation += delta;

            // If in inventory (not worn), don't print anything.
            if( char_self.inventory_state().inv->has_item( *it ) ) {
                continue;
            }

            // If the color hasn't changed, don't print anything.
            const std::string &col_before = rad_badge_color( before ).first;
            const std::string &col_after = rad_badge_color( it->irradiation ).first;
            if( col_before == col_after ) {
                continue;
            }

            //~ %1$s = previous badge color, %2%s = current badge color
            char_self.add_msg_if_player( m_bad, _( "Your radiation badge changes from %1$s to %2$s!" ),
                               col_before, col_after );
        }

        if( rads > 0.0f ) {
            return true;
        }
    }
    return false;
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
        healing_factor *= addiction_scaling( 0.25f, 0.75f, ccb::domains::character::addiction_level( char_self,  addiction_nicotine ) );
    }

    if( char_self.has_effect( effect_drunk ) ) {
        healing_factor *= 0.5;
    } else {
        healing_factor *= addiction_scaling( 0.25f, 0.75f, ccb::domains::character::addiction_level( char_self,  addiction_alcohol ) );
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
            ( *( char_self.world() != nullptr ? *char_self.world() :
                 g->runtime() ).events() ).send<event_type::broken_bone_mends>( char_self.getID(), bp );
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
    } else if( char_self.enchantment_cache->modify_value( enchant_vals::mod::WEAKNESS_TO_WATER, 0 ) < 0 &&
               ccb::sim::random::chance( char_self.world(),  300 ) ) {
        char_self.add_msg_if_player( m_good, _( "You feel the water runs on your skin, making you feel better." ) );
    }

    // Remove onfire effect
    if( saturation > 10 || ccb::sim::random::ratio( char_self.world(),  saturation, 10 ) ) {
        char_self.remove_effect( effect_onfire );
    }
}

void ccb::domains::character::apply_wetness_morale( Character &char_self,  units::temperature temperature )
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
    const body_part_set wet_friendliness = ccb::domains::character::exclusive_flag_coverage( char_self,  flag_WATER_FRIENDLY );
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
    const double sens_mult = clamp( 1.0 + 0.5 * std::log( std::clamp( ccb::domains::character::get_sensitive( char_self ), 1,
        500 ) / 100.0 ) / std::log( 5.0 ), 0.5, 1.5 );
    const int scaled_effect = round( morale_effect * sens_mult );
    if( scaled_effect != 0 || morale_effect == 0 ) {
        morale_effect = scaled_effect;
    }

    // 61_seconds because decay is applied in 1_minutes increments
    char_self.add_morale( morale_wet, morale_effect, total_morale, 61_seconds, 61_seconds, true );
}

void Character::add_addiction( const addiction_id &type, int strength )
{
    if( type.is_null() ) {
        return;
    }
    time_duration timer = 2_hours;
    if( has_trait( trait_ADDICTIVE ) ) {
        strength *= 2;
        timer = 1_hours;
    } else if( has_trait( trait_NONADDICTIVE ) ) {
        strength /= 2;
        timer = 6_hours;
    }
    //Update existing addiction
    for( addiction &i : metabolism_.addictions ) {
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
            strength > i.intensity * ccb::sim::random::range( world(),  2, 5 ) ) {
            i.intensity++;
        }

        add_msg_debug( debugmode::DF_CHAR_HEALTH, "Updating addiction: %d intensity, %d sated",
                       i.intensity, to_turns<int>( i.sated ) );

        return;
    }

    // Add a new addiction
    const int roll = ccb::sim::random::range( world(),  0, 100 );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "Addiction: roll %d vs strength %d", roll, strength );
    if( roll < strength ) {
        const std::string type_name = type->get_type_name().translated();
        add_msg_debug( debugmode::DF_CHAR_HEALTH, "%s got addicted to %s", disp_name(), type_name );
        metabolism_.addictions.emplace_back( type, 1 );
        ( *( world() != nullptr ? *world() : g->runtime() ).events() ).send<event_type::gains_addiction>
        ( getID(), type );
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

void Character::rem_addiction( const addiction_id &type )
{
    auto iter = std::find_if( metabolism_.addictions.begin(), metabolism_.addictions.end(),
    [type]( const addiction & ad ) {
        return ad.type == type;
    } );

    if( iter != metabolism_.addictions.end() ) {
        metabolism_.addictions.erase( iter );
        ( *( world() != nullptr ? *world() : g->runtime() ).events() ).send<event_type::loses_addiction>
        ( getID(), type );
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
