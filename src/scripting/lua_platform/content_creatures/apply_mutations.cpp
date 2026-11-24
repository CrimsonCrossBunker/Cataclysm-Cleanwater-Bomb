#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void creatures_content_transaction::impl::apply_mutation()
{
    for( const mutation_registration &entry : this->mutations ) {
        const trait_id id( entry.definition->id );
        this->mutation_undo.emplace_back(
            id, id.is_valid() ? std::optional<mutation_branch>( id.obj() ) : std::nullopt );
        const mutation_definition_data &source = *entry.definition;
        mutation_branch native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.set_platform_text( source.name.native(), source.description.native() );
        native.points = static_cast<int>( source.points );
        native.vitamin_cost = static_cast<int>( source.vitamin_cost );
        native.visibility = static_cast<int>( source.visibility );
        native.ugliness = static_cast<int>( source.ugliness );
        native.cost = static_cast<int>( source.activation_cost );
        native.cooldown = time_duration::from_turns( source.cooldown_turns );
        native.bodytemp_min = units::from_legacy_bodypart_temp_delta(
                                  static_cast<int>( source.bodytemp_min ) );
        native.bodytemp_max = units::from_legacy_bodypart_temp_delta(
                                  static_cast<int>( source.bodytemp_max ) );
        if( source.scent_intensity ) {
            native.scent_intensity = static_cast<int>( *source.scent_intensity );
        }
        native.social_mods.lie = static_cast<int>( source.social_lie );
        native.social_mods.persuade = static_cast<int>( source.social_persuade );
        native.social_mods.intimidate = static_cast<int>( source.social_intimidate );
        native.startingtrait = source.starting_trait;
        native.chargen_allow_npc = source.chargen_allow_npc;
        native.random_start_allowed = source.random_start_allowed;
        native.mixed_effect = source.mixed_effect;
        native.activated = source.active;
        native.starts_active = source.starts_active;
        native.destroys_gear = source.destroys_gear;
        native.allow_soft_gear = source.allow_soft_gear;
        native.hunger = source.consumes_kcal;
        native.thirst = source.consumes_thirst;
        native.sleepiness = source.consumes_sleepiness;
        native.mana = source.consumes_mana;
        native.stamina = source.consumes_stamina;
        native.valid = source.valid;
        native.purifiable = source.purifiable;
        native.threshold = source.threshold;
        native.strict_threshreq = source.strict_threshold_requirement;
        native.profession = source.profession;
        native.debug = source.debug;
        native.player_display = source.player_display;
        native.vanity = source.vanity;
        native.dummy = source.dummy;
        native.hide_on_activated = source.hide_on_activated;
        native.hide_on_deactivated = source.hide_on_deactivated;
        native.activation_msg = source.activation_message.empty() ?
                                no_translation( "You activate your %s." ) :
                                source.activation_message.native();
        if( !source.activation_handler.empty() ) {
            native.activated_is_setup = source.activation_stays_on;
            native.platform_on_activate = [owner = this->owner,
            handler = source.activation_handler]( Character & character, const trait_id & mutation ) {
                detail::invoke_mutation_lifecycle_handler( owner, mutation.str(), "activation", handler,
                    character );
            };
        }
        if( !source.deactivation_handler.empty() ) {
            native.platform_on_deactivate = [owner = this->owner,
            handler = source.deactivation_handler]( Character & character, const trait_id & mutation ) {
                detail::invoke_mutation_lifecycle_handler( owner, mutation.str(), "deactivation", handler,
                    character );
            };
        }
        if( !source.scent_type.empty() ) {
            native.scent_typeid = scenttype_id( source.scent_type );
        }
        if( !source.spawn_item.empty() ) {
            native.set_platform_spawn_item(
                source.spawn_item, source.spawn_item_message.native() );
        }
        if( !source.ranged_mutation.empty() ) {
            native.set_platform_ranged_mutation(
                source.ranged_mutation, source.ranged_mutation_message.native() );
        }
        if( !source.override_look_id.empty() ) {
            native.override_look.emplace(
                source.override_look_id, source.override_look_category );
        }
        if( source.transform ) {
            native.transform = cata::make_value<mut_transform>();
            native.transform->target = trait_id( source.transform->target );
            native.transform->msg_transform = source.transform->message.native();
            native.transform->active = source.transform->active;
            native.transform->safe = source.transform->safe;
            native.transform->moves = static_cast<int>( source.transform->moves );
        }
        if( source.personality ) {
            native.personality_score = cata::make_value<mut_personality_score>();
            native.personality_score->min_aggression = static_cast<int>(
                    source.personality->min_aggression );
            native.personality_score->max_aggression = static_cast<int>(
                    source.personality->max_aggression );
            native.personality_score->min_bravery = static_cast<int>(
                    source.personality->min_bravery );
            native.personality_score->max_bravery = static_cast<int>(
                    source.personality->max_bravery );
            native.personality_score->min_collector = static_cast<int>(
                    source.personality->min_collector );
            native.personality_score->max_collector = static_cast<int>(
                    source.personality->max_collector );
            native.personality_score->min_altruism = static_cast<int>(
                    source.personality->min_altruism );
            native.personality_score->max_altruism = static_cast<int>(
                    source.personality->max_altruism );
        }
        for( const mutation_variant_definition_data &variant : source.variants ) {
            mutation_variant value;
            value.id = variant.id;
            value.alt_name = variant.name.native();
            value.alt_description = variant.description.native();
            value.append_desc = variant.append_description;
            value.weight = static_cast<int>( variant.weight );
            value.parent = id;
            native.variants.emplace( value.id, std::move( value ) );
        }
        for( const std::string &value : source.initial_martial_arts ) {
            native.initial_ma_styles.emplace_back( value );
        }
        for( const std::string &value : source.threshold_substitutes ) {
            native.threshold_substitutes.emplace_back( value );
        }
        for( const auto &[vitamin, turns] : source.vitamin_rates ) {
            native.vitamin_rates.emplace(
                vitamin_id( vitamin ), time_duration::from_turns( turns ) );
        }
        for( const auto &[material, vitamin, multiplier] : source.vitamin_absorption ) {
            native.vitamin_absorb_multi[material_id( material )].emplace(
                vitamin_id( vitamin ), multiplier );
        }
        for( const auto &[quality, amount] : source.provided_qualities ) {
            native.provided_qualities.emplace(
                quality_id( quality ), static_cast<int>( amount ) );
        }
        for( const std::string &value : source.ignored_by ) {
            native.ignored_by.emplace_back( value );
        }
        for( const std::string &value : source.empathize_with ) {
            native.empathize_with.emplace_back( value );
        }
        for( const std::string &value : source.no_empathize_with ) {
            native.no_empathize_with.emplace_back( value );
        }
        for( const std::string &value : source.can_only_eat ) {
            native.can_only_eat.emplace( value );
        }
        for( const std::string &value : source.can_only_heal_with ) {
            native.can_only_heal_with.emplace( value );
        }
        for( const std::string &value : source.can_heal_with ) {
            native.can_heal_with.emplace( value );
        }
        for( const std::string &value : source.allowed_categories ) {
            native.allowed_category.emplace( value );
        }
        for( const std::string &value : source.prereqs ) {
            native.prereqs.emplace_back( value );
        }
        for( const std::string &value : source.prereqs2 ) {
            native.prereqs2.emplace_back( value );
        }
        for( const std::string &value : source.threshold_requirements ) {
            native.threshreq.emplace_back( value );
        }
        for( const std::string &value : source.cancels ) {
            native.cancels.emplace_back( value );
        }
        for( const std::string &value : source.replacements ) {
            native.replacements.emplace_back( value );
        }
        for( const std::string &value : source.additions ) {
            native.additions.emplace_back( value );
        }
        native.types.insert( source.types.begin(), source.types.end() );
        for( const std::string &value : source.categories ) {
            native.category.emplace_back( value );
        }
        for( const std::string &value : source.flags ) {
            native.flags.emplace( value );
        }
        for( const std::string &value : source.active_flags ) {
            native.active_flags.emplace( value );
        }
        for( const std::string &value : source.inactive_flags ) {
            native.inactive_flags.emplace( value );
        }
        for( const auto &[monster, amount] : source.monster_cameras ) {
            native.moncams.emplace( mtype_id( monster ), static_cast<int>( amount ) );
        }
        for( const std::string &value : source.enchantments ) {
            native.enchantments.emplace_back( value );
        }
        for( const std::string &value : source.no_cbm_bodyparts ) {
            native.no_cbm_on_bp.emplace( value );
        }
        for( const auto &[spell, level] : source.learned_spells ) {
            native.spells_learned.emplace( spell_id( spell ), static_cast<int>( level ) );
        }
        for( const auto &[skill, amount] : source.craft_skill_bonuses ) {
            native.craft_skill_bonus.emplace( skill_id( skill ), static_cast<int>( amount ) );
        }
        for( const auto &[bodypart, amount] : source.lumination ) {
            native.lumination.emplace( bodypart_str_id( bodypart ), static_cast<float>( amount ) );
        }
        for( const auto &[species, amount] : source.anger_relations ) {
            native.anger_relations.emplace( species_id( species ), static_cast<int>( amount ) );
        }
        for( const mutation_wet_protection_definition_data &value :
             source.wet_protection ) {
            native.protection.emplace(
                bodypart_str_id( value.bodypart ),
                tripoint( static_cast<int>( value.ignored ),
                          static_cast<int>( value.neutral ),
                          static_cast<int>( value.good ) ) );
        }
        for( const auto &[bodypart, amount] : source.encumbrance_always ) {
            native.encumbrance_always.emplace(
                bodypart_str_id( bodypart ), static_cast<int>( amount ) );
        }
        for( const auto &[bodypart, amount] : source.encumbrance_covered ) {
            native.encumbrance_covered.emplace(
                bodypart_str_id( bodypart ), static_cast<int>( amount ) );
        }
        for( const auto &[bodypart, amount] : source.encumbrance_multipliers ) {
            native.encumbrance_multiplier_always.emplace(
                bodypart_str_id( bodypart ), static_cast<float>( amount ) );
        }
        for( const std::string &value : source.restricts_gear ) {
            if( bodypart_str_id( value ).is_valid() ) {
                native.restricts_gear.emplace( value );
            } else {
                native.restricts_gear_subparts.emplace( value );
            }
        }
        for( const std::string &value : source.remove_rigid ) {
            if( bodypart_str_id( value ).is_valid() ) {
                native.remove_rigid.emplace( value );
            } else {
                native.remove_rigid_subparts.emplace( value );
            }
        }
        for( const std::string &value : source.allowed_item_flags ) {
            native.allowed_items.emplace( value );
        }
        for( const mutation_armor_definition_data &value : source.armor ) {
            native.armor[bodypart_str_id( value.bodypart )].set_resist(
                damage_type_id( value.damage_type ), static_cast<float>( value.amount ) );
        }
        for( const std::string &value : source.integrated_armor ) {
            native.integrated_armor.emplace_back( value );
        }
        for( const auto &[bodypart, amount] : source.bionic_slot_bonuses ) {
            native.set_platform_bionic_slot_bonus(
                bodypart_str_id( bodypart ), static_cast<int>( amount ) );
        }
        const auto add_damage = []( damage_instance & target,
        const mutation_damage_definition_data & value ) {
            target.add_damage(
                damage_type_id( value.damage_type ), static_cast<float>( value.amount ),
                static_cast<float>( value.armor_penetration ),
                static_cast<float>( value.armor_penetration_multiplier ),
                static_cast<float>( value.damage_multiplier ),
                static_cast<float>( value.unconditional_armor_penetration_multiplier ),
                static_cast<float>( value.unconditional_damage_multiplier ) );
        };
        for( const mutation_attack_definition_data &value : source.attacks ) {
            mut_attack attack;
            attack.attack_text_u = value.player_message.native();
            attack.attack_text_npc = value.npc_message.native();
            for( const std::string &required : value.required_mutations ) {
                attack.required_mutations.emplace( required );
            }
            for( const std::string &blocker : value.blocker_mutations ) {
                attack.blocker_mutations.emplace( blocker );
            }
            if( !value.bodypart.empty() ) {
                attack.bp = bodypart_str_id( value.bodypart );
            }
            attack.chance = static_cast<int>( value.chance );
            attack.hardcoded_effect = value.hardcoded;
            for( const mutation_damage_definition_data &damage : value.base_damage ) {
                add_damage( attack.base_damage, damage );
            }
            for( const mutation_damage_definition_data &damage : value.strength_damage ) {
                add_damage( attack.strength_damage, damage );
            }
            native.attacks_granted.push_back( std::move( attack ) );
        }
        for( const std::vector<mutation_reflex_definition_data> &group :
             source.reflex_triggers ) {
            std::vector<reflex_activation_data> native_group;
            native_group.reserve( group.size() );
            for( const mutation_reflex_definition_data &value : group ) {
                reflex_activation_data trigger;
                const std::string owner = this->owner;
                const std::string mutation_id = source.id;
                const std::string handler = value.handler;
                trigger.trigger = [owner, mutation_id, handler](
                const const_dialogue & dialogue ) {
                    return detail::invoke_mutation_condition_handler(
                               owner, mutation_id, handler, dialogue ).value_or( false );
                };
                trigger.msg_on = {
                    value.message_on.native(),
                    *io::string_to_enum_optional<game_message_type>( value.message_on_type )
                };
                trigger.msg_off = {
                    value.message_off.native(),
                    *io::string_to_enum_optional<game_message_type>( value.message_off_type )
                };
                trigger.was_loaded = true;
                native_group.push_back( std::move( trigger ) );
            }
            native.trigger_list.push_back( std::move( native_group ) );
        }
        for( const mutation_comfort_definition_data &value : source.comfort ) {
            comfort_data comfort;
            comfort.conditions_or = value.conditions_or;
            comfort.base_comfort = static_cast<int>( value.base_comfort );
            comfort.add_human_comfort = value.add_human_comfort;
            comfort.use_better_comfort = value.use_better_comfort;
            comfort.add_sleep_aids = value.add_sleep_aids;
            comfort.msg_try.text = value.try_message.native();
            comfort.msg_try.type = *io::string_to_enum_optional<game_message_type>(
                                       value.try_message_type );
            comfort.msg_hint.text = value.hint_message.native();
            comfort.msg_hint.type = *io::string_to_enum_optional<game_message_type>(
                                        value.hint_message_type );
            comfort.msg_sleep.text = value.sleep_message.native();
            comfort.msg_sleep.type = *io::string_to_enum_optional<game_message_type>(
                                         value.sleep_message_type );
            for( const mutation_comfort_condition_definition_data &condition :
                 value.conditions ) {
                comfort_data::condition native_condition;
                native_condition.ccategory =
                    *io::string_to_enum_optional<comfort_data::category>( condition.type );
                native_condition.id = condition.id;
                native_condition.flag = condition.flag;
                native_condition.intensity = static_cast<int>( condition.intensity );
                native_condition.active = condition.active;
                native_condition.invert = condition.invert;
                comfort.conditions.push_back( std::move( native_condition ) );
            }
            comfort.was_loaded = true;
            native.comfort.push_back( std::move( comfort ) );
        }
        detail::mutation_registry().restore( native );
    }

    if( !this->mutations.empty() ) {
        detail::mutation_registry().finalize();
        detail::refresh_mutation_registry_cache();
    }
    this->next_apply_phase = creatures_content_apply_phase::behavior;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
