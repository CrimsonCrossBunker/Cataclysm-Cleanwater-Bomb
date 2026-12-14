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

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/magic_enchantment_split_internal.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/mod_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/dialogue/talker.h"
#include "domains/character/char_progression_social_ops.h"

namespace
{
std::optional<std::string_view> enchant_mod_name_primary( enchant_vals::mod data )
{
    switch( data ) {
        case enchant_vals::mod::ARTIFACT_RESONANCE: return "ARTIFACT_RESONANCE";
        case enchant_vals::mod::STRENGTH: return "STRENGTH";
        case enchant_vals::mod::DEXTERITY: return "DEXTERITY";
        case enchant_vals::mod::PERCEPTION: return "PERCEPTION";
        case enchant_vals::mod::INTELLIGENCE: return "INTELLIGENCE";
        case enchant_vals::mod::SPEED: return "SPEED";
        case enchant_vals::mod::ATTACK_SPEED: return "ATTACK_SPEED";
        case enchant_vals::mod::AIMING_SPEED: return "AIMING_SPEED";
        case enchant_vals::mod::RELOADING_SPEED: return "RELOADING_SPEED";
        case enchant_vals::mod::MOVE_COST: return "MOVE_COST";
        case enchant_vals::mod::METABOLISM: return "METABOLISM";
        case enchant_vals::mod::MAX_MANA: return "MAX_MANA";
        case enchant_vals::mod::REGEN_MANA: return "REGEN_MANA";
        case enchant_vals::mod::BIONIC_POWER: return "BIONIC_POWER";
        case enchant_vals::mod::POWER_TRICKLE: return "POWER_TRICKLE";
        case enchant_vals::mod::MAX_STAMINA: return "MAX_STAMINA";
        case enchant_vals::mod::REGEN_STAMINA: return "REGEN_STAMINA";
        case enchant_vals::mod::FAT_TO_MAX_HP: return "FAT_TO_MAX_HP";
        case enchant_vals::mod::CARDIO_MULTIPLIER: return "CARDIO_MULTIPLIER";
        case enchant_vals::mod::MAX_HP: return "MAX_HP";
        case enchant_vals::mod::REGEN_HP: return "REGEN_HP";
        case enchant_vals::mod::REGEN_HP_AWAKE: return "REGEN_HP_AWAKE";
        case enchant_vals::mod::MUT_INSTABILITY_MOD: return "MUT_INSTABILITY_MOD";
        case enchant_vals::mod::MUT_ADDITIONAL_OPTIONS: return "MUT_ADDITIONAL_OPTIONS";
        case enchant_vals::mod::RANGE_DODGE: return "RANGE_DODGE";
        case enchant_vals::mod::HUNGER: return "HUNGER";
        case enchant_vals::mod::THIRST: return "THIRST";
        case enchant_vals::mod::SLEEPINESS: return "SLEEPINESS";
        case enchant_vals::mod::SLEEPINESS_REGEN: return "SLEEPINESS_REGEN";
        case enchant_vals::mod::FOCUS_REGEN: return "FOCUS_REGEN";
        case enchant_vals::mod::PAIN: return "PAIN";
        case enchant_vals::mod::PAIN_REMOVE: return "PAIN_REMOVE";
        case enchant_vals::mod::PAIN_PENALTY_MOD_STR: return "PAIN_PENALTY_MOD_STR";
        case enchant_vals::mod::PAIN_PENALTY_MOD_DEX: return "PAIN_PENALTY_MOD_DEX";
        case enchant_vals::mod::PAIN_PENALTY_MOD_INT: return "PAIN_PENALTY_MOD_INT";
        case enchant_vals::mod::PAIN_PENALTY_MOD_PER: return "PAIN_PENALTY_MOD_PER";
        case enchant_vals::mod::PAIN_PENALTY_MOD_SPEED: return "PAIN_PENALTY_MOD_SPEED";
        case enchant_vals::mod::MELEE_DAMAGE: return "MELEE_DAMAGE";
        case enchant_vals::mod::MELEE_RANGE_MODIFIER: return "MELEE_RANGE_MODIFIER";
        case enchant_vals::mod::MELEE_TO_HIT: return "MELEE_TO_HIT";
        case enchant_vals::mod::SMASH_BONUS: return "SMASH_BONUS";
        case enchant_vals::mod::RANGED_DAMAGE: return "RANGED_DAMAGE";
        case enchant_vals::mod::RANGED_ARMOR_PENETRATION: return "RANGED_ARMOR_PENETRATION";
        case enchant_vals::mod::DODGE_CHANCE: return "DODGE_CHANCE";
        case enchant_vals::mod::FREE_DODGES: return "FREE_DODGES";
        case enchant_vals::mod::BONUS_BLOCK: return "BONUS_BLOCK";
        case enchant_vals::mod::BONUS_DODGE: return "BONUS_DODGE";
        case enchant_vals::mod::ATTACK_NOISE: return "ATTACK_NOISE";
        case enchant_vals::mod::SHOUT_NOISE: return "SHOUT_NOISE";
        case enchant_vals::mod::FOOTSTEP_NOISE: return "FOOTSTEP_NOISE";
        case enchant_vals::mod::VISION_RANGE: return "VISION_RANGE";
        case enchant_vals::mod::CARRY_WEIGHT: return "CARRY_WEIGHT";
        case enchant_vals::mod::WEAPON_DISPERSION: return "WEAPON_DISPERSION";
        case enchant_vals::mod::SOCIAL_LIE: return "SOCIAL_LIE";
        case enchant_vals::mod::SOCIAL_PERSUADE: return "SOCIAL_PERSUADE";
        case enchant_vals::mod::SOCIAL_INTIMIDATE: return "SOCIAL_INTIMIDATE";
        case enchant_vals::mod::SLEEPY: return "SLEEPY";
        case enchant_vals::mod::BODYTEMP_SLEEP: return "BODYTEMP_SLEEP";
        case enchant_vals::mod::LUMINATION: return "LUMINATION";
        case enchant_vals::mod::EFFECTIVE_HEALTH_MOD: return "EFFECTIVE_HEALTH_MOD";
        case enchant_vals::mod::MOD_HEALTH: return "MOD_HEALTH";
        case enchant_vals::mod::MOD_HEALTH_CAP: return "MOD_HEALTH_CAP";
        case enchant_vals::mod::HEALTHY_RATE: return "HEALTHY_RATE";
        case enchant_vals::mod::READING_EXP: return "READING_EXP";
        default: return std::nullopt;
    }
}

std::optional<std::string_view> enchant_mod_name_secondary( enchant_vals::mod data )
{
    switch( data ) {
        case enchant_vals::mod::SKILL_RUST_RESIST: return "SKILL_RUST_RESIST";
        case enchant_vals::mod::OVERMAP_SIGHT: return "OVERMAP_SIGHT";
        case enchant_vals::mod::READING_SPEED_MULTIPLIER: return "READING_SPEED_MULTIPLIER";
        case enchant_vals::mod::KCAL: return "KCAL";
        case enchant_vals::mod::VITAMIN_ABSORB_MOD: return "VITAMIN_ABSORB_MOD";
        case enchant_vals::mod::MELEE_STAMINA_CONSUMPTION: return "MELEE_STAMINA_CONSUMPTION";
        case enchant_vals::mod::OBTAIN_COST_MULTIPLIER: return "OBTAIN_COST_MULTIPLIER";
        case enchant_vals::mod::CASTING_TIME_MULTIPLIER: return "CASTING_TIME_MULTIPLIER";
        case enchant_vals::mod::CRAFTING_SPEED_MULTIPLIER: return "CRAFTING_SPEED_MULTIPLIER";
        case enchant_vals::mod::BIONIC_MANA_PENALTY: return "BIONIC_MANA_PENALTY";
        case enchant_vals::mod::STEALTH_MODIFIER: return "STEALTH_MODIFIER";
        case enchant_vals::mod::WEAKNESS_TO_WATER: return "WEAKNESS_TO_WATER";
        case enchant_vals::mod::MENDING_MODIFIER: return "MENDING_MODIFIER";
        case enchant_vals::mod::STOMACH_SIZE_MULTIPLIER: return "STOMACH_SIZE_MULTIPLIER";
        case enchant_vals::mod::DIGESTION_RATE_MULTIPLIER: return "DIGESTION_RATE_MULTIPLIER";
        case enchant_vals::mod::LEARNING_FOCUS: return "LEARNING_FOCUS";
        case enchant_vals::mod::RECOIL_MODIFIER: return "RECOIL_MODIFIER";
        case enchant_vals::mod::ARMOR_ALL: return "ARMOR_ALL";
        case enchant_vals::mod::EXTRA_ELEC_PAIN: return "EXTRA_ELEC_PAIN";
        case enchant_vals::mod::ITEM_ATTACK_SPEED: return "ITEM_ATTACK_SPEED";
        case enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE: return "EQUIPMENT_DAMAGE_CHANCE";
        case enchant_vals::mod::THEORETICAL_SKILL_CATCHUP_BONUS: return "THEORETICAL_SKILL_CATCHUP_BONUS";
        case enchant_vals::mod::CLIMATE_CONTROL_HEAT: return "CLIMATE_CONTROL_HEAT";
        case enchant_vals::mod::CLIMATE_CONTROL_CHILL: return "CLIMATE_CONTROL_CHILL";
        case enchant_vals::mod::COMBAT_CATCHUP: return "COMBAT_CATCHUP";
        case enchant_vals::mod::KNOCKBACK_RESIST: return "KNOCKBACK_RESIST";
        case enchant_vals::mod::KNOCKDOWN_RESIST: return "KNOCKDOWN_RESIST";
        case enchant_vals::mod::FALL_DAMAGE: return "FALL_DAMAGE";
        case enchant_vals::mod::FORCEFIELD: return "FORCEFIELD";
        case enchant_vals::mod::EVASION: return "EVASION";
        case enchant_vals::mod::OVERKILL_DAMAGE: return "OVERKILL_DAMAGE";
        case enchant_vals::mod::RANGE: return "RANGE";
        case enchant_vals::mod::AVOID_FRIENDRY_FIRE: return "AVOID_FRIENDRY_FIRE";
        case enchant_vals::mod::MOVECOST_SWIM_MOD: return "MOVECOST_SWIM_MOD";
        case enchant_vals::mod::MOVECOST_OBSTACLE_MOD: return "MOVECOST_OBSTACLE_MOD";
        case enchant_vals::mod::MOVECOST_FLATGROUND_MOD: return "MOVECOST_FLATGROUND_MOD";
        case enchant_vals::mod::PHASE_DISTANCE: return "PHASE_DISTANCE";
        case enchant_vals::mod::SHOUT_NOISE_STR_MULT: return "SHOUT_NOISE_STR_MULT";
        case enchant_vals::mod::NIGHT_VIS: return "NIGHT_VIS";
        case enchant_vals::mod::HEARING_MULT: return "HEARING_MULT";
        case enchant_vals::mod::BANDAGE_BONUS: return "BANDAGE_BONUS";
        case enchant_vals::mod::DISINFECTANT_BONUS: return "DISINFECTANT_BONUS";
        case enchant_vals::mod::BLEED_STOP_BONUS: return "BLEED_STOP_BONUS";
        case enchant_vals::mod::UGLINESS: return "UGLINESS";
        case enchant_vals::mod::VOMIT_MUL: return "VOMIT_MUL";
        case enchant_vals::mod::SCENT_MASK: return "SCENT_MASK";
        case enchant_vals::mod::CONSUME_TIME_MOD: return "CONSUME_TIME_MOD";
        case enchant_vals::mod::THROW_STR: return "THROW_STR";
        case enchant_vals::mod::THROW_DAMAGE: return "THROW_DAMAGE";
        case enchant_vals::mod::SWEAT_MULTIPLIER: return "SWEAT_MULTIPLIER";
        case enchant_vals::mod::STAMINA_REGEN_MOD: return "STAMINA_REGEN_MOD";
        case enchant_vals::mod::MOVEMENT_EXERTION_MODIFIER: return "MOVEMENT_EXERTION_MODIFIER";
        case enchant_vals::mod::WEAKPOINT_ACCURACY: return "WEAKPOINT_ACCURACY";
        case enchant_vals::mod::BLEEDING_RATE: return "BLEEDING_RATE";
        case enchant_vals::mod::WEIGHT: return "WEIGHT";
        case enchant_vals::mod::MOTION_ALARM: return "MOTION_ALARM";
        case enchant_vals::mod::TOTAL_WEIGHT: return "TOTAL_WEIGHT";
        case enchant_vals::mod::FUEL_USAGE: return "FUEL_USAGE";
        case enchant_vals::mod::TURNING_DIFFICULTY: return "TURNING_DIFFICULTY";
        case enchant_vals::mod::SENSITIVE_MOD: return "SENSITIVE_MOD";
        case enchant_vals::mod::SENSITIVE_RATE: return "SENSITIVE_RATE";
        case enchant_vals::mod::SENSITIVE_RATE_UP: return "SENSITIVE_RATE_UP";
        case enchant_vals::mod::SENSITIVE_RATE_DOWN: return "SENSITIVE_RATE_DOWN";
        case enchant_vals::mod::NUM_MOD:
        default: return std::nullopt;
    }
}

void load_intermittent_activation( enchantment &ench, const JsonObject &jo )
{
    if( !jo.has_object( "intermittent_activation" ) ) {
        return;
    }
    JsonObject jobj = jo.get_object( "intermittent_activation" );
    for( const JsonObject effect_obj : jobj.get_array( "effects" ) ) {
        time_duration dur = read_from_json_string<time_duration>(
                                effect_obj.get_member( "frequency" ), time_duration::units );
        if( effect_obj.has_array( "spell_effects" ) ) {
            for( const JsonObject fake_spell_obj : effect_obj.get_array( "spell_effects" ) ) {
                fake_spell fake;
                fake.load( fake_spell_obj );
                ench.add_activation( dur, fake );
            }
        } else if( effect_obj.has_object( "spell_effects" ) ) {
            fake_spell fake;
            JsonObject fake_spell_obj = effect_obj.get_object( "spell_effects" );
            fake.load( fake_spell_obj );
            ench.add_activation( dur, fake );
        }
    }
}

void load_limb_score_modifiers( enchantment &ench, const JsonObject &jo )
{
    if( !jo.has_array( "limb_score_modifier" ) ) {
        return;
    }
    for( const JsonObject value_obj : jo.get_array( "limb_score_modifier" ) ) {
        enchantment::limb_score_mod_bp mod;
        mandatory( value_obj, false, "score", mod.score );
        optional( value_obj, false, "part", mod.part, bodypart_str_id::NULL_ID() );
        if( value_obj.has_member( "add" ) ) {
            mandatory( value_obj, false, "add", mod.add );
        }
        if( value_obj.has_member( "multiply" ) ) {
            mandatory( value_obj, false, "multiply", mod.mult );
        }
        ench.limb_score_mods.emplace_back( mod );
    }
}

void load_special_visions( enchantment &ench, const JsonObject &jo, bool was_loaded )
{
    if( !jo.has_array( "special_vision" ) ) {
        return;
    }
    for( const JsonObject vision_obj : jo.get_array( "special_vision" ) ) {
        enchantment::special_vision vision;
        enchantment::special_vision_descriptions desc;
        if( vision_obj.has_array( "descriptions" ) ) {
            for( const JsonObject descriptions_obj : vision_obj.get_array( "descriptions" ) ) {
                mandatory( descriptions_obj, was_loaded, "id", desc.id );
                if( descriptions_obj.has_string( "color" ) ) {
                    desc.color = color_from_string( descriptions_obj.get_string( "color" ) );
                }
                optional( descriptions_obj, was_loaded, "symbol", desc.symbol );
                mandatory( descriptions_obj, was_loaded, "text", desc.description );
                if( descriptions_obj.has_member( "text_condition" ) ) {
                    descriptions_obj.throw_error_at( "text_condition",
                                                     "JSON enchantment vision conditions are retired; use Lua handlers" );
                }
                desc.condition = []( const const_dialogue & ) {
                    return true;
                };
                vision.special_vision_descriptions_vector.emplace_back( desc );
            }
        }
        mandatory( vision_obj, was_loaded, "distance", vision.range );
        if( vision_obj.has_member( "condition" ) ) {
            vision_obj.throw_error_at( "condition",
                                       "JSON enchantment vision conditions are retired; use Lua handlers" );
        }
        vision.condition = []( const const_dialogue & ) {
            return true;
        };
        optional( vision_obj, was_loaded, "precise", vision.precise );
        optional( vision_obj, was_loaded, "ignores_aiming_cone", vision.ignores_aiming_cone );
        ench.special_vision_vector.emplace_back( vision );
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

template<typename TKey>
static void load_add_and_multiply_dbl_or_var( const JsonObject &jo, std::string_view array_key,
        const std::string &type_key, std::map<TKey, dbl_or_var> &add_map,
        std::map<TKey, dbl_or_var> &mult_map )
{
    if( jo.has_array( array_key ) ) {
        for( const JsonObject value_obj : jo.get_array( array_key ) ) {

            TKey value;
            mandatory( value_obj, false, type_key, value );

            if( value_obj.has_member( "add" ) ) {
                dbl_or_var add;
                mandatory( value_obj, false, "add", add );
                add_map.emplace( value, add );
            }

            if( value_obj.has_member( "multiply" ) ) {
                dbl_or_var mult;
                mandatory( value_obj, false, "multiply", mult );

                mult_map.emplace( value, mult );
            }

        }
    }
}

void enchantment::load_enchantment( const JsonObject &jo, const std::string &src )
{
    spell_factory.load( jo, src );
}

void enchantment::finalize_all()
{
    spell_factory.finalize();
}

void enchantment::reset()
{
    spell_factory.reset();
}

enchantment_id enchantment::load_inline_enchantment( const JsonValue &jv,
        std::string_view src,
        std::string &inline_id )
{
    if( jv.test_string() ) {
        return enchantment_id( jv.get_string() );
    } else if( jv.test_object() ) {
        if( inline_id.empty() ) {
            jv.throw_error( "Inline enchantment cannot be created without an id." );
        }

        enchantment inline_enchant;
        inline_enchant.load( jv.get_object(), src, inline_id );
        mod_tracker::assign_src( inline_enchant, src );
        spell_factory.insert( inline_enchant );
        return enchantment_id( inline_id );
    } else {
        jv.throw_error( "Enchantment needs to be either string or enchantment object." );
    }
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
        return dialog_condition( d );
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
        return dialog_condition( d );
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
        return dialog_condition( d );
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

void enchantment::bodypart_changes::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "gain", gain );
    optional( jo, was_loaded, "lose", lose );
}

void enchantment::bodypart_changes::deserialize( const JsonObject &jo )
{
    load( jo );
}

void enchantment::bodypart_changes::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "gain", gain );
    jsout.member( "lose", lose );
    jsout.end_object();
}

void enchantment::load( const JsonObject &jo, std::string_view,
                        const std::optional<std::string> &inline_id, bool is_child )
{
    optional( jo, was_loaded, "id", id, enchantment_id( inline_id.value_or( "" ) ) );

    jo.read( "hit_you_effect", hit_you_effect );
    jo.read( "hit_me_effect", hit_me_effect );
    jo.read( "emitter", emitter );

    load_intermittent_activation( *this, jo );

    active_conditions.first = io::string_to_enum<has>( jo.get_string( "has", "HELD" ) );
    if( jo.has_string( "condition" ) ) {
        std::string condit;
        optional( jo, was_loaded, "condition", condit );
        std::optional<condition> con = io::string_to_enum_optional<condition>( condit );
        if( con.has_value() ) {
            active_conditions.second = con.value();
        } else {
            active_conditions.second = condition::DIALOG_CONDITION;
        }
    } else if( jo.has_member( "condition" ) ) {
        active_conditions.second = condition::DIALOG_CONDITION;
    } else {
        active_conditions.second = condition::ALWAYS;
    }
    if( active_conditions.second == condition::DIALOG_CONDITION ) {
        jo.throw_error_at( "condition",
                           "JSON enchantment dialogue conditions are retired; use Lua enchantment handlers" );
    }

    for( JsonObject jsobj : jo.get_array( "ench_effects" ) ) {
        ench_effects.emplace( efftype_id( jsobj.get_string( "effect" ) ), jsobj.get_int( "intensity" ) );
    }

    optional( jo, was_loaded, "modified_bodyparts", modified_bodyparts );
    optional( jo, was_loaded, "mutations", mutations );

    optional( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "description", description );

    if( is_child ) {
        return;
    }

    load_add_and_multiply_dbl_or_var<enchant_vals::mod>( jo, "values", "value", values_add,
            values_multiply );

    load_add_and_multiply_dbl_or_var<skill_id>( jo, "skills", "value", skill_values_add,
            skill_values_multiply );

    load_add_and_multiply_dbl_or_var<std::string>( jo, "custom", "value", custom_values_add,
            custom_values_multiply );

    load_add_and_multiply_dbl_or_var<bodypart_str_id>( jo, "encumbrance_modifier", "part",
            encumbrance_values_add, encumbrance_values_multiply );

    load_add_and_multiply_dbl_or_var<bodypart_str_id>( jo, "max_hp_modifier", "part",
            max_hp_values_add, max_hp_values_multiply );

    load_limb_score_modifiers( *this, jo );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "melee_damage_bonus", "type",
            damage_values_add, damage_values_multiply );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "incoming_damage_mod", "type",
            armor_values_add, armor_values_multiply );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "incoming_damage_mod_post_absorbed", "type",
            extra_damage_add, extra_damage_multiply );

    load_special_visions( *this, jo, was_loaded );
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
