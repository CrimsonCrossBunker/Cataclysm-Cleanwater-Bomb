#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_A_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_A_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"

namespace cata::lua_platform::character_detail
{
struct magic_type_definition_handle {
    std::shared_ptr < magic_type_definition_data > definition;
    std::shared_ptr < owner_token > token;

    magic_type_definition_handle &cannot_cast_when( const std::string &flag ) {
        require_building_handle( token, *definition, "magic type" );
        if( flag.empty() ) {
            throw std::runtime_error( "magic-type casting flag cannot be empty" );
        }
        definition->cannot_cast_flags.insert( flag );
        return *this;
    }

    magic_type_definition_handle &progression( const std::string &level_handler,
            const std::string &experience_handler ) {
        require_building_handle( token, *definition, "magic type" );
        if( level_handler.empty() || experience_handler.empty() ) {
            throw std::runtime_error( "magic-type progression needs two named handlers" );
        }
        definition->level_for_experience_handler = level_handler;
        definition->experience_for_level_handler = experience_handler;
        return *this;
    }

    magic_type_definition_handle &casting_experience( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type casting-experience handler cannot be empty" );
        }
        definition->casting_experience_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_chance( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-chance handler cannot be empty" );
        }
        definition->failure_chance_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_cost( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-cost handler cannot be empty" );
        }
        definition->failure_cost_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_experience( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-experience handler cannot be empty" );
        }
        definition->failure_experience_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &on_failure( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure handler cannot be empty" );
        }
        definition->failure_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "magic type" );
        return definition->id;
    }
};

struct movement_mode_definition_handle {
    std::shared_ptr < movement_mode_definition_data > definition;
    std::shared_ptr < owner_token > token;

    movement_mode_definition_handle &messages( const std::string &steed,
            const sol::table &options ) {
        require_building_handle( token, *definition, "movement mode" );
        movement_mode_message_definition_data messages;
        messages.steed = steed;
        messages.prepare = detail::read_singular_text(
                               options.get < sol::object > ( "prepare" ), "", "movement-mode prepare message" );
        messages.success = detail::read_singular_text(
                               options.get < sol::object > ( "success" ), "", "movement-mode success message" );
        messages.failure = detail::read_singular_text_or(
                               options.get < sol::object > ( "failure" ), messages.failure,
                               "movement-mode failure message" );
        if( messages.prepare.empty() || messages.success.empty() || messages.failure.empty() ) {
            throw std::runtime_error( "movement-mode messages cannot be empty" );
        }
        definition->messages.push_back( std::move( messages ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "movement mode" );
        return definition->id;
    }
};

struct profession_definition_handle {
    std::shared_ptr < profession_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_definition_handle &items( const std::string &both,
                                         const std::string &male,
                                         const std::string &female ) {
        require_building_handle( token, *definition, "profession" );
        definition->items_both = both.empty() ? "EMPTY_GROUP" : both;
        definition->items_male = male.empty() ? "EMPTY_GROUP" : male;
        definition->items_female = female.empty() ? "EMPTY_GROUP" : female;
        return *this;
    }

    profession_definition_handle &requirement( const std::string &achievement ) {
        require_building_handle( token, *definition, "profession" );
        definition->requirements.push_back( achievement );
        return *this;
    }

    profession_definition_handle &skill( const std::string &skill,
                                         const std::int64_t level ) {
        require_building_handle( token, *definition, "profession" );
        definition->skills.emplace_back( skill, level );
        return *this;
    }

    profession_definition_handle &addiction( const std::string &type,
            const std::int64_t intensity ) {
        require_building_handle( token, *definition, "profession" );
        definition->addictions.push_back( { type, intensity } );
        return *this;
    }

    profession_definition_handle &cbm( const std::string &bionic ) {
        require_building_handle( token, *definition, "profession" );
        definition->cbms.push_back( bionic );
        return *this;
    }

    profession_definition_handle &proficiency( const std::string &proficiency ) {
        require_building_handle( token, *definition, "profession" );
        definition->proficiencies.push_back( proficiency );
        return *this;
    }

    profession_definition_handle &recipe( const std::string &recipe ) {
        require_building_handle( token, *definition, "profession" );
        definition->recipes.push_back( recipe );
        return *this;
    }

    profession_definition_handle &trait( const std::string &trait,
                                         const std::string &variant ) {
        require_building_handle( token, *definition, "profession" );
        definition->traits.push_back( { trait, variant } );
        return *this;
    }

    profession_definition_handle &forbid_trait( const std::string &trait ) {
        require_building_handle( token, *definition, "profession" );
        definition->forbidden_traits.push_back( trait );
        return *this;
    }

    profession_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "profession" );
        definition->flags.push_back( flag );
        return *this;
    }

    profession_definition_handle &hobby( const std::string &profession ) {
        require_building_handle( token, *definition, "profession" );
        definition->hobbies.push_back( profession );
        return *this;
    }

    profession_definition_handle &martial_art( const std::string &style ) {
        require_building_handle( token, *definition, "profession" );
        definition->martial_arts.push_back( style );
        return *this;
    }

    profession_definition_handle &martial_art_choice( const std::string &style ) {
        require_building_handle( token, *definition, "profession" );
        definition->martial_arts_choices.push_back( style );
        return *this;
    }

    profession_definition_handle &pet( const std::string &monster,
                                       const std::int64_t amount ) {
        require_building_handle( token, *definition, "profession" );
        definition->pets.emplace_back( monster, amount );
        return *this;
    }

    profession_definition_handle &spell( const std::string &spell,
                                         const std::int64_t level ) {
        require_building_handle( token, *definition, "profession" );
        definition->spells.emplace_back( spell, level );
        return *this;
    }

    profession_definition_handle &mission( const std::string &mission ) {
        require_building_handle( token, *definition, "profession" );
        definition->missions.push_back( mission );
        return *this;
    }

    profession_definition_handle &on_start( const std::string &handler_id ) {
        require_building_handle( token, *definition, "profession" );
        if( handler_id.empty() ) {
            throw std::runtime_error(
                "profession start handler id cannot be empty" );
        }
        definition->start_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession" );
        return definition->id;
    }
};

struct profession_group_definition_handle {
    std::shared_ptr < profession_group_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_group_definition_handle &profession( const std::string &profession_id ) {
        require_building_handle( token, *definition, "profession group" );
        if( profession_id.empty() ) {
            throw std::runtime_error( "profession-group entry id cannot be empty" );
        }
        definition->professions.push_back( profession_id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession group" );
        return definition->id;
    }
};

struct widget_definition_handle {
    std::shared_ptr < widget_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static widget_clause_definition_data parse_clause( const sol::table &options ) {
        widget_clause_definition_data clause;
        clause.id = options.get_or( "id", std::string() );
        clause.symbol = options.get_or( "symbol", options.get_or( "sym", std::string() ) );
        clause.text = detail::read_singular_text( options["text"], {}, "widget clause text" );
        clause.color = options.get_or( "color", std::string() );
        clause.value = options.get_or < std::int64_t > (
                           "value", std::numeric_limits < int >::min() );
        clause.condition_handler = options.get_or(
                                       "condition", options.get_or( "condition_handler", std::string() ) );
        clause.parse_tags = options.get_or( "parse_tags", false );
        if( const sol::optional < sol::table > children =
                options.get < sol::optional < sol::table>>( "widgets" ) ) {
            const std::size_t count = require_dense_array(
                                          *children, "widget clause children", 0, 1024 );
            clause.widgets.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = children->raw_get < sol::object > ( index );
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( "widget clause children must contain widget ids" );
                }
                clause.widgets.push_back( value.as < std::string > () );
            }
        }
        return clause;
    }

    widget_definition_handle &bodypart( const std::string &bodypart ) {
        require_building_handle( token, *definition, "widget" );
        definition->bodyparts.push_back( bodypart );
        return *this;
    }

    widget_definition_handle &color( const std::string &color ) {
        require_building_handle( token, *definition, "widget" );
        definition->colors.push_back( color );
        return *this;
    }

    widget_definition_handle &break_at( const std::int64_t percentage ) {
        require_building_handle( token, *definition, "widget" );
        definition->breaks.push_back( percentage );
        return *this;
    }

    widget_definition_handle &child( const std::string &widget ) {
        require_building_handle( token, *definition, "widget" );
        definition->widgets.push_back( widget );
        return *this;
    }

    widget_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "widget" );
        definition->flags.push_back( flag );
        return *this;
    }

    widget_definition_handle &clause( const sol::table &options ) {
        require_building_handle( token, *definition, "widget" );
        definition->clauses.push_back( parse_clause( options ) );
        return *this;
    }

    widget_definition_handle &default_clause( const sol::table &options ) {
        require_building_handle( token, *definition, "widget" );
        definition->default_clause = parse_clause( options );
        return *this;
    }

    widget_definition_handle &custom_value( const std::string &handler ) {
        require_building_handle( token, *definition, "widget" );
        definition->variable = "custom";
        definition->custom_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "widget" );
        return definition->id;
    }
};

struct enchantment_definition_handle {
    std::shared_ptr < enchantment_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static enchantment_fake_spell_definition_data parse_spell( const sol::table &options ) {
        enchantment_fake_spell_definition_data spell;
        spell.spell = options.get_or( "id", options.get_or( "spell", std::string() ) );
        if( const sol::optional < std::int64_t > maximum =
                options.get < sol::optional < std::int64_t>>( "max_level" ) ) {
            spell.max_level = *maximum;
        }
        spell.level = options.get_or < std::int64_t > ( "level", fake_spell::level_default );
        spell.self = options.get_or( "self", fake_spell::self_default );
        spell.trigger_once_in = options.get_or < std::int64_t > (
                                    "trigger_once_in", fake_spell::trigger_once_in_default );
        spell.trigger_message = read_singular_text(
                                    options.get < sol::object > ( "trigger_message" ), {}, "spell trigger message" );
        spell.npc_trigger_message = read_singular_text(
                                        options.get < sol::object > ( "npc_trigger_message" ), {}, "NPC spell trigger message" );
        return spell;
    }

    enchantment_definition_handle &modifier( const std::string &kind,
            const std::string &target, const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        enchantment_modifier_definition_data value;
        value.kind = kind;
        value.target = target;
        value.part = options.get_or( "part", std::string() );
        if( const sol::optional < double > add = options.get < sol::optional<double >> ( "add" ) ) {
            value.add = *add;
        }
        if( const sol::optional < double > multiply =
                options.get < sol::optional < double>>( "multiply" ) ) {
            value.multiply = *multiply;
        }
        value.add_handler = options.get_or( "add_handler", std::string() );
        value.multiply_handler = options.get_or( "multiply_handler", std::string() );
        const auto load_ids = [&]( const char *key ) {
            std::optional<std::vector<std::string>> ids;
            if( const auto list = options.get<sol::optional<sol::table>>( key ) ) {
                const std::size_t count = require_dense_array( *list, key, 0, 256 );
                ids.emplace();
                ids->reserve( count );
                for( std::size_t index = 1; index <= count; ++index ) {
                    ids->push_back( list->raw_get<std::string>( index ) );
                }
            }
            return ids;
        };
        value.load_skills = load_ids( "load_skills" );
        value.load_spell_levels = load_ids( "load_spell_levels" );
        definition->modifiers.push_back( std::move( value ) );
        return *this;
    }

    enchantment_definition_handle &value( const std::string &target,
                                          const sol::table &options ) {
        return modifier( "value", target, options );
    }

    enchantment_definition_handle &skill( const std::string &target,
                                          const sol::table &options ) {
        return modifier( "skill", target, options );
    }

    enchantment_definition_handle &custom( const std::string &target,
                                           const sol::table &options ) {
        return modifier( "custom", target, options );
    }

    enchantment_definition_handle &encumbrance( const std::string &bodypart,
            const sol::table &options ) {
        return modifier( "encumbrance", bodypart, options );
    }

    enchantment_definition_handle &max_hp( const std::string &bodypart,
                                           const sol::table &options ) {
        return modifier( "max_hp", bodypart, options );
    }

    enchantment_definition_handle &limb_score( const std::string &score,
            const sol::table &options ) {
        return modifier( "limb_score", score, options );
    }

    enchantment_definition_handle &melee_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "melee_damage", damage_type, options );
    }

    enchantment_definition_handle &incoming_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "incoming_damage", damage_type, options );
    }

    enchantment_definition_handle &post_armor_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "post_armor_damage", damage_type, options );
    }

    enchantment_definition_handle &effect( const std::string &effect,
                                           const std::int64_t intensity ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->effects.emplace_back( effect, intensity );
        return *this;
    }

    enchantment_definition_handle &bodypart_change( const std::string &gain,
            const std::string &lose ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->modified_bodyparts.emplace_back( gain, lose );
        return *this;
    }

    enchantment_definition_handle &mutation( const std::string &mutation ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->mutations.push_back( mutation );
        return *this;
    }

    enchantment_definition_handle &hit_you( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->hit_you_effects.push_back( parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &hit_me( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->hit_me_effects.push_back( parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &every( const std::int64_t turns,
                                          const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->intermittent_effects.emplace_back( turns, parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &vision( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        enchantment_vision_definition_data vision;
        vision.distance = options.get_or( "distance", 0.0 );
        vision.distance_handler = options.get_or( "distance_handler", std::string() );
        vision.condition_handler = options.get_or( "condition", options.get_or(
                "condition_handler", std::string() ) );
        vision.precise = options.get_or( "precise", false );
        vision.ignores_aiming_cone = options.get_or( "ignores_aiming_cone", false );
        vision.target_inputs = read_enchantment_vision_target_inputs( options );
        if( const sol::optional < sol::table > descriptions =
                options.get < sol::optional < sol::table>>( "descriptions" ) ) {
            const std::size_t count = require_dense_array(
                                          *descriptions, "enchantment vision descriptions", 1, 256 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = descriptions->raw_get < sol::object > ( index );
                if( !value.is < sol::table > () ) {
                    throw std::runtime_error(
                        "enchantment vision descriptions must contain tables" );
                }
                const sol::table item = value.as < sol::table > ();
                enchantment_vision_description_definition_data description;
                description.id = item.get_or( "id", description.id );
                description.color = item.get_or( "color", description.color );
                description.symbol = item.get_or(
                                         "symbol", item.get_or( "sym", description.symbol ) );
                description.text = read_singular_text(
                                       item.get < sol::object > ( "text" ), {}, "enchantment vision description" );
                description.condition_handler = item.get_or(
                                                    "condition", item.get_or( "condition_handler", std::string() ) );
                description.target_inputs = read_enchantment_vision_target_inputs( item );
                vision.descriptions.push_back( std::move( description ) );
            }
        }
        definition->visions.push_back( std::move( vision ) );
        return *this;
    }

    enchantment_definition_handle &active_when( const std::string &handler ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->condition = "DIALOG_CONDITION";
        definition->condition_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "enchantment" );
        return definition->id;
    }
};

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

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_A_H
