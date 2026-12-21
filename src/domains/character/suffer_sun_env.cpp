#include "domains/character/suffer_internal.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/subbodypart.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/effects/periodic_effect_engine.h"
#include "sim/stats/modifier_stack.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const bionic_id bio_gills( "bio_gills" );
static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_crowd_crushed( "crowd_crushed" );
static const efftype_id effect_datura( "datura" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_sunscreen( "sunscreen" );
static const json_character_flag json_flag_ALBINO( "ALBINO" );
static const json_character_flag json_flag_DAYFEAR( "DAYFEAR" );
static const json_character_flag json_flag_GILLS( "GILLS" );
static const json_character_flag json_flag_GLARE_RESIST( "GLARE_RESIST" );
static const json_character_flag json_flag_REBREATHER_INTERNAL( "REBREATHER_INTERNAL" );
static const json_character_flag json_flag_SUFFOCATION_IMMUNE( "SUFFOCATION_IMMUNE" );
static const json_character_flag json_flag_SUNBURN( "SUNBURN" );
static const json_character_flag json_flag_SUNBURN_SUPERNATURAL( "SUNBURN_SUPERNATURAL" );
static const json_character_flag
json_flag_SUNBURN_SUPERNATURAL_REDUCTION( "SUNBURN_SUPERNATURAL_REDUCTION" );
static const sub_bodypart_str_id sub_body_part_head_throat( "head_throat" );
static const sub_bodypart_str_id sub_body_part_torso_neck( "torso_neck" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );
static const trait_id trait_FRESHWATEROSMOSIS( "FRESHWATEROSMOSIS" );
static const trait_id trait_LEAVES( "LEAVES" );
static const trait_id trait_LEAVES2( "LEAVES2" );
static const trait_id trait_LEAVES3( "LEAVES3" );
static const trait_id trait_TROGLO( "TROGLO" );
static const trait_id trait_TROGLO2( "TROGLO2" );
static const trait_id trait_TROGLO3( "TROGLO3" );
static const trait_id trait_UNDINE_ABSORB_WATER( "UNDINE_ABSORB_WATER" );
static const vitamin_id vitamin_vitC( "vitC" );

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
        const map &here = you.active_map();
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
    map &here = you.active_map();
    creature_tracker *creatures = you.world() != nullptr ? you.world()->creatures() : nullptr;
    int crowd = 0;
    float crowd_pressure = 0.0f;
    int impassable_ter = 0;
    // This looks scary, but it's really just casting the enum to an integer. So medium size characters == 3.
    int your_size = static_cast<std::underlying_type_t<creature_size>>( you.get_size() );
    int crush_grabs_req = your_size - 1;
    // minimum of 1 grabber required
    crush_grabs_req = std::max( 1, crush_grabs_req );

    for( auto&& dest : here.points_in_radius( you.pos_bub(), 1, 0 ) ) { // *NOPAD*
        const monster *const mon = creatures != nullptr ? creatures->creature_at<monster>( dest ) : nullptr;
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
        if( you.world() != nullptr && &you == &you.world()->u() &&
            you.world()->distractions().distraction_oxygen ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *you.world(), distraction_type::oxygen,
                    _( "You're suffocating!" ) );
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

void suffer::in_sunlight( Character &you )
{
    const tripoint_bub_ms position = you.pos_bub();

    if( you.world() == nullptr || !ccb::domains::game::is_in_sunlight( *you.world(), position ) ) {
        return;
    }

    const bool leafy = you.has_trait( trait_LEAVES ) ||
                       you.has_trait( trait_LEAVES2 ) ||
                       you.has_trait( trait_LEAVES3 );
    int sunlight_nutrition = 0;
    if( leafy && you.world()->weather() != nullptr ) {
        const bool leafier = you.has_trait( trait_LEAVES2 );
        const bool leafiest = you.has_trait( trait_LEAVES3 );
        const double sleeve_factor = ccb::domains::character::armwear_factor( you );
        const bool has_hat = ccb::domains::character::wearing_something_on( you,  bodypart_id( "head" ) );
        const float weather_factor = std::min( incident_sun_irradiance(
                you.world(),
                you.world()->weather()->weather_id,
                calendar::now( you.world() ) ) / irradiance::moderate, 1.f );
        const int player_local_temp = units::to_fahrenheit(
                                          you.world()->weather()->get_temperature(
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
        you.world()->weather() != nullptr &&
        incident_sun_irradiance( you.world(), you.world()->weather()->weather_id,
                                 calendar::now( you.world() ) ) > irradiance::moderate ) {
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
        you.world()->weather() != nullptr &&
        incident_sun_irradiance( you.world(), you.world()->weather()->weather_id,
                                 calendar::now( you.world() ) ) > irradiance::low ) {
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
