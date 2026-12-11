#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const damage_type_id damage_heat( "heat" );

namespace cata::lua_platform
{

void items_content_transaction::impl::apply_foundations_migrations_and_flags()
{
    for( const auto &entry : item_migrations ) {
        migration native = entry->specification;
        native.source = owner;
        auto &registry = item_controller->migrations;
        for( const itype_id &id : entry->from ) {
            const auto previous = registry.find( id );
            item_migration_undo.emplace_back(
                id, previous == registry.end() ? std::nullopt :
                std::optional<std::vector<migration>>( previous->second ) );
            native.id = id;
            item_controller->add_migration( native );
        }
    }
    for( const json_flag_registration &entry : json_flags ) {
        const flag_id id( entry.definition->id );
        json_flag_undo.emplace_back(
            id, id.is_valid() ? std::optional<json_flag>( id.obj() ) : std::nullopt );
        const json_flag_definition_data &source = *entry.definition;
        json_flag native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( owner ) );
        native.info_ = source.info.native();
        native.restriction_ = source.restriction.native();
        native.name_ = source.name.native();
        native.item_prefix_ = source.item_prefix.native();
        native.item_suffix_ = source.item_suffix.native();
        native.conflicts_ = source.conflicts;
        native.inherit_ = source.inherit;
        native.craft_inherit_ = source.craft_inherit;
        native.requires_flag_ = source.requires_flag;
        native.taste_mod_ = static_cast<int>( source.taste_modifier );
        detail::json_flag_registry().restore( native );
    }

    for( const math_function_registration &entry : math_functions ) {
        const jmath_func_id id( entry.definition->id );
        math_function_undo.emplace_back(
            id, id.is_valid() ? std::optional<jmath_func>( id.obj() ) : std::nullopt );
        const math_function_definition_data &source = *entry.definition;
        jmath_func native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.num_params = static_cast<int>( source.num_args );
        native._str = source.expression;
        detail::jmath_func_registry().restore( native );
    }
    if( !math_functions.empty() ) {
        detail::jmath_func_registry().finalize();
    }

    for( const tool_quality_registration &entry : tool_qualities ) {
        const quality_id id( entry.definition->id );
        tool_quality_undo.emplace_back(
            id, id.is_valid() ? std::optional<quality>( id.obj() ) : std::nullopt );
        quality native;
        native.id = id;
        native.name = entry.definition->name.native();
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( owner ) );
        for( const auto &[level, text] : entry.definition->usages ) {
            native.usages.emplace_back( static_cast<int>( level ), text );
        }
        detail::tool_quality_registry().restore( native );
    }
}

void items_content_transaction::impl::apply_foundations_skills()
{
    for( const skill_display_registration &entry : skill_displays ) {
        const skill_displayType_id id( entry.definition->id );
        skill_display_undo.emplace_back(
            id, id.is_valid() ? std::optional<SkillDisplayType>( id.obj() ) : std::nullopt );
        SkillDisplayType::skillTypes.erase(
            std::remove_if( SkillDisplayType::skillTypes.begin(),
                            SkillDisplayType::skillTypes.end(),
        [&id]( const SkillDisplayType & value ) {
            return value.ident() == id;
        } ),
        SkillDisplayType::skillTypes.end() );
        SkillDisplayType::skillTypes.emplace_back(
            id, entry.definition->label.native() );
    }

    for( const skill_registration &entry : skills ) {
        const skill_id id( entry.definition->id );
        skill_undo.emplace_back(
            id, id.is_valid() ? std::optional<Skill>( id.obj() ) : std::nullopt );
        Skill::skills.erase( std::remove_if( Skill::skills.begin(), Skill::skills.end(),
        [&id]( const Skill & value ) {
            return value.ident() == id;
        } ), Skill::skills.end() );
        Skill::contextual_skills.erase( id );
        const skill_definition_data &source = *entry.definition;
        Skill native( id, source.name.native(), source.description.native(),
                      source.tags, skill_displayType_id( source.display_category ) );
        native._sort_rank = static_cast<int>( source.sort_rank );
        native.consumes_focus = source.consumes_focus;
        native._teachable = source.teachable;
        native._obsolete = source.obsolete;
        native._time_to_attack = {
            static_cast<int>( source.attack_min_time ),
            static_cast<int>( source.attack_base_time ),
            static_cast<int>( source.attack_reduction_per_level )
        };
        native._companion_combat_rank_factor =
            static_cast<int>( source.companion_combat_rank_factor );
        native._companion_survival_rank_factor =
            static_cast<int>( source.companion_survival_rank_factor );
        native._companion_industry_rank_factor =
            static_cast<int>( source.companion_industry_rank_factor );
        for( const auto &[practice_id, weight] : source.companion_practice ) {
            native._companion_skill_practice[practice_id] = static_cast<int>( weight );
        }
        for( const auto &[level, description] : source.theory_descriptions ) {
            native._level_descriptions_theory[static_cast<int>( level )] =
                description.native();
        }
        for( const auto &[level, description] : source.practice_descriptions ) {
            native._level_descriptions_practice[static_cast<int>( level )] =
                description.native();
        }
        native._requires_all_traits = source.requires_all_traits;
        native._requires_any_traits = source.requires_any_traits;
        if( native.is_contextual_skill() ) {
            Skill::contextual_skills[id] = std::move( native );
        } else {
            Skill::skills.push_back( std::move( native ) );
        }
    }
}

void items_content_transaction::impl::apply_foundations_vitamins_and_damage()
{
    for( const vitamin_registration &entry : vitamins ) {
        const vitamin_id id( entry.definition->id );
        vitamin_undo.emplace_back(
            id, id.is_valid() ? std::optional<vitamin>( id.obj() ) : std::nullopt );
        const vitamin_definition_data &source = *entry.definition;
        vitamin native;
        native.id = id;
        native.was_loaded = true;
        native.name_ = source.name.native();
        native.type_ = source.type == "vitamin" ? vitamin_type::VITAMIN :
                       source.type == "toxin" ? vitamin_type::TOXIN :
                       source.type == "drug" ? vitamin_type::DRUG : vitamin_type::COUNTER;
        native.deficiency_ = source.deficiency.empty() ? efftype_id::NULL_ID() :
                             efftype_id( source.deficiency );
        native.excess_ = source.excess.empty() ? efftype_id::NULL_ID() :
                         efftype_id( source.excess );
        native.min_ = static_cast<int>( source.minimum );
        native.max_ = static_cast<int>( source.maximum );
        native.rate_ = time_duration::from_turns( source.rate_turns );
        if( source.weight_micrograms ) {
            native.weight_per_unit = vitamin_units::mass(
                                         static_cast<int>( *source.weight_micrograms ), {} );
        }
        for( const auto &[start, end] : source.disease ) {
            native.disease_.emplace_back( static_cast<int>( start ), static_cast<int>( end ) );
        }
        for( const auto &[start, end] : source.disease_excess ) {
            native.disease_excess_.emplace_back( static_cast<int>( start ), static_cast<int>( end ) );
        }
        for( const auto &[decay_id, rate] : source.decays_into ) {
            native.decays_into_.emplace_back( vitamin_id( decay_id ), static_cast<int>( rate ) );
        }
        native.flags_ = source.flags;
        detail::vitamin_registry().restore( native );
    }

    for( const damage_type_registration &entry : damage_types ) {
        const damage_type_id id( entry.definition->id );
        damage_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<damage_type>( id.obj() ) : std::nullopt );
        const damage_type_definition_data &source = *entry.definition;
        damage_type native;
        native.id = id;
        native.name = source.name.native();
        native.skill = source.skill.empty() ? skill_id::NULL_ID() : skill_id( source.skill );
        native.magic_color = color_from_string( source.magic_color );
        native.bash_conversion_factor = source.bash_conversion_factor;
        native.melee_crit_dmg_mult = source.melee_crit_dmg_mult;
        native.melee_crit_dmg_mult_per_skill = source.melee_crit_dmg_mult_per_skill;
        native.melee_crit_armor_mult = source.melee_crit_armor_mult;
        native.melee_crit_armor_penetration = source.melee_crit_armor_penetration;
        native.melee_only = source.melee_only;
        native.physical = source.physical;
        native.mon_difficulty = source.monster_difficulty;
        native.no_resist = source.no_resist;
        native.edged = source.edged;
        native.env = source.environmental;
        native.material_required = source.material_required;
        native.immune_flags = cata::flat_set<std::string>(
                                  source.character_immune_flags.begin(),
                                  source.character_immune_flags.end() );
        native.mon_immune_flags = cata::flat_set<std::string>(
                                      source.monster_immune_flags.begin(),
                                      source.monster_immune_flags.end() );
        if( !source.derived_from.empty() ) {
            native.derived_from = {
                damage_type_id( source.derived_from ),
                static_cast<float>( source.derived_factor )
            };
        }
        native.was_loaded = true;
        detail::damage_type_registry().restore( native );
    }
}

void items_content_transaction::impl::apply_material_scalar_fields(
    const material_definition_data &source, material_type &native )
{
    if( !source.name.empty() ) {
        native._name = source.name.native();
    }
    if( !source.salvaged_into.empty() ) {
        native._salvaged_into = itype_id( source.salvaged_into );
    }
    if( !source.repaired_with.empty() ) {
        native._repaired_with.clear();
        for( const std::string &rep : source.repaired_with ) {
            native._repaired_with.insert( itype_id( rep ) );
        }
    }
    if( !source.repaired_with_name.empty() ) {
        native._repaired_with_name = source.repaired_with_name.native();
    }
    if( source.chip_resistance ) {
        native._chip_resist = static_cast<int>( *source.chip_resistance );
    }
    if( source.breathability ) {
        native._breathability = static_cast<breathability_rating>( *source.breathability );
    }
    if( source.repair_difficulty ) {
        native._repair_difficulty = static_cast<int>( *source.repair_difficulty );
    }
    if( source.density ) {
        native._density = static_cast<float>( *source.density );
    }
    if( source.sheet_thickness ) {
        native._sheet_thickness = static_cast<float>( *source.sheet_thickness );
    }
    if( source.specific_heat_liquid ) {
        native._specific_heat_liquid = static_cast<float>( *source.specific_heat_liquid );
    }
    if( source.specific_heat_solid ) {
        native._specific_heat_solid = static_cast<float>( *source.specific_heat_solid );
    }
    if( source.latent_heat ) {
        native._latent_heat = static_cast<float>( *source.latent_heat );
    }
    if( source.freezing_point ) {
        native._freeze_point = static_cast<float>( *source.freezing_point );
    }
    if( source.rotting ) {
        native._rotting = *source.rotting;
    }
    if( source.soft ) {
        native._soft = *source.soft;
    }
    if( source.uncomfortable ) {
        native._uncomfortable = *source.uncomfortable;
    }
    if( source.conductive ) {
        native._conductive = *source.conductive;
    }
    if( source.wind_resistance ) {
        native._wind_resist = static_cast<int>( *source.wind_resistance );
    }
    if( !source.bash_damage_verb.empty() ) {
        native._bash_dmg_verb = source.bash_damage_verb.native();
    }
    if( !source.cut_damage_verb.empty() ) {
        native._cut_dmg_verb = source.cut_damage_verb.native();
    }
}

void items_content_transaction::impl::apply_material_combat_and_burn_fields(
    const material_definition_data &source, material_type &native )
{
    for( std::size_t level = 0; level < source.damage_adjectives.size(); ++level ) {
        const authored_text &adjective = source.damage_adjectives[level];
        if( adjective.empty() ) {
            continue;
        }
        if( level > native._dmg_adj.size() ) {
            throw std::runtime_error( "material '" + source.id +
                                      "' has an undefined intermediate adjective level" );
        }
        if( level == native._dmg_adj.size() ) {
            native._dmg_adj.push_back( adjective.native() );
        } else {
            native._dmg_adj[level] = adjective.native();
        }
    }
    for( const auto &[damage_id, amount] : source.resistances ) {
        const damage_type_id damage_key( damage_id );
        native._resistances.set_resist( damage_key, static_cast<float>( amount ) );
        if( !native.has_dedicated_resist( damage_key ) ) {
            native._res_was_loaded.push_back( damage_key );
        }
    }
    for( const auto &[vitamin_key, amount] : source.vitamins ) {
        native._vitamins[vitamin_id( vitamin_key )] = amount;
    }
    if( !source.burn_data.empty() ) {
        native._burn_data.clear();
    }
    for( const material_burn_definition &burn : source.burn_data ) {
        native._burn_data.push_back( {
            burn.immune,
            units::from_milliliter<std::int64_t>( burn.volume_ml_per_turn ),
            static_cast<float>( burn.fuel ), static_cast<float>( burn.smoke ),
            static_cast<float>( burn.burn )
        } );
    }
    if( native._burn_data.empty() ) {
        mat_burn_data default_burn;
        default_burn.burn = native._resistances.type_resist( damage_heat ) <= 0.0F;
        native._burn_data.push_back( default_burn );
    }
    if( !source.burn_products.empty() ) {
        native._burn_products.clear();
    }
    for( const auto &[product, efficiency] : source.burn_products ) {
        native._burn_products.emplace_back( itype_id( product ),
                                            static_cast<float>( efficiency ) );
    }
    if( source.has_fuel ) {
        native.fuel.energy = units::from_kilojoule<std::int64_t>(
                                 source.fuel_energy_kilojoules );
        native.fuel.pump_terrain = source.fuel_pump_terrain;
        native.fuel.is_perpetual_fuel = source.perpetual_fuel;
        native.fuel.explosion_data.explosion_chance_hot =
            static_cast<int>( source.explosion_chance_hot );
        native.fuel.explosion_data.explosion_chance_cold =
            static_cast<int>( source.explosion_chance_cold );
        native.fuel.explosion_data.explosion_factor =
            static_cast<float>( source.explosion_factor );
        native.fuel.explosion_data.fiery_explosion = source.fiery_explosion;
        native.fuel.explosion_data.fuel_size_factor =
            static_cast<float>( source.fuel_size_factor );
    }
}

void items_content_transaction::impl::apply_proficiency_and_weapon_catalogs()
{
    for( const proficiency_category_registration &entry : proficiency_categories ) {
        const proficiency_category_id id( entry.definition->id );
        proficiency_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<proficiency_category>( id.obj() ) : std::nullopt );
        proficiency_category native;
        native.id = id;
        native._name = entry.definition->name.native();
        native._description = entry.definition->description.native();
        native.was_loaded = true;
        detail::proficiency_category_registry().restore( native );
    }
    const auto proficiency_attribute = []( const std::string & attribute ) {
        if( attribute == "strength" ) {
            return proficiency_bonus_type::strength;
        }
        if( attribute == "dexterity" ) {
            return proficiency_bonus_type::dexterity;
        }
        if( attribute == "intelligence" ) {
            return proficiency_bonus_type::intelligence;
        }
        if( attribute == "perception" ) {
            return proficiency_bonus_type::perception;
        }
        return proficiency_bonus_type::stamina;
    };
    for( const proficiency_registration &entry : proficiencies ) {
        const proficiency_id id( entry.definition->id );
        proficiency_undo.emplace_back(
            id, id.is_valid() ? std::optional<proficiency>( id.obj() ) : std::nullopt );
        const proficiency_definition_data &source = *entry.definition;
        proficiency native;
        native.id = id;
        native._category = proficiency_category_id( source.category );
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native._name = source.name.native();
        native._description = source.description.native();
        native._can_learn = source.can_learn;
        native._ignore_focus = source.ignore_focus;
        native._teachable = source.teachable;
        native._default_time_multiplier = static_cast<float>( source.time_multiplier );
        native._default_skill_penalty = static_cast<float>( source.skill_penalty );
        native._default_weakpoint_bonus = static_cast<float>( source.weakpoint_bonus );
        native._default_weakpoint_penalty = static_cast<float>( source.weakpoint_penalty );
        native._time_to_learn = time_duration::from_turns(
                                    static_cast<int>( source.time_to_learn_turns ) );
        for( const std::string &required : source.required ) {
            native._required.insert( proficiency_id( required ) );
        }
        for( const proficiency_bonus_definition &bonus : source.bonuses ) {
            native._bonuses[bonus.category].push_back( {
                proficiency_attribute( bonus.attribute ), static_cast<float>( bonus.value )
            } );
        }
        detail::proficiency_registry().restore( native );
    }
    for( const weapon_category_registration &entry : weapon_categories ) {
        const weapon_category_id id( entry.definition->id );
        weapon_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<weapon_category>( id.obj() ) : std::nullopt );
        weapon_category native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.name_ = entry.definition->name.native();
        for( const std::string &proficiency : entry.definition->proficiencies ) {
            native.proficiencies_.emplace_back( proficiency );
        }
        detail::weapon_category_registry().restore( native );
    }
}

void items_content_transaction::impl::apply_category_and_ammo_catalogs()
{
    for( const item_category_registration &entry : item_categories ) {
        const item_category_id id( entry.definition->id );
        item_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<item_category>( id.obj() ) : std::nullopt,
            id.is_valid() ? id.obj().get_spawn_rate() : 1.0F );
        const item_category_definition_data &source = *entry.definition;
        item_category native( id, source.header.native(),
                              source.noun.native(),
                              static_cast<int>( source.sort_rank ) );
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( owner ) );
        if( !source.zone.empty() ) {
            native.zone_ = zone_type_id( source.zone );
        }
        for( const item_category_priority_definition &priority : source.priority_zones ) {
            zone_priority_data rule;
            rule.was_loaded = true;
            rule.id = zone_type_id( priority.zone );
            rule.filthy = priority.filthy;
            for( const std::string &flag : priority.flags ) {
                rule.flags.insert( flag_id( flag ) );
            }
            native.zone_priority_.push_back( std::move( rule ) );
        }
        detail::item_category_registry().restore( native );
        if( id.is_valid() ) {
            id.obj().set_spawn_rate( static_cast<float>( source.spawn_rate ) );
        }
    }
    for( const crafting_category_registration &entry : crafting_categories ) {
        const crafting_category_id id( entry.definition->id );
        crafting_category_undo.emplace_back(
            id, id.is_valid() ? std::optional<crafting_category>( id.obj() ) : std::nullopt );
        crafting_category native;
        native.id = id;
        native.was_loaded = true;
        native.is_hidden = entry.definition->hidden;
        native.is_practice = entry.definition->practice;
        native.is_building = entry.definition->building;
        native.is_wildcard = entry.definition->wildcard;
        native.subcategories = entry.definition->subcategories;
        detail::crafting_category_registry().restore( native );
    }
    const std::size_t load_index = ammunition_type::mod_load_index( owner );
    for( const ammunition_type_registration &entry : ammunition_types ) {
        const ammotype id( entry.definition->id );
        const auto previous = ammunition_type::registry().find( id );
        ammunition_type_undo.emplace_back(
            id, previous == ammunition_type::registry().end() ?
            std::optional<ammunition_type>() : std::optional<ammunition_type>( previous->second ) );
        ammunition_type native;
        if( entry.operation == definition_operation::upsert &&
            previous != ammunition_type::registry().end() ) {
            native = previous->second;
        }
        if( load_index >= native.json_name_order_ ) {
            native.name_ = entry.definition->name.native();
        }
        if( load_index >= native.json_default_order_ ) {
            native.default_ammotype_ = itype_id( entry.definition->default_item );
        }
        ammunition_type::registry()[id] = std::move( native );
    }
}

void items_content_transaction::impl::apply_foundations()
{
    apply_foundations_migrations_and_flags();
    apply_foundations_skills();
    apply_foundations_vitamins_and_damage();
}

void items_content_transaction::impl::apply_materials()
{
    auto &registry = detail::material_registry();
    const auto find_parent = [&registry]( const std::string & id ) -> const material_type * {
        const material_id parent_id( id );
        return registry.is_valid( parent_id ) ? &registry.obj( parent_id ) :
               registry.find_abstract( id );
    };
    std::vector<std::size_t> order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order( materials,
    []( const material_registration & entry ) {
    return entry.definition->id;
}, []( const material_registration & entry ) {
    return entry.definition->copy_from;
}, [&find_parent]( const std::string & id ) {
    return find_parent( id ) != nullptr;
    }, order, inheritance_error, "material" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : order ) {
        const material_definition_data &source = *materials[index].definition;
        const material_id id( source.id );
        material_undo.emplace_back(
            id, id.is_valid() ? std::optional<material_type>( id.obj() ) : std::nullopt );
        material_type native;
        if( !source.copy_from.empty() ) {
            native = *find_parent( source.copy_from );
        } else {
            native._bash_dmg_verb = no_translation( "damages" );
            native._cut_dmg_verb = no_translation( "damages" );
        }
        native.id = id;
        mod_tracker::assign_src( native, owner );
        native.was_loaded = true;
        apply_material_scalar_fields( source, native );
        apply_material_combat_and_burn_fields( source, native );
        registry.restore( native );
    }
}

void items_content_transaction::impl::apply_catalogs()
{
    apply_proficiency_and_weapon_catalogs();
    apply_category_and_ammo_catalogs();
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
