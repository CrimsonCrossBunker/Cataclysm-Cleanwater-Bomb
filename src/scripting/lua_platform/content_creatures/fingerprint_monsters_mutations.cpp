#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

template<typename T>
void hash_number( std::uint64_t &state, const T value )
{
    hash_part( state, std::to_string( value ) );
}

template<typename Values>
void hash_strings( std::uint64_t &state, const Values &values )
{
    for( const auto &value : values ) {
        hash_part( state, value );
    }
}

void hash_labeled_ids(
    std::uint64_t &state, const std::string_view label,
    const std::set<std::string> &ids )
{
    for( const std::string &id : ids ) {
        hash_part( state, label );
        hash_part( state, id );
    }
}

void hash_labeled_int_map(
    std::uint64_t &state, const std::string_view label,
    const std::map<std::string, std::int64_t> &values )
{
    for( const auto &[id, amount] : values ) {
        hash_part( state, label );
        hash_part( state, id );
        hash_part( state, std::to_string( amount ) );
    }
}

void append_anatomy_fingerprint(
    const std::vector<anatomy_registration> &anatomies,
    const std::vector<body_graph_registration> &body_graphs,
    std::uint64_t &state )
{
    for( const auto &entry : anatomies ) {
        hash_part( state, "anatomy" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const std::string &part : entry.definition->parts ) {
            hash_part( state, part );
        }
    }
    for( const auto &entry : body_graphs ) {
        hash_part( state, "body_graph" );
        hash_part( state, operation_name( entry.operation ) );
        const body_graph_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.parent_body_part );
        hash_part( state, value.mirror );
        hash_part( state, value.label_fill );
        hash_part( state, value.fill_symbol );
        hash_part( state, value.fill_color );
        for( const std::string &row : value.rows ) {
            hash_part( state, "row" );
            hash_part( state, row );
        }
        for( const std::string &row : value.fill_rows ) {
            hash_part( state, "fill_row" );
            hash_part( state, row );
        }
        for( const body_graph_part_definition_data &part : value.parts ) {
            hash_part( state, part.symbol );
            hash_part( state, part.nested_graph );
            hash_part( state, part.selected_color );
            hash_part( state, part.display_symbol );
            for( const std::string &id : part.body_parts ) {
                hash_part( state, "body" );
                hash_part( state, id );
            }
            for( const std::string &id : part.sub_body_parts ) {
                hash_part( state, "sub_body" );
                hash_part( state, id );
            }
        }
    }
}

void append_monster_scalars_fingerprint(
    const monster_definition_data &value, std::uint64_t &state )
{
    hash_part( state, value.id );
    hash_part( state, value.copy_from );
    for( const std::string &option : value.authored_options ) {
        hash_part( state, "authored_option" );
        hash_part( state, option );
    }
    hash_part( state, value.defense );
    hash_part( state, std::to_string( value.defense_chance ) );
    hash_part( state, value.name );
    hash_part( state, value.plural_name );
    hash_part( state, value.description );
    hash_part( state, value.symbol );
    hash_part( state, value.color );
    if( value.color_grading ) {
        hash_part( state, "color_grading_mask" );
        hash_part( state, color_grading_mask_fingerprint( *value.color_grading ) );
    }
    hash_part( state, value.looks_like );
    hash_part( state, value.body_type );
    hash_part( state, value.default_faction );
    hash_part( state, value.harvest );
    hash_part( state, value.dissect );
    hash_part( state, value.decay );
    hash_part( state, value.speed_description );
    hash_part( state, value.death_drops );
    hash_part( state, value.death_corpse_type );
    hash_part( state, value.death_message );
    hash_part( state, std::to_string( value.volume_ml ) );
    hash_part( state, std::to_string( value.weight_grams ) );
    hash_part( state, value.phase );
    hash_part( state, std::to_string( value.difficulty_adjustment ) );
    hash_part( state, std::to_string( value.hp ) );
    hash_part( state, std::to_string( value.speed ) );
    hash_part( state, std::to_string( value.aggression ) );
    hash_part( state, std::to_string( value.morale ) );
    hash_part( state, std::to_string( value.tracking_distance ) );
    hash_part( state, std::to_string( value.attack_cost ) );
    hash_part( state, std::to_string( value.grab_strength ) );
    hash_part( state, std::to_string( value.melee_skill ) );
    hash_part( state, std::to_string( value.melee_dice ) );
    hash_part( state, std::to_string( value.melee_sides ) );
    hash_part( state, std::to_string( value.melee_armor_penetration ) );
    hash_part( state, std::to_string( value.dodge ) );
    hash_part( state, std::to_string( value.vision_day ) );
    hash_part( state, std::to_string( value.vision_night ) );
    hash_part( state, std::to_string( value.regenerates ) );
    hash_part( state, std::to_string( value.bleed_rate ) );
    hash_part( state, std::to_string( value.status_chance_multiplier ) );
    hash_part( state, std::to_string( value.luminance ) );
    hash_part( state, value.regenerates_in_dark ? "dark_regen" : "no_dark_regen" );
    hash_part( state, value.regenerates_morale ? "morale_regen" : "no_morale_regen" );
    hash_part( state, value.aggressive_to_characters ? "character_aggro" : "selective_aggro" );
}

void append_monster_collections_fingerprint(
    const monster_definition_data &value, std::uint64_t &state )
{
    for( const auto &[id, portions] : value.materials ) {
        hash_part( state, "material" );
        hash_part( state, id );
        hash_part( state, std::to_string( portions ) );
    }
    hash_labeled_ids( state, "species", value.species );
    hash_labeled_ids( state, "category", value.categories );
    hash_labeled_ids( state, "flag", value.flags );
    hash_labeled_ids( state, "track_scent", value.tracked_scents );
    hash_labeled_ids( state, "ignore_scent", value.ignored_scents );
    hash_labeled_ids( state, "anger", value.anger_triggers );
    hash_labeled_ids( state, "fear", value.fear_triggers );
    hash_labeled_ids( state, "placate", value.placate_triggers );
    for( const auto &[id, amount] : value.armor ) {
        hash_part( state, "armor" );
        hash_part( state, id );
        hash_part( state, std::to_string( amount ) );
    }
    for( const auto &[id, damage] : value.melee_damage ) {
        hash_part( state, "melee_damage" );
        hash_part( state, id );
        hash_part( state, std::to_string( damage.amount ) );
        hash_part( state, std::to_string( damage.armor_penetration ) );
    }
    for( const monster_attack_reference_definition_data &attack : value.attacks ) {
        hash_part( state, "attack" );
        hash_part( state, attack.id );
        hash_part( state, attack.cooldown ? std::to_string( *attack.cooldown ) :
                   "native_cooldown" );
    }
    for( const auto &[attack_id, handler_id] : value.attack_handlers ) {
        hash_part( state, attack_id );
        hash_part( state, handler_id );
    }
    for( const std::string &set : value.weakpoint_sets ) {
        hash_part( state, "weakpoint_set" );
        hash_part( state, set );
    }
    for( const ::weakpoint_family &family : value.weakpoint_families ) {
        hash_part( state, "weakpoint_family" );
        hash_part( state, family.id );
        hash_part( state, family.proficiency.str() );
        hash_part( state, family.bonus ? std::to_string( *family.bonus ) : "native_bonus" );
        hash_part( state, family.penalty ? std::to_string( *family.penalty ) : "native_penalty" );
    }
    hash_labeled_int_map( state, "emission", value.emissions );
    hash_labeled_int_map( state, "starting_ammo", value.starting_ammo );
    hash_labeled_int_map( state, "regeneration_modifier", value.regeneration_modifiers );
    for( const std::string &goal : value.goals ) {
        hash_part( state, "goal" );
        hash_part( state, goal );
    }
    hash_part( state, value.death_handler );
}

void append_monster_fingerprint(
    const std::map<std::string, std::string> &monster_death_bindings,
    const std::vector<monster_registration> &monsters,
    std::uint64_t &state )
{
    for( const auto &[id, handler] : monster_death_bindings ) {
        hash_part( state, "monster_death_binding" );
        hash_part( state, id );
        hash_part( state, handler );
    }
    for( const auto &entry : monsters ) {
        hash_part( state, "monster" );
        hash_part( state, operation_name( entry.operation ) );
        append_monster_scalars_fingerprint( *entry.definition, state );
        append_monster_collections_fingerprint( *entry.definition, state );
    }
}

void append_field_type_fingerprint(
    const std::vector<field_type_registration> &field_types, std::uint64_t &state )
{
    for( const auto &entry : field_types ) {
        hash_part( state, "field_type" );
        hash_part( state, operation_name( entry.operation ) );
        const field_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, std::to_string( value.underwater_age_speedup_turns ) );
        hash_part( state, std::to_string( value.outdoor_age_speedup_turns ) );
        hash_part( state, std::to_string( value.decay_amount_factor ) );
        hash_part( state, std::to_string( value.percent_spread ) );
        hash_part( state, std::to_string( value.gas_absorption_turns ) );
        hash_part( state, std::to_string( value.priority ) );
        hash_part( state, std::to_string( value.half_life_turns ) );
        hash_part( state, value.phase );
        hash_part( state, value.description_affix );
        hash_part( state, value.wandering_field );
        hash_part( state, value.looks_like );
        hash_part( state, value.splattering ? "splattering" : "not_splattering" );
        hash_part( state, value.has_fire ? "fire" : "not_fire" );
        hash_part( state, value.has_acid ? "acid" : "not_acid" );
        hash_part( state, value.has_electricity ? "electricity" : "not_electricity" );
        hash_part( state, value.has_fume ? "fume" : "not_fume" );
        hash_part( state, value.moppable ? "moppable" : "not_moppable" );
        hash_part( state, value.accelerated_decay ? "accelerated" : "normal_decay" );
        hash_part( state, value.display_items ? "display_items" : "hide_items" );
        hash_part( state, value.display_field ? "display_field" : "hide_field" );
        hash_part( state, value.linear_half_life ? "linear" : "nonlinear" );
        hash_part( state, value.indestructible ? "indestructible" : "destructible" );
        hash_part( state, value.mopsafe ? "mopsafe" : "not_mopsafe" );
        hash_part( state, value.decrease_intensity_on_contact ?
                   "contact_decrease" : "contact_stable" );
        for( const std::string &id : value.immune_monsters ) {
            hash_part( state, "immune_monster" );
            hash_part( state, id );
        }
        for( const std::string &id : value.blocked_monsters ) {
            hash_part( state, "blocked_monster" );
            hash_part( state, id );
        }
        for( const field_intensity_definition_data &level : value.intensity_levels ) {
            hash_part( state, level.name );
            hash_part( state, level.symbol );
            hash_part( state, level.color );
            hash_part( state, level.dangerous ? "dangerous" : "safe" );
            hash_part( state, level.transparent ? "transparent" : "opaque" );
            hash_part( state, std::to_string( level.move_cost ) );
            hash_part( state, std::to_string( level.upgrade_chance ) );
            hash_part( state, std::to_string( level.upgrade_duration_turns ) );
            hash_part( state, std::to_string( level.light_emitted ) );
            hash_part( state, std::to_string( level.local_light_override ) );
            hash_part( state, std::to_string( level.translucency ) );
            hash_part( state, std::to_string( level.concentration ) );
            hash_part( state, std::to_string( level.convection_temperature_modifier ) );
            hash_part( state, std::to_string( level.scent_neutralization ) );
            for( const field_effect_definition_data &effect : level.effects ) {
                hash_part( state, effect.effect );
                hash_part( state, std::to_string( effect.duration_min_turns ) );
                hash_part( state, std::to_string( effect.duration_max_turns ) );
                hash_part( state, std::to_string( effect.intensity ) );
                hash_part( state, effect.body_part );
                hash_part( state, effect.environmental ? "environmental" : "direct" );
                hash_part( state, effect.message );
                hash_part( state, effect.npc_message );
            }
        }
    }
}

void append_monster_attack_fingerprint(
    const std::vector<monster_attack_registration> &monster_attacks, std::uint64_t &state )
{
    for( const auto &entry : monster_attacks ) {
        hash_part( state, "monster_attack" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->cooldown ) );
        hash_part( state, entry.definition->handler );
        if( entry.definition->melee ) {
            const monster_melee_definition &melee = *entry.definition->melee;
            hash_part( state, "melee" );
            hash_part( state, entry.definition->hit_handler );
            hash_part( state, std::to_string( melee.move_cost ) );
            hash_part( state, std::to_string( melee.minimum_hit_size ) );
            hash_part( state, melee.dodgeable ? "dodgeable" : "unavoidable" );
            hash_part( state, melee.blockable ? "blockable" : "unblockable" );
            if( melee.damage ) {
                hash_part( state, "explicit_damage" );
                for( const monster_melee_damage_definition &unit : *melee.damage ) {
                    hash_part( state, unit.type );
                    hash_part( state, std::to_string( unit.amount ) );
                    hash_part( state, std::to_string( unit.armor_penetration ) );
                    hash_part( state, std::to_string( unit.armor_multiplier ) );
                }
            }
            for( const auto &message : melee.messages ) {
                hash_part( state, message ? "custom_message" : "default_message" );
                if( message ) {
                    hash_part( state, *message );
                }
            }
        }
    }
}

void append_weakpoint_set_fingerprint(
    const std::vector<weakpoint_set_registration> &weakpoint_sets, std::uint64_t &state )
{
    const auto hash_damage_map = [&state]( const std::string_view kind,
    const std::map<std::string, double> &values ) {
        for( const auto &[damage_id, amount] : values ) {
            hash_part( state, kind );
            hash_part( state, damage_id );
            hash_part( state, std::to_string( amount ) );
        }
    };
    for( const auto &entry : weakpoint_sets ) {
        hash_part( state, "weakpoint_set" );
        hash_part( state, operation_name( entry.operation ) );
        const weakpoint_set_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        for( const weakpoint_definition_data &point : value.weakpoints ) {
            hash_part( state, point.id );
            hash_part( state, point.name );
            hash_part( state, std::to_string( point.coverage ) );
            hash_part( state, point.good ? "good" : "neutral" );
            hash_part( state, point.head ? "head" : "not_head" );
            hash_damage_map( "armor_multiplier", point.armor_multipliers );
            hash_damage_map( "armor_penalty", point.armor_penalties );
            hash_damage_map( "damage_multiplier", point.damage_multipliers );
            hash_damage_map( "critical_multiplier", point.critical_multipliers );
            for( const weakpoint_effect_definition_data &effect : point.effects ) {
                hash_part( state, effect.effect );
                hash_part( state, std::to_string( effect.chance ) );
                hash_part( state, effect.permanent ? "permanent" : "temporary" );
                hash_part( state, std::to_string( effect.duration_min_turns ) );
                hash_part( state, std::to_string( effect.duration_max_turns ) );
                hash_part( state, std::to_string( effect.intensity_min ) );
                hash_part( state, std::to_string( effect.intensity_max ) );
                hash_part( state, std::to_string( effect.damage_required_min ) );
                hash_part( state, std::to_string( effect.damage_required_max ) );
                hash_part( state, effect.message );
                hash_part( state, effect.handler );
            }
        }
    }
}

void append_morale_and_disease_fingerprint(
    const creatures_content_fingerprint_phase phase,
    const std::vector<morale_type_registration> &morale_types,
    const std::vector<disease_type_registration> &disease_types,
    std::uint64_t &state )
{
    if( phase == creatures_content_fingerprint_phase::morale_type ) {
        for( const auto &entry : morale_types ) {
            hash_part( state, "morale_type" );
            hash_part( state, operation_name( entry.operation ) );
            hash_part( state, entry.definition->id );
            hash_part( state, entry.definition->text );
            hash_part( state, entry.definition->permanent ? "permanent" : "temporary" );
        }
        return;
    }
    for( const auto &entry : disease_types ) {
        hash_part( state, "disease_type" );
        hash_part( state, operation_name( entry.operation ) );
        const disease_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.symptoms );
        hash_part( state, std::to_string( value.minimum_duration_turns ) );
        hash_part( state, std::to_string( value.maximum_duration_turns ) );
        hash_part( state, std::to_string( value.minimum_intensity ) );
        hash_part( state, std::to_string( value.maximum_intensity ) );
        hash_part( state, value.health_threshold ?
                   std::to_string( *value.health_threshold ) : "no_health_threshold" );
        for( const std::string &body_part : value.affected_body_parts ) {
            hash_part( state, body_part );
        }
    }
}

void append_wound_fix_fingerprint(
    const std::vector<wound_fix_registration> &wound_fixes, std::uint64_t &state )
{
    for( const auto &entry : wound_fixes ) {
        hash_part( state, "wound_fix" );
        hash_part( state, operation_name( entry.operation ) );
        const wound_fix_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, value.success_message );
        hash_part( state, std::to_string( value.duration_turns ) );
        hash_part( state, std::to_string( value.health_delta ) );
        for( const auto &[skill, level] : value.skills ) {
            hash_part( state, "skill" );
            hash_part( state, skill );
            hash_part( state, std::to_string( level ) );
        }
        for( const wound_fix_proficiency_definition_data &proficiency : value.proficiencies ) {
            hash_part( state, "proficiency" );
            hash_part( state, proficiency.id );
            hash_part( state, std::to_string( proficiency.multiplier ) );
            hash_part( state, proficiency.mandatory ? "mandatory" : "optional" );
        }
        for( const std::string &wound_id : value.wounds_removed ) {
            hash_part( state, "removes" );
            hash_part( state, wound_id );
        }
        for( const std::string &wound_id : value.wounds_added ) {
            hash_part( state, "adds" );
            hash_part( state, wound_id );
        }
        for( const wound_fix_requirement_definition_data &requirement : value.requirements ) {
            hash_part( state, "requires" );
            hash_part( state, requirement.id );
            hash_part( state, std::to_string( requirement.count ) );
        }
    }
}

void append_mutation_fingerprint(
    const std::vector<mutation_registration> &mutations, std::uint64_t &state )
{
    for( const auto &entry : mutations ) {
        const auto &value = *entry.definition;
        hash_part( state, "mutation" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.description );
        hash_part( state, "activation_message" );
        hash_part( state, value.activation_message );
        if( !value.activation_handler.empty() ) {
            hash_part( state, "on_activate" );
            hash_part( state, value.activation_handler );
            hash_part( state, value.activation_stays_on ? "stays_on" : "one_shot" );
        }
        if( !value.deactivation_handler.empty() ) {
            hash_part( state, "on_deactivate" );
            hash_part( state, value.deactivation_handler );
        }
        if( value.transform ) {
            hash_part( state, "transform_message" );
            hash_part( state, value.transform->message );
        } else {
            hash_part( state, "no_transform" );
        }
        for( const mutation_variant_definition_data &variant : value.variants ) {
            hash_part( state, "variant_name" );
            hash_part( state, variant.id );
            hash_part( state, variant.name );
            hash_part( state, "variant_description" );
            hash_part( state, variant.description );
        }
        hash_number( state, value.points );
        hash_number( state, value.vitamin_cost );
        hash_number( state, value.visibility );
        hash_number( state, value.ugliness );
        hash_number( state, value.activation_cost );
        hash_number( state, value.cooldown_turns );
        hash_number( state, value.bodytemp_min );
        hash_number( state, value.bodytemp_max );
        hash_part( state, value.starting_trait ? "starting" : "not_starting" );
        hash_part( state, value.active ? "active" : "inactive" );
        hash_part( state, value.threshold ? "threshold" : "normal" );
        hash_strings( state, value.initial_martial_arts );
        hash_strings( state, value.threshold_substitutes );
        hash_strings( state, value.prereqs );
        hash_strings( state, value.prereqs2 );
        hash_strings( state, value.threshold_requirements );
        hash_strings( state, value.cancels );
        hash_strings( state, value.replacements );
        hash_strings( state, value.additions );
        hash_strings( state, value.flags );
        hash_strings( state, value.active_flags );
        hash_strings( state, value.inactive_flags );
        hash_strings( state, value.types );
        hash_strings( state, value.enchantments );
        hash_strings( state, value.categories );
        hash_strings( state, value.no_cbm_bodyparts );
        hash_strings( state, value.restricts_gear );
        hash_strings( state, value.remove_rigid );
        for( const auto &[id, amount] : value.vitamin_rates ) {
            hash_part( state, id );
            hash_number( state, amount );
        }
        hash_number( state, value.universal_bionic_slots );
        for( const mutation_attack_definition_data &attack : value.attacks ) {
            hash_part( state, attack.player_message );
            hash_part( state, attack.npc_message );
            hash_strings( state, attack.required_mutations );
            hash_strings( state, attack.blocker_mutations );
            hash_part( state, attack.bodypart );
            hash_number( state, attack.chance );
        }
        for( const auto &group : value.reflex_triggers ) {
            for( const mutation_reflex_definition_data &trigger : group ) {
                hash_part( state, "reflex_message_on" );
                hash_part( state, trigger.message_on );
                hash_part( state, "reflex_message_off" );
                hash_part( state, trigger.message_off );
            }
        }
        for( const mutation_comfort_definition_data &comfort : value.comfort ) {
            hash_part( state, "comfort_try_message" );
            hash_part( state, comfort.try_message );
            hash_part( state, "comfort_hint_message" );
            hash_part( state, comfort.hint_message );
            hash_part( state, "comfort_sleep_message" );
            hash_part( state, comfort.sleep_message );
        }
    }
}

} // namespace

void creatures_content_transaction::impl::append_fingerprint_late(
    const creatures_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    if( phase == creatures_content_fingerprint_phase::anatomy ) {
        append_anatomy_fingerprint( anatomies, body_graphs, state );
    } else if( phase == creatures_content_fingerprint_phase::monster ) {
        append_monster_fingerprint( monster_death_bindings, monsters, state );
    } else if( phase == creatures_content_fingerprint_phase::field_type ) {
        append_field_type_fingerprint( field_types, state );
    } else if( phase == creatures_content_fingerprint_phase::monster_attack ) {
        append_monster_attack_fingerprint( monster_attacks, state );
    } else if( phase == creatures_content_fingerprint_phase::weakpoint_set ) {
        append_weakpoint_set_fingerprint( weakpoint_sets, state );
    } else if( phase == creatures_content_fingerprint_phase::morale_type ||
               phase == creatures_content_fingerprint_phase::disease_type ) {
        append_morale_and_disease_fingerprint( phase, morale_types, disease_types, state );
    } else if( phase == creatures_content_fingerprint_phase::wound_fix ) {
        append_wound_fix_fingerprint( wound_fixes, state );
    } else if( phase == creatures_content_fingerprint_phase::mutation ) {
        append_mutation_fingerprint( mutations, state );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
