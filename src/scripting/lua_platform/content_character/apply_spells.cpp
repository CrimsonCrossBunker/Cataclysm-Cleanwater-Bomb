#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::apply_spell()
{
    const DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    for( const spell_registration &entry : this->spells ) {
        const spell_id id( entry.definition->id );
        const spell_type *previous = id.is_valid() ? &id.obj() : nullptr;
        if( entry.operation == definition_operation::upsert && previous && !previous->src.empty() &&
            loader.source_load_order( previous->src.back().second.str() ) >
            loader.source_load_order( this->owner ) ) {
            continue;
        }
        this->spell_undo.emplace_back(
            id, previous ? std::optional < spell_type > ( *previous ) : std::nullopt );
        const spell_definition_data &source = *entry.definition;

        spell_type native;
        native.id = id;
        native.src_mod = mod_id( this->owner );
        native.src.emplace_back( id, native.src_mod );
        native.was_loaded = true;
        native.name = source.name.native();
        native.description = source.description.native();
        native.message = source.message.native();
        native.skill = skill_id( source.skill );
        native.teachable = source.teachable;
        native.spell_components = requirement_id( source.components );
        native.sound_description = source.sound_description.native();
        native.sound_type = *io::string_to_enum_optional < sounds::sound_t > ( source.sound_type );
        native.sound_ambient = source.sound_ambient;
        native.sound_id = source.sound_id;
        native.sound_variant = source.sound_variant;
        native.effect_name = source.effect;
        if( source.effect_handler.empty() ) {
            native.effect = spell_effect::effect_map.at( source.effect );
        } else if( source.effect_per_impact ) {
            const std::string owner = this->owner;
            const std::string handler = source.effect_handler;
            native.effect = [owner, handler]( const spell & cast_spell, Creature & caster,
            const tripoint_bub_ms & target ) {
                detail::invoke_spell_impact_handler( owner, handler, cast_spell, caster, target );
            };
        } else {
            const std::string owner = this->owner;
            const std::string spell_name = source.id;
            const std::string handler = source.effect_handler;
            native.effect = [owner, spell_name, handler](
            const spell & cast_spell, Creature & caster, const tripoint_bub_ms & target ) {
                invoke_spell_effect_handler(
                    owner, spell_name, handler, cast_spell, caster, target );
            };
        }
        native.spell_area = *io::string_to_enum_optional < spell_shape > ( source.shape );
        native.spell_area_function = spell_effect::shape_map.at( native.spell_area );
        native.effect_str = source.effect_data;
        native.explosion_light = explosion_light_str_id( source.explosion_light );
        if( !source.field.empty() ) {
            native.field = field_type_id( source.field );
        }
        native.spell_class = trait_id( source.spell_class );
        native.dmg_type = damage_type_id( source.damage_type );
        if( !source.magic_type.empty() ) {
            native.magic_type = magic_type_id( source.magic_type );
        }
        const std::optional < magic_energy_type > energy = source.energy_source.empty() ?
            std::optional < magic_energy_type > () :
            io::string_to_enum_optional < magic_energy_type > ( source.energy_source );
        native.set_platform_energy_source(
            energy,
            source.energy_vitamin.empty() ? std::optional < vitamin_id > () :
            std::optional < vitamin_id > ( vitamin_id( source.energy_vitamin ) ),
            energy && *energy == magic_energy_type::vitamin ?
            std::optional < nc_color > ( color_from_string(
                                             source.energy_color, report_color_error::no ) ) :
            std::optional < nc_color > () );
        native.set_platform_progression(
            source.get_level_formula.empty() ? std::optional < jmath_func_id > () :
            std::optional < jmath_func_id > ( jmath_func_id( source.get_level_formula ) ),
            source.exp_for_level_formula.empty() ? std::optional < jmath_func_id > () :
            std::optional < jmath_func_id > ( jmath_func_id( source.exp_for_level_formula ) ),
            source.max_book_level ?
            std::optional < int > ( static_cast < int >( *source.max_book_level ) ) :
            std::optional < int > () );
        for( const std::string &target : source.valid_targets ) {
            native.valid_targets.set(
                *io::string_to_enum_optional < spell_target > ( target ) );
        }
        for( const std::string &flag : source.flags ) {
            native.flags.insert( flag );
            if( const std::optional < spell_flag > parsed =
                    io::string_to_enum_optional < spell_flag > ( flag ) ) {
                native.spell_tags.set( *parsed );
            }
        }
        for( const std::string &monster : source.targeted_monsters ) {
            native.targeted_monster_ids.emplace( monster );
        }
        for( const std::string &species : source.targeted_species ) {
            native.targeted_species_ids.emplace( species );
        }
        for( const std::string &species : source.ignored_species ) {
            native.ignored_species_ids.emplace( species );
        }
        for( const std::string &bodypart : source.affected_bodyparts ) {
            native.affected_bps.set( bodypart_str_id( bodypart ) );
        }
        const auto make_fake_spell = []( const enchantment_fake_spell_definition_data & value ) {
            fake_spell result( spell_id( value.spell ), value.self );
            if( value.max_level ) {
                result.max_level = static_cast < int >( *value.max_level );
            }
            result.level = static_cast < int >( value.level );
            result.trigger_once_in = static_cast < int >( value.trigger_once_in );
            result.trigger_message = value.trigger_message.native();
            result.npc_trigger_message = value.npc_trigger_message.native();
            return result;
        };
        for( const enchantment_fake_spell_definition_data &spell :
             source.additional_spells ) {
            native.additional_spells.push_back( make_fake_spell( spell ) );
        }
        for( const auto &[spell, level] : source.learned_spells ) {
            native.learn_spells.emplace( spell, static_cast < int >( level ) );
        }
        native.channelling_turns = static_cast < int >( source.channel_turns );
        native.channel_spell = source.channel_spell;
        native.channel_end_spell = source.channel_end_spell;
        native.channel_interrupt_spell = source.channel_interrupt_spell;
        native.channel_uses_energy = source.channel_uses_energy;
        if( !source.caster_condition_handler.empty() ) {
            const std::string owner = this->owner;
            const std::string spell_name = source.id;
            const std::string handler = source.caster_condition_handler;
            native.has_caster_condition = true;
            native.caster_condition = [owner, spell_name, handler](
            const const_dialogue & dialogue ) {
                return invoke_spell_condition_handler(
                           owner, spell_name, "caster", handler, dialogue ).value_or( false );
            };
        }
        native.caster_condition_fail_message_ = source.caster_condition_fail_message.native();
        if( !source.target_condition_handler.empty() ) {

            const std::string owner = this->owner;
            const std::string spell_name = source.id;
            const std::string handler = source.target_condition_handler;
            native.has_target_condition = true;
            native.target_condition = [owner, spell_name, handler](
            const const_dialogue & dialogue ) {
                return invoke_spell_condition_handler(
                           owner, spell_name, "target", handler, dialogue ).value_or( false );
            };
        }
        native.target_condition_fail_message_ = source.target_condition_fail_message.native();
        const auto make_stat = [&]( const std::string & name ) {
            dbl_or_var result( source.stats.at( name ) );
            const auto maximum = source.stat_maximums.find( name );
            if( maximum != source.stat_maximums.end() ) {
                result.max.emplace( maximum->second );
            }
            const auto dynamic = source.stat_handlers.find( name );
            if( dynamic != source.stat_handlers.end() ) {
                const std::string owner = this->owner;
                const std::string spell_name = source.id;
                const std::string handler = dynamic->second;
                const double fallback = source.stats.at( name );
                runtime_dbl_provider provider;
                provider.callback = [owner, spell_name, name, handler, fallback](
                const const_dialogue & dialogue ) {
                    return invoke_spell_stat_handler(
                               owner, spell_name, name, handler, dialogue ).value_or( fallback );
                };
                result.min.val = std::move( provider );
            }
            return result;
        };
        native.field_chance = make_stat( "field_chance" );
        native.min_field_intensity = make_stat( "min_field_intensity" );
        native.field_intensity_increment = make_stat( "field_intensity_increment" );
        native.max_field_intensity = make_stat( "max_field_intensity" );
        native.field_intensity_variance = make_stat( "field_intensity_variance" );
        native.min_accuracy = make_stat( "min_accuracy" );
        native.accuracy_increment = make_stat( "accuracy_increment" );
        native.max_accuracy = make_stat( "max_accuracy" );
        native.min_damage = make_stat( "min_damage" );
        native.damage_increment = make_stat( "damage_increment" );
        native.max_damage = make_stat( "max_damage" );
        native.min_range = make_stat( "min_range" );
        native.range_increment = make_stat( "range_increment" );
        native.max_range = make_stat( "max_range" );
        native.min_aoe = make_stat( "min_aoe" );
        native.aoe_increment = make_stat( "aoe_increment" );
        native.max_aoe = make_stat( "max_aoe" );
        native.min_dot = make_stat( "min_dot" );
        native.dot_increment = make_stat( "dot_increment" );
        native.max_dot = make_stat( "max_dot" );
        native.min_duration = make_stat( "min_duration" );
        native.duration_increment = make_stat( "duration_increment" );
        native.max_duration = make_stat( "max_duration" );
        native.min_pierce = make_stat( "min_pierce" );
        native.pierce_increment = make_stat( "pierce_increment" );
        native.max_pierce = make_stat( "max_pierce" );
        native.min_bash_scaling = make_stat( "min_bash_scaling" );
        native.bash_scaling_increment = make_stat( "bash_scaling_increment" );
        native.max_bash_scaling = make_stat( "max_bash_scaling" );
        native.base_energy_cost = make_stat( "base_energy_cost" );
        native.energy_increment = make_stat( "energy_increment" );
        native.final_energy_cost = make_stat( "final_energy_cost" );
        native.difficulty = make_stat( "difficulty" );
        native.multiple_projectiles = make_stat( "multiple_projectiles" );
        native.max_level = make_stat( "max_level" );
        native.base_casting_time = make_stat( "base_casting_time" );
        native.casting_time_increment = make_stat( "casting_time_increment" );
        native.final_casting_time = make_stat( "final_casting_time" );
        detail::spell_registry().restore( native );
    }
    if( !this->spells.empty() ) {
        detail::spell_registry().finalize();
    }
}

void character_content_transaction::impl::apply_mission_definition()
{
    for( const mission_definition_registration &entry : this->mission_definitions ) {
        const mission_type_id id( entry.definition->id );
        this->mission_definition_undo.emplace_back(
            id, id.is_valid() ? std::optional < mission_type > ( id.obj() ) : std::nullopt );
        const mission_definition_data &source = *entry.definition;
        mission_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.set_platform_name( source.name.native() );
        native.description = source.description.native();
        native.goal = *io::string_to_enum_optional < mission_goal > ( source.goal );
        native.difficulty = static_cast < int >( source.difficulty );
        native.value = static_cast < int >( source.value );
        native.urgent = source.urgent;
        native.has_generic_rewards = source.has_generic_rewards;
        for( const std::string &origin : source.origins ) {
            native.origins.push_back(
                *io::string_to_enum_optional < mission_origin > ( origin ) );
        }
        native.item_id = source.item.empty() ? itype_id::NULL_ID() : itype_id( source.item );
        native.group_id = source.item_group.empty() ? item_group_id::NULL_ID() :
                          item_group_id( source.item_group );
        native.container_id = source.required_container.empty() ? itype_id::NULL_ID() :
                              itype_id( source.required_container );
        native.empty_container = source.empty_container.empty() ? itype_id::NULL_ID() :
                                 itype_id( source.empty_container );
        native.item_count = static_cast < int >( source.item_count );
        native.remove_container = source.remove_container;
        native.invisible_on_complete = source.invisible_on_complete;
        native.recruit_class = source.recruit_class.empty() ? npc_class_id::NULL_ID() :
                               npc_class_id( source.recruit_class );
        native.monster_type = source.monster_type.empty() ? mtype_id::NULL_ID() :
                              mtype_id( source.monster_type );
        if( !source.monster_species.empty() ) {
            native.monster_species = species_id( source.monster_species );
        }
        native.monster_kill_goal = static_cast < int >( source.monster_kill_goal );
        if( !source.destination.empty() ) {
            native.target_id = oter_type_str_id( source.destination );
        }
        native.follow_up = source.followup.empty() ? mission_type_id::NULL_ID() :

                           mission_type_id( source.followup );
        for( const auto &[phase, text] : source.dialogue ) {
            native.dialogue.emplace( phase, no_translation( text ) );
        }
        for( const auto &reward : source.likely_rewards ) {
            dbl_or_var quantity( reward.value );
            if( !reward.quantity_variable.empty() ) {
                quantity.min.val = var_info( var_type::global, reward.quantity_variable );
                quantity.min.default_val = reward.value;
            }
            native.likely_rewards.emplace_back( std::move( quantity ),
                                                str_or_var( reward.description ) );
        }

        native.deadline = duration_or_var(
                              time_duration::from_turns( source.deadline_min_turns ) );
        if( source.deadline_max_turns ) {
            native.deadline.max.emplace(
                time_duration::from_turns( *source.deadline_max_turns ) );
        }
        if( !source.deadline_handler.empty() ) {
            const std::string owner = this->owner;
            const std::string mission_id = source.id;
            const std::string handler = source.deadline_handler;
            runtime_duration_provider provider;
            provider.callback = [owner, mission_id, handler](
            const const_dialogue & dialogue ) {
                return time_duration::from_turns(
                           invoke_mission_deadline_handler(
                               owner, mission_id, handler, dialogue ).value_or( 0 ) );
            };
            native.deadline.min.val = std::move( provider );
            native.deadline.max.reset();
        }

        if( !source.place_handler.empty() ) {
            const std::string owner = this->owner;
            const std::string mission_id = source.id;
            const std::string handler = source.place_handler;
            native.place = [owner, mission_id, handler]( const tripoint_abs_omt & position ) {
                return invoke_mission_place_handler(
                           owner, mission_id, handler, position ).value_or( false );
            };
        } else if( source.place == "never" ) {
            native.place = mission_place::never;
        } else if( source.place == "near_town" ) {
            native.place = mission_place::near_town;
        } else {
            native.place = mission_place::always;
        }
        const auto make_phase = [this, &source](
                                    const std::string & phase,
        const std::string & handler ) {
            const std::string owner = this->owner;
            const std::string mission_id = source.id;
            return [owner, mission_id, phase, handler]( mission * active_mission, Character & character ) {
                invoke_mission_phase_handler(
                    owner, mission_id, phase, handler, active_mission, character );
            };
        };
        if( !source.start_handler.empty() ) {
            native.start = make_phase( "start", source.start_handler );
        }
        if( !source.end_handler.empty() ) {
            native.end = make_phase( "success", source.end_handler );
        }
        if( !source.fail_handler.empty() ) {
            native.fail = make_phase( "failure", source.fail_handler );
        }
        if( !source.goal_condition_handler.empty() ) {
            const std::string owner = this->owner;
            const std::string mission_id = source.id;
            const std::string handler = source.goal_condition_handler;
            native.goal_condition = [owner, mission_id, handler](
            const const_dialogue & dialogue ) {
                return invoke_mission_condition_handler(
                           owner, mission_id, "goal", handler, dialogue ).value_or( false );
            };
        }
        detail::mission_type_registry().restore( native );
    }
    if( !this->mission_definitions.empty() ) {
        detail::mission_type_registry().finalize();
    }
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
