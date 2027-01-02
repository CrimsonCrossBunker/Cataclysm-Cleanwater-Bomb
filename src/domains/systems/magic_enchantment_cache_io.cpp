#include "domains/systems/magic_enchantment.h"

#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/units.h"

static const bodypart_str_id body_part_all( "all" );

template<typename TKey>
double enchant_cache::get_value( const TKey &value, const std::map<TKey, double> &value_map ) const
{
    if( value_map.empty() ) {
        return 0;
    }
    const auto found = value_map.find( value );
    if( found == value_map.cend() ) {
        return 0;
    }
    return found->second;
}

template<typename TKey>
void enchant_cache::save_add_and_multiply( JsonOut &jsout, const std::string_view &member_key,
        const std::string &type_key, const std::map<TKey, double> &add_map,
        const std::map<TKey, double> &mult_map ) const
{
    if( add_map.empty() && mult_map.empty() ) {
        return;
    }
    jsout.member( member_key );
    jsout.start_array();
    std::set<TKey> values_add_multiply;
    for( auto& [ type, add ] : add_map ) {
        if( float_equals( add, 0.0 ) ) {
            continue;
        }
        jsout.start_object();
        jsout.member( type_key, type );
        jsout.member( "add", add );
        const double multiply = get_value<TKey>( type, mult_map );
        if( !float_equals( multiply, 0.0 ) ) {
            jsout.member( "multiply", multiply );
            values_add_multiply.insert( type );
        }
        jsout.end_object();
    }
    for( auto& [ type, multiply ] : mult_map ) {
        if( float_equals( multiply, 0.0 ) ||
            values_add_multiply.find( type ) != values_add_multiply.end() ) {
            continue;
        }
        jsout.start_object();
        jsout.member( type_key, type );
        jsout.member( "multiply", multiply );
        jsout.end_object();
    }
    jsout.end_array();
}

namespace
{
void serialize_enchant_values( JsonOut &jsout, const enchant_cache &cache,
                               const std::map<enchant_vals::mod, double> &values_add,
                               const std::map<enchant_vals::mod, double> &values_multiply )
{
    if( values_add.empty() && values_multiply.empty() ) {
        return;
    }
    jsout.member( "values" );
    jsout.start_array();
    std::set<enchant_vals::mod> values_add_multiply;
    for( const auto& [ enchant, add ] : values_add ) {
        if( float_equals( add, 0.0 ) ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "value", io::enum_to_string<enchant_vals::mod>( enchant ) );
        jsout.member( "add", add );
        const double multiply = cache.get_value_multiply( enchant );
        if( !float_equals( multiply, 0.0 ) ) {
            jsout.member( "multiply", multiply );
            values_add_multiply.insert( enchant );
        }
        jsout.end_object();
    }
    for( const auto& [ enchant, multiply ] : values_multiply ) {
        if( float_equals( multiply, 0.0 ) ||
            values_add_multiply.find( enchant ) != values_add_multiply.end() ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "value", io::enum_to_string<enchant_vals::mod>( enchant ) );
        jsout.member( "multiply", multiply );
        jsout.end_object();
    }
    jsout.end_array();
}

void serialize_limb_score_modifiers(
    JsonOut &jsout, const enchant_cache &cache,
    const std::map<limb_score_id, double> &limb_score_add,
    const std::map<limb_score_id, double> &limb_score_multiply,
    const std::map<std::pair<bodypart_str_id, limb_score_id>, double> &limb_score_bp_add,
    const std::map<std::pair<bodypart_str_id, limb_score_id>, double> &limb_score_bp_multiply )
{
    if( limb_score_add.empty() && limb_score_multiply.empty() &&
        limb_score_bp_add.empty() && limb_score_bp_multiply.empty() ) {
        return;
    }
    jsout.member( "limb_score_modifier" );
    jsout.start_array();
    std::set<limb_score_id> scores_add_multiply;
    for( const std::pair<const limb_score_id, double> &pair : limb_score_add ) {
        if( float_equals( pair.second, 0.0 ) ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "score", pair.first );
        jsout.member( "add", pair.second );
        const double multiply = cache.get_value<limb_score_id>( pair.first, limb_score_multiply );
        if( !float_equals( multiply, 0.0 ) ) {
            jsout.member( "multiply", multiply );
            scores_add_multiply.insert( pair.first );
        }
        jsout.end_object();
    }
    for( const std::pair<const limb_score_id, double> &pair : limb_score_multiply ) {
        if( float_equals( pair.second, 0.0 ) ||
            scores_add_multiply.find( pair.first ) != scores_add_multiply.end() ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "score", pair.first );
        jsout.member( "multiply", pair.second );
        jsout.end_object();
    }
    std::set<std::pair<bodypart_str_id, limb_score_id>> bp_add_multiply;
    for( const std::pair<const std::pair<bodypart_str_id, limb_score_id>, double> &pair :
         limb_score_bp_add ) {
        if( float_equals( pair.second, 0.0 ) ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "score", pair.first.second );
        jsout.member( "part", pair.first.first );
        jsout.member( "add", pair.second );
        const double multiply = cache.get_value<std::pair<bodypart_str_id, limb_score_id>>( pair.first,
                                limb_score_bp_multiply );
        if( !float_equals( multiply, 0.0 ) ) {
            jsout.member( "multiply", multiply );
            bp_add_multiply.insert( pair.first );
        }
        jsout.end_object();
    }
    for( const std::pair<const std::pair<bodypart_str_id, limb_score_id>, double> &pair :
         limb_score_bp_multiply ) {
        if( float_equals( pair.second, 0.0 ) ||
            bp_add_multiply.find( pair.first ) != bp_add_multiply.end() ) {
            continue;
        }
        jsout.start_object();
        jsout.member( "score", pair.first.second );
        jsout.member( "part", pair.first.first );
        jsout.member( "multiply", pair.second );
        jsout.end_object();
    }
    jsout.end_array();
}

void serialize_special_vision(
    JsonOut &jsout, const std::vector<enchant_cache::special_vision> &special_vision_vector )
{
    jsout.member( "special_vision" );
    jsout.start_array();
    for( const enchant_cache::special_vision &struc : special_vision_vector ) {
        jsout.start_object();
        jsout.member( "distance", struc.range );
        jsout.member( "precise", struc.precise );
        jsout.member( "ignores_aiming_cone", struc.ignores_aiming_cone );
        if( !struc.definition_source.is_empty() ) {
            jsout.member( "definition_source", struc.definition_source );
            jsout.member( "definition_index", struc.definition_index );
        }
        jsout.member( "descriptions" );
        jsout.start_array();
        for( const enchant_cache::special_vision_descriptions &struc_desc :
             struc.special_vision_descriptions_vector ) {
            jsout.start_object();
            jsout.member( "id", struc_desc.id );
            jsout.member( "color", string_from_color( struc_desc.color ) );
            jsout.member( "symbol", struc_desc.symbol );
            if( struc_desc.description.empty() ) {
                jsout.member( "text", struc_desc.text );
            } else {
                jsout.member( "text", struc_desc.description.translated() );
            }
            jsout.end_object();
        }
        jsout.end_array();
        jsout.end_object();
    }
    jsout.end_array();
}
} // namespace

void enchant_cache::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    if( !behavior_source.is_empty() ) {
        jsout.member( "behavior_source", behavior_source );
    }
    if( !name.empty() ) {
        jsout.member( "name", name.translated() );
    }
    if( !description.empty() ) {
        jsout.member( "description", description.translated() );
    }
    jsout.member( "has", io::enum_to_string<enchantment::has>( active_conditions.first ) );
    jsout.member( "condition", io::enum_to_string<enchantment::condition>( active_conditions.second ) );
    if( emitter ) {
        jsout.member( "emitter", emitter );
    }

    if( !hit_you_effect.empty() ) {
        jsout.member( "hit_you_effect", hit_you_effect );
    }

    if( !hit_me_effect.empty() ) {
        jsout.member( "hit_me_effect", hit_me_effect );
    }

    if( !intermittent_activation.empty() ) {
        jsout.member( "intermittent_activation" );
        jsout.start_object();
        jsout.member( "effects" );
        jsout.start_array();
        for( const std::pair<const time_duration, std::vector<fake_spell>> &pair :
             intermittent_activation ) {
            jsout.start_object();
            jsout.member( "frequency", to_string_writable( pair.first ) );
            jsout.member( "spell_effects", pair.second );
            jsout.end_object();
        }
        jsout.end_array();
        jsout.end_object();
    }

    if( !ench_effects.empty() ) {
        jsout.member( "ench_effects" );
        jsout.start_array();
        for( const std::pair<const efftype_id, int> &eff : ench_effects ) {
            jsout.start_object();
            jsout.member( "effect", eff.first );
            jsout.member( "intensity", eff.second );
            jsout.end_object();
        }
        jsout.end_array();
    }

    jsout.member( "modified_bodyparts", modified_bodyparts );
    jsout.member( "mutations", mutations );

    serialize_enchant_values( jsout, *this, values_add, values_multiply );

    save_add_and_multiply<skill_id>( jsout, "skills", "value", skill_values_add,
                                     skill_values_multiply );

    save_add_and_multiply<std::string>( jsout, "custom", "value", custom_values_add,
                                        custom_values_multiply );

    save_add_and_multiply<bodypart_str_id>( jsout, "encumbrance_modifier", "part",
                                            encumbrance_values_add, encumbrance_values_multiply );

    save_add_and_multiply<bodypart_str_id>( jsout, "max_hp_modifier", "part",
                                            max_hp_values_add, max_hp_values_multiply );

    serialize_limb_score_modifiers( jsout, *this, limb_score_add, limb_score_multiply,
                                    limb_score_bp_add, limb_score_bp_multiply );

    save_add_and_multiply<damage_type_id>( jsout, "melee_damage_bonus", "type", damage_values_add,
                                           damage_values_multiply );

    save_add_and_multiply<damage_type_id>( jsout, "incoming_damage_mod", "type", armor_values_add,
                                           armor_values_multiply );

    save_add_and_multiply<damage_type_id>( jsout, "incoming_damage_mod_post_absorbed", "type",
                                           extra_damage_add, extra_damage_multiply );

    serialize_special_vision( jsout, special_vision_vector );

    jsout.end_object();
}

double enchant_cache::get_value_add( const enchant_vals::mod value ) const
{
    return enchant_cache::get_value<enchant_vals::mod>( value, values_add );
}

double enchant_cache::get_skill_value_add( const skill_id &value ) const
{
    return get_value<skill_id>( value, skill_values_add );
}

double enchant_cache::get_custom_value_add( const std::string &value ) const
{
    return get_value<std::string>( value, custom_values_add );
}

int enchant_cache::get_encumbrance_add( const bodypart_str_id &value ) const
{
    if( encumbrance_values_add.empty() ) {
        return 0;
    }
    return get_value<bodypart_str_id>( value,
                                       encumbrance_values_add ) + get_value<bodypart_str_id>( body_part_all, encumbrance_values_add );
}

int enchant_cache::get_damage_add( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, damage_values_add );
}

int enchant_cache::get_armor_add( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, armor_values_add );
}

int enchant_cache::get_extra_damage_add( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, extra_damage_add );
}

double enchant_cache::get_max_hp_add( const bodypart_str_id &value ) const
{
    return get_value<bodypart_str_id>( value,
                                       max_hp_values_add ) + get_value<bodypart_str_id>( body_part_all, max_hp_values_add );
}

double enchant_cache::get_limb_score_add( const limb_score_id &score ) const
{
    return get_value<limb_score_id>( score, limb_score_add );
}

double enchant_cache::get_limb_score_bp_add( const bodypart_str_id &bp,
        const limb_score_id &score ) const
{
    if( limb_score_bp_add.empty() ) {
        return 0.0;
    }
    return get_value<std::pair<bodypart_str_id, limb_score_id>>( std::make_pair( bp, score ),
            limb_score_bp_add );
}

double enchant_cache::get_value_multiply( const enchant_vals::mod value ) const
{
    return get_value<enchant_vals::mod>( value, values_multiply );
}

double enchant_cache::get_skill_value_multiply( const skill_id &value ) const
{
    return get_value<skill_id>( value, skill_values_multiply );
}

double enchant_cache::get_custom_value_multiply( const std::string &value ) const
{
    return get_value<std::string>( value, custom_values_multiply );
}

double enchant_cache::get_encumbrance_multiply( const bodypart_str_id &value ) const
{
    if( encumbrance_values_multiply.empty() ) {
        return 0.0;
    }
    return get_value<bodypart_str_id>( value,
                                       encumbrance_values_multiply ) + get_value<bodypart_str_id>( body_part_all,
                                               encumbrance_values_multiply );
}

double enchant_cache::get_damage_multiply( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, damage_values_multiply );
}

double enchant_cache::get_armor_multiply( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, armor_values_multiply );
}

double enchant_cache::get_extra_damage_multiply( const damage_type_id &value ) const
{
    return get_value<damage_type_id>( value, extra_damage_multiply );
}

double enchant_cache::get_max_hp_multiply( const bodypart_str_id &value ) const
{
    return get_value<bodypart_str_id>( value,
                                       max_hp_values_multiply ) + get_value<bodypart_str_id>( body_part_all,
                                               max_hp_values_multiply );
}

double enchant_cache::get_limb_score_multiply( const limb_score_id &score ) const
{
    return get_value<limb_score_id>( score, limb_score_multiply );
}

double enchant_cache::get_limb_score_bp_multiply( const bodypart_str_id &bp,
        const limb_score_id &score ) const
{
    if( limb_score_bp_multiply.empty() ) {
        return 0.0;
    }
    return get_value<std::pair<bodypart_str_id, limb_score_id>>( std::make_pair( bp, score ),
            limb_score_bp_multiply );
}

enchant_cache::special_vision enchant_cache::get_vision( const const_dialogue &d ) const
{
    if( special_vision_vector.empty() ) {
        return {};
    }

    const double distance = rl_dist_exact( d.const_actor( true )->pos_abs(),
                                           d.const_actor( false )->pos_abs() );

    for( const special_vision &struc : special_vision_vector ) {
        if( struc.ignores_aiming_cone && struc.range >= distance && struc.condition( d ) ) {
            return struc;
        }
    }

    for( const special_vision &struc : special_vision_vector ) {
        if( !struc.ignores_aiming_cone && struc.range >= distance && struc.condition( d ) ) {
            return struc;
        }
    }

    return {};
}

bool enchant_cache::get_vision_can_see( const enchant_cache::special_vision &vision_struct ) const
{
    return !vision_struct.is_empty();
}

enchant_cache::special_vision_descriptions enchant_cache::get_vision_description_struct(
    const enchant_cache::special_vision &vision_struct, const_dialogue &d ) const
{
    if( vision_struct.is_empty() ) {
        return {};
    }

    for( const enchant_cache::special_vision_descriptions &desc :
         vision_struct.special_vision_descriptions_vector ) {
        if( desc.condition( d ) ) {
            return desc;
        }
    }
    return {};
}

double enchant_cache::modify_value( const enchant_vals::mod mod_val, double value ) const
{
    value += get_value_add( mod_val );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

double enchant_cache::modify_value( const skill_id &mod_val, double value ) const
{
    value += get_skill_value_add( mod_val );
    value *= 1.0 + get_skill_value_multiply( mod_val );
    return value;
}

double enchant_cache::modify_value( const std::string &mod_val, double value ) const
{
    value += get_custom_value_add( mod_val );
    value *= 1.0 + get_custom_value_multiply( mod_val );
    return value;
}

units::energy enchant_cache::modify_value( const enchant_vals::mod mod_val,
        units::energy value ) const
{
    value += units::from_millijoule<double>( get_value_add( mod_val ) );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

units::mass enchant_cache::modify_value( const enchant_vals::mod mod_val,
        units::mass value ) const
{
    value += units::from_gram<double>( get_value_add( mod_val ) );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

units::volume enchant_cache::modify_value( const enchant_vals::mod mod_val,
        units::volume value ) const
{
    value += units::from_milliliter<double>( get_value_add( mod_val ) );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

units::power enchant_cache::modify_value( const enchant_vals::mod mod_val,
        units::power value ) const
{
    value += units::from_milliwatt<double>( get_value_add( mod_val ) );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

units::temperature_delta enchant_cache::modify_value( const enchant_vals::mod mod_val,
        units::temperature_delta value ) const
{
    value += units::from_celsius_delta<double>( get_value_add( mod_val ) );
    value *= 1 + get_value_multiply( mod_val );
    return value;
}

time_duration enchant_cache::modify_value( const enchant_vals::mod mod_val,
        time_duration value ) const
{
    value += time_duration::from_seconds<double>( get_value_add( mod_val ) );
    value *= 1.0 + get_value_multiply( mod_val );
    return value;
}

double enchant_cache::modify_melee_damage( const damage_type_id &mod_val, double value ) const
{
    value += get_damage_add( mod_val );
    value *= 1.0 + get_damage_multiply( mod_val );
    return value;
}

double enchant_cache::modify_encumbrance( const bodypart_str_id &mod_val, double value ) const
{
    if( encumbrance_values_add.empty() && encumbrance_values_multiply.empty() ) {
        return value;
    }
    value += get_encumbrance_add( mod_val );
    value *= 1.0 + get_encumbrance_multiply( mod_val );
    return value;
}

double enchant_cache::modify_damage_units_by_armor_protection( const damage_type_id &mod_val,
        double value ) const
{
    value += get_armor_add( mod_val );
    value *= 1.0 + get_armor_multiply( mod_val );
    return value;
}

double enchant_cache::modify_damage_units_by_extra_damage( const damage_type_id &mod_val,
        double value ) const
{
    value += get_extra_damage_add( mod_val );
    value *= 1.0 + get_extra_damage_multiply( mod_val );
    return value;
}

int enchant_cache::mult_bonus( enchant_vals::mod value_type, int base_value ) const
{
    return get_value_multiply( value_type ) * base_value;
}

int enchant_cache::skill_mult_bonus( const skill_id &value_type, int base_value ) const
{
    return get_skill_value_multiply( value_type ) * base_value;
}

void enchant_cache::clear()
{
    //I'm trusting all of these vectors and maps to have clear functions that avoid memory leaks.
    //Fingers crossed!
    values_add.clear();
    values_multiply.clear();
    skill_values_add.clear();
    skill_values_multiply.clear();
    custom_values_add.clear();
    custom_values_multiply.clear();
    damage_values_add.clear();
    damage_values_multiply.clear();
    armor_values_add.clear();
    armor_values_multiply.clear();
    encumbrance_values_add.clear();
    encumbrance_values_multiply.clear();
    max_hp_values_add.clear();
    max_hp_values_multiply.clear();
    limb_score_add.clear();
    limb_score_multiply.clear();
    limb_score_bp_add.clear();
    limb_score_bp_multiply.clear();
    extra_damage_add.clear();
    extra_damage_multiply.clear();
    special_vision_vector.clear();
    hit_me_effect.clear();
    hit_you_effect.clear();
    ench_effects.clear();
    emitter.reset();
    mutations.clear();
    modified_bodyparts.clear();
    intermittent_activation.clear();
    details.clear();
}

bool enchant_cache::operator==( const enchant_cache &rhs ) const
{
    if( this->values_add.size() != rhs.values_add.size() ||
        this->values_multiply.size() != rhs.values_multiply.size() ) {
        return false;
    }
    auto iter_add = this->values_add.cbegin();
    auto iter_add2 = rhs.values_add.cbegin();
    while( iter_add != this->values_add.cend() && iter_add2 != rhs.values_add.cend() ) {
        if( iter_add->second != iter_add2->second || iter_add->first != iter_add2->first ) {
            return false;
        }
        iter_add++;
        iter_add2++;
    }
    auto iter_mult = this->values_multiply.cbegin();
    auto iter_mult2 = rhs.values_multiply.cbegin();
    while( iter_mult != this->values_multiply.cend() && iter_mult2 != rhs.values_multiply.cend() ) {
        if( iter_mult->second != iter_mult2->second || iter_mult->first != iter_mult2->first ) {
            return false;
        }
        iter_mult++;
        iter_mult2++;
    }
    if( active_conditions != rhs.active_conditions ||
        ( active_conditions.second == condition::DIALOG_CONDITION &&
          behavior_source != rhs.behavior_source ) ||
        special_vision_vector.size() != rhs.special_vision_vector.size() ) {
        return false;
    }
    for( std::size_t index = 0; index < special_vision_vector.size(); ++index ) {
        const special_vision &left = special_vision_vector[index];
        const special_vision &right = rhs.special_vision_vector[index];
        if( left.definition_source != right.definition_source ||
            left.definition_index != right.definition_index ) {
            return false;
        }
    }
    return this->id == rhs.id &&
           this->get_mutations() == rhs.get_mutations();
}
