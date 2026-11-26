#include "lua_platform_content_character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"
#include "scripting/lua_platform/content_character/handles_a.h"
#include "scripting/lua_platform/content_character/handles_b.h"

namespace cata::lua_platform
{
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

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
