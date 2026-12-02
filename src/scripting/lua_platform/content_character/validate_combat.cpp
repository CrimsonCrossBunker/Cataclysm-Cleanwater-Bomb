#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void validate_profession_item_requirements(
    const detail::profession_item_substitution_native_requirement &requirements,
    const std::string &owner,
    const bool check_engine_state,
    const character_content_validation_index &index )
{
    std::set<std::string> traits;
    for( const std::string &trait : requirements.present ) {
        require_valid_id( trait, "profession item substitution trait" );
        if( !traits.insert( trait ).second ||
            ( check_engine_state && !index_defines( index.defines_trait, trait ) &&
              !trait_id( trait ).is_valid() ) ) {
            throw std::runtime_error( std::string( owner ).append(
                                          " has an unknown, duplicate, or contradictory trait '" ).append( trait ).append( "'" ) );
        }
    }
    for( const std::string &trait : requirements.absent ) {
        require_valid_id( trait, "profession item substitution trait" );
        if( !traits.insert( trait ).second ||
            ( check_engine_state && !index_defines( index.defines_trait, trait ) &&
              !trait_id( trait ).is_valid() ) ) {
            throw std::runtime_error( std::string( owner ).append(
                                          " has an unknown, duplicate, or contradictory trait '" ).append( trait ).append( "'" ) );
        }
    }
}

void validate_profession_item_rules(
    const std::vector<profession_item_substitution_registration> &profession_item_substitutions,
    const std::vector<profession_item_bonus_registration> &profession_item_bonuses,
    const bool check_engine_state,
    const character_content_validation_index &index )
{
    std::set<std::string> profession_item_substitution_ids;
    for( const profession_item_substitution_registration &entry :
         profession_item_substitutions ) {
        const profession_item_substitution_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "profession item substitution" );
        if( !profession_item_substitution_ids.insert( definition.id ).second ||
            definition.rules.empty() || definition.rules.size() > 256 ||
            ( check_engine_state && !index_defines( index.defines_item, definition.id ) &&
              !item::type_is_defined( itype_id( definition.id ) ) ) ) {
            throw std::runtime_error( "profession item substitution '" + definition.id +
                                      "' has an unknown item, no rules, or a duplicate id" );
        }
        for( const detail::profession_item_substitution_native_rule &rule :
             definition.rules ) {
            validate_profession_item_requirements(
                rule.requirements, "profession item substitution '" + definition.id + "'",
                check_engine_state, index );
            if( rule.replacements.empty() || rule.replacements.size() > 64 ) {
                throw std::runtime_error( "profession item substitution '" + definition.id +
                                          "' requires bounded replacement lists" );
            }
            for( const detail::profession_item_substitution_native_replacement &replacement :
                 rule.replacements ) {
                require_valid_id( replacement.item, "profession item replacement" );
                if( !std::isfinite( replacement.ratio ) || replacement.ratio <= 0.0 ||
                    ( check_engine_state &&
                      !index_defines( index.defines_item, replacement.item ) &&
                      !item::type_is_defined( itype_id( replacement.item ) ) ) ) {
                    throw std::runtime_error( "profession item substitution '" + definition.id +
                                              "' has an invalid replacement '" +
                                              replacement.item + "'" );
                }
            }
        }
        validate_operation(
            check_engine_state, entry.operation,
            detail::profession_item_substitution_registry_contains( definition.id ),
            definition.id, "profession item substitution" );
    }

    std::set<std::string> profession_item_bonus_ids;
    for( const profession_item_bonus_registration &entry : profession_item_bonuses ) {
        const profession_item_bonus_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "profession item bonus group" );
        if( !profession_item_bonus_ids.insert( definition.id ).second ||
            definition.requirements.empty() || definition.requirements.size() > 256 ||
            ( check_engine_state && !index_defines( index.defines_item_group, definition.id ) &&
              !item_group::group_is_defined( item_group_id( definition.id ) ) ) ) {
            throw std::runtime_error( "profession item bonus '" + definition.id +
                                      "' has an unknown group, no conditions, or a duplicate id" );
        }
        for( const detail::profession_item_substitution_native_requirement &requirements :
             definition.requirements ) {
            validate_profession_item_requirements(
                requirements, "profession item bonus '" + definition.id + "'",
                check_engine_state, index );
        }
        validate_operation(
            check_engine_state, entry.operation,
            detail::profession_item_bonus_registry_contains( definition.id ),
            definition.id, "profession item bonus" );
    }
}

void validate_technique_entry(
    const technique_registration &entry,
    const std::vector<martial_art_registration> &martial_arts,
    const runtime &owner_runtime,
    const bool check_engine_state,
    const character_content_validation_index &index,
    std::set<std::string> &technique_ids )
{
    const technique_definition_data &definition = *entry.definition;
    require_valid_id( definition.id, "technique" );
    if( definition.name.empty() ||
        !technique_ids.insert( definition.id ).second ||
        definition.cooldown_turns < 0 ||
        definition.cooldown_turns > to_turns<int>( 1_days ) ||
        ( definition.cooldown_turns > 0 && !definition.manual_activation ) ||
        definition.weighting < 0 ||
        !std::isfinite( definition.cooldown_seconds ) ||
        definition.cooldown_seconds < 0.0 || definition.cooldown_seconds > 86400.0 ||
        definition.repeat_min < 1 ||
        definition.repeat_max < definition.repeat_min ||
        definition.down_dur < 0 ||
        definition.stun_dur < 0 ||
        definition.knockback_dist < 0 ||
        !std::isfinite( definition.knockback_spread ) ||
        definition.knockback_spread < 0.0 ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' has invalid ranges or a duplicate registration" );
    }
    if( definition.manual_activation && ( definition.crit_tec || definition.defensive ||
                                          definition.dummy ||
                                          definition.dodge_counter || definition.block_counter ||
                                          definition.miss_recovery || definition.grab_break ||
                                          definition.attack_vectors.empty() ) ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' cannot be activated manually" );
    }
    if( !definition.grapple_action.empty() ) {
        if( ( definition.grapple_action != "hold" && definition.grapple_action != "drag" &&
              definition.grapple_action != "throw" ) ||
            !definition.manual_activation || !definition.strictly_unarmed ||
            definition.reach_tec || definition.reach_ok ||
            definition.grapple_power <= 0 || !fits_native_int( definition.grapple_power ) ||
            definition.grapple_stamina <= 0 || !fits_native_int( definition.grapple_stamina ) ||
            definition.grapple_cooldown_turns <= 0 ||
            !fits_native_int( definition.grapple_cooldown_turns ) ) {
            throw std::runtime_error( "technique '" + definition.id +
                                      "' has invalid grappling parameters" );
        }
    }
    if( !definition.grapple_handler.empty() &&
        ( definition.grapple_action.empty() ||
          owner_runtime.handlers.count( definition.grapple_handler ) == 0 ) ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' requires a grapple action and a registered grapple plan handler" );
    }
    if( definition.flags.count( "LUA_POSITION_TECHNIQUE" ) != 0 ) {
        throw std::runtime_error( "use position_plan to author position techniques" );
    }
    for( const std::string &category : definition.weapon_categories ) {
        if( check_engine_state && !index_defines( index.defines_weapon_category, category ) &&
            !weapon_category_id( category ).is_valid() ) {
            throw std::runtime_error( "technique references unknown weapon category '" + category + "'" );
        }
    }
    for( const auto &[type, multiplier] : definition.damage_multipliers ) {
        if( check_engine_state && !index_defines( index.defines_damage_type, type ) &&
            !damage_type_id( type ).is_valid() ) {
            throw std::runtime_error( "technique references unknown damage type '" + type + "'" );
        }
    }
    if( !definition.position_handler.empty() &&
        ( !definition.manual_activation || !definition.grapple_action.empty() ||
          !definition.apply_handler.empty() || !definition.aoe.empty() ||
          definition.disarms || definition.take_weapon || definition.side_switch ||
          definition.needs_ammo || definition.wall_adjacent ||
          definition.reach_tec || definition.reach_ok || definition.down_dur != 0 ||
          definition.stun_dur != 0 || definition.knockback_dist != 0 ||
          definition.repeat_min != 1 || definition.repeat_max != 1 ||
          owner_runtime.handlers.count( definition.position_handler ) == 0 ) ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' requires a registered position plan and a manual single-position action" );
    }
    for( const std::string &vector : definition.attack_vectors ) {
        if( vector.empty() ||
            ( check_engine_state && !index_defines( index.defines_attack_vector, vector ) &&
              !attack_vector_id( vector ).is_valid() ) ) {
            throw std::runtime_error( "technique '" + definition.id +
                                      "' references an invalid attack vector '" +
                                      vector + "'" );
        }
    }
    for( const auto &[skill, level] : definition.min_skills ) {
        if( skill.empty() || level < 0 ||
            level > std::numeric_limits<int>::max() ||
            ( check_engine_state && !index_defines( index.defines_skill, skill ) &&
              !skill_id( skill ).is_valid() ) ) {
            throw std::runtime_error( "technique '" + definition.id +
                                      "' references an invalid skill requirement" );
        }
    }
    if( !definition.apply_handler.empty() &&
        owner_runtime.handlers.count( definition.apply_handler ) == 0 ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' references missing application handler '" +
                                  definition.apply_handler + "'" );
    }
    if( !definition.condition_handler.empty() &&
        owner_runtime.handlers.count( definition.condition_handler ) == 0 ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' references missing condition handler '" +
                                  definition.condition_handler + "'" );
    }
    if( !definition.charge_damage_handler.empty() &&
        owner_runtime.handlers.count( definition.charge_damage_handler ) == 0 ) {
        throw std::runtime_error( "technique '" + definition.id +
                                  "' references missing charge damage handler '" +
                                  definition.charge_damage_handler + "'" );
    }
    validate_operation( check_engine_state, entry.operation,
                        matec_id( definition.id ).is_valid(),
                        definition.id, "technique" );
    for( const std::string &style : definition.styles ) {
        require_valid_id( style, "martial art" );
        if( check_engine_state &&
            !registration_id_exists( martial_arts, style ) &&
            !matype_id( style ).is_valid() ) {
            throw std::runtime_error( "technique '" + definition.id +
                                      "' references an invalid martial art '" + style + "'" );
        }
    }
}

void validate_martial_arts(
    const std::vector<martial_art_registration> &martial_arts,
    const std::vector<technique_registration> &techniques,
    const runtime &owner_runtime,
    const bool check_engine_state,
    const character_content_validation_index &index )
{
    std::set<std::string> martial_art_ids;
    for( const martial_art_registration &entry : martial_arts ) {
        const martial_art_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "martial art" );
        if( definition.name.empty() ||
            !martial_art_ids.insert( definition.id ).second ||
            definition.learn_difficulty < 0 ||
            definition.arm_block < 0 || definition.arm_block > 100 ||
            definition.leg_block < 0 || definition.leg_block > 100 ) {
            throw std::runtime_error( "martial art '" + definition.id +
                                      "' has invalid ranges or a duplicate registration" );
        }
        for( const auto &[skill, level] : definition.autolearn_skills ) {
            if( skill.empty() || level < 0 ||
                ( check_engine_state && !index_defines( index.defines_skill, skill ) &&
                  !skill_id( skill ).is_valid() ) ) {
                throw std::runtime_error( "martial art '" + definition.id +
                                          "' references an invalid autolearn skill" );
            }
        }
        if( check_engine_state ) {
            for( const std::string &technique : definition.techniques ) {
                if( !registration_id_exists( techniques, technique ) &&
                    !matec_id( technique ).is_valid() ) {
                    throw std::runtime_error( "martial art '" + definition.id +
                                              "' references an invalid technique '" +
                                              technique + "'" );
                }
            }
            for( const std::string &weapon : definition.weapons ) {
                if( !index_defines( index.defines_item, weapon ) && !itype_id( weapon ).is_valid() ) {
                    throw std::runtime_error( "martial art '" + definition.id +
                                              "' references an invalid weapon '" +
                                              weapon + "'" );
                }
            }
            for( const std::string &category : definition.weapon_categories ) {
                if( !index_defines( index.defines_weapon_category, category ) &&
                    !weapon_category_id( category ).is_valid() ) {
                    throw std::runtime_error( "martial art '" + definition.id +
                                              "' references an invalid weapon category '" +
                                              category + "'" );
                }
            }
        }
        for( const auto &[phase, handler_id] : definition.handlers ) {
            static const std::set<std::string> phases = {
                "static", "move", "pause", "hit", "attack", "dodge",
                "block", "gethit", "miss", "crit", "kill"
            };
            if( phases.count( phase ) == 0 || handler_id.empty() ||
                owner_runtime.handlers.count( handler_id ) == 0 ) {
                throw std::runtime_error( "martial art '" + definition.id +
                                          "' has an invalid " + phase + " handler" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            matype_id( definition.id ).is_valid(),
                            definition.id, "martial art" );
    }
}

void validate_magic_types(
    const std::vector<magic_type_registration> &magic_types,
    const runtime &owner_runtime,
    const bool check_engine_state,
    const character_content_validation_index &index )
{
    std::set<std::string> magic_type_ids;
    for( const magic_type_registration &entry : magic_types ) {
        const magic_type_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "magic type" );
        const std::optional<magic_energy_type> energy =
            platform_magic_energy_type( definition.energy_source );
        if( !magic_type_ids.insert( definition.id ).second || !energy ||
            !std::isfinite( definition.failure_cost_fraction ) ||
            definition.failure_cost_fraction < 0.0 ||
            !std::isfinite( definition.failure_experience_fraction ) ||
            definition.failure_experience_fraction < 0.0 ||
            color_from_string( definition.energy_color,
                               report_color_error::no ) == c_unset ||
            ( definition.max_book_level &&
              ( *definition.max_book_level < 0 ||
                *definition.max_book_level > std::numeric_limits<int>::max() ) ) ||
            definition.level_for_experience_handler.empty() !=
            definition.experience_for_level_handler.empty() ) {
            throw std::runtime_error( "magic type '" + definition.id +
                                      "' has invalid energy, progression, limits, or fractions" );
        }
        if( *energy == magic_energy_type::vitamin ) {
            if( definition.vitamin.empty() ||
                ( check_engine_state &&
                  !index_defines( index.defines_vitamin, definition.vitamin ) &&
                  !vitamin_id( definition.vitamin ).is_valid() ) ) {
                throw std::runtime_error( "magic type '" + definition.id +
                                          "' needs a valid vitamin energy source" );
            }
        } else if( !definition.vitamin.empty() ) {
            throw std::runtime_error( "magic type '" + definition.id +
                                      "' declares a vitamin for non-vitamin energy" );
        }
        for( const std::string &flag : definition.cannot_cast_flags ) {
            if( flag.empty() ) {
                throw std::runtime_error( "magic type '" + definition.id +
                                          "' has an empty casting restriction" );
            }
        }
        const std::array<std::pair<const char *, const std::string *>, 7> handlers = { {
                { "level-for-experience", &definition.level_for_experience_handler },
                { "experience-for-level", &definition.experience_for_level_handler },
                { "casting-experience", &definition.casting_experience_handler },
                { "failure-chance", &definition.failure_chance_handler },
                { "failure-cost", &definition.failure_cost_handler },
                { "failure-experience", &definition.failure_experience_handler },
                { "failure", &definition.failure_handler },
            }
        };
        for( const auto &[label, handler_id] : handlers ) {
            if( !handler_id->empty() && owner_runtime.handlers.count( *handler_id ) == 0 ) {
                throw std::runtime_error( "magic type '" + definition.id +
                                          "' references missing " + label +
                                          " handler '" + *handler_id + "'" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            magic_type_id( definition.id ).is_valid(),
                            definition.id, "magic type" );
    }
}

void validate_movement_modes(
    const std::vector<movement_mode_registration> &movement_modes,
    const bool check_engine_state )
{
    std::set<std::string> movement_mode_ids;
    for( const movement_mode_registration &entry : movement_modes ) {
        const movement_mode_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "movement mode" );
        if( !movement_mode_ids.insert( definition.id ).second ||
            definition.name.empty() ||
            !platform_movement_mode_type( definition.kind ) ||
            definition.character_symbol == 0 || definition.panel_symbol == 0 ||
            color_from_string( definition.panel_color,
                               report_color_error::no ) == c_unset ||
            color_from_string( definition.symbol_color,
                               report_color_error::no ) == c_unset ||
            !std::isfinite( definition.exertion ) || definition.exertion < 0.0 ||
            definition.exertion > std::numeric_limits<float>::max() ||
            !std::isfinite( definition.riding_exertion ) ||
            definition.riding_exertion < 0.0 ||
            definition.riding_exertion > std::numeric_limits<float>::max() ||
            !std::isfinite( definition.stamina_multiplier ) ||
            definition.stamina_multiplier < 0.0 ||
            definition.stamina_multiplier > std::numeric_limits<float>::max() ||
            !std::isfinite( definition.sound_multiplier ) ||
            definition.sound_multiplier < 0.0 ||
            definition.sound_multiplier > std::numeric_limits<float>::max() ||
            !std::isfinite( definition.speed_multiplier ) ||
            definition.speed_multiplier <= 0.0 ||
            definition.speed_multiplier > std::numeric_limits<float>::max() ||
            definition.mech_power_kilojoules < 0 ||
            definition.mech_power_kilojoules > std::numeric_limits<int>::max() ||
            definition.swim_speed_modifier < std::numeric_limits<int>::min() ||
            definition.swim_speed_modifier > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "movement mode '" + definition.id +
                                      "' has invalid symbols, colors, type, or movement values" );
        }
        std::set<steed_type> steed_messages;
        for( const movement_mode_message_definition_data &messages :
             definition.messages ) {
            const std::optional<steed_type> steed =
                platform_steed_type( messages.steed );
            if( !steed || !steed_messages.insert( *steed ).second ||
                messages.prepare.empty() || messages.success.empty() ||
                messages.failure.empty() ) {
                throw std::runtime_error( "movement mode '" + definition.id +
                                          "' has invalid or duplicate steed messages" );
            }
        }
        if( steed_messages.size() != 3 ) {
            throw std::runtime_error( "movement mode '" + definition.id +
                                      "' needs messages for none, animal, and mech" );
        }
        validate_operation( check_engine_state, entry.operation,
                            move_mode_id( definition.id ).is_valid(),
                            definition.id, "movement mode" );
    }
}

} // namespace

void character_content_transaction::impl::validate_combat_and_movement(
    const runtime &owner_runtime, const bool check_engine_state,
    const character_content_validation_index &index ) const
{
    validate_profession_item_rules(
        profession_item_substitutions, profession_item_bonuses, check_engine_state, index );
    std::set<std::string> technique_ids;
    for( const technique_registration &entry : techniques ) {
        validate_technique_entry(
            entry, martial_arts, owner_runtime, check_engine_state, index, technique_ids );
    }
    validate_martial_arts( martial_arts, techniques, owner_runtime, check_engine_state, index );
    validate_magic_types( magic_types, owner_runtime, check_engine_state, index );
    validate_movement_modes( movement_modes, check_engine_state );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
