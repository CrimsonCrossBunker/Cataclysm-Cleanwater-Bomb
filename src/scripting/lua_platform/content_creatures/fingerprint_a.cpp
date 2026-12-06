#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{
namespace
{

template<typename Value>
void hash_number( std::uint64_t &state, const Value value )
{
    hash_part( state, std::to_string( value ) );
}

void append_foundations_fingerprint(
    const std::vector<monster_flag_registration> &monster_flags,
    const std::vector<species_registration> &species,
    const std::vector<emission_registration> &emissions,
    const std::vector<monster_faction_registration> &monster_factions,
    const std::vector<mutation_type_registration> &mutation_types,
    const std::vector<connect_group_registration> &connect_groups,
    const std::vector<mutation_category_registration> &mutation_categories,
    std::uint64_t &state )
{
    for( const auto &entry : monster_flags ) {
        hash_part( state, "monster_flag" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
    }
    for( const auto &entry : species ) {
        const auto &value = *entry.definition;
        hash_part( state, "species" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.description );
        hash_part( state, value.footsteps );
        hash_part( state, value.bleeds );
        for( const std::string &flag : value.flags ) {
            hash_part( state, flag );
        }
        for( const std::string &trigger : value.anger ) {
            hash_part( state, "anger" );
            hash_part( state, trigger );
        }
        for( const std::string &trigger : value.fear ) {
            hash_part( state, "fear" );
            hash_part( state, trigger );
        }
        for( const std::string &trigger : value.placate ) {
            hash_part( state, "placate" );
            hash_part( state, trigger );
        }
    }
    for( const auto &entry : emissions ) {
        const auto &value = *entry.definition;
        hash_part( state, "emission" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.field );
        hash_number( state, value.intensity );
        hash_number( state, value.quantity );
        hash_number( state, value.chance );
        hash_part( state, value.profile_handler );
    }
    for( const auto &entry : monster_factions ) {
        const auto &value = *entry.definition;
        hash_part( state, "monster_faction" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.base );
        for( const auto &[target, attitude] : value.attitudes ) {
            hash_part( state, target );
            hash_part( state, attitude );
        }
    }
    for( const auto &entry : mutation_types ) {
        hash_part( state, "mutation_type" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
    }
    for( const auto &entry : connect_groups ) {
        hash_part( state, "connect_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
    }
    for( const auto &entry : mutation_categories ) {
        const auto &value = *entry.definition;
        hash_part( state, "mutation_category" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.threshold_mutation );
        hash_part( state, value.mutagen_message );
        hash_part( state, value.memorial_message );
        hash_part( state, value.vitamin );
        hash_number( state, value.threshold_minimum );
        hash_number( state, value.base_removal_chance );
        hash_number( state, value.base_removal_cost_multiplier );
        hash_part( state, value.work_in_progress ? "wip" : "complete" );
        hash_part( state, value.skip_consistency_test ? "skip_test" : "check" );
    }
}

void append_behavior_fingerprint( const std::vector<behavior_registration> &behaviors,
                                  std::uint64_t &state )
{
    for( const auto &entry : behaviors ) {
        hash_part( state, "behavior" );
        hash_part( state, operation_name( entry.operation ) );
        const behavior_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.strategy );
        hash_part( state, value.goal );
        for( const std::string &child : value.children ) {
            hash_part( state, "child" );
            hash_part( state, child );
        }
        for( const behavior_condition_definition_data &condition : value.conditions ) {
            hash_part( state, condition.native ? "native_condition" : "lua_condition" );
            hash_part( state, condition.policy );
            hash_part( state, condition.argument );
            hash_part( state, condition.inverted ? "inverted" : "direct" );
        }
        if( value.score ) {
            hash_part( state, value.score->native ? "native_score" : "lua_score" );
            hash_part( state, value.score->policy );
            hash_part( state, value.score->argument );
        } else {
            hash_part( state, "no_score" );
        }
    }
}

void append_effect_type_modifiers_fingerprint( const effect_type_definition_data &value,
        std::uint64_t &state )
{
    for( const auto &[key, modifier] : value.modifiers ) {
        hash_part( state, key.first );
        hash_part( state, std::to_string( static_cast<int>( key.second ) ) );
        std::ostringstream values;
        values.imbue( std::locale::classic() );
        values << std::hexfloat << modifier.base << ',' << modifier.per_intensity << ','
               << modifier.resisted_base << ',' << modifier.resisted_per_intensity;
        hash_part( state, values.str() );
    }
    for( const vitamin_rate_effect &vitamin : value.vitamin_modifiers ) {
        hash_part( state, "vitamin" );
        hash_part( state, vitamin.vitamin.str() );
        const auto hash_profile = [&]( const auto & rates, const auto & ticks,
        const auto & absorption ) {
            hash_part( state, std::to_string( rates.size() ) );
            for( const auto &[minimum, maximum] : rates ) {
                hash_part( state, std::to_string( minimum ) );
                hash_part( state, std::to_string( maximum ) );
            }
            hash_part( state, std::to_string( ticks.size() ) );
            for( const time_duration tick : ticks ) {
                hash_part( state, std::to_string( to_turns<int>( tick ) ) );
            }
            hash_part( state, std::to_string( absorption.size() ) );
            for( const float factor : absorption ) {
                std::ostringstream number;
                number.imbue( std::locale::classic() );
                number << std::hexfloat << factor;
                hash_part( state, number.str() );
            }
        };
        hash_profile( vitamin.rate, vitamin.tick, vitamin.absorb_mult );
        hash_profile( vitamin.red_rate, vitamin.red_tick, vitamin.red_absorb_mult );
    }
    for( const limb_score_effect &modifier : value.limb_score_modifiers ) {
        hash_part( state, "limb_score" );
        hash_part( state, modifier.score_id.str() );
        std::ostringstream values;
        values.imbue( std::locale::classic() );
        values << std::hexfloat << modifier.mod << ',' << modifier.red_mod << ','
               << modifier.scaling << ',' << modifier.red_scaling;
        hash_part( state, values.str() );
    }
    for( const effect_dur_mod &modifier : value.duration_modifiers ) {
        hash_part( state, "on_hit_effect_duration" );
        hash_part( state, modifier.effect_id.str() );
        std::ostringstream multiplier;
        multiplier.imbue( std::locale::classic() );
        multiplier << std::hexfloat << modifier.modifier;
        hash_part( state, multiplier.str() );
        hash_part( state, modifier.same_bp ? "same_part" : "any_part" );
    }
}

void append_effect_type_flags_fingerprint( const effect_type_definition_data &value,
        std::uint64_t &state )
{
    hash_part( state, value.apply_memorial_log );
    hash_part( state, value.remove_memorial_log );
    hash_part( state, value.blood_analysis_description );
    hash_part( state, std::to_string( value.maximum_intensity ) );
    if( value.maximum_effective_intensity != 0 ) {
        hash_part( state, "maximum_effective_intensity" );
        hash_part( state, std::to_string( value.maximum_effective_intensity ) );
    }
    hash_part( state, std::to_string( value.maximum_duration_turns ) );
    hash_part( state, std::to_string( value.intensity_duration_turns ) );
    hash_part( state, std::to_string( value.duration_add_percent ) );
    hash_part( state, std::to_string( value.intensity_add_value ) );
    hash_part( state, std::to_string( value.intensity_decay_step ) );
    hash_part( state, std::to_string( value.intensity_decay_tick ) );
    hash_part( state, value.intensity_decay_removes ? "decay_removes" : "decay_keeps" );
    hash_part( state, value.main_parts_only ? "main_parts" : "all_parts" );
    hash_part( state, value.pain_sizing ? "pain_sizing" : "fixed_pain" );
    hash_part( state, value.hurt_sizing ? "hurt_sizing" : "fixed_hurt" );
    if( value.painkiller_addiction_reduces ) {
        hash_part( state, "painkiller_addiction_reduces" );
    }
    hash_part( state, value.show_in_info ? "show_info" : "hide_info" );
    hash_part( state, value.show_intensity ? "show_intensity" : "hide_intensity" );
    hash_part( state, value.part_descriptions ? "part_descriptions" : "global_descriptions" );
    const auto hash_ids = [&]( const std::string_view kind, const auto & ids ) {
        for( const std::string &id : ids ) {
            hash_part( state, kind );
            hash_part( state, id );
        }
    };
    hash_ids( "flag", value.flags );
    hash_ids( "immune_character_flag", value.immune_character_flags );
    hash_ids( "immune_bodypart_flag", value.immune_bodypart_flags );
    hash_ids( "resist_trait", value.resist_traits );
    for( const auto &[id, optional] : value.resist_effects ) {
        hash_part( state, optional ? "resist_optional_effect" : "resist_effect" );
        hash_part( state, id );
    }
    for( const auto &[id, optional] : value.removes_effects ) {
        hash_part( state, optional ? "removes_optional_effect" : "removes_effect" );
        hash_part( state, id );
    }
    for( const auto &[id, optional] : value.blocks_effects ) {
        hash_part( state, optional ? "blocks_optional_effect" : "blocks_effect" );
        hash_part( state, id );
    }
    hash_ids( "enchantment", value.enchantments );
}

void append_effect_type_fingerprint( const std::vector<effect_type_registration> &effect_types,
                                     std::uint64_t &state )
{
    for( const auto &entry : effect_types ) {
        hash_part( state, "effect_type" );
        hash_part( state, operation_name( entry.operation ) );
        const effect_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        for( const authored_text &text : value.names ) {
            hash_part( state, "name" );
            hash_part( state, text );
        }
        if( !value.speed_name.empty() ) {
            hash_part( state, "speed_name" );
            hash_part( state, value.speed_name );
        }
        for( const authored_text &text : value.descriptions ) {
            hash_part( state, "description" );
            hash_part( state, text );
        }
        for( const authored_text &text : value.reduced_descriptions ) {
            hash_part( state, "reduced_description" );
            hash_part( state, text );
        }
        hash_part( state, value.remove_message );
        hash_part( state, value.apply_message );
        hash_part( state, value.death_message );
        hash_part( state, value.rating );
        for( const auto &[text, rating] : value.apply_messages ) {
            hash_part( state, "apply_message" );
            hash_part( state, text );
            hash_part( state, std::to_string( static_cast<int>( rating ) ) );
        }
        for( const auto &[text, rating] : value.decay_messages ) {
            hash_part( state, "decay_message" );
            hash_part( state, text );
            hash_part( state, std::to_string( static_cast<int>( rating ) ) );
        }
        for( const auto &[text, weight] : value.miss_messages ) {
            hash_part( state, "miss_message" );
            hash_part( state, text );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, value.death_event );
        hash_part( state, value.harmful_cough ? "harmful_cough" : "harmless_cough" );
        if( value.monster_only_death_roll ) {
            hash_part( state, "monster_death_roll" );
        }
        for( const auto &[numerator, denominator] : value.death_chances ) {
            hash_part( state, "death_chance" );
            hash_part( state, std::to_string( numerator ) );
            hash_part( state, std::to_string( denominator ) );
        }
        for( const auto &[numerator, denominator] : value.resisted_death_chances ) {
            hash_part( state, "resisted_death_chance" );
            hash_part( state, std::to_string( numerator ) );
            hash_part( state, std::to_string( denominator ) );
        }
        append_effect_type_modifiers_fingerprint( value, state );
        append_effect_type_flags_fingerprint( value, state );
    }
}

void append_sub_body_part_fingerprint(
    const std::vector<sub_body_part_registration> &sub_body_parts, std::uint64_t &state )
{
    for( const auto &entry : sub_body_parts ) {
        hash_part( state, "sub_body_part" );
        hash_part( state, operation_name( entry.operation ) );
        const sub_body_part_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.plural_name );
        hash_part( state, value.parent );
        hash_part( state, value.opposite );
        hash_part( state, value.side );
        hash_part( state, value.secondary ? "secondary" : "primary" );
        hash_part( state, std::to_string( value.maximum_coverage ) );
        hash_part( state, value.similar_body_part );
        if( value.locations_under ) {
            if( value.locations_under->empty() ) {
                hash_part( state, "no_locations_under" );
            }
            for( const std::string &location : *value.locations_under ) {
                hash_part( state, "under" );
                hash_part( state, location );
            }
        }
        for( const auto &[damage_id, amount] : value.unarmed_damage ) {
            hash_part( state, damage_id );
            hash_part( state, std::to_string( amount ) );
        }
    }
}

void append_wound_type_fingerprint( const std::vector<wound_type_registration> &wound_types,
                                    std::uint64_t &state )
{
    for( const auto &entry : wound_types ) {
        hash_part( state, "wound" );
        hash_part( state, operation_name( entry.operation ) );
        const wound_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.plural_name );
        hash_part( state, value.description );
        hash_part( state, std::to_string( value.pain_min ) );
        hash_part( state, std::to_string( value.pain_max ) );
        hash_part( state, std::to_string( value.healing_min_turns ) );
        hash_part( state, std::to_string( value.healing_max_turns ) );
        hash_part( state, std::to_string( value.damage_min ) );
        hash_part( state, std::to_string( value.damage_max ) );
        hash_part( state, std::to_string( value.weight ) );
        hash_part( state, std::to_string( value.per_part_limit ) );
        hash_part( state, value.required_body_part_flag );
        hash_part( state, value.forbidden_body_part_flag );
        for( const std::string &damage_type : value.damage_types ) {
            hash_part( state, "damage_type" );
            hash_part( state, damage_type );
        }
        for( const wound_limb_score_definition_data &score : value.limb_scores ) {
            hash_part( state, "limb_score" );
            hash_part( state, score.id );
            hash_part( state, std::to_string( score.penalty ) );
        }
        for( const wound_progression_definition_data &progression : value.progressions ) {
            hash_part( state, "progression" );
            hash_part( state, progression.id );
            hash_part( state, std::to_string( progression.chance ) );
        }
        for( const std::string &kind : value.required_body_part_types ) {
            hash_part( state, "require_body_part_type" );
            hash_part( state, kind );
        }
        for( const std::string &kind : value.forbidden_body_part_types ) {
            hash_part( state, "forbid_body_part_type" );
            hash_part( state, kind );
        }
    }
}

void append_body_part_scalars_fingerprint( const body_part_definition_data &value,
        std::uint64_t &state )
{
    hash_part( state, value.smash_message );
    hash_part( state, value.legacy_id );
    hash_part( state, value.similar_body_part );
    hash_part( state, value.winded_effect );
    hash_part( state, value.no_power_effect );
    hash_part( state, value.feels_discomfort ? "discomfort" : "no_discomfort" );
    hash_number( state, value.health_scaling.str_mod );
    hash_number( state, value.health_scaling.dex_mod );
    hash_number( state, value.health_scaling.int_mod );
    hash_number( state, value.health_scaling.per_mod );
    hash_number( state, value.health_scaling.health_mod );
    hash_number( state, value.heal_bonus );
    hash_number( state, value.mend_rate );
    hash_number( state, value.drench_increment );
    hash_number( state, value.drying_rate );
    hash_number( state, value.wet_morale );
    hash_number( state, value.ugliness );
    hash_number( state, value.ugliness_mandatory );
    hash_number( state, value.environmental_protection );
    hash_number( state, value.fire_warmth_c );
    hash_number( state, value.minimum_temperature_c );
    hash_number( state, value.maximum_temperature_c );
    hash_number( state, value.smash_efficiency );
    hash_number( state, value.pain_multiplier );
    hash_number( state, value.hot_morale );
    hash_number( state, value.cold_morale );
    hash_number( state, value.squeamish_penalty );
    hash_number( state, value.bionic_slots );
    hash_number( state, value.encumbrance_threshold );
    hash_number( state, value.encumbrance_limit );
    hash_number( state, value.health_limit );
    hash_number( state, value.technique_encumbrance_limit );
    hash_number( state, value.bmi_encumbrance_threshold );
    hash_number( state, value.bmi_encumbrance_scalar );
    hash_number( state, value.power_efficiency );
}

void append_body_part_fingerprint( const std::vector<body_part_registration> &body_parts,
                                   std::uint64_t &state )
{
    for( const auto &entry : body_parts ) {
        hash_part( state, "body_part" );
        hash_part( state, operation_name( entry.operation ) );
        const body_part_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.plural_name );
        hash_part( state, value.accusative );
        hash_part( state, value.plural_accusative );
        hash_part( state, value.heading );
        hash_part( state, value.plural_heading );
        hash_part( state, value.encumbrance_text );
        hash_part( state, value.hp_bar_text );
        hash_part( state, value.main_part );
        hash_part( state, value.connected_to );
        hash_part( state, value.opposite );
        hash_part( state, value.side );
        hash_part( state, std::to_string( value.hit_size ) );
        hash_part( state, std::to_string( value.hit_difficulty ) );
        hash_part( state, std::to_string( value.base_health ) );
        hash_part( state, std::to_string( value.drench_capacity ) );
        hash_part( state, value.limb ? "limb" : "not_limb" );
        hash_part( state, value.vital ? "vital" : "not_vital" );
        for( const std::string &sub_part : value.sub_parts ) {
            hash_part( state, "sub_part" );
            hash_part( state, sub_part );
        }
        for( const auto &[kind, weight] : value.limb_types ) {
            hash_part( state, kind );
            hash_part( state, std::to_string( weight ) );
        }
        for( const auto &[damage_id, amount] : value.armor ) {
            hash_part( state, "armor" );
            hash_part( state, damage_id );
            hash_part( state, std::to_string( amount ) );
        }
        for( const damage_unit &damage : value.unarmed_damage ) {
            hash_part( state, "unarmed" );
            hash_part( state, damage.type.str() );
            hash_number( state, damage.amount );
            hash_number( state, damage.res_pen );
        }
        append_body_part_scalars_fingerprint( value, state );
        for( const std::string &flag : value.conditional_flags ) {
            hash_part( state, "conditional_flag" );
            hash_part( state, flag );
        }
        for( const matec_id &technique : value.techniques ) {
            hash_part( state, "technique" );
            hash_part( state, technique.str() );
        }
        for( const auto &[weight, encumbrance] : value.encumbrance_per_weight ) {
            hash_part( state, "encumbrance_per_weight" );
            hash_number( state, units::to_milligram( weight ) );
            hash_number( state, encumbrance );
        }
        for( const bp_onhit_effect &effect : value.hit_effects ) {
            hash_part( state, "hit_effect" );
            hash_part( state, effect.id.str() );
            hash_part( state, effect.dtype.str() );
            hash_part( state, effect.global ? "global" : "local" );
            hash_number( state, effect.dmg_threshold );
            hash_number( state, effect.scale_increment );
            hash_number( state, effect.chance );
            hash_number( state, effect.chance_dmg_scaling );
            hash_number( state, effect.intensity );
            hash_number( state, effect.intensity_dmg_scaling );
            hash_number( state, effect.max_intensity );
            hash_number( state, effect.duration );
            hash_number( state, effect.duration_dmg_scaling );
            hash_number( state, effect.max_duration );
        }
        for( const std::string &flag : value.flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
        for( const auto &[score_id, score] : value.limb_scores ) {
            hash_part( state, score_id );
            hash_part( state, std::to_string( score.score ) );
            hash_part( state, std::to_string( score.maximum ) );
        }
        for( const body_part_quality_definition_data &quality : value.qualities ) {
            hash_part( state, quality.id );
            hash_part( state, std::to_string( quality.level ) );
            hash_part( state, std::to_string( quality.disable_fraction ) );
        }
    }
}

} // namespace

void creatures_content_transaction::impl::append_fingerprint_early(
    const creatures_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    if( phase == creatures_content_fingerprint_phase::foundations ) {
        append_foundations_fingerprint( monster_flags, species, emissions, monster_factions,
                                        mutation_types, connect_groups, mutation_categories,
                                        state );
    } else if( phase == creatures_content_fingerprint_phase::behavior ) {
        append_behavior_fingerprint( behaviors, state );
    } else if( phase == creatures_content_fingerprint_phase::effect_type ) {
        append_effect_type_fingerprint( effect_types, state );
    } else if( phase == creatures_content_fingerprint_phase::sub_body_part ) {
        append_sub_body_part_fingerprint( sub_body_parts, state );
    } else if( phase == creatures_content_fingerprint_phase::wound_type ) {
        append_wound_type_fingerprint( wound_types, state );
    } else if( phase == creatures_content_fingerprint_phase::body_part ) {
        append_body_part_fingerprint( body_parts, state );
    }
}

void creatures_content_transaction::append_fingerprint(
    const creatures_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    switch( phase ) {
        case creatures_content_fingerprint_phase::foundations:
        case creatures_content_fingerprint_phase::behavior:
        case creatures_content_fingerprint_phase::effect_type:
        case creatures_content_fingerprint_phase::sub_body_part:
        case creatures_content_fingerprint_phase::wound_type:
        case creatures_content_fingerprint_phase::body_part:
            pimpl_->append_fingerprint_early( phase, state );
            break;
        case creatures_content_fingerprint_phase::anatomy:
        case creatures_content_fingerprint_phase::monster:
        case creatures_content_fingerprint_phase::field_type:
        case creatures_content_fingerprint_phase::monster_attack:
        case creatures_content_fingerprint_phase::weakpoint_set:
        case creatures_content_fingerprint_phase::morale_type:
        case creatures_content_fingerprint_phase::disease_type:
        case creatures_content_fingerprint_phase::wound_fix:
        case creatures_content_fingerprint_phase::mutation:
            pimpl_->append_fingerprint_late( phase, state );
            break;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_creatures.h"

namespace cata::lua_platform
{

void creatures_content_transaction::append_fingerprint(
    creatures_content_fingerprint_phase, std::uint64_t & ) const {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
