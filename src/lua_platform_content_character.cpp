#include "lua_platform_content_character.h"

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

struct spell_definition_handle {
    std::shared_ptr < spell_definition_data > definition;
    std::shared_ptr < owner_token > token;

    spell_definition_handle &target( const std::string &target ) {
        require_building_handle( token, *definition, "spell" );
        definition->valid_targets.push_back( target );
        return *this;
    }

    spell_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "spell" );
        definition->flags.push_back( flag );
        return *this;
    }

    spell_definition_handle &target_monster( const std::string &monster ) {
        require_building_handle( token, *definition, "spell" );
        definition->targeted_monsters.push_back( monster );
        return *this;
    }

    spell_definition_handle &target_species( const std::string &species ) {
        require_building_handle( token, *definition, "spell" );
        definition->targeted_species.push_back( species );
        return *this;
    }

    spell_definition_handle &ignore_species( const std::string &species ) {
        require_building_handle( token, *definition, "spell" );
        definition->ignored_species.push_back( species );
        return *this;
    }

    spell_definition_handle &bodypart( const std::string &bodypart ) {
        require_building_handle( token, *definition, "spell" );
        definition->affected_bodyparts.push_back( bodypart );
        return *this;
    }

    spell_definition_handle &extra_spell( const sol::table &options ) {
        require_building_handle( token, *definition, "spell" );
        definition->additional_spells.push_back(
            enchantment_definition_handle::parse_spell( options ) );
        return *this;
    }

    spell_definition_handle &learn_spell( const std::string &spell,
                                          const std::int64_t level ) {
        require_building_handle( token, *definition, "spell" );
        definition->learned_spells.emplace_back( spell, level );
        return *this;
    }

    spell_definition_handle &stat( const std::string &name, const double value ) {
        require_building_handle( token, *definition, "spell" );
        const auto found = definition->stats.find( name );
        if( found == definition->stats.end() ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        found->second = value;
        definition->stat_maximums.erase( name );
        definition->stat_handlers.erase( name );
        return *this;
    }

    spell_definition_handle &stat_range( const std::string &name,
                                         const double minimum,
                                         const double maximum ) {
        require_building_handle( token, *definition, "spell" );
        const auto found = definition->stats.find( name );
        if( found == definition->stats.end() ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        found->second = minimum;
        definition->stat_maximums[name] = maximum;
        definition->stat_handlers.erase( name );
        return *this;
    }

    spell_definition_handle &dynamic_stat( const std::string &name,
                                           const std::string &handler ) {
        require_building_handle( token, *definition, "spell" );
        if( definition->stats.count( name ) == 0 ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        definition->stat_maximums.erase( name );
        definition->stat_handlers[name] = handler;
        return *this;
    }

    spell_definition_handle &lua_effect( const std::string &handler ) {
        require_building_handle( token, *definition, "spell" );
        definition->effect = "lua";
        definition->effect_handler = handler;
        definition->effect_per_impact = false;
        return *this;
    }

    spell_definition_handle &lua_impact( const std::string &handler ) {
        lua_effect( handler );
        definition->effect_per_impact = true;
        return *this;
    }

    spell_definition_handle &caster_when( const std::string &handler,
                                          const sol::object &failure_message ) {
        require_building_handle( token, *definition, "spell" );
        authored_text message = read_singular_text(
                                    failure_message, {}, "spell caster failure message" );
        definition->caster_condition_handler = handler;
        definition->caster_condition_fail_message = std::move( message );
        return *this;
    }

    spell_definition_handle &target_when( const std::string &handler,
                                          const sol::object &failure_message ) {
        require_building_handle( token, *definition, "spell" );
        authored_text message = read_singular_text(
                                    failure_message, {}, "spell target failure message" );
        definition->target_condition_handler = handler;
        definition->target_condition_fail_message = std::move( message );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "spell" );
        return definition->id;
    }
};

struct mission_definition_handle {
    std::shared_ptr < mission_definition_data > definition;
    std::shared_ptr < owner_token > token;

    mission_definition_handle &origin( const std::string &origin ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->origins.push_back( origin );
        return *this;
    }

    mission_definition_handle &dialogue( const std::string &phase,
                                         const std::string &text ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->dialogue[phase] = text;
        return *this;
    }

    mission_definition_handle &reward( const double value, const std::string &description,
                                       const sol::optional<std::string> &quantity_variable = {} ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->likely_rewards.push_back( {
            value, description, quantity_variable.value_or( std::string() )
        } );
        return *this;
    }

    mission_definition_handle &deadline( const std::int64_t minimum_turns,
                                         const sol::optional < std::int64_t > &maximum_turns ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->deadline_min_turns = minimum_turns;
        definition->deadline_max_turns = maximum_turns ?
                                         std::optional < std::int64_t > ( *maximum_turns ) : std::nullopt;
        definition->deadline_handler.clear();
        return *this;
    }

    mission_definition_handle &dynamic_deadline( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->deadline_handler = handler;
        definition->deadline_max_turns.reset();
        return *this;
    }

    mission_definition_handle &place_when( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->place_handler = handler;
        return *this;
    }

    mission_definition_handle &start_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->start_handler = handler;
        return *this;
    }

    mission_definition_handle &finish_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->end_handler = handler;
        return *this;
    }

    mission_definition_handle &fail_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->fail_handler = handler;
        return *this;
    }

    mission_definition_handle &complete_when( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->goal = "MGOAL_CONDITION";
        definition->goal_condition_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mission definition" );
        return definition->id;
    }
};

struct profession_item_substitution_definition_handle {
    std::shared_ptr < profession_item_substitution_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static std::vector < std::string > traits( const sol::table &options,
            const std::string &key ) {
        const sol::optional < sol::table > values =
            options.get < sol::optional < sol::table>>( key );
        if( !values ) {
            return {};
        }
        const std::size_t count = require_dense_array(
                                      *values, "profession item substitution " + key, 0, 64 );
        std::vector < std::string > result;
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = values->raw_get < sol::object > ( index );
            if( !value.is < std::string > () ) {
                throw std::runtime_error(
                    "profession item substitution trait lists require strings" );
            }
            result.push_back( value.as < std::string > () );
        }
        return result;
    }

    profession_item_substitution_definition_handle &when(
        const sol::table &conditions, const sol::table &replacements ) {
        require_building_handle( token, *definition, "profession item substitution" );
        if( definition->rules.size() >= 256 ) {
            throw std::runtime_error(
                "profession item substitution exceeds the Platform rule limit" );
        }
        detail::profession_item_substitution_native_rule rule;
        rule.requirements.present = traits( conditions, "present" );
        rule.requirements.absent = traits( conditions, "absent" );
        const std::size_t count = require_dense_array(
                                      replacements,
                                      "profession item substitution replacements", 1, 64 );
        rule.replacements.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = replacements.raw_get < sol::object > ( index );
            detail::profession_item_substitution_native_replacement replacement;
            if( value.is < std::string > () ) {
                replacement.item = value.as < std::string > ();
            } else if( value.is < sol::table > () ) {
                const sol::table options = value.as < sol::table > ();
                replacement.item = options.get_or( "item", std::string() );
                replacement.ratio = options.get_or( "ratio", 1.0 );
            } else {
                throw std::runtime_error(
                    "profession item replacements require item ids or option tables" );
            }
            rule.replacements.push_back( std::move( replacement ) );
        }
        definition->rules.push_back( std::move( rule ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession item substitution" );
        return definition->id;
    }
};

struct profession_item_bonus_definition_handle {
    std::shared_ptr < profession_item_bonus_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_item_bonus_definition_handle &when( const sol::table &conditions ) {
        require_building_handle( token, *definition, "profession item bonus" );
        if( definition->requirements.size() >= 256 ) {
            throw std::runtime_error(
                "profession item bonus exceeds the Platform condition limit" );
        }
        detail::profession_item_substitution_native_requirement requirements;
        requirements.present = profession_item_substitution_definition_handle::traits(
                                   conditions, "present" );
        requirements.absent = profession_item_substitution_definition_handle::traits(
                                  conditions, "absent" );
        definition->requirements.push_back( std::move( requirements ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession item bonus" );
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

namespace cata::lua_platform
{

character_content_transaction::character_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique < impl > ( std::move( owner ), generation ) )
{}

character_content_transaction::~character_content_transaction() = default;

bool character_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const definition_operation operation = raw_operation == 4 ?
                                           definition_operation::upsert :
                                           static_cast<definition_operation>( raw_operation );
    const auto register_catalog = [this, operation]( auto handle, auto & registrations,
    const char *kind ) {
        content_detail::register_catalog_handle( handle, registrations, pimpl_->token,
            operation, kind );
    };
#define CATA_CHARACTER_REGISTER( handle_type, member, kind ) \
    if( value.is<handle_type>() ) { \
        register_catalog( value.as<handle_type>(), pimpl_->member, kind ); \
        return true; \
    }
    CATA_CHARACTER_REGISTER( profession_definition_handle, professions, "profession" )
    CATA_CHARACTER_REGISTER( profession_group_definition_handle, profession_groups,
                             "profession group" )
    CATA_CHARACTER_REGISTER( widget_definition_handle, widgets, "widget" )
    CATA_CHARACTER_REGISTER( enchantment_definition_handle, enchantments, "enchantment" )
    CATA_CHARACTER_REGISTER( bionic_definition_handle, bionics, "bionic" )
    CATA_CHARACTER_REGISTER( spell_definition_handle, spells, "spell" )
    CATA_CHARACTER_REGISTER( mission_definition_handle, mission_definitions,
                             "mission definition" )
    CATA_CHARACTER_REGISTER( profession_item_substitution_definition_handle,
                             profession_item_substitutions, "profession item substitution" )
    CATA_CHARACTER_REGISTER( profession_item_bonus_definition_handle, profession_item_bonuses,
                             "profession item bonus" )
    CATA_CHARACTER_REGISTER( technique_definition_handle, techniques, "technique" )
    CATA_CHARACTER_REGISTER( martial_art_definition_handle, martial_arts, "martial art" )
    CATA_CHARACTER_REGISTER( magic_type_definition_handle, magic_types, "magic type" )
    CATA_CHARACTER_REGISTER( movement_mode_definition_handle, movement_modes, "movement mode" )
#undef CATA_CHARACTER_REGISTER
    return false;
}

void character_content_transaction::impl::install_profession( sol::table &content )
{
    content.set_function( "patch_profession", [this]( const std::string & id,
    const sol::table & options ) {
        if( token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        profession_patch patch;
        patch.target = profession_id( id );
        const auto read_name = [&options]( const char *key ) -> std::optional<authored_text> {
            const sol::object name = options.raw_get<sol::object>( key );
            if( !name.valid() || name.get_type() == sol::type::nil )
            {
                return std::nullopt;
            }
            return read_singular_text( name, {}, key );
        };
        patch.name_male = read_name( "name_male" );
        patch.name_female = read_name( "name_female" );
        if( const auto flags = options.get<sol::optional<sol::table>>( "remove_flags" ) ) {
            const std::size_t count = require_dense_array( *flags, "profession remove_flags", 0, 4096 );
            for( std::size_t i = 1; i <= count; ++i ) {
                const sol::object flag = flags->raw_get<sol::object>( i );
                if( !flag.is<std::string>() ) {
                    throw std::runtime_error( "profession remove_flags must contain strings" );
                }
                patch.remove_flags.push_back( flag.as<std::string>() );
            }
        }
        profession_patches.push_back( std::move( patch ) );
    } );
    content.set_function( "Profession", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        const authored_text common_name = read_singular_text(
                                              options.get < sol::object > ( "name" ), definition->id,
                                              "profession name" );
        definition->name_male = detail::read_singular_text_or(
                                    options.get < sol::object > ( "name_male" ), common_name,
                                    "profession male name" );
        definition->name_female = detail::read_singular_text_or(
                                      options.get < sol::object > ( "name_female" ), common_name,
                                      "profession female name" );
        const authored_text common_description = read_singular_text(
                options.get < sol::object > ( "description" ), {}, "profession description" );
        definition->description_male = detail::read_singular_text_or(
                                           options.get < sol::object > ( "description_male" ), common_description,
                                           "profession male description" );
        definition->description_female = detail::read_singular_text_or(
                                             options.get < sol::object > ( "description_female" ), common_description,
                                             "profession female description" );
        definition->points = options.get_or < std::int64_t > ( "points", 0 );
        if( const sol::optional < std::int64_t > starting_cash =
                options.get < sol::optional < std::int64_t>>( "starting_cash" ) ) {
            definition->starting_cash = *starting_cash;
        }
        definition->npc_background = options.get_or(
                                         "npc_background", definition->npc_background );
        definition->chargen_allow_npc = options.get_or( "chargen_allow_npc", true );
        definition->age_lower = options.get_or < std::int64_t > (
                                    "age_lower", profession::DEFAULT_PROF_AGE_LOWER );
        definition->age_upper = options.get_or < std::int64_t > (
                                    "age_upper", profession::DEFAULT_PROF_AGE_UPPER );
        definition->starting_vehicle = options.get_or( "vehicle", std::string() );
        definition->items_both = options.get_or( "items_both", definition->items_both );
        definition->items_male = options.get_or( "items_male", definition->items_male );
        definition->items_female = options.get_or( "items_female", definition->items_female );
        definition->no_bonus = options.get_or( "no_bonus", std::string() );
        definition->hard_requirement = options.get_or( "hard_requirement", false );
        definition->hobbies_whitelist = options.get_or( "whitelist_hobbies", true );
        definition->martial_arts_choice_amount = options.get_or < std::int64_t > (
                "starting_styles_choices_amount", 1 );
        definition->subtype = options.get_or( "subtype", std::string() );
        definition->start_handler = options.get_or(
                                        "on_start", options.get_or(
                                            "start_handler", std::string() ) );

        profession_definition_handle handle{ definition, this->token };
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) +
                                              " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };

        each_string( "requirements", "profession requirements",
        [&handle]( const std::string & value ) {
            handle.requirement( value );
        } );
        each_array_entry( "skills", "profession skills",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession skills must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.skill( item.get_or( "id", item.get_or( "name", std::string() ) ),
                          item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        each_array_entry( "addictions", "profession addictions",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession addictions must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.addiction( item.get_or( "type", std::string() ),
                              item.get_or < std::int64_t > ( "intensity", 1 ) );
        } );
        each_string( "cbms", "profession CBMs", [&handle]( const std::string & value ) {
            handle.cbm( value );
        } );
        each_string( "proficiencies", "profession proficiencies",
        [&handle]( const std::string & value ) {
            handle.proficiency( value );
        } );
        each_string( "recipes", "profession recipes", [&handle]( const std::string & value ) {
            handle.recipe( value );
        } );
        each_array_entry( "traits", "profession traits",
        [&handle]( const sol::object & value ) {
            if( value.is < std::string > () ) {
                handle.trait( value.as < std::string > (), std::string() );
                return;
            }
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession traits must contain strings or tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.trait( item.get_or( "id", item.get_or( "trait", std::string() ) ),
                          item.get_or( "variant", std::string() ) );
        } );
        each_string( "forbidden_traits", "profession forbidden traits",
        [&handle]( const std::string & value ) {
            handle.forbid_trait( value );
        } );
        each_string( "flags", "profession flags", [&handle]( const std::string & value ) {
            handle.flag( value );
        } );
        each_string( "hobbies", "profession hobbies", [&handle]( const std::string & value ) {
            handle.hobby( value );
        } );
        each_string( "starting_styles", "profession starting styles",
        [&handle]( const std::string & value ) {
            handle.martial_art( value );
        } );
        each_string( "starting_styles_choices", "profession starting style choices",
        [&handle]( const std::string & value ) {
            handle.martial_art_choice( value );
        } );
        each_array_entry( "pets", "profession pets", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession pets must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.pet( item.get_or( "id", item.get_or( "name", std::string() ) ),
                        item.get_or < std::int64_t > ( "amount", 1 ) );
        } );
        each_array_entry( "spells", "profession spells", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession spells must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.spell( item.get_or( "id", item.get_or( "spell", std::string() ) ),
                          item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        each_string( "missions", "profession missions", [&handle]( const std::string & value ) {
            handle.mission( value );
        } );
        return handle;
    } );
}

void character_content_transaction::impl::install_profession_group( sol::table &content )
{
    content.set_function( "ProfessionGroup", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_group_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        return profession_group_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_widget( sol::table &content )
{
    content.set_function( "extend_sidebar", [this]( const std::string & id,
    const sol::table & children ) {
        if( token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        sidebar_extension extension;
        extension.target = widget_id( id );
        const std::size_t count = require_dense_array( children, "sidebar children", 1, 4096 );
        extension.children.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::object child = children.raw_get<sol::object>( i );
            if( !child.is<std::string>() ) {
                throw std::runtime_error( "sidebar children must contain widget IDs" );
            }
            extension.children.emplace_back( child.as<std::string>() );
        }
        sidebar_extensions.push_back( std::move( extension ) );
    } );
    content.set_function( "Widget", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < widget_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->width = options.get_or < std::int64_t > ( "width", 0 );
        definition->height = options.get_or < std::int64_t > ( "height", 1 );
        definition->symbols = options.get_or( "symbols", definition->symbols );
        definition->fill = options.get_or( "fill", definition->fill );
        definition->label = detail::read_singular_text(
                                options.get < sol::object > ( "label" ), "", "widget label" );
        definition->description = options.get_or( "description", std::string() );
        definition->style = options.get_or( "style", definition->style );
        definition->arrange = options.get_or( "arrange", definition->arrange );
        definition->body_graph = options.get_or( "body_graph", definition->body_graph );
        definition->direction = options.get_or( "direction", std::string() );
        definition->text_align = options.get_or( "text_align", definition->text_align );
        definition->label_align = options.get_or( "label_align", definition->label_align );
        if( const sol::optional < bool > pad_labels =
                options.get < sol::optional < bool>>( "pad_labels" ) ) {
            definition->pad_labels = *pad_labels;

        }
        if( const sol::optional < std::string > separator =
                options.get < sol::optional < std::string>>( "separator" ) ) {
            definition->separator = *separator;
        }
        if( const sol::optional < std::int64_t > padding =
                options.get < sol::optional < std::int64_t>>( "padding" ) ) {
            definition->padding = *padding;
        }
        definition->variable = options.get_or( "var", std::string() );
        definition->custom_handler = options.get_or(
                                         "custom_handler", std::string() );
        definition->text = options.get_or( "string", std::string() );
        widget_definition_handle handle{ definition, this->token };

        if( !options.get < sol::optional < sol::table>>( "bodyparts" ) ) {
            if( const sol::optional < std::string > bodypart =
                    options.get < sol::optional < std::string>>( "bodypart" ) ) {
                handle.bodypart( *bodypart );
            }
        }
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };
        each_string( "bodyparts", "widget bodyparts", [&handle]( const std::string & value ) {
            handle.bodypart( value );
        } );
        each_string( "colors", "widget colors", [&handle]( const std::string & value ) {
            handle.color( value );
        } );
        each_array_entry( "breaks", "widget breaks", [&handle]( const sol::object & value ) {
            if( !value.is < lua_Integer > () ) {
                throw std::runtime_error( "widget breaks must contain integers" );
            }
            handle.break_at( value.as < std::int64_t > () );
        } );
        each_string( "widgets", "widget children", [&handle]( const std::string & value ) {
            handle.child( value );
        } );
        each_string( "flags", "widget flags", [&handle]( const std::string & value ) {
            handle.flag( value );
        } );
        each_array_entry( "clauses", "widget clauses", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "widget clauses must contain tables" );
            }
            handle.clause( value.as < sol::table > () );
        } );
        if( const sol::optional < sol::table > default_clause =
                options.get < sol::optional < sol::table>>( "default_clause" ) ) {
            handle.default_clause( *default_clause );
        }
        if( !definition->custom_handler.empty() ) {
            handle.custom_value( definition->custom_handler );
        }
        return handle;
    } );
}

void character_content_transaction::impl::install_enchantment( sol::table &content )
{
    content.set_function( "upsert_enchantment", [this]( const enchantment_definition_handle & handle ) {
        if( handle.token != token ) {
            throw std::runtime_error( "cannot register an enchantment definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "enchantment" );
        handle.definition->registered = true;
        enchantments.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "Enchantment", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < enchantment_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text(
                               options.get < sol::object > ( "name" ), {}, "enchantment name" );
        definition->description = read_singular_text(
                                      options.get < sol::object > ( "description" ), {}, "enchantment description" );
        definition->has = options.get_or( "has", definition->has );
        definition->condition = options.get_or( "condition", definition->condition );
        definition->condition_handler = options.get_or(
                                            "condition_handler", std::string() );
        if( const sol::optional<sol::table> activation = options.get<sol::optional<sol::table>>(
                "load_character_inputs" ) ) {
            const auto &ids = read_enchantment_ids;
            definition->load_character_inputs = enchantment_character_inputs{
                ids( *activation, "effects" ), ids( *activation, "traits" ),
                ids( *activation, "worn_items" ), ids( *activation, "worn_flags" ),
                ids( *activation, "wielded_flags" ), ids( *activation, "effect_intensities" ),
                ids( *activation, "character_variables" ), ids( *activation, "global_variables" ),
                ids( *activation, "character_flags" ), ids( *activation, "proficiency_percentages" ),
                ids( *activation, "spell_levels" ), ids( *activation, "spell_school_levels" ),
                ids( *activation, "spell_school_level_sums" ),
                activation->get_or( "move_mode", false ),
                activation->get_or( "armed", false ), activation->get_or( "pain", false ),
                activation->get_or( "morale", false ), activation->get_or( "max_mana", false ),
                activation->get_or( "radiation", false ), activation->get_or( "kill_xp", false ),
                std::nullopt, {}, ids( *activation, "spell_school_counts" ), {},
                activation->get_or( "stats", false ), ids( *activation, "vitamins" ),
                activation->get_or( "physiology", false ), activation->get_or( "fine_detail_vision", false ),
                ids( *activation, "skills" ), activation->get_or( "base_stats", false ),
                activation->get_or( "climate_heat", false ), ids( *activation, "category_counts" ),
                {}, ids( *activation, "hit_points" ), ids( *activation, "max_hit_points" ),
                ids( *activation, "known_proficiencies" ), activation->get_or( "calorie_reserves", false ),
                ids( *activation, "species" ), ids( *activation, "wielded_skills" ),
                ids( *activation, "wielded_categories" ), ids( *activation, "wielded_ammunition" ),
                ids( *activation, "encumbrance" ), activation->get_or( "identity", false ),
                activation->get_or( "stat_bonuses", false ), activation->get_or( "artifact_resonance", false ), {}, {}, {},
                ids( *activation, "active_traits" ), ids( *activation, "wielded_damage" ), {},
                activation->get_or( "attack_speed", false ), ids( *activation, "character_strings" ),
                activation->get_or( "mana", false )
            };
            if( const auto defaults =
                    activation->get<sol::optional<sol::table>>( "global_variable_defaults" ) ) {
                auto &inputs = *definition->load_character_inputs;
                for( const auto &[key, raw] : *defaults ) {
                    if( key.get_type() != sol::type::string || !raw.is<double>() ||
                        !std::isfinite( raw.as<double>() ) ) {
                        throw std::runtime_error( "global_variable_defaults requires variable names and finite numbers" );
                    }
                    const std::string name = key.as<std::string>();
                    inputs.global_variable_defaults.emplace( name, raw.as<double>() );
                    if( std::find( inputs.global_variables.begin(), inputs.global_variables.end(),
                                   name ) == inputs.global_variables.end() ) {
                        inputs.global_variables.push_back( name );
                    }
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "calorie_history" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "calorie_history requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t day = query.get_or<std::int64_t>( "day", 0 );
                    const std::string kind = query.get_or( "kind", std::string( "total" ) );
                    if( day < 0 || !fits_native_int( day ) || ( kind != "total" && kind != "spent" &&
                            kind != "gained" && kind != "ingested" ) ) {
                        throw std::runtime_error( "calorie_history has an invalid day or kind" );
                    }
                    definition->load_character_inputs->calorie_history.emplace( key.as<std::string>(),
                            detail::enchantment_calorie_query{ static_cast<int>( day ), kind } );
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "nearby_characters" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "nearby_characters requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t radius = query.get_or<std::int64_t>( "radius", 1000 );
                    const std::string attitude = query.get_or( "attitude", std::string( "any" ) );
                    if( !fits_native_int( radius ) || ( attitude != "any" && attitude != "allies" &&
                                                        attitude != "not_allies" && attitude != "hostile" ) ) {
                        throw std::runtime_error( "nearby_characters has an invalid radius or attitude" );
                    }
                    definition->load_character_inputs->nearby_characters.emplace( key.as<std::string>(),
                            detail::enchantment_character_count_query{ static_cast<int>( radius ), attitude,
                                    query.get_or( "allow_hallucinations", false ) } );
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "nearby_monsters" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "nearby_monsters requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t radius = query.get_or<std::int64_t>( "radius", 1000 );
                    const std::string attitude = query.get_or( "attitude", std::string( "hostile" ) );
                    if( radius < 0 || !fits_native_int( radius ) ||
                        ( attitude != "hostile" && attitude != "friendly" && attitude != "both" ) ) {
                        throw std::runtime_error( "nearby_monsters has an invalid radius or attitude" );
                    }
                    definition->load_character_inputs->nearby_monsters.emplace( key.as<std::string>(),
                    detail::enchantment_monster_count_query{
                        static_cast<int>( radius ), attitude, ids( query, "species" ), ids( query, "types" )
                    } );
                }
            }
            for( const char *field : {
                     "body_part_effects", "body_part_effect_intensities", "body_part_armor"
                 } ) {
                if( const auto parts = activation->get<sol::optional<sol::table>>( field ) ) {
                    auto &requests = std::string_view( field ) == "body_part_effects" ?
                                     definition->load_character_inputs->body_part_effects :
                                     std::string_view( field ) == "body_part_effect_intensities" ?
                                     definition->load_character_inputs->body_part_effect_intensities :
                                     definition->load_character_inputs->body_part_armor;
                    for( const auto &[part, raw] : *parts ) {
                        if( part.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                            throw std::runtime_error( std::string( field ) + " requires body part IDs and ID arrays" );
                        }
                        requests.emplace( part.as<std::string>(),
                                          read_enchantment_id_array( raw.as<sol::table>(), field ) );
                    }
                }
            }
            if( const auto environment = activation->get<sol::optional<sol::table>>( "environment" ) ) {
                auto &inputs = definition->load_character_inputs->environment.emplace();
                inputs.terrain_flags = ids( *environment, "terrain_flags" );
                inputs.fields = ids( *environment, "fields" );
                inputs.position_z = environment->get_or( "position_z", false );
                inputs.daylight = environment->get_or( "daylight", false );
                inputs.outside = environment->get_or( "outside", false );
                inputs.terrain = environment->get_or( "terrain", false );
                inputs.divable = environment->get_or( "divable", false );
                inputs.overmap_terrain = environment->get_or( "overmap_terrain", false );
                inputs.temperature_kelvin = environment->get_or( "temperature_kelvin", false );
                inputs.season = environment->get_or( "season", false );
                inputs.weather = environment->get_or( "weather", false );
                inputs.dimension = environment->get_or( "dimension", false );
                inputs.moon_phase = environment->get_or( "moon_phase", false );
                inputs.turns_since_midnight = environment->get_or( "turns_since_midnight", false );
                inputs.temperature_fahrenheit = environment->get_or( "temperature_fahrenheit", false );
                inputs.furniture = environment->get_or( "furniture", false );
                inputs.faction_camp = environment->get_or( "faction_camp", false );
                if( const auto nearby = environment->get<sol::optional<sol::table>>( "nearby_overmap_terrain" ) ) {
                    for( const auto &[key, value] : *nearby ) {
                        if( key.get_type() != sol::type::string || !value.is<lua_Integer>() ) {
                            throw std::runtime_error( "nearby_overmap_terrain requires terrain IDs and integer radii" );
                        }
                        const lua_Integer radius = value.as<lua_Integer>();
                        if( radius < 0 || !fits_native_int( radius ) ) {
                            throw std::runtime_error( "nearby_overmap_terrain radius is out of range" );
                        }
                        inputs.nearby_overmap_terrain.emplace( key.as<std::string>(), static_cast<int>( radius ) );
                    }
                }
            }
        }
        definition->emitter = options.get_or( "emitter", std::string() );
        definition->native_modifier_order = options.get_or( "native_modifier_order", false );
        definition->item_instance = options.get_or( "item_instance", false );
        enchantment_definition_handle handle{ definition, this->token };
        if( !definition->condition_handler.empty() ) {
            handle.active_when( definition->condition_handler );
        }
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto modifier_array = [&each_array_entry, &handle](
        const char *key, const char *label, const char *kind, const char *target_key ) {
            each_array_entry( key, label, [&handle, kind, target_key, label](
            const sol::object & value ) {
                if( !value.is < sol::table > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain tables" );
                }
                const sol::table item = value.as < sol::table > ();
                handle.modifier( kind, item.get_or( target_key, std::string() ), item );
            } );
        };
        modifier_array( "values", "enchantment values", "value", "value" );
        modifier_array( "skills", "enchantment skills", "skill", "value" );
        modifier_array( "custom", "enchantment custom values", "custom", "value" );
        modifier_array( "encumbrance_modifier", "enchantment encumbrance modifiers",
                        "encumbrance", "part" );
        modifier_array( "max_hp_modifier", "enchantment maximum-HP modifiers",
                        "max_hp", "part" );
        modifier_array( "limb_score_modifier", "enchantment limb-score modifiers",
                        "limb_score", "score" );
        modifier_array( "melee_damage_bonus", "enchantment melee-damage modifiers",
                        "melee_damage", "type" );
        modifier_array( "incoming_damage_mod", "enchantment incoming-damage modifiers",
                        "incoming_damage", "type" );
        modifier_array( "incoming_damage_mod_post_absorbed",
                        "enchantment post-armor damage modifiers",
                        "post_armor_damage", "type" );
        each_array_entry( "ench_effects", "enchantment effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment effects must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.effect( item.get_or( "effect", std::string() ),
                           item.get_or < std::int64_t > ( "intensity", 1 ) );
        } );
        each_array_entry( "modified_bodyparts", "enchantment body-part changes",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment body-part changes must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.bodypart_change( item.get_or( "gain", std::string() ),
                                    item.get_or( "lose", std::string() ) );
        } );
        each_array_entry( "mutations", "enchantment mutations",
        [&handle]( const sol::object & value ) {
            if( !value.is < std::string > () ) {
                throw std::runtime_error( "enchantment mutations must contain strings" );
            }
            handle.mutation( value.as < std::string > () );
        } );
        each_array_entry( "hit_you_effect", "enchantment hit-you effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment hit-you effects must contain tables" );
            }
            handle.hit_you( value.as < sol::table > () );
        } );
        each_array_entry( "hit_me_effect", "enchantment hit-me effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment hit-me effects must contain tables" );
            }
            handle.hit_me( value.as < sol::table > () );
        } );
        each_array_entry( "intermittent_effects", "enchantment intermittent effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment intermittent effects must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            const sol::optional < sol::table > spell =
                item.get < sol::optional < sol::table>>( "spell" );
            if( !spell ) {
                throw std::runtime_error( "enchantment intermittent effect requires a spell table" );

            }
            handle.every( item.get_or < std::int64_t > ( "frequency_turns", 0 ), *spell );
        } );
        each_array_entry( "special_vision", "enchantment special vision",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment special vision must contain tables" );
            }
            handle.vision( value.as < sol::table > () );
        } );
        return handle;
    } );
}

void character_content_transaction::impl::install_bionic( sol::table &content )
{
    content.set_function( "Bionic", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < bionic_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text(
                               options.get < sol::object > ( "name" ), {}, "bionic name" );
        definition->description = read_singular_text(
                                      options.get < sol::object > ( "description" ), {}, "bionic description" );
        const sol::object reason = options.get < sol::object > ( "cant_remove_reason" );
        if( reason.valid() && reason.get_type() != sol::type::nil ) {
            definition->cant_remove_reason = read_singular_text(
                                                 reason, {}, "bionic removal reason" );
        }
        definition->activation_energy_millijoules = options.get_or < std::int64_t > (
                "activation_energy_millijoules", 0 );
        definition->deactivation_energy_millijoules = options.get_or < std::int64_t > (
                "deactivation_energy_millijoules", 0 );
        definition->over_time_energy_millijoules = options.get_or < std::int64_t > (
                "over_time_energy_millijoules", 0 );
        definition->trigger_energy_millijoules = options.get_or < std::int64_t > (
                "trigger_energy_millijoules", 0 );
        definition->capacity_energy_millijoules = options.get_or < std::int64_t > (
                "capacity_energy_millijoules", 0 );
        definition->charge_time_turns = options.get_or < std::int64_t > ( "charge_time_turns", 0 );
        definition->power_gen_emission = options.get_or( "power_gen_emission", std::string() );
        definition->fake_weapon = options.get_or( "fake_weapon", std::string() );
        definition->upgraded_bionic = options.get_or( "upgraded_bionic", std::string() );
        definition->required_bionic = options.get_or( "required_bionic", std::string() );
        definition->installation_requirement = options.get_or(
                "installation_requirement", std::string() );
        definition->fuel_efficiency = options.get_or( "fuel_efficiency", 0.0 );
        definition->passive_fuel_efficiency = options.get_or(
                "passive_fuel_efficiency", 0.0 );
        if( const sol::optional < double > penalty =
                options.get < sol::optional < double>>( "coverage_power_gen_penalty" ) ) {
            definition->coverage_power_gen_penalty = *penalty;
        }
        definition->social_lie = options.get_or < std::int64_t > ( "social_lie", 0 );
        definition->social_persuade = options.get_or < std::int64_t > ( "social_persuade", 0 );
        definition->social_intimidate = options.get_or < std::int64_t > ( "social_intimidate", 0 );
        if( const sol::optional < sol::table > social =
                options.get < sol::optional < sol::table>>( "social_modifiers" ) ) {
            definition->social_lie = social->get_or < std::int64_t > (
                                         "lie", definition->social_lie );
            definition->social_persuade = social->get_or < std::int64_t > (
                                              "persuade", definition->social_persuade );
            definition->social_intimidate = social->get_or < std::int64_t > (
                                                "intimidate", definition->social_intimidate );
        }
        definition->dupes_allowed = options.get_or( "dupes_allowed", false );
        definition->activated_on_install = options.get_or( "activated_on_install", false );
        definition->included = options.get_or( "included", false );
        definition->activate_remove_cbm = options.get_or( "activate_remove_cbm", false );
        definition->is_remote_fueled = options.get_or( "is_remote_fueled", false );
        definition->exothermic_power_gen = options.get_or( "exothermic_power_gen", false );
        definition->activated_close_ui = options.get_or( "activated_close_ui", false );
        definition->deactivated_close_ui = options.get_or( "deactivated_close_ui", false );
        bionic_definition_handle handle{ definition, this->token };

        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };
        if( const sol::optional < sol::table > spell =
                options.get < sol::optional < sol::table>>( "activation_spell" ) ) {
            handle.activation_spell( *spell );
        }
        each_string( "fuel_options", "bionic fuel options",
        [&handle]( const std::string & value ) {
            handle.fuel( value );
        } );
        each_string( "enchantments", "bionic enchantments",
        [&handle]( const std::string & value ) {
            handle.enchantment( value );
        } );
        each_string( "martial_arts", "bionic martial arts",
        [&handle]( const std::string & value ) {
            handle.martial_art( value );
        } );
        each_string( "proficiencies", "bionic proficiencies",
        [&handle]( const std::string & value ) {
            handle.proficiency( value );
        } );
        each_string( "passive_pseudo_items", "bionic passive pseudo-items",
        [&handle]( const std::string & value ) {
            handle.passive_item( value );
        } );
        each_string( "toggled_pseudo_items", "bionic toggled pseudo-items",
        [&handle]( const std::string & value ) {
            handle.toggled_item( value );
        } );
        each_string( "canceled_mutations", "bionic canceled mutations",
        [&handle]( const std::string & value ) {
            handle.cancel_mutation( value );
        } );
        each_string( "included_bionics", "bionic included bionics",
        [&handle]( const std::string & value ) {
            handle.include_bionic( value );
        } );
        each_string( "auto_deactivated_bionics", "bionic auto-deactivated bionics",
        [&handle]( const std::string & value ) {
            handle.auto_deactivate( value );
        } );
        each_string( "flags", "bionic flags", [&handle]( const std::string & value ) {
            handle.flag( value, "always" );
        } );
        each_string( "active_flags", "bionic active flags",
        [&handle]( const std::string & value ) {
            handle.flag( value, "active" );
        } );
        each_string( "inactive_flags", "bionic inactive flags",
        [&handle]( const std::string & value ) {
            handle.flag( value, "inactive" );
        } );
        each_array_entry( "environment_protection", "bionic environmental protection",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error(
                    "bionic environmental protection must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.environment_protection(
                item.get_or( "bodypart", std::string() ),
                item.get_or < std::int64_t > ( "amount", 0 ) );
        } );
        each_array_entry( "protection", "bionic protection",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "bionic protection must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.armor(
                item.get_or( "bodypart", std::string() ),
                item.get_or( "damage_type", item.get_or( "type", std::string() ) ),
                item.get_or( "amount", 0.0 ) );
        } );
        each_array_entry( "occupied_bodyparts", "bionic occupied body parts",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "bionic occupied body parts must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.occupies( item.get_or( "bodypart", std::string() ),
                             item.get_or < std::int64_t > ( "slots", 0 ) );
        } );
        each_array_entry( "encumbrance", "bionic encumbrance",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "bionic encumbrance must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.encumbers( item.get_or( "bodypart", std::string() ),

                              item.get_or < std::int64_t > ( "amount", 0 ) );
        } );
        each_string( "installable_weapon_flags", "bionic installable weapon flags",
        [&handle]( const std::string & value ) {
            handle.installable_weapon_flag( value );
        } );
        each_string( "replaced_bodyparts", "bionic replaced body parts",
        [&handle]( const std::string & value ) {
            handle.replace_bodypart( value );
        } );
        each_string( "mutation_conflicts", "bionic mutation conflicts",
        [&handle]( const std::string & value ) {
            handle.conflict_mutation( value );
        } );
        each_string( "give_mutation_on_removal", "bionic removal mutations",
        [&handle]( const std::string & value ) {
            handle.give_mutation_when_removed( value );
        } );
        each_array_entry( "learned_spells", "bionic learned spells",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "bionic learned spells must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.learn_spell( item.get_or( "spell", std::string() ),
                                item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        each_string( "available_upgrades", "bionic available upgrades",
        [&handle]( const std::string & value ) {
            handle.available_upgrade( value );
        } );
        return handle;
    } );
}

void character_content_transaction::impl::install_spell( sol::table &content )
{
    content.set_function( "upsert_spell", [this]( const spell_definition_handle & handle ) {
        if( handle.token != token ) {
            throw std::runtime_error( "cannot register a spell definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "spell" );
        handle.definition->registered = true;
        spells.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "Spell", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < spell_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text(
                               options.get < sol::object > ( "name" ), {}, "spell name" );
        definition->description = read_singular_text(
                                      options.get < sol::object > ( "description" ), {}, "spell description" );
        definition->message = read_singular_text(
                                  options.get < sol::object > ( "message" ), definition->message.raw,
                                  "spell casting message" );
        definition->skill = options.get_or( "skill", definition->skill );
        definition->magic_type = options.get_or( "magic_type", std::string() );
        definition->components = options.get_or( "components", std::string() );
        definition->sound_description = read_singular_text(
                                            options.get < sol::object > ( "sound_description" ),
                                            definition->sound_description.raw, "spell sound description" );
        definition->sound_type = options.get_or( "sound_type", definition->sound_type );
        definition->sound_ambient = options.get_or( "sound_ambient", false );
        definition->sound_id = options.get_or( "sound_id", std::string() );
        definition->sound_variant = options.get_or(
                                        "sound_variant", definition->sound_variant );
        definition->effect = options.get_or( "effect", definition->effect );
        definition->effect_handler = options.get_or( "effect_handler", std::string() );
        definition->shape = options.get_or( "shape", definition->shape );
        definition->effect_data = options.get_or(
                                      "effect_data", options.get_or( "effect_str", std::string() ) );
        definition->explosion_light = options.get_or( "explosion_light", std::string() );
        definition->field = options.get_or(
                                "field", options.get_or( "field_id", std::string() ) );
        definition->spell_class = options.get_or( "spell_class", definition->spell_class );
        definition->energy_source = options.get_or(
                                        "energy_source", definition->energy_source );
        definition->energy_vitamin = options.get_or( "energy_vitamin", std::string() );
        definition->energy_color = options.get_or(
                                       "energy_color", definition->energy_color );
        if( const sol::optional < sol::table > energy =
                options.get < sol::optional < sol::table>>( "energy" ) ) {
            definition->energy_source = energy->get_or(
                                            "source", energy->get_or( "type", definition->energy_source ) );
            definition->energy_vitamin = energy->get_or(
                                             "vitamin", definition->energy_vitamin );
            definition->energy_color = energy->get_or(
                                           "color", definition->energy_color );
        }
        definition->damage_type = options.get_or( "damage_type", std::string() );
        definition->get_level_formula = options.get_or(
                                            "get_level_formula", options.get_or(
                                                "get_level_formula_id", std::string() ) );
        definition->exp_for_level_formula = options.get_or(
                                                "exp_for_level_formula", options.get_or(
                                                        "exp_for_level_formula_id", std::string() ) );
        if( const sol::optional < std::int64_t > maximum =
                options.get < sol::optional < std::int64_t>>( "max_book_level" ) ) {
            definition->max_book_level = *maximum;
        }
        definition->caster_condition_handler = options.get_or(
                "caster_condition", options.get_or( "caster_condition_handler", std::string() ) );
        definition->caster_condition_fail_message = read_singular_text(
                options.get < sol::object > ( "caster_condition_fail_message" ), {},
                "spell caster failure message" );
        definition->target_condition_handler = options.get_or(
                "target_condition", options.get_or( "target_condition_handler", std::string() ) );
        definition->target_condition_fail_message = read_singular_text(
                options.get < sol::object > ( "target_condition_fail_message" ), {},
                "spell target failure message" );
        definition->teachable = options.get_or( "teachable", true );
        if( const sol::optional < sol::table > channel =
                options.get < sol::optional < sol::table>>( "channel" ) ) {
            const std::int64_t max_channel_turns = channel->get_or < std::int64_t > (
                    "max_channel_turns", 0 );
            definition->channel_turns = channel->get < sol::optional < std::int64_t>>(
                                            "turns" ).value_or( max_channel_turns );
            definition->channel_spell = channel->get_or( "spell", channel->get_or(
                    "channel_spell", std::string() ) );
            definition->channel_end_spell = channel->get_or(
                                                "end_spell", channel->get_or(
                                                    "channel_end_spell", std::string() ) );
            definition->channel_interrupt_spell = channel->get_or(
                    "interrupt_spell", channel->get_or(
                        "channel_interrupt_spell", std::string() ) );
            definition->channel_uses_energy = channel->get_or(
                                                  "uses_energy", channel->get_or(
                                                          "channel_uses_energy", true ) );
        }
        const auto has_option = [&options]( const std::string & name ) {
            const sol::object value = options.raw_get < sol::object > ( name );
            return value.valid() && value.get_type() != sol::type::nil;
        };
        const bool has_final_energy = has_option( "final_energy_cost" );
        const bool has_final_casting = has_option( "final_casting_time" );
        for( auto &[name, value] : definition->stats ) {
            const sol::object supplied = options.raw_get < sol::object > ( name );
            if( !supplied.valid() || supplied.get_type() == sol::type::nil ) {
                continue;
            }
            if( supplied.is < double > () ) {
                value = supplied.as < double > ();
                continue;
            }
            if( supplied.is < sol::table > () ) {
                const sol::table range = supplied.as < sol::table > ();
                value = range.get_or( "minimum", range.get_or( "min", value ) );
                definition->stat_maximums[name] = range.get_or(
                                                      "maximum", range.get_or( "max", value ) );
                continue;
            }
            throw std::runtime_error( "spell stat '" + name +
                                      "' must be a number or range table" );
        }
        if( !has_final_energy ) {
            definition->stats["final_energy_cost"] = definition->stats["base_energy_cost"];
        }
        if( !has_final_casting ) {
            definition->stats["final_casting_time"] = definition->stats["base_casting_time"];
        }
        spell_definition_handle handle{ definition, this->token };
        if( !definition->effect_handler.empty() ) {
            handle.lua_effect( definition->effect_handler );
        }

        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };
        each_string( "valid_targets", "spell valid targets",
        [&handle]( const std::string & value ) {
            handle.target( value );
        } );
        each_string( "flags", "spell flags", [&handle]( const std::string & value ) {
            handle.flag( value );
        } );
        each_string( "targeted_monsters", "spell targeted monsters",
        [&handle]( const std::string & value ) {
            handle.target_monster( value );

        } );
        each_string( "targeted_species", "spell targeted species",
        [&handle]( const std::string & value ) {
            handle.target_species( value );
        } );
        each_string( "ignored_species", "spell ignored species",
        [&handle]( const std::string & value ) {
            handle.ignore_species( value );
        } );
        each_string( "affected_bodyparts", "spell affected body parts",
        [&handle]( const std::string & value ) {
            handle.bodypart( value );
        } );
        each_array_entry( "additional_spells", "spell additional spells",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "spell additional spells must contain tables" );
            }
            handle.extra_spell( value.as < sol::table > () );
        } );
        each_array_entry( "learned_spells", "spell learned spells",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "spell learned spells must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.learn_spell( item.get_or( "spell", std::string() ),
                                item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        if( const sol::optional < sol::table > handlers =
                options.get < sol::optional < sol::table>>( "dynamic_stats" ) ) {
            std::size_t count = 0;
            for( const auto &entry : *handlers ) {
                if( ++count > definition->stats.size() ||
                    !entry.first.is < std::string > () || !entry.second.is < std::string > () ) {
                    throw std::runtime_error(
                        "spell dynamic_stats must map known stat names to handler ids" );
                }
                handle.dynamic_stat( entry.first.as < std::string > (),
                                     entry.second.as < std::string > () );
            }
        }
        return handle;
    } );
}

void character_content_transaction::impl::install_mission( sol::table &content )
{
    content.set_function( "Mission", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < mission_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text(
                               options.get < sol::object > ( "name" ), {}, "mission name" );
        definition->description = read_singular_text(
                                      options.get < sol::object > ( "description" ), {}, "mission description" );
        definition->goal = options.get_or( "goal", definition->goal );
        definition->difficulty = options.get_or < std::int64_t > ( "difficulty", 0 );
        definition->value = options.get_or < std::int64_t > ( "value", 0 );
        definition->urgent = options.get_or( "urgent", false );
        definition->has_generic_rewards = options.get_or( "has_generic_rewards", true );
        definition->item = options.get_or( "item", std::string() );
        definition->item_group = options.get_or( "item_group", std::string() );
        definition->required_container = options.get_or(
                                             "required_container", std::string() );
        definition->empty_container = options.get_or( "empty_container", std::string() );
        const std::int64_t count = options.get_or < std::int64_t > ( "count", 1 );
        definition->item_count = options.get < sol::optional < std::int64_t>>(
                                     "item_count" ).value_or( count );
        definition->remove_container = options.get_or( "remove_container", false );
        definition->invisible_on_complete = options.get_or(
                                                "invisible_on_complete", false );
        definition->recruit_class = options.get_or( "recruit_class", std::string() );
        definition->monster_type = options.get_or( "monster_type", std::string() );
        definition->monster_species = options.get_or( "monster_species", std::string() );
        definition->monster_kill_goal = options.get_or < std::int64_t > (
                                            "monster_kill_goal", -1 );
        definition->destination = options.get_or( "destination", std::string() );
        definition->followup = options.get_or( "followup", std::string() );
        definition->place = options.get_or( "place", definition->place );
        definition->place_handler = options.get_or( "place_handler", std::string() );
        definition->start_handler = options.get_or( "start_handler", std::string() );
        definition->end_handler = options.get_or( "end_handler", std::string() );
        definition->fail_handler = options.get_or( "fail_handler", std::string() );
        definition->goal_condition_handler = options.get_or(
                "goal_condition", options.get_or( "goal_condition_handler", std::string() ) );
        definition->deadline_handler = options.get_or( "deadline_handler", std::string() );
        if( const sol::optional < std::int64_t > deadline =
                options.get < sol::optional < std::int64_t>>( "deadline_turns" ) ) {
            definition->deadline_min_turns = *deadline;
        }
        if( const sol::optional < sol::table > deadline =
                options.get < sol::optional < sol::table>>( "deadline" ) ) {
            const std::int64_t min_turns = deadline->get_or < std::int64_t > (
                                               "min_turns", 0 );
            definition->deadline_min_turns = deadline->get < sol::optional < std::int64_t>>(
                                                 "minimum_turns" ).value_or( min_turns );
            if( const sol::optional < std::int64_t > maximum =
                    deadline->get < sol::optional < std::int64_t>>( "maximum_turns" ) ) {
                definition->deadline_max_turns = *maximum;
            } else if( const sol::optional < std::int64_t > maximum =
                           deadline->get < sol::optional < std::int64_t>>( "max_turns" ) ) {
                definition->deadline_max_turns = *maximum;
            }
            definition->deadline_handler = deadline->get_or(
                                               "handler", definition->deadline_handler );
        }
        if( const sol::optional < sol::table > phases =
                options.get < sol::optional < sol::table>>( "phases" ) ) {
            definition->start_handler = phases->get_or( "start", definition->start_handler );
            definition->end_handler = phases->get_or( "success", phases->get_or(
                    "end", definition->end_handler ) );
            definition->fail_handler = phases->get_or( "failure", phases->get_or(
                    "fail", definition->fail_handler ) );
        }
        mission_definition_handle handle{ definition, this->token };
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 256 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        each_array_entry( "origins", "mission origins", [&handle]( const sol::object & value ) {
            if( !value.is < std::string > () ) {
                throw std::runtime_error( "mission origins must contain strings" );
            }
            handle.origin( value.as < std::string > () );
        } );
        each_array_entry( "likely_rewards", "mission likely rewards",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "mission likely rewards must contain tables" );
            }
            const sol::table reward = value.as < sol::table > ();
            handle.reward( reward.get_or( "value", 0.0 ),
                           reward.get_or( "description", reward.get_or(
                                              "text", std::string() ) ) );
        } );
        if( const sol::optional < sol::table > dialogue =
                options.get < sol::optional < sol::table>>( "dialogue" ) ) {
            std::size_t count = 0;
            for( const auto &entry : *dialogue ) {
                if( ++count > 64 || !entry.first.is < std::string > () ||
                    !entry.second.is < std::string > () ) {
                    throw std::runtime_error(
                        "mission dialogue must map phase names to strings" );
                }
                handle.dialogue( entry.first.as < std::string > (),
                                 entry.second.as < std::string > () );
            }
        }
        if( !definition->place_handler.empty() ) {
            handle.place_when( definition->place_handler );
        }
        if( !definition->goal_condition_handler.empty() ) {
            handle.complete_when( definition->goal_condition_handler );
        }
        return handle;
    } );
}

void character_content_transaction::impl::install_profession_item_substitution(
    sol::table &content )
{
    content.set_function( "ProfessionItemSubstitution", [this](
    const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_item_substitution_definition_data > ();
        definition->id = options.get_or( "item", options.get_or( "id", std::string() ) );
        return profession_item_substitution_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_profession_item_bonus( sol::table &content )
{
    content.set_function( "ProfessionItemBonus", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_item_bonus_definition_data > ();
        definition->id = options.get_or( "group", options.get_or( "id", std::string() ) );
        return profession_item_bonus_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_technique( sol::table &content )
{
    content.set_function( "Technique", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < technique_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), "", "technique name" );
        definition->description = detail::read_singular_text(
                                      options.get < sol::object > ( "description" ), "", "technique description" );
        definition->avatar_message = detail::read_singular_text(
                                         options.get < sol::object > ( "avatar_message" ), "", "technique avatar message" );
        definition->npc_message = detail::read_singular_text(
                                      options.get < sol::object > ( "npc_message" ), "", "technique NPC message" );
        definition->crit_tec = options.get_or( "crit_tec", false );
        definition->crit_ok = options.get_or( "crit_ok", false );
        definition->manual_activation = options.get_or( "manual_activation", false );
        definition->cooldown_seconds = options.get_or( "cooldown_seconds", 0.0 );
        definition->cooldown_handler = options.get_or( "cooldown_duration", std::string() );
        definition->cooldown_turns = options.get_or( "cooldown_turns", std::int64_t( 0 ) );
        definition->grapple_action = options.get_or( "grapple_action", std::string() );
        definition->grapple_power = options.get_or( "grapple_power", std::int64_t( 100 ) );
        definition->grapple_stamina = options.get_or( "grapple_stamina", std::int64_t( 0 ) );
        definition->grapple_cooldown_turns = options.get_or(
                "grapple_cooldown_turns", std::int64_t( 0 ) );
        definition->grapple_handler = options.get_or( "grapple_plan", std::string() );
        definition->position_handler = options.get_or( "position_plan", std::string() );
        definition->wall_adjacent = options.get_or( "wall_adjacent", false );
        definition->reach_tec = options.get_or( "reach_tec", false );
        definition->reach_ok = options.get_or( "reach_ok", false );
        definition->needs_ammo = options.get_or( "needs_ammo", false );
        definition->defensive = options.get_or( "defensive", false );
        definition->disarms = options.get_or( "disarms", false );
        definition->take_weapon = options.get_or( "take_weapon", false );
        definition->side_switch = options.get_or( "side_switch", false );
        definition->dummy = options.get_or( "dummy", false );
        definition->dodge_counter = options.get_or( "dodge_counter", false );
        definition->block_counter = options.get_or( "block_counter", false );
        definition->miss_recovery = options.get_or( "miss_recovery", false );
        definition->grab_break = options.get_or( "grab_break", false );
        definition->weighting = options.get_or < std::int64_t > ( "weighting", 1 );
        definition->repeat_min = options.get_or < std::int64_t > ( "repeat_min", 1 );
        definition->repeat_max = options.get_or < std::int64_t > ( "repeat_max", 1 );
        definition->down_dur = options.get_or < std::int64_t > ( "down_dur", 0 );
        definition->stun_dur = options.get_or < std::int64_t > ( "stun_dur", 0 );
        definition->knockback_dist = options.get_or < std::int64_t > ( "knockback_dist", 0 );
        definition->knockback_spread = options.get_or( "knockback_spread", 0.0 );
        definition->knockback_follow = options.get_or( "knockback_follow", false );
        definition->aoe = options.get_or( "aoe", std::string() );
        definition->unarmed_allowed = options.get_or( "unarmed_allowed", false );
        definition->melee_allowed = options.get_or( "melee_allowed", false );
        definition->strictly_unarmed = options.get_or( "strictly_unarmed", false );
        definition->condition_handler = options.get_or(
                                            "active_when",
                                            options.get_or( "condition_handler", std::string() ) );
        definition->charge_damage_handler = options.get_or( "charge_damage", std::string() );
        definition->apply_handler = options.get_or(
                                        "on_apply",
                                        options.get_or( "apply_handler", std::string() ) );
        return technique_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_martial_art( sol::table &content )
{
    content.set_function( "MartialArt", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < martial_art_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), "", "martial-art name" );
        definition->description = detail::read_singular_text(
                                      options.get < sol::object > ( "description" ), "", "martial-art description" );
        definition->initiate_avatar = detail::read_singular_text(
                                          options.get < sol::object > ( "initiate_avatar" ), "", "martial-art avatar message" );
        definition->initiate_npc = detail::read_singular_text(
                                       options.get < sol::object > ( "initiate_npc" ), "", "martial-art NPC message" );
        definition->priority = options.get_or < std::int64_t > ( "priority", 0 );
        definition->primary_skill = options.get_or( "primary_skill", std::string() );
        definition->learn_difficulty = options.get_or < std::int64_t > ( "learn_difficulty", 0 );
        definition->teachable = options.get_or( "teachable", true );
        definition->arm_block = options.get_or < std::int64_t > ( "arm_block", 0 );
        definition->leg_block = options.get_or < std::int64_t > ( "leg_block", 0 );
        definition->arm_block_with_bio_armor_arms =
            options.get_or( "arm_block_with_bio_armor_arms", false );
        definition->leg_block_with_bio_armor_legs =
            options.get_or( "leg_block_with_bio_armor_legs", false );
        definition->strictly_unarmed = options.get_or( "strictly_unarmed", false );
        definition->strictly_melee = options.get_or( "strictly_melee", false );
        definition->allow_all_weapons = options.get_or( "allow_all_weapons", false );
        definition->force_unarmed = options.get_or( "force_unarmed", false );
        definition->prevent_weapon_blocking =
            options.get_or( "prevent_weapon_blocking", false );
        for( const char *phase : {
                 "static", "move", "pause", "hit", "attack", "dodge",
                 "block", "gethit", "miss", "crit", "kill"
             } ) {
            const std::string handler = options.get_or(
                                            std::string( "on_" ) + phase, std::string() );
            if( !handler.empty() ) {
                definition->handlers.emplace( phase, handler );
            }
        }
        return martial_art_definition_handle{
            std::move( definition ), this->token

        };
    } );
}

void character_content_transaction::impl::install_magic_type( sol::table &content )
{
    content.set_function( "MagicType", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < magic_type_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->energy_source = options.get_or( "energy", std::string( "none" ) );
        definition->vitamin = options.get_or( "vitamin", std::string() );
        definition->energy_color = options.get_or( "energy_color", std::string( "cyan" ) );
        if( const sol::optional < std::string > message =
                options.get < sol::optional < std::string>>( "cannot_cast_message" ) ) {
            definition->cannot_cast_message = *message;

        }
        if( const sol::optional < std::int64_t > maximum =
                options.get < sol::optional < std::int64_t>>( "max_book_level" ) ) {
            definition->max_book_level = *maximum;
        }
        definition->failure_cost_fraction = options.get_or(
                                                "failure_cost_fraction", 0.0 );
        definition->failure_experience_fraction = options.get_or(
                "failure_experience_fraction", 0.2 );
        return magic_type_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_movement_mode( sol::table &content )
{
    content.set_function( "MovementMode", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < movement_mode_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), definition->id, "movement-mode name" );
        definition->kind = options.get_or( "kind", std::string( "walking" ) );
        definition->panel_color = options.get_or( "panel_color", std::string( "white" ) );
        definition->symbol_color = options.get_or( "symbol_color", std::string( "white" ) );
        definition->exertion = options.get_or( "exertion", 1.0 );
        definition->riding_exertion = options.get_or( "riding_exertion", 0.0 );
        definition->stamina_multiplier = options.get_or(
                                             "stamina_multiplier", 1.0 );
        definition->sound_multiplier = options.get_or(
                                           "sound_multiplier", 1.0 );
        definition->speed_multiplier = options.get_or(
                                           "speed_multiplier", 1.0 );
        definition->mech_power_kilojoules = options.get_or < std::int64_t > (
                                                "mech_power_kilojoules", 2 );
        definition->swim_speed_modifier = options.get_or < std::int64_t > (
                                              "swim_speed_modifier", 0 );
        definition->stop_hauling = options.get_or( "stop_hauling", false );
        const auto read_symbol = [&options]( const char *name ) {
            const std::string symbol = options.get_or( name, std::string() );
            const utf8_wrapper wrapped( symbol );
            if( wrapped.size() != 1 ) {
                throw std::runtime_error( std::string( "movement-mode " ) + name +
                                          " must be one Unicode codepoint" );
            }
            return wrapped.at( 0 );
        };
        definition->character_symbol = read_symbol( "character_symbol" );
        definition->panel_symbol = read_symbol( "panel_symbol" );
        return movement_mode_definition_handle{
            std::move( definition ), this->token
        };
    } );
}


void character_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype < profession_definition_handle > (
        "ProfessionDefinition", sol::no_constructor,
        "id", sol::property( &profession_definition_handle::id ),
        "items", &profession_definition_handle::items,
        "requirement", &profession_definition_handle::requirement,
        "skill", &profession_definition_handle::skill,
        "addiction", &profession_definition_handle::addiction,
        "cbm", &profession_definition_handle::cbm,
        "proficiency", &profession_definition_handle::proficiency,
        "recipe", &profession_definition_handle::recipe,
        "trait", &profession_definition_handle::trait,
        "forbid_trait", &profession_definition_handle::forbid_trait,
        "flag", &profession_definition_handle::flag,
        "hobby", &profession_definition_handle::hobby,
        "martial_art", &profession_definition_handle::martial_art,
        "martial_art_choice", &profession_definition_handle::martial_art_choice,
        "pet", &profession_definition_handle::pet,
        "spell", &profession_definition_handle::spell,
        "mission", &profession_definition_handle::mission,
        "on_start", &profession_definition_handle::on_start );
    ccb.new_usertype < profession_group_definition_handle > (
        "ProfessionGroupDefinition", sol::no_constructor,
        "id", sol::property( &profession_group_definition_handle::id ),
        "profession", &profession_group_definition_handle::profession );
    ccb.new_usertype < widget_definition_handle > (
        "WidgetDefinition", sol::no_constructor,
        "id", sol::property( &widget_definition_handle::id ),
        "bodypart", &widget_definition_handle::bodypart,
        "color", &widget_definition_handle::color,
        "break_at", &widget_definition_handle::break_at,
        "child", &widget_definition_handle::child,
        "flag", &widget_definition_handle::flag,
        "clause", &widget_definition_handle::clause,
        "default_clause", &widget_definition_handle::default_clause,
        "custom_value", &widget_definition_handle::custom_value );
    ccb.new_usertype < enchantment_definition_handle > (
        "EnchantmentDefinition", sol::no_constructor,
        "id", sol::property( &enchantment_definition_handle::id ),
        "value", &enchantment_definition_handle::value,
        "skill", &enchantment_definition_handle::skill,
        "custom", &enchantment_definition_handle::custom,
        "encumbrance", &enchantment_definition_handle::encumbrance,
        "max_hp", &enchantment_definition_handle::max_hp,
        "limb_score", &enchantment_definition_handle::limb_score,
        "melee_damage", &enchantment_definition_handle::melee_damage,
        "incoming_damage", &enchantment_definition_handle::incoming_damage,
        "post_armor_damage", &enchantment_definition_handle::post_armor_damage,
        "effect", &enchantment_definition_handle::effect,
        "bodypart_change", &enchantment_definition_handle::bodypart_change,
        "mutation", &enchantment_definition_handle::mutation,
        "hit_you", &enchantment_definition_handle::hit_you,
        "hit_me", &enchantment_definition_handle::hit_me,
        "every", &enchantment_definition_handle::every,
        "vision", &enchantment_definition_handle::vision,
        "active_when", &enchantment_definition_handle::active_when );
    ccb.new_usertype < bionic_definition_handle > (
        "BionicDefinition", sol::no_constructor,
        "id", sol::property( &bionic_definition_handle::id ),
        "activation_spell", &bionic_definition_handle::activation_spell,
        "fuel", &bionic_definition_handle::fuel,
        "enchantment", &bionic_definition_handle::enchantment,
        "martial_art", &bionic_definition_handle::martial_art,
        "proficiency", &bionic_definition_handle::proficiency,
        "passive_item", &bionic_definition_handle::passive_item,
        "toggled_item", &bionic_definition_handle::toggled_item,
        "cancel_mutation", &bionic_definition_handle::cancel_mutation,
        "include_bionic", &bionic_definition_handle::include_bionic,
        "auto_deactivate", &bionic_definition_handle::auto_deactivate,
        "flag", &bionic_definition_handle::flag,
        "environment_protection", &bionic_definition_handle::environment_protection,
        "armor", &bionic_definition_handle::armor,
        "occupies", &bionic_definition_handle::occupies,
        "encumbers", &bionic_definition_handle::encumbers,
        "installable_weapon_flag", &bionic_definition_handle::installable_weapon_flag,
        "replace_bodypart", &bionic_definition_handle::replace_bodypart,
        "conflict_mutation", &bionic_definition_handle::conflict_mutation,
        "give_mutation_when_removed", &bionic_definition_handle::give_mutation_when_removed,
        "learn_spell", &bionic_definition_handle::learn_spell,
        "available_upgrade", &bionic_definition_handle::available_upgrade );
    ccb.new_usertype < spell_definition_handle > (
        "SpellDefinition", sol::no_constructor,
        "id", sol::property( &spell_definition_handle::id ),
        "target", &spell_definition_handle::target,
        "flag", &spell_definition_handle::flag,
        "target_monster", &spell_definition_handle::target_monster,
        "target_species", &spell_definition_handle::target_species,
        "ignore_species", &spell_definition_handle::ignore_species,
        "bodypart", &spell_definition_handle::bodypart,
        "extra_spell", &spell_definition_handle::extra_spell,
        "learn_spell", &spell_definition_handle::learn_spell,
        "stat", &spell_definition_handle::stat,
        "stat_range", &spell_definition_handle::stat_range,
        "dynamic_stat", &spell_definition_handle::dynamic_stat,
        "lua_effect", &spell_definition_handle::lua_effect,
        "lua_impact", &spell_definition_handle::lua_impact,
        "caster_when", &spell_definition_handle::caster_when,
        "target_when", &spell_definition_handle::target_when );
    ccb.new_usertype < mission_definition_handle > (
        "MissionDefinition", sol::no_constructor,
        "id", sol::property( &mission_definition_handle::id ),
        "origin", &mission_definition_handle::origin,
        "dialogue", &mission_definition_handle::dialogue,
        "reward", &mission_definition_handle::reward,
        "deadline", &mission_definition_handle::deadline,
        "dynamic_deadline", &mission_definition_handle::dynamic_deadline,
        "place_when", &mission_definition_handle::place_when,
        "start_with", &mission_definition_handle::start_with,
        "finish_with", &mission_definition_handle::finish_with,
        "fail_with", &mission_definition_handle::fail_with,
        "complete_when", &mission_definition_handle::complete_when );

    ccb.new_usertype < profession_item_substitution_definition_handle > (
        "ProfessionItemSubstitutionDefinition", sol::no_constructor,
        "id", sol::property( &profession_item_substitution_definition_handle::id ),
        "when", &profession_item_substitution_definition_handle::when );
    ccb.new_usertype < profession_item_bonus_definition_handle > (
        "ProfessionItemBonusDefinition", sol::no_constructor,
        "id", sol::property( &profession_item_bonus_definition_handle::id ),
        "when", &profession_item_bonus_definition_handle::when );
    ccb.new_usertype < technique_definition_handle > (
        "TechniqueDefinition", sol::no_constructor,
        "id", sol::property( &technique_definition_handle::id ),
        "flag", &technique_definition_handle::flag,
        "attack_vector", &technique_definition_handle::attack_vector,
        "style", &technique_definition_handle::style,
        "weapon_category", &technique_definition_handle::weapon_category,
        "damage_multiplier", &technique_definition_handle::damage_multiplier,
        "move_cost_multiplier", &technique_definition_handle::move_cost_multiplier,
        "accuracy_bonus", &technique_definition_handle::accuracy_bonus,
        "requires_skill", &technique_definition_handle::requires_skill,
        "active_when", &technique_definition_handle::active_when,
        "cooldown_duration", &technique_definition_handle::cooldown_duration,
        "charge_damage", &technique_definition_handle::charge_damage,
        "on_apply", &technique_definition_handle::on_apply );
    ccb.new_usertype < martial_art_definition_handle > (
        "MartialArtDefinition", sol::no_constructor,
        "id", sol::property( &martial_art_definition_handle::id ),
        "autolearn", &martial_art_definition_handle::autolearn,
        "technique", &martial_art_definition_handle::technique,
        "weapon", &martial_art_definition_handle::weapon,
        "weapon_category", &martial_art_definition_handle::weapon_category,
        "on", &martial_art_definition_handle::on );
    ccb.new_usertype < magic_type_definition_handle > (
        "MagicTypeDefinition", sol::no_constructor,
        "id", sol::property( &magic_type_definition_handle::id ),
        "cannot_cast_when", &magic_type_definition_handle::cannot_cast_when,
        "progression", &magic_type_definition_handle::progression,
        "casting_experience", &magic_type_definition_handle::casting_experience,
        "failure_chance", &magic_type_definition_handle::failure_chance,
        "failure_cost", &magic_type_definition_handle::failure_cost,
        "failure_experience", &magic_type_definition_handle::failure_experience,
        "on_failure", &magic_type_definition_handle::on_failure );
    ccb.new_usertype < movement_mode_definition_handle > (
        "MovementModeDefinition", sol::no_constructor,
        "id", sol::property( &movement_mode_definition_handle::id ),
        "messages", &movement_mode_definition_handle::messages );

    pimpl_->install_profession( content );
    pimpl_->install_profession_group( content );
    pimpl_->install_widget( content );
    pimpl_->install_enchantment( content );
    pimpl_->install_bionic( content );
    pimpl_->install_spell( content );
    pimpl_->install_mission( content );
    pimpl_->install_profession_item_substitution( content );
    pimpl_->install_profession_item_bonus( content );
    pimpl_->install_technique( content );
    pimpl_->install_martial_art( content );
    pimpl_->install_magic_type( content );
    pimpl_->install_movement_mode( content );

    const auto edit_catalog = [this]( const std::string & id, auto & registrations,
    const char *kind ) {
        return content_detail::clone_staged_for_edit( id, registrations, pimpl_->token, kind );
    };
#define CATA_CHARACTER_EDIT( lua_name, handle_type, member, kind ) \
    content.set_function( lua_name, [this, edit_catalog]( const std::string &id ) { \
        using edited_handle = handle_type; \
        return edited_handle{ edit_catalog( id, pimpl_->member, kind ), pimpl_->token }; \
    } )
    CATA_CHARACTER_EDIT( "edit_profession", profession_definition_handle, professions, "profession" );
    CATA_CHARACTER_EDIT( "edit_profession_group", profession_group_definition_handle,
                         profession_groups, "profession_group" );
    CATA_CHARACTER_EDIT( "edit_widget", widget_definition_handle, widgets, "widget" );
    CATA_CHARACTER_EDIT( "edit_enchantment", enchantment_definition_handle, enchantments,
                         "enchantment" );
    CATA_CHARACTER_EDIT( "edit_bionic", bionic_definition_handle, bionics, "bionic" );
    CATA_CHARACTER_EDIT( "edit_spell", spell_definition_handle, spells, "spell" );
    CATA_CHARACTER_EDIT( "edit_mission", mission_definition_handle,
                         mission_definitions, "mission_definition" );
    CATA_CHARACTER_EDIT( "edit_profession_item_substitution",
                         profession_item_substitution_definition_handle,
                         profession_item_substitutions, "profession_item_substitution" );
    CATA_CHARACTER_EDIT( "edit_profession_item_bonus",
                         profession_item_bonus_definition_handle,
                         profession_item_bonuses, "profession_item_bonus" );
    CATA_CHARACTER_EDIT( "edit_technique", technique_definition_handle, techniques, "technique" );
    CATA_CHARACTER_EDIT( "edit_martial_art", martial_art_definition_handle, martial_arts,
                         "martial_art" );
    CATA_CHARACTER_EDIT( "edit_magic_type", magic_type_definition_handle, magic_types, "magic_type" );
    CATA_CHARACTER_EDIT( "edit_movement_mode", movement_mode_definition_handle,
                         movement_modes, "movement_mode" );
#undef CATA_CHARACTER_EDIT

    static_cast < void >( lua );
}

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct character_content_transaction::impl {};

character_content_transaction::character_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

character_content_transaction::~character_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
