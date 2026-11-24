#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::append_fingerprint_late(
    const character_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    const auto *pimpl_ = this;
    switch( phase ) {
        case character_content_fingerprint_phase::bionic: {
            for( const bionic_registration &entry : pimpl_->bionics ) {
                hash_part( state, "bionic" );
                hash_part( state, operation_name( entry.operation ) );
                const bionic_definition_data &value = *entry.definition;
                hash_part( state, value.id );
                hash_part( state, value.name );
                hash_part( state, value.description );
                if( value.cant_remove_reason ) {
                    hash_part( state, *value.cant_remove_reason );
                } else {
                    hash_part( state, "no_cant_remove_reason" );
                }
                hash_part( state, std::to_string( value.activation_energy_millijoules ) );
                hash_part( state, std::to_string( value.deactivation_energy_millijoules ) );
                hash_part( state, std::to_string( value.over_time_energy_millijoules ) );
                hash_part( state, std::to_string( value.trigger_energy_millijoules ) );
                hash_part( state, std::to_string( value.capacity_energy_millijoules ) );
                hash_part( state, std::to_string( value.charge_time_turns ) );
                if( value.activation_spell ) {
                    const enchantment_fake_spell_definition_data &spell = *value.activation_spell;
                    hash_part( state, "activation_spell" );
                    hash_part( state, spell.spell );
                    hash_part( state, spell.max_level ?
                               std::to_string( *spell.max_level ) : "default_max_level" );
                    hash_part( state, std::to_string( spell.level ) );
                    hash_part( state, spell.self ? "self" : "target" );
                    hash_part( state, std::to_string( spell.trigger_once_in ) );
                    hash_part( state, spell.trigger_message );
                    hash_part( state, spell.npc_trigger_message );
                } else {
                    hash_part( state, "no_activation_spell" );
                }
                hash_part( state, value.power_gen_emission );
                hash_part( state, value.fake_weapon );
                hash_part( state, value.upgraded_bionic );
                hash_part( state, value.required_bionic );
                hash_part( state, value.installation_requirement );
                const auto hash_strings = [&state]( const char *kind,
                const std::vector < std::string > &values ) {
                    for( const std::string &item : values ) {
                        hash_part( state, kind );
                        hash_part( state, item );
                    }
                };
                hash_strings( "fuel", value.fuel_options );
                hash_strings( "enchantment", value.enchantments );
                hash_strings( "martial_art", value.martial_arts );
                hash_strings( "proficiency", value.proficiencies );
                hash_strings( "passive_item", value.passive_pseudo_items );
                hash_strings( "toggled_item", value.toggled_pseudo_items );
                hash_strings( "canceled_mutation", value.canceled_mutations );
                hash_strings( "included_bionic", value.included_bionics );
                hash_strings( "auto_deactivated_bionic", value.auto_deactivated_bionics );
                hash_strings( "flag", value.flags );
                hash_strings( "active_flag", value.active_flags );
                hash_strings( "inactive_flag", value.inactive_flags );
                for( const auto &[bodypart, amount] : value.environment_protection ) {
                    hash_part( state, "environment_protection" );
                    hash_part( state, bodypart );
                    hash_part( state, std::to_string( amount ) );
                }
                for( const bionic_protection_definition_data &protection : value.protection ) {
                    hash_part( state, "protection" );
                    hash_part( state, protection.bodypart );
                    hash_part( state, protection.damage_type );
                    hash_part( state, std::to_string( protection.amount ) );
                }
                for( const auto &[bodypart, slots] : value.occupied_bodyparts ) {
                    hash_part( state, "occupied_bodypart" );
                    hash_part( state, bodypart );
                    hash_part( state, std::to_string( slots ) );
                }
                for( const auto &[bodypart, amount] : value.encumbrance ) {
                    hash_part( state, "encumbrance" );
                    hash_part( state, bodypart );
                    hash_part( state, std::to_string( amount ) );
                }

                hash_strings( "installable_weapon_flag", value.installable_weapon_flags );
                hash_strings( "replaced_bodypart", value.replaced_bodyparts );
                hash_strings( "mutation_conflict", value.mutation_conflicts );
                hash_strings( "removal_mutation", value.give_mutation_on_removal );
                for( const auto &[spell, level] : value.learned_spells ) {
                    hash_part( state, "learned_spell" );
                    hash_part( state, spell );
                    hash_part( state, std::to_string( level ) );
                }
                hash_strings( "available_upgrade", value.available_upgrades );
                hash_part( state, std::to_string( value.fuel_efficiency ) );
                hash_part( state, std::to_string( value.passive_fuel_efficiency ) );
                hash_part( state, value.coverage_power_gen_penalty ?
                           std::to_string( *value.coverage_power_gen_penalty ) :
                           "no_coverage_power_gen_penalty" );
                hash_part( state, std::to_string( value.social_lie ) );
                hash_part( state, std::to_string( value.social_persuade ) );
                hash_part( state, std::to_string( value.social_intimidate ) );
                hash_part( state, value.dupes_allowed ? "dupes_allowed" : "no_dupes" );
                hash_part( state, value.activated_on_install ?
                           "activated_on_install" : "not_activated_on_install" );
                hash_part( state, value.included ? "included" : "not_included" );
                hash_part( state, value.activate_remove_cbm ?
                           "activate_remove_cbm" : "no_activate_remove_cbm" );
                hash_part( state, value.is_remote_fueled ?
                           "remote_fueled" : "not_remote_fueled" );
                hash_part( state, value.exothermic_power_gen ?
                           "exothermic" : "not_exothermic" );
                hash_part( state, value.activated_close_ui ?
                           "activated_close_ui" : "keep_ui_on_activation" );
                hash_part( state, value.deactivated_close_ui ?
                           "deactivated_close_ui" : "keep_ui_on_deactivation" );
            }
            break;
        }

        case character_content_fingerprint_phase::spell: {
            for( const spell_registration &entry : pimpl_->spells ) {
                hash_part( state, "spell" );
                hash_part( state, operation_name( entry.operation ) );
                const spell_definition_data &value = *entry.definition;
                hash_part( state, value.id );
                hash_part( state, value.name );
                hash_part( state, value.description );
                hash_part( state, value.message );
                hash_part( state, value.skill );
                hash_part( state, value.magic_type );
                hash_part( state, value.components );
                hash_part( state, value.sound_description );
                hash_part( state, value.sound_type );
                hash_part( state, value.sound_ambient ? "ambient" : "nonambient" );
                hash_part( state, value.sound_id );
                hash_part( state, value.sound_variant );
                hash_part( state, value.effect );
                hash_part( state, value.effect_handler );
                if( value.effect_per_impact ) {
                    hash_part( state, "impact" );
                }
                hash_part( state, value.shape );
                hash_part( state, value.effect_data );
                hash_part( state, value.explosion_light );
                hash_part( state, value.field );
                hash_part( state, value.spell_class );
                hash_part( state, value.energy_source );
                hash_part( state, value.energy_vitamin );
                hash_part( state, value.energy_color );
                hash_part( state, value.damage_type );
                hash_part( state, value.get_level_formula );
                hash_part( state, value.exp_for_level_formula );
                hash_part( state, value.max_book_level ?
                           std::to_string( *value.max_book_level ) : "no_max_book_level" );
                hash_part( state, value.caster_condition_handler );
                hash_part( state, value.caster_condition_fail_message );
                hash_part( state, value.target_condition_handler );
                hash_part( state, value.target_condition_fail_message );
                const auto hash_spell_strings = [&state]( const char *kind,
                const std::vector < std::string > &values ) {
                    for( const std::string &item : values ) {
                        hash_part( state, kind );
                        hash_part( state, item );
                    }
                };
                hash_spell_strings( "target", value.valid_targets );
                hash_spell_strings( "flag", value.flags );
                hash_spell_strings( "targeted_monster", value.targeted_monsters );
                hash_spell_strings( "targeted_species", value.targeted_species );
                hash_spell_strings( "ignored_species", value.ignored_species );
                hash_spell_strings( "bodypart", value.affected_bodyparts );
                for( const enchantment_fake_spell_definition_data &spell : value.additional_spells ) {
                    hash_part( state, "additional_spell" );
                    hash_part( state, spell.spell );
                    hash_part( state, spell.max_level ?
                               std::to_string( *spell.max_level ) : "default_max_level" );
                    hash_part( state, std::to_string( spell.level ) );
                    hash_part( state, spell.self ? "self" : "target" );
                    hash_part( state, std::to_string( spell.trigger_once_in ) );
                    hash_part( state, spell.trigger_message );
                    hash_part( state, spell.npc_trigger_message );
                }
                for( const auto &[spell, level] : value.learned_spells ) {
                    hash_part( state, "learned_spell" );
                    hash_part( state, spell );
                    hash_part( state, std::to_string( level ) );
                }
                hash_part( state, std::to_string( value.channel_turns ) );
                hash_part( state, value.channel_spell );
                hash_part( state, value.channel_end_spell );
                hash_part( state, value.channel_interrupt_spell );
                hash_part( state, value.channel_uses_energy ?
                           "channel_uses_energy" : "free_channel" );
                hash_part( state, value.teachable ? "teachable" : "unteachable" );
                for( const auto &[stat, number] : value.stats ) {
                    hash_part( state, stat );
                    hash_part( state, std::to_string( number ) );
                    const auto maximum = value.stat_maximums.find( stat );
                    hash_part( state, maximum == value.stat_maximums.end() ?
                               "no_maximum" : std::to_string( maximum->second ) );
                    const auto handler = value.stat_handlers.find( stat );
                    hash_part( state, handler == value.stat_handlers.end() ?
                               "static" : handler->second );
                }
            }
            break;
        }

        case character_content_fingerprint_phase::mission_definition: {
            for( const mission_definition_registration &entry : pimpl_->mission_definitions ) {
                hash_part( state, "mission_definition" );
                hash_part( state, operation_name( entry.operation ) );
                const mission_definition_data &value = *entry.definition;
                hash_part( state, value.id );

                hash_part( state, value.name );
                hash_part( state, value.description );
                hash_part( state, value.goal );
                hash_part( state, std::to_string( value.difficulty ) );
                hash_part( state, std::to_string( value.value ) );
                hash_part( state, std::to_string( value.deadline_min_turns ) );
                hash_part( state, value.deadline_max_turns ?
                           std::to_string( *value.deadline_max_turns ) : "no_deadline_maximum" );
                hash_part( state, value.deadline_handler );
                hash_part( state, value.urgent ? "urgent" : "not_urgent" );
                hash_part( state, value.has_generic_rewards ?
                           "generic_rewards" : "no_generic_rewards" );
                for( const std::string &origin : value.origins ) {
                    hash_part( state, "origin" );
                    hash_part( state, origin );
                }
                hash_part( state, value.item );
                hash_part( state, value.item_group );
                hash_part( state, value.required_container );
                hash_part( state, value.empty_container );
                hash_part( state, std::to_string( value.item_count ) );
                hash_part( state, value.remove_container ?
                           "remove_container" : "keep_container" );
                hash_part( state, value.invisible_on_complete ?
                           "invisible_on_complete" : "visible_on_complete" );
                hash_part( state, value.recruit_class );
                hash_part( state, value.monster_type );
                hash_part( state, value.monster_species );
                hash_part( state, std::to_string( value.monster_kill_goal ) );
                hash_part( state, value.destination );
                hash_part( state, value.followup );
                hash_part( state, value.place );
                hash_part( state, value.place_handler );
                hash_part( state, value.start_handler );
                hash_part( state, value.end_handler );
                hash_part( state, value.fail_handler );
                hash_part( state, value.goal_condition_handler );
                for( const auto &[phase, text] : value.dialogue ) {
                    hash_part( state, phase );
                    hash_part( state, text );
                }
                for( const auto &reward : value.likely_rewards ) {
                    hash_part( state, "likely_reward" );
                    hash_part( state, std::to_string( reward.value ) );
                    hash_part( state, reward.description );
                    if( !reward.quantity_variable.empty() ) {
                        hash_part( state, "quantity_variable" );
                        hash_part( state, reward.quantity_variable );
                    }
                }
            }
            break;
        }

        case character_content_fingerprint_phase::profession_item: {
            for( const profession_item_substitution_registration &entry :
                 pimpl_->profession_item_substitutions ) {
                hash_part( state, "profession_item_substitution" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                for( const detail::profession_item_substitution_native_rule &rule :
                     entry.definition->rules ) {
                    for( const std::string &trait : rule.requirements.present ) {
                        hash_part( state, "present" );
                        hash_part( state, trait );
                    }
                    for( const std::string &trait : rule.requirements.absent ) {
                        hash_part( state, "absent" );
                        hash_part( state, trait );
                    }
                    for( const detail::profession_item_substitution_native_replacement &replacement :
                         rule.replacements ) {
                        hash_part( state, replacement.item );
                        hash_part( state, std::to_string( replacement.ratio ) );
                    }
                }
            }
            for( const profession_item_bonus_registration &entry : pimpl_->profession_item_bonuses ) {
                hash_part( state, "profession_item_bonus" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                for( const detail::profession_item_substitution_native_requirement &requirements :
                     entry.definition->requirements ) {
                    for( const std::string &trait : requirements.present ) {
                        hash_part( state, "present" );
                        hash_part( state, trait );
                    }
                    for( const std::string &trait : requirements.absent ) {
                        hash_part( state, "absent" );
                        hash_part( state, trait );
                    }
                }
            }
            break;
        }

        case character_content_fingerprint_phase::magic_type: {
            for( const magic_type_registration &entry : pimpl_->magic_types ) {
                hash_part( state, "magic_type" );
                hash_part( state, operation_name( entry.operation ) );
                const magic_type_definition_data &value = *entry.definition;
                hash_part( state, value.id );
                hash_part( state, value.energy_source );
                hash_part( state, value.vitamin );
                hash_part( state, value.energy_color );
                hash_part( state, value.cannot_cast_message.value_or( "no_message" ) );
                hash_part( state, value.max_book_level ?
                           std::to_string( *value.max_book_level ) : "no_book_limit" );
                hash_part( state, std::to_string( value.failure_cost_fraction ) );
                hash_part( state, std::to_string( value.failure_experience_fraction ) );
                for( const std::string &flag : value.cannot_cast_flags ) {
                    hash_part( state, flag );
                }
                hash_part( state, value.level_for_experience_handler );
                hash_part( state, value.experience_for_level_handler );
                hash_part( state, value.casting_experience_handler );
                hash_part( state, value.failure_chance_handler );
                hash_part( state, value.failure_cost_handler );
                hash_part( state, value.failure_experience_handler );
                hash_part( state, value.failure_handler );
            }
            break;
        }

        case character_content_fingerprint_phase::movement_mode: {
            for( const movement_mode_registration &entry : pimpl_->movement_modes ) {
                hash_part( state, "movement_mode" );
                hash_part( state, operation_name( entry.operation ) );
                const movement_mode_definition_data &value = *entry.definition;
                hash_part( state, value.id );
                hash_part( state, value.name );
                hash_part( state, value.kind );
                hash_part( state, std::to_string( value.character_symbol ) );
                hash_part( state, std::to_string( value.panel_symbol ) );
                hash_part( state, value.panel_color );
                hash_part( state, value.symbol_color );
                hash_part( state, std::to_string( value.exertion ) );
                hash_part( state, std::to_string( value.riding_exertion ) );
                hash_part( state, std::to_string( value.stamina_multiplier ) );
                hash_part( state, std::to_string( value.sound_multiplier ) );
                hash_part( state, std::to_string( value.speed_multiplier ) );
                hash_part( state, std::to_string( value.mech_power_kilojoules ) );
                hash_part( state, std::to_string( value.swim_speed_modifier ) );
                hash_part( state, value.stop_hauling ? "stop_hauling" : "keep_hauling" );
                for( const movement_mode_message_definition_data &messages : value.messages ) {
                    hash_part( state, messages.steed );
                    hash_part( state, messages.prepare );
                    hash_part( state, messages.success );
                    hash_part( state, messages.failure );
                }
            }
            break;
        }
        default:
            break;
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
