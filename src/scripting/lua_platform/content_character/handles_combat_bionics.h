#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_COMBAT_BIONICS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_COMBAT_BIONICS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/handles_abilities.h"

namespace cata::lua_platform::character_detail
{
struct bionic_definition_handle {
    std::shared_ptr < bionic_definition_data > definition;
    std::shared_ptr < owner_token > token;

    bionic_definition_handle &activation_spell( const sol::table &options ) {
        require_building_handle( token, *definition, "bionic" );
        definition->activation_spell = enchantment_definition_handle::parse_spell( options );
        return *this;
    }

    bionic_definition_handle &fuel( const std::string &material ) {
        require_building_handle( token, *definition, "bionic" );
        definition->fuel_options.push_back( material );
        return *this;
    }

    bionic_definition_handle &enchantment( const std::string &enchantment ) {
        require_building_handle( token, *definition, "bionic" );
        definition->enchantments.push_back( enchantment );
        return *this;
    }

    bionic_definition_handle &martial_art( const std::string &style ) {
        require_building_handle( token, *definition, "bionic" );
        definition->martial_arts.push_back( style );
        return *this;
    }

    bionic_definition_handle &proficiency( const std::string &proficiency ) {
        require_building_handle( token, *definition, "bionic" );
        definition->proficiencies.push_back( proficiency );
        return *this;
    }

    bionic_definition_handle &passive_item( const std::string &item ) {
        require_building_handle( token, *definition, "bionic" );
        definition->passive_pseudo_items.push_back( item );
        return *this;
    }

    bionic_definition_handle &toggled_item( const std::string &item ) {
        require_building_handle( token, *definition, "bionic" );
        definition->toggled_pseudo_items.push_back( item );
        return *this;
    }

    bionic_definition_handle &cancel_mutation( const std::string &trait ) {
        require_building_handle( token, *definition, "bionic" );
        definition->canceled_mutations.push_back( trait );
        return *this;
    }

    bionic_definition_handle &include_bionic( const std::string &bionic ) {
        require_building_handle( token, *definition, "bionic" );
        definition->included_bionics.push_back( bionic );
        return *this;
    }

    bionic_definition_handle &auto_deactivate( const std::string &bionic ) {
        require_building_handle( token, *definition, "bionic" );
        definition->auto_deactivated_bionics.push_back( bionic );
        return *this;
    }

    bionic_definition_handle &flag( const std::string &flag,
                                    const std::string &state ) {
        require_building_handle( token, *definition, "bionic" );
        if( state.empty() || state == "always" ) {
            definition->flags.push_back( flag );
        } else if( state == "active" ) {
            definition->active_flags.push_back( flag );
        } else if( state == "inactive" ) {
            definition->inactive_flags.push_back( flag );
        } else {
            throw std::runtime_error( "bionic flag state must be always, active, or inactive" );
        }
        return *this;
    }

    bionic_definition_handle &environment_protection( const std::string &bodypart,
            const std::int64_t amount ) {
        require_building_handle( token, *definition, "bionic" );
        definition->environment_protection.emplace_back( bodypart, amount );
        return *this;
    }

    bionic_definition_handle &armor( const std::string &bodypart,
                                     const std::string &damage_type,
                                     const double amount ) {
        require_building_handle( token, *definition, "bionic" );
        definition->protection.push_back( { bodypart, damage_type, amount } );
        return *this;
    }

    bionic_definition_handle &occupies( const std::string &bodypart,
                                        const std::int64_t slots ) {
        require_building_handle( token, *definition, "bionic" );
        definition->occupied_bodyparts.emplace_back( bodypart, slots );
        return *this;
    }

    bionic_definition_handle &encumbers( const std::string &bodypart,
                                         const std::int64_t amount ) {
        require_building_handle( token, *definition, "bionic" );
        definition->encumbrance.emplace_back( bodypart, amount );
        return *this;
    }

    bionic_definition_handle &installable_weapon_flag( const std::string &flag ) {
        require_building_handle( token, *definition, "bionic" );
        definition->installable_weapon_flags.push_back( flag );
        return *this;
    }

    bionic_definition_handle &replace_bodypart( const std::string &bodypart ) {
        require_building_handle( token, *definition, "bionic" );
        definition->replaced_bodyparts.push_back( bodypart );
        return *this;
    }

    bionic_definition_handle &conflict_mutation( const std::string &trait ) {
        require_building_handle( token, *definition, "bionic" );
        definition->mutation_conflicts.push_back( trait );
        return *this;
    }

    bionic_definition_handle &give_mutation_when_removed( const std::string &trait ) {
        require_building_handle( token, *definition, "bionic" );
        definition->give_mutation_on_removal.push_back( trait );
        return *this;
    }

    bionic_definition_handle &learn_spell( const std::string &spell,
                                           const std::int64_t level ) {
        require_building_handle( token, *definition, "bionic" );
        definition->learned_spells.emplace_back( spell, level );
        return *this;
    }

    bionic_definition_handle &available_upgrade( const std::string &bionic ) {
        require_building_handle( token, *definition, "bionic" );
        definition->available_upgrades.push_back( bionic );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "bionic" );
        return definition->id;
    }
};

struct technique_definition_handle {
    std::shared_ptr < technique_definition_data > definition;
    std::shared_ptr < owner_token > token;

    technique_definition_handle &weapon_category( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique weapon category cannot be empty" );
        }
        definition->weapon_categories.insert( value );
        return *this;
    }

    technique_definition_handle &damage_multiplier( const std::string &type, const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( type.empty() || !std::isfinite( value ) || value <= 0 || value > 10 ) {
            throw std::runtime_error( "technique damage multiplier must be in (0, 10]" );
        }
        definition->damage_multipliers[type] = value;
        return *this;
    }

    technique_definition_handle &move_cost_multiplier( const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( !std::isfinite( value ) || value <= 0 || value > 10 ) {
            throw std::runtime_error( "technique move-cost multiplier must be in (0, 10]" );
        }
        definition->move_cost_multiplier = value;
        return *this;
    }

    technique_definition_handle &accuracy_bonus( const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( !std::isfinite( value ) || value < -20 || value > 20 ) {
            throw std::runtime_error( "technique accuracy bonus must be in [-20, 20]" );
        }
        definition->accuracy_bonus = value;
        return *this;
    }

    technique_definition_handle &style( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique style id cannot be empty" );
        }
        definition->styles.insert( value );
        return *this;
    }

    technique_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    technique_definition_handle &attack_vector( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique attack-vector id cannot be empty" );
        }
        definition->attack_vectors.push_back( value );
        return *this;
    }

    technique_definition_handle &requires_skill( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "technique" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "technique skill requirement must be non-negative" );
        }
        definition->min_skills.emplace_back( skill, level );
        return *this;
    }

    technique_definition_handle &on_apply( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique application handler id cannot be empty" );
        }
        definition->apply_handler = handler_id;
        return *this;
    }

    technique_definition_handle &cooldown_duration( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique cooldown handler id cannot be empty" );
        }
        definition->cooldown_handler = handler_id;
        return *this;
    }

    technique_definition_handle &active_when( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique condition handler id cannot be empty" );
        }
        definition->condition_handler = handler_id;
        return *this;
    }

    technique_definition_handle &charge_damage( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique charge damage handler id cannot be empty" );
        }
        definition->charge_damage_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "technique" );
        return definition->id;
    }
};

struct martial_art_definition_handle {
    std::shared_ptr < martial_art_definition_data > definition;
    std::shared_ptr < owner_token > token;

    martial_art_definition_handle &autolearn( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "martial art" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "martial-art autolearn skill must be non-negative" );
        }
        definition->autolearn_skills.emplace_back( skill, level );
        return *this;
    }

    martial_art_definition_handle &technique( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art technique id cannot be empty" );
        }
        definition->techniques.push_back( value );
        return *this;
    }

    martial_art_definition_handle &weapon( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art weapon id cannot be empty" );
        }
        definition->weapons.push_back( value );
        return *this;
    }

    martial_art_definition_handle &weapon_category( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art weapon-category id cannot be empty" );
        }
        definition->weapon_categories.push_back( value );
        return *this;
    }

    martial_art_definition_handle &on( const std::string &phase,
                                       const std::string &handler_id ) {
        require_building_handle( token, *definition, "martial art" );
        if( !martialart::is_lifecycle_phase( phase ) ) {
            throw std::runtime_error( "unknown martial-art phase '" + phase + "'" );
        }
        if( handler_id.empty() ) {
            throw std::runtime_error( "martial-art handler id cannot be empty" );
        }
        definition->handlers[phase] = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "martial art" );
        return definition->id;
    }
};

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_COMBAT_BIONICS_H
