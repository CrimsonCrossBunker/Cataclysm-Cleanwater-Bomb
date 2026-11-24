#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void creatures_content_transaction::impl::apply_anatomy()
{

    for( const anatomy_registration &entry : this->anatomies ) {
        const anatomy_id id( entry.definition->id );
        this->anatomy_undo.emplace_back(
            id, id.is_valid() ? std::optional<anatomy>( id.obj() ) : std::nullopt );
        anatomy native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        for( const std::string &part : entry.definition->parts ) {
            native.unloaded_bps.emplace_back( part );
        }
        detail::anatomy_registry().restore( native ).finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::body_graph;
}

void creatures_content_transaction::impl::apply_body_graph()
{

    for( const body_graph_registration &entry : this->body_graphs ) {
        const bodygraph_id id( entry.definition->id );
        this->body_graph_undo.emplace_back(
            id, id.is_valid() ? std::optional<bodygraph>( id.obj() ) : std::nullopt );
        const body_graph_definition_data &source = *entry.definition;
        bodygraph native;
        native.id = id;
        native.was_loaded = true;
        if( !source.parent_body_part.empty() ) {
            native.parent_bp = bodypart_str_id( source.parent_body_part ).id();
        }
        if( !source.mirror.empty() ) {
            native.mirror = bodygraph_id( source.mirror );
        }
        for( const std::string &row : source.rows ) {
            native.rows.push_back( utf8_display_split( row ) );
        }
        for( const std::string &row : source.fill_rows ) {
            native.fill_rows.push_back( utf8_display_split( row ) );
        }
        native.label_fill = source.label_fill;
        native.fill_sym = source.fill_symbol;
        native.fill_color = color_from_string( source.fill_color,
                                               report_color_error::no );
        for( const body_graph_part_definition_data &source_part : source.parts ) {
            bodygraph_part part;
            for( const std::string &body_part : source_part.body_parts ) {
                part.bodyparts.push_back( bodypart_str_id( body_part ).id() );
            }
            for( const std::string &sub_part : source_part.sub_body_parts ) {
                part.sub_bodyparts.push_back( sub_bodypart_str_id( sub_part ).id() );
            }
            part.nested_graph = source_part.nested_graph.empty() ?
                                bodygraph_id::NULL_ID() : bodygraph_id( source_part.nested_graph );
            part.sel_color = color_from_string( source_part.selected_color,
                                                report_color_error::no );
            part.sym = source_part.display_symbol.empty() ?
                       native.fill_sym : source_part.display_symbol;
            native.parts.emplace( source_part.symbol, std::move( part ) );
        }
        detail::bodygraph_registry().restore( native ).finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::field_type;
}

void creatures_content_transaction::impl::apply_field_type()
{
    for( const field_type_registration &entry : this->field_types ) {
        const field_type_str_id id( entry.definition->id );
        this->field_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<field_type>( id.obj() ) : std::nullopt );
        const field_type_definition_data &source = *entry.definition;
        field_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        for( const field_intensity_definition_data &source_level :
             source.intensity_levels ) {
            field_intensity_level level;
            level.name = source_level.name.native();
            level.symbol = UTF8_getch( source_level.symbol );
            level.color = color_from_string( source_level.color,
                                             report_color_error::no );
            level.dangerous = source_level.dangerous;
            level.transparent = source_level.transparent;
            level.move_cost = static_cast<int>( source_level.move_cost );
            level.intensity_upgrade_chance = static_cast<int>(
                                                 source_level.upgrade_chance );
            level.intensity_upgrade_duration = time_duration::from_turns(
                                                   static_cast<int>( source_level.upgrade_duration_turns ) );
            level.light_emitted = static_cast<float>( source_level.light_emitted );
            level.local_light_override = static_cast<float>(
                                             source_level.local_light_override );
            level.translucency = static_cast<float>( source_level.translucency );
            level.concentration = static_cast<int>( source_level.concentration );
            level.convection_temperature_mod = static_cast<int>(
                                                   source_level.convection_temperature_modifier );
            level.scent_neutralization = static_cast<int>(
                                             source_level.scent_neutralization );
            for( const field_effect_definition_data &source_effect :
                 source_level.effects ) {
                field_effect effect;
                effect.id = efftype_id( source_effect.effect );
                effect.src.emplace_back( effect.id, mod_id( this->owner ) );
                effect.min_duration = time_duration::from_turns(
                                          static_cast<int>( source_effect.duration_min_turns ) );
                effect.max_duration = time_duration::from_turns(
                                          static_cast<int>( source_effect.duration_max_turns ) );
                effect.intensity = static_cast<int>( source_effect.intensity );
                effect.bp = source_effect.body_part.empty() ?
                            bodypart_str_id::NULL_ID() :
                            bodypart_str_id( source_effect.body_part );
                effect.is_environmental = source_effect.environmental;
                effect.message = source_effect.message.empty() ? translation() :
                                 source_effect.message.native();
                effect.message_npc = source_effect.npc_message.empty() ? translation() :
                                     source_effect.npc_message.native();
                level.field_effects.push_back( std::move( effect ) );
            }
            native.intensity_levels.push_back( std::move( level ) );
        }
        native.underwater_age_speedup = time_duration::from_turns(
                                            static_cast<int>( source.underwater_age_speedup_turns ) );
        native.outdoor_age_speedup = time_duration::from_turns(
                                         static_cast<int>( source.outdoor_age_speedup_turns ) );
        native.decay_amount_factor = static_cast<int>( source.decay_amount_factor );
        native.percent_spread = static_cast<int>( source.percent_spread );
        native.gas_absorption_factor = time_duration::from_turns(
                                           static_cast<int>( source.gas_absorption_turns ) );
        native.priority = static_cast<int>( source.priority );
        native.half_life = time_duration::from_turns(
                               static_cast<int>( source.half_life_turns ) );
        static const std::map<std::string, phase_id> phases = {
            { "null", phase_id::PNULL }, { "solid", phase_id::SOLID },
            { "liquid", phase_id::LIQUID }, { "gas", phase_id::GAS },
            { "plasma", phase_id::PLASMA }
        };
        static const std::map<std::string, description_affix> affixes = {
            { "in", description_affix::DESCRIPTION_AFFIX_IN },
            { "covered_in", description_affix::DESCRIPTION_AFFIX_COVERED_IN },
            { "on", description_affix::DESCRIPTION_AFFIX_ON },
            { "under", description_affix::DESCRIPTION_AFFIX_UNDER },
            { "illuminated_by", description_affix::DESCRIPTION_AFFIX_ILLUMINATED_BY }
        };
        native.phase = phases.at( source.phase );
        native.desc_affix = affixes.at( source.description_affix );
        native.wandering_field = source.wandering_field.empty() ?
                                 field_type_str_id::NULL_ID() :
                                 field_type_str_id( source.wandering_field );
        native.looks_like = source.looks_like;
        native.is_splattering = source.splattering;
        native.has_fire = source.has_fire;
        native.has_acid = source.has_acid;
        native.has_elec = source.has_electricity;
        native.has_fume = source.has_fume;
        native.moppable = source.moppable;
        native.accelerated_decay = source.accelerated_decay;
        native.display_items = source.display_items;
        native.display_field = source.display_field;
        native.linear_half_life = source.linear_half_life;
        native.indestructible = source.indestructible;
        native.mopsafe = source.mopsafe;
        native.decrease_intensity_on_contact = source.decrease_intensity_on_contact;
        for( const std::string &monster_id : source.immune_monsters ) {
            native.immune_mtypes.emplace( monster_id );
        }
        for( const std::string &monster_id : source.blocked_monsters ) {
            native.block_mtypes.emplace( monster_id );
        }
        get_all_field_types().insert( native );
    }
    if( !this->field_types.empty() ) {
        get_all_field_types().finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::monster_attack;
}

void creatures_content_transaction::impl::apply_monster_attack()
{

    for( const monster_attack_registration &entry : this->monster_attacks ) {
        const monster_attack_definition_data &source = *entry.definition;
        const mtype_special_attack *previous =
            detail::monster_attack_registry_find( source.id );
        this->monster_attack_undo.emplace_back(
            source.id, previous == nullptr ? std::optional<mtype_special_attack>() :
            std::optional<mtype_special_attack>( *previous ) );
        std::unique_ptr<mattack_actor> actor;
        if( source.melee ) {
            const monster_melee_definition &melee = *source.melee;
            auto native = std::make_unique<melee_actor>();
            native->id = source.id;
            native->cooldown = source.cooldown;
            native->was_loaded = true;
            native->move_cost = static_cast<int>( melee.move_cost );
            native->hitsize_min = static_cast<int>( melee.minimum_hit_size );
            native->dodgeable = melee.dodgeable;
            native->uncanny_dodgeable = melee.dodgeable;
            native->blockable = melee.blockable;
            native->lua_hit_owner = this->owner;
            native->lua_hit_handler = source.hit_handler;
            if( melee.damage ) {
                native->damage_max_instance.clear();
                for( const monster_melee_damage_definition &unit : *melee.damage ) {
                    native->damage_max_instance.add_damage( damage_type_id( unit.type ),
                                                            static_cast<float>( unit.amount ), static_cast<float>( unit.armor_penetration ),
                                                            static_cast<float>( unit.armor_multiplier ) );
                }
            }
            for( std::size_t index = 0; index < melee.messages.size(); ++index ) {
                if( melee.messages[index] ) {
                    const auto field = melee_message_fields[index].second;
                    native.get()->*field = melee.messages[index]->native();
                }
            }
            actor = std::move( native );
        } else {
            actor = std::make_unique<lua_monster_attack_actor>(
                        source.id, source.cooldown, this->owner, source.handler );
        }
        detail::monster_attack_registry_set( mtype_special_attack( std::move( actor ) ) );
    }
    this->next_apply_phase = creatures_content_apply_phase::weakpoint_set;
}

void creatures_content_transaction::impl::apply_weakpoint_set()
{

    for( const weakpoint_set_registration &entry : this->weakpoint_sets ) {
        const weakpoints_id id( entry.definition->id );
        this->weakpoint_set_undo.emplace_back(
            id, id.is_valid() ? std::optional<weakpoints>( id.obj() ) : std::nullopt );
        weakpoints native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        for( const weakpoint_definition_data &source_point :
             entry.definition->weakpoints ) {
            weakpoint point;
            point.id = source_point.id;
            point.name = source_point.name.empty() ? translation() :
                         source_point.name.native();
            point.coverage = static_cast<float>( source_point.coverage );
            point.is_good = source_point.good;
            point.is_head = source_point.head;
            const auto copy_damage_map = []( const std::map<std::string, double> &source,
            std::unordered_map<damage_type_id, float> &target ) {
                for( const auto &[damage_id, value] : source ) {
                    target[damage_type_id( damage_id )] = static_cast<float>( value );
                }
            };
            copy_damage_map( source_point.armor_multipliers, point.armor_mult );
            copy_damage_map( source_point.armor_penalties, point.armor_penalty );
            copy_damage_map( source_point.damage_multipliers, point.damage_mult );
            copy_damage_map( source_point.critical_multipliers, point.crit_mult );
            for( const weakpoint_effect_definition_data &source_effect :
                 source_point.effects ) {
                weakpoint_effect effect;
                effect.effect = efftype_id( source_effect.effect );
                effect.chance = static_cast<float>( source_effect.chance );
                effect.permanent = source_effect.permanent;
                effect.duration = {
                    time_duration::from_turns(
                    static_cast<int>( source_effect.duration_min_turns ) ),
                    time_duration::from_turns(
                    static_cast<int>( source_effect.duration_max_turns ) )
                };
                effect.intensity = {
                    static_cast<int>( source_effect.intensity_min ),
                    static_cast<int>( source_effect.intensity_max )
                };
                effect.damage_required = {
                    static_cast<float>( source_effect.damage_required_min ),
                    static_cast<float>( source_effect.damage_required_max )
                };
                effect.message = source_effect.message.empty() ? translation() :
                                 source_effect.message.native();
                effect.lua_platform_mod = this->owner;
                effect.lua_platform_handler = source_effect.handler;
                effect.lua_platform_set_id = entry.definition->id;
                effect.lua_platform_weakpoint_id = source_point.id;
                point.effects.push_back( std::move( effect ) );
            }
            native.weakpoint_list.push_back( std::move( point ) );
        }
        std::sort( native.weakpoint_list.begin(), native.weakpoint_list.end(),
        []( const weakpoint & lhs, const weakpoint & rhs ) {
            return lhs.coverage < rhs.coverage;
        } );
        detail::weakpoint_set_registry().restore( native ).finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::morale_type;
}

void creatures_content_transaction::impl::apply_morale_type()
{
    for( const morale_type_registration &entry : this->morale_types ) {
        const morale_type id( entry.definition->id );
        this->morale_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<morale_type_data>( id.obj() ) :
            std::nullopt );
        morale_type_data native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.text = entry.definition->text.native();
        native.permanent = entry.definition->permanent;
        detail::morale_type_registry().restore( native );
    }
    if( !this->morale_types.empty() ) {
        detail::morale_type_registry().finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::disease_type;
}

void creatures_content_transaction::impl::apply_disease_type()
{

    for( const disease_type_registration &entry : this->disease_types ) {
        const diseasetype_id id( entry.definition->id );
        this->disease_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<disease_type>( id.obj() ) :
            std::nullopt );
        const disease_type_definition_data &source = *entry.definition;
        disease_type native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.min_duration = time_duration::from_turns(
                                  static_cast<int>( source.minimum_duration_turns ) );
        native.max_duration = time_duration::from_turns(
                                  static_cast<int>( source.maximum_duration_turns ) );
        native.min_intensity = static_cast<int>( source.minimum_intensity );
        native.max_intensity = static_cast<int>( source.maximum_intensity );
        native.symptoms = efftype_id( source.symptoms );
        if( source.health_threshold ) {
            native.health_threshold = static_cast<int>( *source.health_threshold );
        }
        for( const std::string &body_part : source.affected_body_parts ) {
            native.affected_bodyparts.insert( bodypart_str_id( body_part ) );
        }
        detail::disease_type_registry().restore( native );
    }
    this->next_apply_phase = creatures_content_apply_phase::wound_fix;
}

void creatures_content_transaction::impl::apply_wound_fix()
{

    for( const wound_fix_registration &entry : this->wound_fixes ) {
        const wound_fix_id id( entry.definition->id );
        this->wound_fix_undo.emplace_back(
            id, id.is_valid() ? std::optional<wound_fix>( id.obj() ) : std::nullopt );
        const wound_fix_definition_data &source = *entry.definition;
        wound_fix native;
        native.id = id;
        native.was_loaded = true;
        native.name = source.name.native();
        native.description = source.description.native();
        native.success_msg = source.success_message.native();
        native.time = time_duration::from_turns( static_cast<int>( source.duration_turns ) );
        native.mod_hp = static_cast<int>( source.health_delta );
        for( const auto &[skill, level] : source.skills ) {
            native.skills.emplace( skill_id( skill ), static_cast<int>( level ) );
        }
        for( const wound_fix_proficiency_definition_data &proficiency :
             source.proficiencies ) {
            native.proficiencies.push_back( {
                proficiency_id( proficiency.id ),
                static_cast<float>( proficiency.multiplier ), proficiency.mandatory
            } );
        }
        for( const std::string &wound_id : source.wounds_removed ) {
            native.wounds_removed.emplace( wound_id );
        }
        for( const std::string &wound_id : source.wounds_added ) {
            native.wounds_added.emplace( wound_id );
        }
        for( const wound_fix_requirement_definition_data &requirement :
             source.requirements ) {
            native.requirement_refs.emplace_back(
                requirement_id( requirement.id ), static_cast<int>( requirement.count ) );
        }
        detail::wound_fix_registry().restore( native ).finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::monster;

}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
