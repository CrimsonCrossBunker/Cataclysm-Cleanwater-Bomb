#include "domains/systems/magic_enchantment.h"

#include "domains/character/body_part_set.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "domains/systems/magic_enchantment_internal.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/creatures/monster.h"
#include "domains/dialogue/talker.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"

namespace
{
std::optional<std::string_view> enchant_mod_name_primary( enchant_vals::mod data )
{
    switch( data ) {
        case enchant_vals::mod::ARTIFACT_RESONANCE:
            return "ARTIFACT_RESONANCE";
        case enchant_vals::mod::STRENGTH:
            return "STRENGTH";
        case enchant_vals::mod::DEXTERITY:
            return "DEXTERITY";
        case enchant_vals::mod::PERCEPTION:
            return "PERCEPTION";
        case enchant_vals::mod::INTELLIGENCE:
            return "INTELLIGENCE";
        case enchant_vals::mod::SPEED:
            return "SPEED";
        case enchant_vals::mod::ATTACK_SPEED:
            return "ATTACK_SPEED";
        case enchant_vals::mod::AIMING_SPEED:
            return "AIMING_SPEED";
        case enchant_vals::mod::RELOADING_SPEED:
            return "RELOADING_SPEED";
        case enchant_vals::mod::MOVE_COST:
            return "MOVE_COST";
        case enchant_vals::mod::METABOLISM:
            return "METABOLISM";
        case enchant_vals::mod::MAX_MANA:
            return "MAX_MANA";
        case enchant_vals::mod::REGEN_MANA:
            return "REGEN_MANA";
        case enchant_vals::mod::BIONIC_POWER:
            return "BIONIC_POWER";
        case enchant_vals::mod::POWER_TRICKLE:
            return "POWER_TRICKLE";
        case enchant_vals::mod::MAX_STAMINA:
            return "MAX_STAMINA";
        case enchant_vals::mod::REGEN_STAMINA:
            return "REGEN_STAMINA";
        case enchant_vals::mod::FAT_TO_MAX_HP:
            return "FAT_TO_MAX_HP";
        case enchant_vals::mod::CARDIO_MULTIPLIER:
            return "CARDIO_MULTIPLIER";
        case enchant_vals::mod::MAX_HP:
            return "MAX_HP";
        case enchant_vals::mod::REGEN_HP:
            return "REGEN_HP";
        case enchant_vals::mod::REGEN_HP_AWAKE:
            return "REGEN_HP_AWAKE";
        case enchant_vals::mod::MUT_INSTABILITY_MOD:
            return "MUT_INSTABILITY_MOD";
        case enchant_vals::mod::MUT_ADDITIONAL_OPTIONS:
            return "MUT_ADDITIONAL_OPTIONS";
        case enchant_vals::mod::RANGE_DODGE:
            return "RANGE_DODGE";
        case enchant_vals::mod::HUNGER:
            return "HUNGER";
        case enchant_vals::mod::THIRST:
            return "THIRST";
        case enchant_vals::mod::SLEEPINESS:
            return "SLEEPINESS";
        case enchant_vals::mod::SLEEPINESS_REGEN:
            return "SLEEPINESS_REGEN";
        case enchant_vals::mod::FOCUS_REGEN:
            return "FOCUS_REGEN";
        case enchant_vals::mod::PAIN:
            return "PAIN";
        case enchant_vals::mod::PAIN_REMOVE:
            return "PAIN_REMOVE";
        case enchant_vals::mod::PAIN_PENALTY_MOD_STR:
            return "PAIN_PENALTY_MOD_STR";
        case enchant_vals::mod::PAIN_PENALTY_MOD_DEX:
            return "PAIN_PENALTY_MOD_DEX";
        case enchant_vals::mod::PAIN_PENALTY_MOD_INT:
            return "PAIN_PENALTY_MOD_INT";
        case enchant_vals::mod::PAIN_PENALTY_MOD_PER:
            return "PAIN_PENALTY_MOD_PER";
        case enchant_vals::mod::PAIN_PENALTY_MOD_SPEED:
            return "PAIN_PENALTY_MOD_SPEED";
        case enchant_vals::mod::MELEE_DAMAGE:
            return "MELEE_DAMAGE";
        case enchant_vals::mod::MELEE_RANGE_MODIFIER:
            return "MELEE_RANGE_MODIFIER";
        case enchant_vals::mod::MELEE_TO_HIT:
            return "MELEE_TO_HIT";
        case enchant_vals::mod::SMASH_BONUS:
            return "SMASH_BONUS";
        case enchant_vals::mod::RANGED_DAMAGE:
            return "RANGED_DAMAGE";
        case enchant_vals::mod::RANGED_ARMOR_PENETRATION:
            return "RANGED_ARMOR_PENETRATION";
        case enchant_vals::mod::DODGE_CHANCE:
            return "DODGE_CHANCE";
        case enchant_vals::mod::FREE_DODGES:
            return "FREE_DODGES";
        case enchant_vals::mod::BONUS_BLOCK:
            return "BONUS_BLOCK";
        case enchant_vals::mod::BONUS_DODGE:
            return "BONUS_DODGE";
        case enchant_vals::mod::ATTACK_NOISE:
            return "ATTACK_NOISE";
        case enchant_vals::mod::SHOUT_NOISE:
            return "SHOUT_NOISE";
        case enchant_vals::mod::FOOTSTEP_NOISE:
            return "FOOTSTEP_NOISE";
        case enchant_vals::mod::VISION_RANGE:
            return "VISION_RANGE";
        case enchant_vals::mod::CARRY_WEIGHT:
            return "CARRY_WEIGHT";
        case enchant_vals::mod::WEAPON_DISPERSION:
            return "WEAPON_DISPERSION";
        case enchant_vals::mod::SOCIAL_LIE:
            return "SOCIAL_LIE";
        case enchant_vals::mod::SOCIAL_PERSUADE:
            return "SOCIAL_PERSUADE";
        case enchant_vals::mod::SOCIAL_INTIMIDATE:
            return "SOCIAL_INTIMIDATE";
        case enchant_vals::mod::SLEEPY:
            return "SLEEPY";
        case enchant_vals::mod::BODYTEMP_SLEEP:
            return "BODYTEMP_SLEEP";
        case enchant_vals::mod::LUMINATION:
            return "LUMINATION";
        case enchant_vals::mod::EFFECTIVE_HEALTH_MOD:
            return "EFFECTIVE_HEALTH_MOD";
        case enchant_vals::mod::MOD_HEALTH:
            return "MOD_HEALTH";
        case enchant_vals::mod::MOD_HEALTH_CAP:
            return "MOD_HEALTH_CAP";
        case enchant_vals::mod::HEALTHY_RATE:
            return "HEALTHY_RATE";
        case enchant_vals::mod::READING_EXP:
            return "READING_EXP";
        default:
            return std::nullopt;
    }
}

std::optional<std::string_view> enchant_mod_name_secondary( enchant_vals::mod data )
{
    switch( data ) {
        case enchant_vals::mod::SKILL_RUST_RESIST:
            return "SKILL_RUST_RESIST";
        case enchant_vals::mod::OVERMAP_SIGHT:
            return "OVERMAP_SIGHT";
        case enchant_vals::mod::READING_SPEED_MULTIPLIER:
            return "READING_SPEED_MULTIPLIER";
        case enchant_vals::mod::KCAL:
            return "KCAL";
        case enchant_vals::mod::VITAMIN_ABSORB_MOD:
            return "VITAMIN_ABSORB_MOD";
        case enchant_vals::mod::MELEE_STAMINA_CONSUMPTION:
            return "MELEE_STAMINA_CONSUMPTION";
        case enchant_vals::mod::OBTAIN_COST_MULTIPLIER:
            return "OBTAIN_COST_MULTIPLIER";
        case enchant_vals::mod::CASTING_TIME_MULTIPLIER:
            return "CASTING_TIME_MULTIPLIER";
        case enchant_vals::mod::CRAFTING_SPEED_MULTIPLIER:
            return "CRAFTING_SPEED_MULTIPLIER";
        case enchant_vals::mod::BIONIC_MANA_PENALTY:
            return "BIONIC_MANA_PENALTY";
        case enchant_vals::mod::STEALTH_MODIFIER:
            return "STEALTH_MODIFIER";
        case enchant_vals::mod::WEAKNESS_TO_WATER:
            return "WEAKNESS_TO_WATER";
        case enchant_vals::mod::MENDING_MODIFIER:
            return "MENDING_MODIFIER";
        case enchant_vals::mod::STOMACH_SIZE_MULTIPLIER:
            return "STOMACH_SIZE_MULTIPLIER";
        case enchant_vals::mod::DIGESTION_RATE_MULTIPLIER:
            return "DIGESTION_RATE_MULTIPLIER";
        case enchant_vals::mod::LEARNING_FOCUS:
            return "LEARNING_FOCUS";
        case enchant_vals::mod::RECOIL_MODIFIER:
            return "RECOIL_MODIFIER";
        case enchant_vals::mod::ARMOR_ALL:
            return "ARMOR_ALL";
        case enchant_vals::mod::EXTRA_ELEC_PAIN:
            return "EXTRA_ELEC_PAIN";
        case enchant_vals::mod::ITEM_ATTACK_SPEED:
            return "ITEM_ATTACK_SPEED";
        case enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE:
            return "EQUIPMENT_DAMAGE_CHANCE";
        case enchant_vals::mod::THEORETICAL_SKILL_CATCHUP_BONUS:
            return "THEORETICAL_SKILL_CATCHUP_BONUS";
        case enchant_vals::mod::CLIMATE_CONTROL_HEAT:
            return "CLIMATE_CONTROL_HEAT";
        case enchant_vals::mod::CLIMATE_CONTROL_CHILL:
            return "CLIMATE_CONTROL_CHILL";
        case enchant_vals::mod::COMBAT_CATCHUP:
            return "COMBAT_CATCHUP";
        case enchant_vals::mod::KNOCKBACK_RESIST:
            return "KNOCKBACK_RESIST";
        case enchant_vals::mod::KNOCKDOWN_RESIST:
            return "KNOCKDOWN_RESIST";
        case enchant_vals::mod::FALL_DAMAGE:
            return "FALL_DAMAGE";
        case enchant_vals::mod::FORCEFIELD:
            return "FORCEFIELD";
        case enchant_vals::mod::EVASION:
            return "EVASION";
        case enchant_vals::mod::OVERKILL_DAMAGE:
            return "OVERKILL_DAMAGE";
        case enchant_vals::mod::RANGE:
            return "RANGE";
        case enchant_vals::mod::AVOID_FRIENDRY_FIRE:
            return "AVOID_FRIENDRY_FIRE";
        case enchant_vals::mod::MOVECOST_SWIM_MOD:
            return "MOVECOST_SWIM_MOD";
        case enchant_vals::mod::MOVECOST_OBSTACLE_MOD:
            return "MOVECOST_OBSTACLE_MOD";
        case enchant_vals::mod::MOVECOST_FLATGROUND_MOD:
            return "MOVECOST_FLATGROUND_MOD";
        case enchant_vals::mod::PHASE_DISTANCE:
            return "PHASE_DISTANCE";
        case enchant_vals::mod::SHOUT_NOISE_STR_MULT:
            return "SHOUT_NOISE_STR_MULT";
        case enchant_vals::mod::NIGHT_VIS:
            return "NIGHT_VIS";
        case enchant_vals::mod::HEARING_MULT:
            return "HEARING_MULT";
        case enchant_vals::mod::BANDAGE_BONUS:
            return "BANDAGE_BONUS";
        case enchant_vals::mod::DISINFECTANT_BONUS:
            return "DISINFECTANT_BONUS";
        case enchant_vals::mod::BLEED_STOP_BONUS:
            return "BLEED_STOP_BONUS";
        case enchant_vals::mod::UGLINESS:
            return "UGLINESS";
        case enchant_vals::mod::VOMIT_MUL:
            return "VOMIT_MUL";
        case enchant_vals::mod::SCENT_MASK:
            return "SCENT_MASK";
        case enchant_vals::mod::CONSUME_TIME_MOD:
            return "CONSUME_TIME_MOD";
        case enchant_vals::mod::THROW_STR:
            return "THROW_STR";
        case enchant_vals::mod::THROW_DAMAGE:
            return "THROW_DAMAGE";
        case enchant_vals::mod::SWEAT_MULTIPLIER:
            return "SWEAT_MULTIPLIER";
        case enchant_vals::mod::STAMINA_REGEN_MOD:
            return "STAMINA_REGEN_MOD";
        case enchant_vals::mod::MOVEMENT_EXERTION_MODIFIER:
            return "MOVEMENT_EXERTION_MODIFIER";
        case enchant_vals::mod::WEAKPOINT_ACCURACY:
            return "WEAKPOINT_ACCURACY";
        case enchant_vals::mod::BLEEDING_RATE:
            return "BLEEDING_RATE";
        case enchant_vals::mod::WEIGHT:
            return "WEIGHT";
        case enchant_vals::mod::MOTION_ALARM:
            return "MOTION_ALARM";
        case enchant_vals::mod::TOTAL_WEIGHT:
            return "TOTAL_WEIGHT";
        case enchant_vals::mod::FUEL_USAGE:
            return "FUEL_USAGE";
        case enchant_vals::mod::TURNING_DIFFICULTY:
            return "TURNING_DIFFICULTY";
        case enchant_vals::mod::SENSITIVE_MOD:
            return "SENSITIVE_MOD";
        case enchant_vals::mod::SENSITIVE_RATE:
            return "SENSITIVE_RATE";
        case enchant_vals::mod::SENSITIVE_RATE_UP:
            return "SENSITIVE_RATE_UP";
        case enchant_vals::mod::SENSITIVE_RATE_DOWN:
            return "SENSITIVE_RATE_DOWN";
        case enchant_vals::mod::NUM_MOD:
        default:
            return std::nullopt;
    }
}
} // namespace

namespace io
{
    // *INDENT-OFF*
    template<>
    std::string enum_to_string<enchantment::has>( enchantment::has data )
    {
        switch ( data ) {
        case enchantment::has::HELD: return "HELD";
        case enchantment::has::WIELD: return "WIELD";
        case enchantment::has::WORN: return "WORN";
        case enchantment::has::NUM_HAS: break;
        }
        cata_fatal( "Invalid enchantment::has" );
    }

    template<>
    std::string enum_to_string<enchantment::condition>( enchantment::condition data )
    {
        switch ( data ) {
        case enchantment::condition::ALWAYS: return "ALWAYS";
        case enchantment::condition::ACTIVE: return "ACTIVE";
        case enchantment::condition::INACTIVE: return "INACTIVE";
        case enchantment::condition::DIALOG_CONDITION: return "DIALOG_CONDITION";
        case enchantment::condition::NUM_CONDITION: break;
        }
        cata_fatal( "Invalid enchantment::condition" );
    }

    template<>
    std::string enum_to_string<enchant_vals::mod>( enchant_vals::mod data )
    {
        if( const std::optional<std::string_view> name = enchant_mod_name_primary( data ) ) {
            return std::string( *name );
        }
        if( const std::optional<std::string_view> name = enchant_mod_name_secondary( data ) ) {
            return std::string( *name );
        }
        cata_fatal( "Invalid enchant_vals::mod" );
    }
    // *INDENT-ON*
} // namespace io

namespace
{
generic_factory<enchantment> spell_factory( "enchantment" );
} // namespace

generic_factory<enchantment> &ccb::domains::registries::enchantment_registry()
{
    return spell_factory;
}

template<>
const enchantment &string_id<enchantment>::obj() const
{
    return spell_factory.obj( *this );
}

template<>
bool string_id<enchantment>::is_valid() const
{
    return spell_factory.is_valid( *this );
}

bool enchantment::is_active( const Character &guy, const item &parent ) const
{
    return guy.has_item( parent ) && is_active_for_owned_item( guy, parent );
}

bool enchantment::is_active_for_owned_item( const Character &guy, const item &parent ) const
{
    if( active_conditions.first == has::HELD &&
        active_conditions.second == condition::ALWAYS ) {
        return true;
    }

    if( !( active_conditions.first == has::HELD ||
           ( active_conditions.first == has::WIELD && guy.is_wielding( parent ) ) ||
           ( active_conditions.first == has::WORN &&
             ( guy.is_worn( parent ) || ccb::domains::character::is_worn_module( guy,  parent ) ) ) ) ) {
        return false;
    }

    return is_active( guy, parent.active );
}

bool enchantment::is_active( const Character &guy, const bool active ) const
{
    if( active_conditions.second == condition::ACTIVE ) {
        return active;
    }

    if( active_conditions.second == condition::INACTIVE ) {
        return !active;
    }

    if( active_conditions.second == condition::ALWAYS ) {
        return true;
    }

    if( active_conditions.second == condition::DIALOG_CONDITION ) {
        const_dialogue d( get_const_talker_for( guy ), nullptr );
        return dialog_condition && dialog_condition( d );
    }
    return false;
}

bool enchantment::is_active( const monster &mon ) const
{
    if( active_conditions.second == condition::ALWAYS ) {
        return true;
    }

    if( active_conditions.second == condition::DIALOG_CONDITION ) {
        const_dialogue d( get_const_talker_for( mon ), nullptr );
        return dialog_condition && dialog_condition( d );
    }

    return false;
}

bool enchantment::is_active( const vehicle &veh, const bool active ) const
{
    if( active_conditions.second == condition::ALWAYS ) {
        return true;
    }

    if( active_conditions.second == condition::ACTIVE ) {
        return active;
    }

    if( active_conditions.second == condition::INACTIVE ) {
        return !active;
    }

    if( active_conditions.second == condition::DIALOG_CONDITION ) {
        const_dialogue d( talker::create( veh ), nullptr );
        return dialog_condition && dialog_condition( d );
    }

    return false;
}

// Returns true if this enchantment is relevant to monsters. Enchantments that are not relevant to monsters are not processed by monsters.
bool enchantment::is_monster_relevant() const
{
    // Check add values.
    for( const std::pair<const enchant_vals::mod, dbl_or_var> &pair_values :
         values_add ) {
        if( pair_values.first == enchant_vals::mod::ARMOR_ALL ||
            pair_values.first == enchant_vals::mod::REGEN_HP ||
            pair_values.first == enchant_vals::mod::VISION_RANGE ||
            pair_values.first == enchant_vals::mod::RANGE_DODGE ||
            pair_values.first == enchant_vals::mod::SPEED ||
            pair_values.first == enchant_vals::mod::LUMINATION ||
            pair_values.first == enchant_vals::mod::TOTAL_WEIGHT ) {
            return true;
        }
    }

    // Check mult values.
    for( const std::pair<const enchant_vals::mod, dbl_or_var> &pair_values :
         values_multiply ) {
        if( pair_values.first == enchant_vals::mod::ARMOR_ALL ||
            pair_values.first == enchant_vals::mod::REGEN_HP ||
            pair_values.first == enchant_vals::mod::VISION_RANGE ||
            pair_values.first == enchant_vals::mod::RANGE_DODGE ||
            pair_values.first == enchant_vals::mod::SPEED ||
            pair_values.first == enchant_vals::mod::LUMINATION ||
            pair_values.first == enchant_vals::mod::TOTAL_WEIGHT ) {
            return true;
        }
    }

    // check for hit you / me effects
    if( !hit_you_effect.empty() || !hit_me_effect.empty() ) {
        return true;
    }

    if( !damage_values_add.empty() || !damage_values_multiply.empty() ||
        !armor_values_add.empty() || !armor_values_multiply.empty() ) {
        return true;
    }

    return false;
}

// Returns true if this enchantment is relevant to vehicles. Enchantments that are not relevant to vehicles are not processed by vehicles.
bool enchantment::is_vehicle_relevant() const
{
    // Check add values.
    for( const std::pair<const enchant_vals::mod, dbl_or_var> &pair_values :
         values_add ) {
        if( pair_values.first == enchant_vals::mod::TOTAL_WEIGHT ||
            pair_values.first == enchant_vals::mod::FUEL_USAGE ||
            pair_values.first == enchant_vals::mod::TURNING_DIFFICULTY ) {
            return true;
        }
    }

    // Check mult values.
    for( const std::pair<const enchant_vals::mod, dbl_or_var> &pair_values :
         values_multiply ) {
        if( pair_values.first == enchant_vals::mod::TOTAL_WEIGHT ||
            pair_values.first == enchant_vals::mod::FUEL_USAGE ||
            pair_values.first == enchant_vals::mod::TURNING_DIFFICULTY ) {
            return true;
        }
    }

    return false;
}

bool enchantment::active_wield() const
{
    return active_conditions.first == has::HELD || active_conditions.first == has::WIELD;
}

void enchantment::add_activation( const time_duration &dur, const fake_spell &fake )
{
    intermittent_activation[dur].emplace_back( fake );
}

double enchantment::get_value_add( const enchant_vals::mod value, const Character &guy ) const
{
    const auto found = values_add.find( value );
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    double result = found == values_add.cend() ? 0.0 : found->second.evaluate( d );
    for( const platform_modifier &modifier : platform_modifiers ) {
        if( modifier.kind == "value" &&
            modifier.target == io::enum_to_string<enchant_vals::mod>( value ) &&
            modifier.add ) {
            result += modifier.add( d );
        }
    }
    return result;
}

double enchantment::get_value_multiply( const enchant_vals::mod value, const Character &guy ) const
{
    const auto found = values_multiply.find( value );
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    double result = found == values_multiply.cend() ? 0.0 : found->second.evaluate( d );
    for( const platform_modifier &modifier : platform_modifiers ) {
        if( modifier.kind == "value" &&
            modifier.target == io::enum_to_string<enchant_vals::mod>( value ) &&
            modifier.multiply ) {
            result += modifier.multiply( d );
        }
    }
    return result;
}

enchantment::special_vision enchantment::get_vision( const const_dialogue &d ) const
{
    // Maybe it's a bad idea to make it part of enchantment code
    // maybe it should be it's own instance of json
    // and enchantment code simply adds values to this instance?
    // `"special_vision" { "id": "nether_vision", "bonus": 20 }`

    if( special_vision_vector.empty() ) {
        return {};
    }

    const double distance = rl_dist_exact( d.const_actor( true )->pos_abs(),
                                           d.const_actor( false )->pos_abs() );

    // first iterate over structs that has ignores_aiming_cone true
    // to prevent cata_tiles::draw_critter_at() from picking texture
    // that cannot be rendered because it's behind you while you are aiming
    for( const special_vision &struc : special_vision_vector ) {
        if( struc.ignores_aiming_cone && struc.range_value( d ) >= distance &&  struc.condition( d ) ) {
            return struc;
        }
    }

    for( const special_vision &struc : special_vision_vector ) {
        if( !struc.ignores_aiming_cone && struc.range_value( d ) >= distance &&  struc.condition( d ) ) {
            return struc;
        }
    }

    return {};
}

bool enchantment::get_vision_can_see( const enchantment::special_vision &vision_struct,
                                      const_dialogue &d ) const
{
    return !vision_struct.is_empty( d );
}

enchantment::special_vision_descriptions enchantment::get_vision_description_struct(
    const enchantment::special_vision &vision_struct, const_dialogue &d ) const
{
    if( vision_struct.is_empty( d ) ) {
        return {};
    }

    for( const enchantment::special_vision_descriptions &desc :
         vision_struct.special_vision_descriptions_vector ) {
        if( desc.condition( d ) ) {
            return desc;
        }
    }
    return {};
}

bool enchantment::modifies_bodyparts() const
{
    return !modified_bodyparts.empty();
}

body_part_set enchantment::modify_bodyparts( const body_part_set &unmodified ) const
{
    body_part_set modified( unmodified );
    for( const bodypart_changes &changes : modified_bodyparts ) {
        if( !changes.gain.is_empty() ) {
            modified.set( changes.gain );
        }
        if( !changes.lose.is_empty() ) {
            modified.reset( changes.lose );
        }
    }
    return modified;
}
