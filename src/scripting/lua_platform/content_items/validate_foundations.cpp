#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

bool native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

bool native_nonnegative_int( const std::int64_t value )
{
    return value >= 0 && value <= std::numeric_limits<int>::max();
}

bool finite_native_float( const double value )
{
    return std::isfinite( value ) && std::fabs( value ) <= std::numeric_limits<float>::max();
}

template<typename ValidationState>
void validate_skills_and_vitamins(
    const std::vector<tool_quality_registration> &tool_qualities,
    const std::vector<skill_display_registration> &skill_displays,
    const std::vector<skill_registration> &skills,
    const std::vector<vitamin_registration> &vitamins,
    const bool check_engine_state,
    const items_content_validation_context &context,
    ValidationState &state )
{
    for( const tool_quality_registration &entry : tool_qualities ) {
        const tool_quality_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "tool quality" );
        if( definition.name.empty() || !state.tool_quality_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "tool quality '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        for( const auto &[level, text] : definition.usages ) {
            if( level <= 0 || !native_int( level ) || text.empty() ) {
                throw std::runtime_error( "tool quality '" + definition.id +
                                          "' has an invalid usage" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            quality_id( definition.id ).is_valid(),
                            definition.id, "tool quality" );
    }

    for( const skill_display_registration &entry : skill_displays ) {
        const skill_display_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "skill display category" );
        if( definition.label.empty() || !state.skill_display_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "skill display category '" + definition.id +
                                      "' requires a label and one registration per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            skill_displayType_id( definition.id ).is_valid(),
                            definition.id, "skill display category" );
    }

    for( const skill_registration &entry : skills ) {
        const skill_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "skill" );
        if( definition.name.empty() || definition.description.empty() ||
            !state.skill_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "skill '" + definition.id +
                                      "' requires name, description, and one registration per transaction" );
        }
        if( !native_int( definition.sort_rank ) || !native_nonnegative_int( definition.attack_min_time ) ||
            !native_nonnegative_int( definition.attack_base_time ) ||
            !native_nonnegative_int( definition.attack_reduction_per_level ) ||
            definition.attack_base_time < definition.attack_min_time ||
            !native_int( definition.companion_combat_rank_factor ) ||
            !native_int( definition.companion_survival_rank_factor ) ||
            !native_int( definition.companion_industry_rank_factor ) ) {
            throw std::runtime_error( "skill '" + definition.id +
                                      "' has values outside the native range" );
        }
        if( definition.tags.count( "contextual_skill" ) == 0 &&
            ( definition.display_category.empty() ||
              ( check_engine_state &&
                state.skill_display_ids.count( definition.display_category ) == 0 &&
                !skill_displayType_id( definition.display_category ).is_valid() ) ) ) {
            throw std::runtime_error( "skill '" + definition.id +
                                      "' references unknown display category '" +
                                      definition.display_category + "'" );
        }
        for( const auto &[id, weight] : definition.companion_practice ) {
            if( !native_int( weight ) ) {
                throw std::runtime_error( "skill '" + definition.id +
                                          "' has an invalid companion practice" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            skill_id( definition.id ).is_valid(),
                            definition.id, "skill" );
    }

    for( const vitamin_registration &entry : vitamins ) {
        const vitamin_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "vitamin" );
        if( definition.name.empty() || !state.vitamin_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "vitamin '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        if( definition.type != "vitamin" && definition.type != "toxin" &&
            definition.type != "drug" && definition.type != "counter" ) {
            throw std::runtime_error( "vitamin '" + definition.id +
                                      "' has unknown kind '" + definition.type + "'" );
        }
        if( !native_int( definition.minimum ) || !native_int( definition.maximum ) ||
            !native_int( definition.rate_turns ) ||
            ( definition.weight_micrograms &&
              ( *definition.weight_micrograms <= 0 || !native_int( *definition.weight_micrograms ) ) ) ) {
            throw std::runtime_error( "vitamin '" + definition.id +
                                      "' bounds or rate are outside the native range" );
        }
        if( check_engine_state && !definition.deficiency.empty() &&
            !ctx_defines( context.defines_effect_type, definition.deficiency ) &&
            !efftype_id( definition.deficiency ).is_valid() ) {
            throw std::runtime_error( "vitamin '" + definition.id +
                                      "' references unknown deficiency effect '" +
                                      definition.deficiency + "'" );
        }
        if( check_engine_state && !definition.excess.empty() &&
            !ctx_defines( context.defines_effect_type, definition.excess ) &&
            !efftype_id( definition.excess ).is_valid() ) {
            throw std::runtime_error( "vitamin '" + definition.id +
                                      "' references unknown excess effect '" + definition.excess + "'" );
        }
        validate_operation( check_engine_state, entry.operation,
                            vitamin_id( definition.id ).is_valid(),
                            definition.id, "vitamin" );
    }
    for( const vitamin_registration &entry : vitamins ) {
        const vitamin_definition_data &definition = *entry.definition;
        for( const auto &[decay_id, rate] : definition.decays_into ) {
            if( decay_id.empty() || !native_int( rate ) ||
                ( check_engine_state && state.vitamin_ids.count( decay_id ) == 0 &&
                  !vitamin_id( decay_id ).is_valid() ) ) {
                throw std::runtime_error( "vitamin '" + definition.id +
                                          "' decays into unknown vitamin '" + decay_id + "'" );
            }
        }
    }
}

template<typename ValidationState>
void validate_flags_math_and_damage_types(
    const std::vector<json_flag_registration> &json_flags,
    const std::vector<math_function_registration> &math_functions,
    const std::vector<damage_type_registration> &damage_types,
    const runtime &owner_runtime,
    const bool check_engine_state,
    ValidationState &state )
{
    for( const json_flag_registration &entry : json_flags ) {
        const json_flag_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "JSON flag" );
        if( !state.json_flag_ids.insert( definition.id ).second ||
            !native_int( definition.taste_modifier ) ) {
            throw std::runtime_error( "JSON flag '" + definition.id +
                                      "' is registered more than once or has an invalid taste modifier" );
        }
        validate_operation( check_engine_state, entry.operation,
                            flag_id( definition.id ).is_valid(),
                            definition.id, "JSON flag" );
    }
    for( const json_flag_registration &entry : json_flags ) {
        const json_flag_definition_data &definition = *entry.definition;
        if( check_engine_state && !definition.requires_flag.empty() &&
            state.json_flag_ids.count( definition.requires_flag ) == 0 &&
            !flag_id( definition.requires_flag ).is_valid() ) {
            throw std::runtime_error( "JSON flag '" + definition.id +
                                      "' requires unknown flag '" + definition.requires_flag + "'" );
        }
        for( const std::string &conflict : definition.conflicts ) {
            if( conflict.empty() || ( check_engine_state && state.json_flag_ids.count( conflict ) == 0 &&
                                      !flag_id( conflict ).is_valid() ) ) {
                throw std::runtime_error( "JSON flag '" + definition.id +
                                          "' conflicts with unknown flag '" + conflict + "'" );
            }
        }
    }

    for( const math_function_registration &entry : math_functions ) {
        const math_function_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "math function" );
        if( !state.math_function_ids.insert( definition.id ).second || definition.num_args < 0 ||
            definition.num_args > 1024 || definition.expression.empty() ||
            definition.expression.size() > 65536 ||
            definition.expression.find( '\0' ) != std::string::npos ||
            get_all_diag_funcs().find( definition.id ) != get_all_diag_funcs().end() ) {
            throw std::runtime_error( "math function '" + definition.id +
                                      "' has invalid or duplicate definition data" );
        }
        validate_operation( check_engine_state, entry.operation,
                            jmath_func_id( definition.id ).is_valid(),
                            definition.id, "math function" );
    }

    for( const damage_type_registration &entry : damage_types ) {
        const damage_type_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "damage type" );
        if( definition.name.empty() || !state.damage_type_ids.insert( definition.id ).second ||
            !finite_native_float( definition.bash_conversion_factor ) ||
            definition.bash_conversion_factor < 0.0 ||
            !finite_native_float( definition.melee_crit_dmg_mult ) ||
            definition.melee_crit_dmg_mult < 0.0 ||
            !finite_native_float( definition.melee_crit_dmg_mult_per_skill ) ||
            definition.melee_crit_dmg_mult_per_skill < 0.0 ||
            !finite_native_float( definition.melee_crit_armor_mult ) ||
            !finite_native_float( definition.melee_crit_armor_penetration ) ||
            definition.melee_crit_armor_penetration < 0.0 ) {
            throw std::runtime_error( "damage type '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        if( check_engine_state && !definition.skill.empty() &&
            state.skill_ids.count( definition.skill ) == 0 &&
            !skill_id( definition.skill ).is_valid() ) {
            throw std::runtime_error( "damage type '" + definition.id +
                                      "' references unknown skill '" + definition.skill + "'" );
        }
        if( !definition.on_hit_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.on_hit_handler ) ) {
            throw std::runtime_error( "damage type '" + definition.id +
                                      "' references missing on-hit handler '" +
                                      definition.on_hit_handler + "'" );
        }
        if( !definition.on_damage_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.on_damage_handler ) ) {
            throw std::runtime_error( "damage type '" + definition.id +
                                      "' references missing on-damage handler '" +
                                      definition.on_damage_handler + "'" );
        }
        validate_operation( check_engine_state, entry.operation,
                            damage_type_id( definition.id ).is_valid(),
                            definition.id, "damage type" );
    }
    for( const damage_type_registration &entry : damage_types ) {
        const damage_type_definition_data &definition = *entry.definition;
        if( check_engine_state && !definition.derived_from.empty() &&
            state.damage_type_ids.count( definition.derived_from ) == 0 &&
            !damage_type_id( definition.derived_from ).is_valid() ) {
            throw std::runtime_error( "damage type '" + definition.id +
                                      "' derives from unknown damage type '" +
                                      definition.derived_from + "'" );
        }
    }
}

template<typename ValidationState>
void validate_declarations_and_materials(
    const std::vector<item_registration> &items,
    const std::vector<std::shared_ptr<item_migration_definition_data>> &item_migrations,
    const std::vector<recipe_registration> &recipes,
    const std::vector<material_registration> &materials,
    const bool check_engine_state,
    ValidationState &state )
{
    for( const item_registration &entry : items ) {
        if( !entry.definition->is_abstract ) {
            state.declared_item_ids.insert( entry.definition->id );
        }
    }
    for( const auto &entry : item_migrations ) {
        const migration &native = entry->specification;
        require_valid_id( native.replace.str(), "item migration replacement" );
        for( const itype_id &id : entry->from ) {
            require_valid_id( id.str(), "item migration source" );
            if( id == native.replace ) {
                throw std::runtime_error( "item migration cannot replace '" + id.str() + "' with itself" );
            }
            state.item_migration_ids.insert( id.str() );
        }
        for( const migration::content &carried : native.contents ) {
            require_valid_id( carried.id.str(), "item migration content" );
        }
    }
    for( const recipe_registration &entry : recipes ) {
        if( !entry.definition->uncraft ) {
            state.declared_recipe_ids.insert( entry.definition->id );
        }
    }

    for( const material_registration &entry : materials ) {
        const material_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "material" );
        if( ( definition.copy_from.empty() && definition.name.empty() ) ||
            definition.chip_resistance.value_or( 0 ) < 0 ||
            !native_int( definition.chip_resistance.value_or( 0 ) ) ||
            definition.breathability.value_or( 0 ) < 0 ||
            definition.breathability.value_or( 0 ) >= static_cast<std::int64_t>( breathability_rating::last ) ||
            definition.repair_difficulty.value_or( 10 ) < 0 ||
            definition.repair_difficulty.value_or( 10 ) > MAX_SKILL ||
            !finite_native_float( definition.density.value_or( 1.0 ) ) ||
            definition.density.value_or( 1.0 ) <= 0.0 ||
            !finite_native_float( definition.sheet_thickness.value_or( 0.0 ) ) ||
            definition.sheet_thickness.value_or( 0.0 ) < 0.0 ||
            !finite_native_float( definition.specific_heat_liquid.value_or( 4.186 ) ) ||
            !finite_native_float( definition.specific_heat_solid.value_or( 2.108 ) ) ||
            !finite_native_float( definition.latent_heat.value_or( 334.0 ) ) ||
            !finite_native_float( definition.freezing_point.value_or( 0.0 ) ) ||
            !state.material_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "material '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        if( definition.wind_resistance && ( *definition.wind_resistance < 0 ||
                                            *definition.wind_resistance > 100 ) ) {
            throw std::runtime_error( "material '" + definition.id +
                                      "' has invalid wind resistance" );
        }
        for( const authored_text &adjective : definition.damage_adjectives ) {
            if( definition.copy_from.empty() && adjective.empty() ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' has an empty damage adjective" );
            }
        }
        for( const auto &[damage_id, amount] : definition.resistances ) {
            if( damage_id.empty() || ( check_engine_state &&
                                       state.damage_type_ids.count( damage_id ) == 0 &&
                                       !damage_type_id( damage_id ).is_valid() ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' references unknown damage type '" + damage_id + "'" );
            }
            if( !finite_native_float( amount ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' has an invalid resistance" );
            }
        }
        for( const auto &[vitamin_key, amount] : definition.vitamins ) {
            if( vitamin_key.empty() || ( check_engine_state &&
                                         state.vitamin_ids.count( vitamin_key ) == 0 &&
                                         !vitamin_id( vitamin_key ).is_valid() ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' references unknown vitamin '" + vitamin_key + "'" );
            }
            if( !finite_native_float( amount ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' has an invalid vitamin amount" );
            }
        }
        const auto known_item = [&state, check_engine_state]( const std::string & id ) {
            return !check_engine_state || id.empty() || state.declared_item_ids.count( id ) != 0 ||
                   item::type_is_defined( itype_id( id ) );
        };
        if( !known_item( definition.salvaged_into ) ) {
            throw std::runtime_error( "material '" + definition.id +
                                      "' references an unknown salvage item" );
        }
        for( const std::string &rep : definition.repaired_with ) {
            if( rep != "null" && !known_item( rep ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' references an unknown repair item '" + rep + "'" );
            }
        }
        for( const auto &[product, efficiency] : definition.burn_products ) {
            if( !known_item( product ) || !finite_native_float( efficiency ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' references an invalid burn product '" + product + "'" );
            }
        }
        for( const material_burn_definition &burn : definition.burn_data ) {
            if( burn.volume_ml_per_turn < 0 || !native_int( burn.volume_ml_per_turn ) ||
                !finite_native_float( burn.fuel ) || !finite_native_float( burn.smoke ) ||
                !finite_native_float( burn.burn ) ) {
                throw std::runtime_error( "material '" + definition.id +
                                          "' has invalid burn data" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            material_id( definition.id ).is_valid(),
                            definition.id, "material" );
    }
}

template<typename ValidationState>
void validate_proficiencies_and_weapons(
    const std::vector<proficiency_category_registration> &proficiency_categories,
    const std::vector<proficiency_registration> &proficiencies,
    const std::vector<weapon_category_registration> &weapon_categories,
    const bool check_engine_state,
    ValidationState &state )
{
    for( const proficiency_category_registration &entry : proficiency_categories ) {
        const proficiency_category_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "proficiency category" );
        if( definition.name.empty() || definition.description.empty() ||
            !state.proficiency_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "proficiency category '" + definition.id +
                                      "' requires name, description, and one registration per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            proficiency_category_id( definition.id ).is_valid(),
                            definition.id, "proficiency category" );
    }
    static const std::set<std::string> proficiency_attributes = {
        "strength", "dexterity", "intelligence", "perception", "stamina"
    };
    for( const proficiency_registration &entry : proficiencies ) {
        const proficiency_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "proficiency" );
        if( definition.name.empty() || definition.description.empty() || definition.category.empty() ||
            definition.time_to_learn_turns <= 0 || !native_int( definition.time_to_learn_turns ) ||
            !finite_native_float( definition.time_multiplier ) || definition.time_multiplier < 0.0 ||
            !finite_native_float( definition.skill_penalty ) || definition.skill_penalty < 0.0 ||
            !finite_native_float( definition.weakpoint_bonus ) ||
            !finite_native_float( definition.weakpoint_penalty ) ||
            !state.proficiency_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "proficiency '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        if( check_engine_state && state.proficiency_category_ids.count( definition.category ) == 0 &&
            !proficiency_category_id( definition.category ).is_valid() ) {
            throw std::runtime_error( "proficiency '" + definition.id +
                                      "' references unknown category '" + definition.category + "'" );
        }
        for( const proficiency_bonus_definition &bonus : definition.bonuses ) {
            if( proficiency_attributes.count( bonus.attribute ) == 0 || bonus.category.empty() ||
                !finite_native_float( bonus.value ) ) {
                throw std::runtime_error( "proficiency '" + definition.id + "' has an invalid bonus" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            proficiency_id( definition.id ).is_valid(),
                            definition.id, "proficiency" );
    }
    for( const proficiency_registration &entry : proficiencies ) {
        for( const std::string &required : entry.definition->required ) {
            if( required.empty() || ( check_engine_state && state.proficiency_ids.count( required ) == 0 &&
                                      !proficiency_id( required ).is_valid() ) ) {
                throw std::runtime_error( "proficiency '" + entry.definition->id +
                                          "' requires unknown proficiency '" + required + "'" );
            }
        }
    }

    for( const weapon_category_registration &entry : weapon_categories ) {
        const weapon_category_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "weapon category" );
        if( definition.name.empty() || !state.weapon_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "weapon category '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        for( const std::string &proficiency : definition.proficiencies ) {
            if( proficiency.empty() || ( check_engine_state &&
                                         state.proficiency_ids.count( proficiency ) == 0 &&
                                         !proficiency_id( proficiency ).is_valid() ) ) {
                throw std::runtime_error( "weapon category '" + definition.id +
                                          "' references unknown proficiency '" + proficiency + "'" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            weapon_category_id( definition.id ).is_valid(),
                            definition.id, "weapon category" );
    }
}

template<typename ValidationState>
void validate_item_crafting_and_ammo_categories(
    const std::vector<item_category_registration> &item_categories,
    const std::vector<crafting_category_registration> &crafting_categories,
    const std::vector<ammunition_type_registration> &ammunition_types,
    const bool check_engine_state,
    ValidationState &state )
{
    for( const item_category_registration &entry : item_categories ) {
        const item_category_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "item category" );
        if( definition.header.empty() || definition.noun.empty() || !native_int( definition.sort_rank ) ||
            !finite_native_float( definition.spawn_rate ) || definition.spawn_rate < 0.0 ||
            !state.item_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "item category '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        for( const item_category_priority_definition &priority : definition.priority_zones ) {
            if( priority.zone.empty() || ( !priority.filthy && priority.flags.empty() ) ) {
                throw std::runtime_error( "item category '" + definition.id +
                                          "' has an unusable priority-zone rule" );
            }
            for( const std::string &flag : priority.flags ) {
                if( flag.empty() || ( check_engine_state && state.json_flag_ids.count( flag ) == 0 &&
                                      !flag_id( flag ).is_valid() ) ) {
                    throw std::runtime_error( "item category '" + definition.id +
                                              "' references unknown flag '" + flag + "'" );
                }
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            item_category_id( definition.id ).is_valid(),
                            definition.id, "item category" );
    }

    for( const crafting_category_registration &entry : crafting_categories ) {
        const crafting_category_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "recipe category" );
        if( definition.id.rfind( "CC_", 0 ) != 0 || definition.subcategories.empty() ||
            !state.crafting_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "recipe category '" + definition.id +
                                      "' requires a CC_ id, subcategories, and one registration per transaction" );
        }
        const std::string prefix = "CSC_" + definition.id.substr( 3 ) + "_";
        std::set<std::string> subcategory_ids;
        for( const std::string &subcategory : definition.subcategories ) {
            if( ( subcategory != "CSC_ALL" && subcategory.rfind( prefix, 0 ) != 0 ) ||
                !subcategory_ids.insert( subcategory ).second ) {
                throw std::runtime_error( "recipe category '" + definition.id +
                                          "' has an invalid or duplicate subcategory '" + subcategory + "'" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            crafting_category_id( definition.id ).is_valid(),
                            definition.id, "recipe category" );
    }

    for( const ammunition_type_registration &entry : ammunition_types ) {
        const ammunition_type_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "ammunition type" );
        if( definition.name.empty() || !state.ammunition_type_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "ammunition type '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            ammotype( definition.id ).is_valid(),
                            definition.id, "ammunition type" );
    }
}

} // namespace

void items_content_transaction::impl::validate_foundations(
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context, validation_state &state ) const
{
    validate_skills_and_vitamins( tool_qualities, skill_displays, skills, vitamins,
                                  check_engine_state, context, state );
    validate_flags_math_and_damage_types( json_flags, math_functions, damage_types,
                                          owner_runtime, check_engine_state, state );
    validate_declarations_and_materials( items, item_migrations, recipes, materials,
                                         check_engine_state, state );
    validate_proficiencies_and_weapons( proficiency_categories, proficiencies, weapon_categories,
                                        check_engine_state, state );
    validate_item_crafting_and_ammo_categories( item_categories, crafting_categories,
            ammunition_types, check_engine_state, state );
}

bool items_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state, const items_content_validation_context &context,
        std::string &error ) const
{
    try {
        impl::validation_state state;
        pimpl_->validate_foundations( owner_runtime, check_engine_state, context, state );
        pimpl_->validate_groups_and_ammo( owner_runtime, check_engine_state, context, state );
        pimpl_->validate_items( owner_runtime, check_engine_state, context, state );
        pimpl_->validate_recipes( owner_runtime, check_engine_state, context, state );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_items.h"

namespace cata::lua_platform
{

bool items_content_transaction::validate( const runtime &, bool,
        const items_content_validation_context &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
