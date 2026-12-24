#include "domains/systems/magic_enchantment.h"

#include "domains/systems/color.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/magic_enchantment_internal.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/map/map_query_ops.h"
#include "domains/creatures/monster.h"
#include "domains/systems/rng.h"
#include "sim/stats/modifier_stack.h"
#include "domains/dialogue/talker.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

template<typename TKey>
static void load_add_and_multiply( const JsonObject &jo, std::string_view array_key,
                                   const std::string &type_key, std::map<TKey, double> &add_map, std::map<TKey, double> &mult_map )
{
    if( jo.has_array( array_key ) ) {
        for( const JsonObject value_obj : jo.get_array( array_key ) ) {

            // Migration from accidental corruption, remove after 0.J
            const TKey value = !value_obj.has_string( type_key ) && value_obj.has_string( "value" ) ?
                               TKey( value_obj.get_string( "value" ) ) :
                               TKey( value_obj.get_string( type_key ) );
            // Values of 0 used to be serialised exist (removed in 0.J exp) so for now load based on != 0 rather than on member existance
            const double add = value_obj.get_float( "add", 0.0 );
            const double mult = value_obj.get_float( "multiply", 0.0 );

            if( add != 0.0 ) {
                add_map.emplace( value, add );
            }

            if( mult != 0.0 ) {
                mult_map.emplace( value, mult );
            }

        }
    }
}

enchant_cache enchant_cache::from_item_definition( const enchantment &definition )
{
    enchant_cache result;
    result.active_conditions = definition.active_conditions;
    result.dialog_condition = definition.dialog_condition;
    result.name = definition.name;
    result.description = definition.description;
    result.behavior_source = definition.id;
    result.force_add( definition );
    return result;
}

void enchant_cache::restore_template_behavior( const enchant_cache &prototype )
{
    // Old saves retain the instance values, but have no serialized callback identity.
    if( behavior_source.is_empty() && active_conditions.second == condition::DIALOG_CONDITION &&
        !prototype.behavior_source.is_empty() ) {
        behavior_source = prototype.behavior_source;
        dialog_condition = prototype.dialog_condition;
        name = prototype.name;
        description = prototype.description;
    }
    for( special_vision &vision : special_vision_vector ) {
        if( !vision.definition_source.is_empty() ) {
            continue;
        }
        const special_vision *match = nullptr;
        bool ambiguous = false;
        for( const special_vision &source : prototype.special_vision_vector ) {
            if( source.definition_source.is_empty() || !float_equals( vision.range, source.range ) ||
                vision.special_vision_descriptions_vector.size() != source.special_vision_descriptions_vector.size()
                ||
                !std::equal( vision.special_vision_descriptions_vector.begin(),
                             vision.special_vision_descriptions_vector.end(),
                             source.special_vision_descriptions_vector.begin(),
            []( const special_vision_descriptions & saved, const special_vision_descriptions & current ) {
            return saved.id == current.id;
        } ) ) {
                continue;
            }
            if( match != nullptr ) {
                ambiguous = true;
                break;
            }
            match = &source;
        }
        if( match && !ambiguous ) {
            vision.definition_source = match->definition_source;
            vision.definition_index = match->definition_index;
            vision.condition = match->condition;
            vision.special_vision_descriptions_vector = match->special_vision_descriptions_vector;
            vision.precise = match->precise;
            vision.ignores_aiming_cone = match->ignores_aiming_cone;
        }
    }
}

namespace
{
template<typename ValuesMap>
void load_enchant_cache_values( const JsonObject &jo, ValuesMap &values_add,
                                ValuesMap &values_multiply )
{
    if( !jo.has_array( "values" ) ) {
        return;
    }
    // enchantments to be silently skipped for recent obsoletion purposes
    static const std::set<std::string> legacy_values = { };
    for( const JsonObject value_obj : jo.get_array( "values" ) ) {
        try {
            const enchant_vals::mod value = io::string_to_enum<enchant_vals::mod>
                                            ( value_obj.get_string( "value" ) );
            const double add = value_obj.get_float( "add", 0 );
            if( add != 0 ) {
                values_add.emplace( value, add );
            }
            const double multiply = value_obj.get_float( "multiply", 0.0 );
            if( !float_equals( multiply, 0.0 ) ) {
                values_multiply.emplace( value, multiply );
            }
        } catch( ... ) {
            value_obj.allow_omitted_members();
            if( legacy_values.find( value_obj.get_string( "value", "" ) ) == legacy_values.end() ) {
                debugmsg( "A relic attempted to load invalid enchantment %s.",
                          value_obj.get_string( "value", "" ) );
            }
        }
    }
}

void load_special_vision_entry( const JsonObject &vision_obj, bool was_loaded,
                                std::vector<enchant_cache::special_vision> &out )
{
    enchant_cache::special_vision _vision;
    enchant_cache::special_vision_descriptions _desc;
    if( vision_obj.has_array( "descriptions" ) ) {
        for( const JsonObject descriptions_obj : vision_obj.get_array( "descriptions" ) ) {
            mandatory( descriptions_obj, was_loaded, "id", _desc.id );
            if( descriptions_obj.has_string( "color" ) ) {
                _desc.color = color_from_string( descriptions_obj.get_string( "color" ) );
            }
            optional( descriptions_obj, was_loaded, "symbol", _desc.symbol );
            mandatory( descriptions_obj, was_loaded, "text", _desc.description );
            if( descriptions_obj.has_member( "text_condition" ) ) {
                descriptions_obj.throw_error_at( "text_condition",
                                                 "JSON enchantment vision conditions are retired; use Lua handlers" );
            }
            _desc.condition = []( const const_dialogue & ) {
                return true;
            };
            _vision.special_vision_descriptions_vector.emplace_back( _desc );
        }
    }

    _vision.range = vision_obj.get_float( "distance", 0.0 );
    if( vision_obj.has_member( "condition" ) ) {
        vision_obj.throw_error_at( "condition",
                                   "JSON enchantment vision conditions are retired; use Lua handlers" );
    }
    _vision.condition = []( const const_dialogue & ) {
        return true;
    };
    optional( vision_obj, was_loaded, "precise", _vision.precise );
    optional( vision_obj, was_loaded, "ignores_aiming_cone", _vision.ignores_aiming_cone );
    _vision.definition_source = enchantment_id( vision_obj.get_string( "definition_source", "" ) );
    if( !_vision.definition_source.is_empty() ) {
        const int index = vision_obj.get_int( "definition_index" );
        if( !_vision.definition_source.is_valid() || index < 0 ||
            static_cast<std::size_t>( index ) >= _vision.definition_source->special_vision_vector.size() ) {
            vision_obj.throw_error_at( "definition_source", "Unknown item vision definition" );
        }
        _vision.definition_index = static_cast<std::size_t>( index );
        const enchantment::special_vision &source =
            _vision.definition_source->special_vision_vector[_vision.definition_index];
        _vision.condition = source.condition;
        _vision.special_vision_descriptions_vector = source.special_vision_descriptions_vector;
    }
    out.emplace_back( _vision );
}
} // namespace

void enchant_cache::load( const JsonObject &jo, std::string_view,
                          const std::optional<std::string> &inline_id )
{
    enchantment::load( jo, "", inline_id, true );
    behavior_source = enchantment_id( jo.get_string( "behavior_source", "" ) );
    if( !behavior_source.is_empty() ) {
        if( !behavior_source.is_valid() ) {
            jo.throw_error_at( "behavior_source", "Unknown item enchantment definition" );
        }
        active_conditions.second = behavior_source->active_conditions.second;
        dialog_condition = behavior_source->dialog_condition;
        name = behavior_source->name;
        description = behavior_source->description;
    }
    load_enchant_cache_values( jo, values_add, values_multiply );

    load_add_and_multiply<skill_id>( jo, "skills", "value",
                                     skill_values_add, skill_values_multiply );

    load_add_and_multiply<std::string>( jo, "custom", "value",
                                        custom_values_add, custom_values_multiply );

    load_add_and_multiply<bodypart_str_id>( jo, "encumbrance_modifier", "part",
                                            encumbrance_values_add, encumbrance_values_multiply );

    load_add_and_multiply<bodypart_str_id>( jo, "max_hp_modifier", "part",
                                            max_hp_values_add, max_hp_values_multiply );

    if( jo.has_array( "limb_score_modifier" ) ) {
        for( const JsonObject value_obj : jo.get_array( "limb_score_modifier" ) ) {
            const limb_score_id score( value_obj.get_string( "score" ) );
            const bodypart_str_id part( value_obj.get_string( "part", bodypart_str_id::NULL_ID().str() ) );
            const double add = value_obj.get_float( "add", 0.0 );
            const double mult = value_obj.get_float( "multiply", 0.0 );
            if( part.is_null() || part.is_empty() ) {
                if( add != 0.0 ) {
                    limb_score_add.emplace( score, add );
                }
                if( mult != 0.0 ) {
                    limb_score_multiply.emplace( score, mult );
                }
            } else {
                if( add != 0.0 ) {
                    limb_score_bp_add.emplace( std::make_pair( part, score ), add );
                }
                if( mult != 0.0 ) {
                    limb_score_bp_multiply.emplace( std::make_pair( part, score ), mult );
                }
            }
        }
    }

    load_add_and_multiply<damage_type_id>( jo, "melee_damage_bonus", "type",
                                           damage_values_add, damage_values_multiply );

    load_add_and_multiply<damage_type_id>( jo, "incoming_damage_mod", "type",
                                           armor_values_add, armor_values_multiply );

    load_add_and_multiply<damage_type_id>( jo, "incoming_damage_mod_post_absorbed", "type",
                                           extra_damage_add, extra_damage_multiply );

    if( jo.has_array( "special_vision" ) ) {
        for( const JsonObject vision_obj : jo.get_array( "special_vision" ) ) {
            load_special_vision_entry( vision_obj, was_loaded, special_vision_vector );
        }
    }
}

bool enchant_cache::stacks_with( const enchantment &rhs ) const
{
    return active_conditions == rhs.active_conditions;
}

bool enchant_cache::add( const enchantment &rhs, Character &you )
{
    if( !stacks_with( rhs ) ) {
        return false;
    }
    force_add( rhs, you );
    return true;
}

bool enchant_cache::add( const enchant_cache &rhs )
{
    if( !stacks_with( rhs ) ) {
        return false;
    }
    force_add( rhs );
    return true;
}

void enchant_cache::force_add_mutation( const enchantment &rhs )
{
    for( const trait_id &branch : rhs.mutations ) {
        mutations.push_back( branch );
    }
}

namespace
{
template<typename Key>
void add_enchant_map( std::map<Key, double> &dst, const std::map<Key, double> &src )
{
    for( const std::pair<const Key, double> &pair_values : src ) {
        dst[pair_values.first] += pair_values.second;
    }
}
} // namespace

void enchant_cache::force_add( const enchant_cache &rhs )
{
    add_enchant_map( values_add, rhs.values_add );
    // values do not multiply against each other, they add.
    // so +10% and -10% will add to 0%
    add_enchant_map( values_multiply, rhs.values_multiply );
    add_enchant_map( skill_values_add, rhs.skill_values_add );
    add_enchant_map( skill_values_multiply, rhs.skill_values_multiply );
    add_enchant_map( custom_values_add, rhs.custom_values_add );
    add_enchant_map( custom_values_multiply, rhs.custom_values_multiply );
    add_enchant_map( damage_values_add, rhs.damage_values_add );
    add_enchant_map( damage_values_multiply, rhs.damage_values_multiply );
    add_enchant_map( encumbrance_values_add, rhs.encumbrance_values_add );
    add_enchant_map( encumbrance_values_multiply, rhs.encumbrance_values_multiply );
    add_enchant_map( max_hp_values_add, rhs.max_hp_values_add );
    add_enchant_map( max_hp_values_multiply, rhs.max_hp_values_multiply );
    add_enchant_map( limb_score_add, rhs.limb_score_add );
    add_enchant_map( limb_score_multiply, rhs.limb_score_multiply );
    add_enchant_map( limb_score_bp_add, rhs.limb_score_bp_add );
    add_enchant_map( limb_score_bp_multiply, rhs.limb_score_bp_multiply );
    add_enchant_map( armor_values_add, rhs.armor_values_add );
    add_enchant_map( armor_values_multiply, rhs.armor_values_multiply );
    add_enchant_map( extra_damage_add, rhs.extra_damage_add );
    add_enchant_map( extra_damage_multiply, rhs.extra_damage_multiply );

    // from cache to cache?
    for( const special_vision &struc : rhs.special_vision_vector ) {
        special_vision_vector.emplace_back( special_vision{
            struc.special_vision_descriptions_vector, struc.condition, struc.range,
            struc.precise, struc.ignores_aiming_cone, struc.definition_source,
            struc.definition_index } );
    }

    hit_me_effect.insert( hit_me_effect.end(), rhs.hit_me_effect.begin(), rhs.hit_me_effect.end() );

    hit_you_effect.insert( hit_you_effect.end(), rhs.hit_you_effect.begin(), rhs.hit_you_effect.end() );

    ench_effects.insert( rhs.ench_effects.begin(), rhs.ench_effects.end() );

    if( rhs.emitter ) {
        emitter = rhs.emitter;
    }

    for( const bodypart_changes &bp : rhs.modified_bodyparts ) {
        modified_bodyparts.emplace_back( bp );
    }

    for( const trait_id &branch : rhs.mutations ) {
        mutations.push_back( branch );
    }

    for( const std::pair<const time_duration, std::vector<fake_spell>> &act_pair :
         rhs.intermittent_activation ) {
        for( const fake_spell &fake : act_pair.second ) {
            intermittent_activation[act_pair.first].emplace_back( fake );
        }
    }
}

void enchant_cache::force_add( const enchantment &rhs, const Character &guy )
{
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    force_add_with_dialogue( rhs, d );
}

void enchant_cache::force_add( const enchantment &rhs, const monster &mon )
{
    const_dialogue d( get_const_talker_for( mon ), nullptr );
    force_add_with_dialogue( rhs, d );
}

void enchant_cache::force_add( const enchantment &rhs, const vehicle &veh )
{
    const_dialogue d( talker::create( veh ), nullptr );
    force_add_with_dialogue( rhs, d );
}

void enchant_cache::force_add( const enchantment &rhs )
{
    const_dialogue d( nullptr, nullptr );
    force_add_with_dialogue( rhs, d );
}

namespace
{
template<typename Key>
void add_evaluated_enchant_map( std::map<Key, double> &dst,
                                const std::map<Key, dbl_or_var> &src,
                                const const_dialogue &d )
{
    for( const std::pair<const Key, dbl_or_var> &pair_values : src ) {
        dst[pair_values.first] += pair_values.second.evaluate( d );
    }
}

void append_enchant_side_effects( enchant_cache &dst, const enchantment &rhs,
                                  const const_dialogue &d )
{
    for( std::size_t index = 0; index < rhs.special_vision_vector.size(); ++index ) {
        const enchantment::special_vision &struc = rhs.special_vision_vector[index];
        dst.special_vision_vector.emplace_back( enchant_cache::special_vision{
            struc.special_vision_descriptions_vector, struc.condition, struc.range_value( d ),
            struc.precise, struc.ignores_aiming_cone, rhs.id, index } );
    }

    dst.hit_me_effect.insert( dst.hit_me_effect.end(), rhs.hit_me_effect.begin(),
                              rhs.hit_me_effect.end() );
    dst.hit_you_effect.insert( dst.hit_you_effect.end(), rhs.hit_you_effect.begin(),
                               rhs.hit_you_effect.end() );
    dst.ench_effects.insert( rhs.ench_effects.begin(), rhs.ench_effects.end() );

    if( rhs.emitter ) {
        dst.emitter = rhs.emitter;
    }

    for( const enchantment::bodypart_changes &bp : rhs.modified_bodyparts ) {
        dst.modified_bodyparts.emplace_back( bp );
    }

    for( const trait_id &branch : rhs.mutations ) {
        dst.mutations.push_back( branch );
    }

    for( const std::pair<const time_duration, std::vector<fake_spell>> &act_pair :
         rhs.intermittent_activation ) {
        for( const fake_spell &fake : act_pair.second ) {
            dst.intermittent_activation[act_pair.first].emplace_back( fake );
        }
    }

    dst.details.emplace_back( rhs.name.translated(), rhs.description.translated() );
}
} // namespace

void enchant_cache::force_add_with_dialogue( const enchantment &rhs, const const_dialogue &d )
{
    add_evaluated_enchant_map( values_add, rhs.values_add, d );
    // values do not multiply against each other, they add.
    // so +10% and -10% will add to 0%
    add_evaluated_enchant_map( values_multiply, rhs.values_multiply, d );
    add_evaluated_enchant_map( skill_values_add, rhs.skill_values_add, d );
    add_evaluated_enchant_map( skill_values_multiply, rhs.skill_values_multiply, d );
    add_evaluated_enchant_map( custom_values_add, rhs.custom_values_add, d );
    add_evaluated_enchant_map( custom_values_multiply, rhs.custom_values_multiply, d );
    add_evaluated_enchant_map( encumbrance_values_add, rhs.encumbrance_values_add, d );
    add_evaluated_enchant_map( encumbrance_values_multiply, rhs.encumbrance_values_multiply, d );
    add_evaluated_enchant_map( max_hp_values_add, rhs.max_hp_values_add, d );
    add_evaluated_enchant_map( max_hp_values_multiply, rhs.max_hp_values_multiply, d );

    for( const enchantment::limb_score_mod_bp &mod : rhs.limb_score_mods ) {
        if( mod.part.is_null() ) {
            limb_score_add[mod.score] += mod.add.evaluate( d );
            limb_score_multiply[mod.score] += mod.mult.evaluate( d );
        } else {
            limb_score_bp_add[std::make_pair( mod.part, mod.score )] += mod.add.evaluate( d );
            limb_score_bp_multiply[std::make_pair( mod.part, mod.score )] += mod.mult.evaluate( d );
        }
    }

    add_evaluated_enchant_map( damage_values_add, rhs.damage_values_add, d );
    add_evaluated_enchant_map( damage_values_multiply, rhs.damage_values_multiply, d );
    add_evaluated_enchant_map( armor_values_add, rhs.armor_values_add, d );
    add_evaluated_enchant_map( armor_values_multiply, rhs.armor_values_multiply, d );
    add_evaluated_enchant_map( extra_damage_add, rhs.extra_damage_add, d );
    add_evaluated_enchant_map( extra_damage_multiply, rhs.extra_damage_multiply, d );

    for( const enchantment::platform_modifier &modifier : rhs.platform_modifiers ) {
        const double add = modifier.add ? modifier.add( d ) : 0.0;
        const double multiply = modifier.multiply ? modifier.multiply( d ) : 0.0;
        if( modifier.kind == "value" ) {
            const enchant_vals::mod key = io::string_to_enum<enchant_vals::mod>( modifier.target );
            values_add[key] += add;
            values_multiply[key] += multiply;
        } else if( modifier.kind == "skill" ) {
            skill_values_add[skill_id( modifier.target )] += add;
            skill_values_multiply[skill_id( modifier.target )] += multiply;
        } else if( modifier.kind == "custom" ) {
            custom_values_add[modifier.target] += add;
            custom_values_multiply[modifier.target] += multiply;
        } else if( modifier.kind == "encumbrance" ) {
            encumbrance_values_add[bodypart_str_id( modifier.target )] += add;
            encumbrance_values_multiply[bodypart_str_id( modifier.target )] += multiply;
        } else if( modifier.kind == "max_hp" ) {
            max_hp_values_add[bodypart_str_id( modifier.target )] += add;
            max_hp_values_multiply[bodypart_str_id( modifier.target )] += multiply;
        } else if( modifier.kind == "limb_score" ) {
            const limb_score_id score( modifier.target );
            const bodypart_str_id part( modifier.part );
            if( modifier.part.empty() || part.is_null() ) {
                limb_score_add[score] += add;
                limb_score_multiply[score] += multiply;
            } else {
                limb_score_bp_add[ { part, score }] += add;
                limb_score_bp_multiply[ { part, score }] += multiply;
            }
        } else if( modifier.kind == "melee_damage" ) {
            damage_values_add[damage_type_id( modifier.target )] += add;
            damage_values_multiply[damage_type_id( modifier.target )] += multiply;
        } else if( modifier.kind == "incoming_damage" ) {
            armor_values_add[damage_type_id( modifier.target )] += add;
            armor_values_multiply[damage_type_id( modifier.target )] += multiply;
        } else if( modifier.kind == "post_armor_damage" ) {
            extra_damage_add[damage_type_id( modifier.target )] += add;
            extra_damage_multiply[damage_type_id( modifier.target )] += multiply;
        }
    }

    append_enchant_side_effects( *this, rhs, d );
}

void enchant_cache::set_has( enchantment::has value )
{
    active_conditions.first = value;
}

void enchant_cache::add_value_add( enchant_vals::mod value, float add_value )
{
    values_add[value] = add_value;
}

void enchant_cache::add_value_mult( enchant_vals::mod value, float mult_value )
{
    values_multiply[value] = mult_value;
}

void enchant_cache::add_hit_me( const fake_spell &sp )
{
    hit_me_effect.push_back( sp );
}

void enchant_cache::add_hit_you( const fake_spell &sp )
{
    hit_you_effect.push_back( sp );
}

void enchant_cache::activate_passive( Character &guy ) const
{
    // since it's a modifier, need to remove original value from the math
    ccb::domains::character::add_stat_modifier( guy,  ccb::sim::StatId::str, "enchantment:passive",
            "Enchantment",
            static_cast<int>( modify_value( enchant_vals::mod::STRENGTH,
                                            guy.get_str_base() ) - guy.get_str_base() ) );

    ccb::domains::character::add_stat_modifier( guy,  ccb::sim::StatId::dex, "enchantment:passive",
            "Enchantment",
            static_cast<int>( modify_value( enchant_vals::mod::DEXTERITY,
                                            guy.get_dex_base() ) - guy.get_dex_base() ) );

    ccb::domains::character::add_stat_modifier( guy,  ccb::sim::StatId::per, "enchantment:passive",
            "Enchantment",
            static_cast<int>( modify_value( enchant_vals::mod::PERCEPTION,
                                            guy.get_per_base() ) - guy.get_per_base() ) );

    ccb::domains::character::add_stat_modifier( guy,  ccb::sim::StatId::intel, "enchantment:passive",
            "Enchantment",
            static_cast<int>( modify_value( enchant_vals::mod::INTELLIGENCE,
                                            guy.get_int_base() ) - guy.get_int_base() ) );

    guy.mod_num_dodges_bonus( modify_value( enchant_vals::mod::BONUS_DODGE,
                                            guy.get_num_dodges_base() ) - guy.get_num_dodges_base() );

    guy.mod_num_blocks_bonus( modify_value( enchant_vals::mod::BONUS_BLOCK,
                                            guy.get_num_blocks_base() ) - guy.get_num_blocks_base() );

    guy.mod_free_dodges( modify_value( enchant_vals::mod::FREE_DODGES,
                                       guy.get_num_free_dodges() ) - guy.get_num_free_dodges() );

    if( emitter ) {
        ccb::sim::WorldRuntime *const wr = guy.world();
        if( wr != nullptr && wr->active_map_context() != nullptr ) {
            map &here = wr->current_map();
            ccb::domains::maps::emit_field( here, guy.pos_bub( here ), *emitter );
        }
    }
    for( const std::pair<const efftype_id, int> &eff : ench_effects ) {
        guy.add_effect( eff.first, 1_seconds, false, eff.second );
    }
    for( const std::pair<const time_duration, std::vector<fake_spell>> &activation :
         intermittent_activation ) {
        // a random approximation!
        if( guy.world() != nullptr && guy.world()->active_map_context() != nullptr &&
            ccb::sim::random::chance( guy.world(), to_seconds<int>( activation.first ) ) ) {
            const map &here = guy.world()->current_map();
            for( const fake_spell &fake : activation.second ) {
                fake.get_spell( guy, 0 ).cast_all_effects( guy, guy.pos_bub( here ) );
            }
        }
    }
}

void enchant_cache::cast_hit_you( Creature &caster, const Creature &target ) const
{
    for( const fake_spell &sp : hit_you_effect ) {
        cast_enchantment_spell( caster, &target, sp );
    }
}

void enchant_cache::cast_hit_me( Creature &caster, const Creature *target ) const
{
    for( const fake_spell &sp : hit_me_effect ) {
        cast_enchantment_spell( caster, target, sp );
    }
}

void enchant_cache::cast_hit_you( Character &caster, const Creature &target ) const
{
    for( const fake_spell &sp : hit_you_effect ) {
        cast_enchantment_spell( caster, &target, sp );
    }
}

void enchant_cache::cast_hit_me( Character &caster, const Creature *target ) const
{
    for( const fake_spell &sp : hit_me_effect ) {
        cast_enchantment_spell( caster, target, sp );
    }
}

void enchant_cache::cast_enchantment_spell( Creature &caster, const Creature *target,
        const fake_spell &sp ) const
{
    if( caster.world() == nullptr || caster.world()->active_map_context() == nullptr ) {
        return;
    }
    const map &here = caster.world()->current_map();
    // check the chances
    if( !ccb::sim::random::chance( caster.world(),  sp.trigger_once_in ) ) {
        return;
    }

    if( sp.self ) {
        caster.add_msg_player_or_npc( m_good,
                                      sp.trigger_message,
                                      sp.npc_trigger_message,
                                      caster.get_name() );
        sp.get_spell( caster, sp.level ).cast_all_effects( caster, caster.pos_bub( here ) );
    } else if( target != nullptr ) {
        const Creature &trg_crtr = *target;
        const spell &spell_lvl = sp.get_spell( caster, sp.level );
        const tripoint_bub_ms target_pos = trg_crtr.pos_bub( here );
        if( !spell_lvl.is_valid_target( caster, target_pos ) ||
            !spell_lvl.is_target_in_range( caster, target_pos ) ) {
            return;
        }

        caster.add_msg_player_or_npc( m_good,
                                      sp.trigger_message,
                                      sp.npc_trigger_message,
                                      caster.get_name(), trg_crtr.disp_name() );

        spell_lvl.cast_all_effects( caster, target_pos );
    }
}
