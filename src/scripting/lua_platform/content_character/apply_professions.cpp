#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const flag_id json_flag_W_LABEL_NONE( "W_LABEL_NONE" );
static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_REMOVABLE( "BIONIC_REMOVABLE" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );

namespace cata::lua_platform
{

void character_content_transaction::impl::apply_profession()
{
    for( const profession_registration &entry : this->professions ) {
        const profession_id id( entry.definition->id );
        this->profession_undo.emplace_back(
            id, id.is_valid() ? std::optional < profession > ( id.obj() ) : std::nullopt );
        const profession_definition_data &source = *entry.definition;
        profession native;
        native.id = id;
        native.was_loaded = true;
        native._name_male = source.name_male.native();
        native._name_female = source.name_female.native();
        native._description_male = source.description_male.native();
        native._description_female = source.description_female.native();
        native._point_cost = static_cast < int >( source.points );
        if( source.starting_cash ) {
            native._starting_cash = static_cast < int >( *source.starting_cash );
        }
        native._starting_npc_background =
            trait_group::Trait_group_tag( source.npc_background );
        native._chargen_allow_npc = source.chargen_allow_npc;
        native.age_lower = static_cast < int >( source.age_lower );
        native.age_upper = static_cast < int >( source.age_upper );
        native._starting_vehicle = source.starting_vehicle.empty() ?
                                   vproto_id::NULL_ID() : vproto_id( source.starting_vehicle );
        native._starting_items = item_group_id( source.items_both );
        native._starting_items_male = item_group_id( source.items_male );
        native._starting_items_female = item_group_id( source.items_female );
        native.no_bonus = itype_id( source.no_bonus );
        for( const std::string &achievement : source.requirements ) {
            native._requirements.emplace_back( achievement );
        }
        native.hard_requirement = source.hard_requirement;
        for( const auto &[skill, level] : source.skills ) {
            native._starting_skills.emplace_back(
                skill_id( skill ), static_cast < int >( level ) );
        }
        for( const profession_addiction_definition_data &value : source.addictions ) {
            native._starting_addictions.emplace_back(
                addiction_id( value.type ), static_cast < int >( value.intensity ) );
        }
        for( const std::string &bionic : source.cbms ) {
            native._starting_CBMs.emplace_back( bionic );
        }
        for( const std::string &proficiency : source.proficiencies ) {
            native._starting_proficiencies.emplace_back( proficiency );
        }
        for( const std::string &recipe : source.recipes ) {
            native._starting_recipes.emplace_back( recipe );
        }
        for( const profession_trait_definition_data &value : source.traits ) {
            native._starting_traits.emplace_back(
                trait_id( value.trait ), value.variant );
        }
        for( const std::string &trait : source.forbidden_traits ) {
            native._forbidden_traits.emplace( trait );
        }
        native.flags.insert( source.flags.begin(), source.flags.end() );
        for( const std::string &hobby : source.hobbies ) {
            native._hobby_exclusion.emplace( hobby );
        }
        native.hobbies_whitelist = source.hobbies_whitelist;
        for( const std::string &style : source.martial_arts ) {
            native._starting_martialarts.emplace_back( style );
        }
        for( const std::string &style : source.martial_arts_choices ) {
            native._starting_martialarts_choices.emplace_back( style );
        }
        native.ma_choice_amount = static_cast < int >( source.martial_arts_choice_amount );
        for( const auto &[monster, amount] : source.pets ) {
            for( std::int64_t count = 0; count < amount; ++count ) {
                native._starting_pets.emplace_back( monster );
            }
        }
        for( const auto &[spell, level] : source.spells ) {
            native._starting_spells.emplace(
                spell_id( spell ), static_cast < int >( level ) );
        }
        for( const std::string &mission : source.missions ) {
            native._missions.emplace_back( mission );
        }
        native._subtype = source.subtype;
        if( !source.start_handler.empty() ) {
            native.lua_platform_mod = this->owner;
            native.lua_platform_start_handler = source.start_handler;
        }
        native.src.emplace_back( id, mod_id( this->owner ) );
        detail::profession_registry().restore( native );
    }
    for( const profession_patch &patch : this->profession_patches ) {
        const profession &previous = patch.target.obj();
        this->profession_undo.emplace_back( patch.target, previous );
        profession native = previous;
        if( patch.name_male ) {
            native._name_male = patch.name_male->native();
        }
        if( patch.name_female ) {
            native._name_female = patch.name_female->native();
        }
        for( const std::string &flag : patch.remove_flags ) {
            native.flags.erase( flag );
        }
        detail::profession_registry().restore( native );
    }
    if( !this->professions.empty() || !this->profession_patches.empty() ) {
        detail::profession_registry().finalize();
    }
}

void character_content_transaction::impl::apply_profession_group()
{
    for( const profession_group_registration &entry : this->profession_groups ) {
        const profession_group_id id( entry.definition->id );
        this->profession_group_undo.emplace_back(
            id, id.is_valid() ? std::optional < profession_group > ( id.obj() ) : std::nullopt );
        profession_group native;
        native.id = id;
        native.was_loaded = true;
        for( const std::string &profession : entry.definition->professions ) {
            native.profession_list.emplace_back( profession );
        }
        detail::profession_group_registry().restore( native );
    }
    if( !this->profession_groups.empty() ) {
        detail::profession_group_registry().finalize();
    }
}

void character_content_transaction::impl::apply_widget()
{
    for( const widget_registration &entry : this->widgets ) {
        const widget_id id( entry.definition->id );
        this->widget_undo.emplace_back(
            id, id.is_valid() ? std::optional < widget > ( id.obj() ) : std::nullopt );
        const widget_definition_data &source = *entry.definition;
        widget native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native._width = static_cast < int >( source.width );
        native._height_max = static_cast < int >( source.height );
        native._height = native._height_max;
        native._symbols = source.symbols;

        native._fill = source.fill;
        native._label = source.label.native();
        native._description = source.description;
        native._style = source.style;
        native._arrange = source.arrange;
        native._body_graph = source.body_graph;
        native._direction = source.direction.empty() ?
                            cardinal_direction::num_cardinal_directions :
                            *io::string_to_enum_optional < cardinal_direction > ( source.direction );
        native._text_align =
            *io::string_to_enum_optional < widget_alignment > ( source.text_align );
        native._label_align =
            *io::string_to_enum_optional < widget_alignment > ( source.label_align );
        native._pad_labels = source.pad_labels.value_or(
                                 source.style != "layout" || source.arrange == "rows" );
        native.explicit_separator = source.separator.has_value();
        native.explicit_padding = source.padding.has_value();
        native._separator = source.separator.value_or( ": " );
        native._padding = static_cast < int >( source.padding.value_or( 2 ) );
        native._var = source.variable.empty() ? widget_var::last :
                      *io::string_to_enum_optional < widget_var > ( source.variable );
        for( const std::string &bodypart : source.bodyparts ) {
            native._bps.emplace( bodypart_str_id( bodypart ).id() );
        }
        for( const std::string &color : source.colors ) {
            native._colors.push_back(
                color_from_string( color, report_color_error::no ) );
        }
        for( const std::int64_t value : source.breaks ) {
            native._breaks.push_back( static_cast < int >( value ) );
        }
        for( const std::string &child : source.widgets ) {
            native._widgets.emplace_back( child );
        }
        native.child_list_edits.push_back( { this->owner, true, native._widgets, {} } );
        for( const std::string &flag : source.flags ) {
            native._flags.emplace( flag );
        }
        native._string = no_translation( source.text );
        const auto make_clause = [this, &source](
        const widget_clause_definition_data & value ) {
            widget_clause result;
            result.id = value.id;
            result.sym = value.symbol;
            result.text = value.text.native();
            result.color = value.color.empty() ? c_unset :
                           color_from_string( value.color, report_color_error::no );
            result.value = static_cast < int >( value.value );
            result.should_parse_tags = value.parse_tags;
            for( const std::string &child : value.widgets ) {
                result.widgets.emplace_back( child );
            }
            if( !value.condition_handler.empty() ) {
                result.has_condition = true;
                const std::string owner = this->owner;
                const std::string widget_name = source.id;
                const std::string clause_name = value.id;
                const std::string handler = value.condition_handler;
                result.condition = [owner, widget_name, clause_name, handler](
                const const_dialogue & d ) {
                    return invoke_widget_condition_handler(
                               owner, widget_name, clause_name, handler, d.reason ).value_or( false );
                };
            }
            return result;
        };
        for( const widget_clause_definition_data &clause : source.clauses ) {
            native._clauses.push_back( make_clause( clause ) );
        }
        if( source.default_clause ) {
            native._default_clause = make_clause( *source.default_clause );
        }
        if( !source.custom_handler.empty() ) {
            native.set_platform_custom_handler( this->owner, source.custom_handler );
        }
        native._label_width = native._label.empty() ||
                              native._flags.count( json_flag_W_LABEL_NONE ) != 0 ?
                              0 : utf8_width( native._label.translated() );
        detail::widget_registry().restore( native );
    }
    for( const sidebar_extension &extension : this->sidebar_extensions ) {
        const widget &previous = extension.target.obj();
        this->widget_undo.emplace_back( extension.target, previous );
        widget native = previous;
        native.append_sidebar_children( this->owner, extension.children );
        detail::widget_registry().restore( native );
    }
    if( !this->widgets.empty() || !this->sidebar_extensions.empty() ) {
        detail::widget_registry().finalize();
    }
}

void character_content_transaction::impl::apply_enchantment()
{
    for( const enchantment_registration &entry : this->enchantments ) {
        const enchantment_id id( entry.definition->id );
        this->enchantment_undo.emplace_back(
            id, id.is_valid() ? std::optional < enchantment > ( id.obj() ) : std::nullopt );
        const enchantment_definition_data &source = *entry.definition;
        enchantment native;
        native.id = id;
        native.item_instance = source.item_instance;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.name = source.name.native();
        native.description = source.description.native();
        native.active_conditions.first =
            *io::string_to_enum_optional < enchantment::has > ( source.has );
        native.active_conditions.second =
            *io::string_to_enum_optional < enchantment::condition > ( source.condition );
        if( !source.condition_handler.empty() ) {
            const std::string owner = this->owner;
            const std::string enchantment_name = source.id;
            const std::string handler = source.condition_handler;
            native.dialog_condition = [owner, enchantment_name, handler,
                                       load_character_inputs = source.load_character_inputs](
            const const_dialogue & dialogue ) {
                return invoke_enchantment_condition_handler(
                           owner, enchantment_name, "activation", std::string_view(),
                           handler, dialogue, load_character_inputs ).value_or( false );
            };
        }
        if( !source.emitter.empty() ) {
            native.emitter = emit_id( source.emitter );
        }
        for( const auto &[effect, intensity] : source.effects ) {
            native.ench_effects.emplace(
                efftype_id( effect ), static_cast < int >( intensity ) );
        }
        for( const auto &[gain, lose] : source.modified_bodyparts ) {
            enchantment::bodypart_changes change;
            change.gain = bodypart_str_id( gain );
            change.lose = bodypart_str_id( lose );
            change.was_loaded = true;
            native.modified_bodyparts.push_back( change );
        }
        for( const std::string &mutation : source.mutations ) {
            native.mutations.emplace_back( mutation );
        }
        for( const enchantment_modifier_definition_data &modifier : source.modifiers ) {
            using numeric_callback = std::function<double( const const_dialogue & )>;
            const auto callback = [&]( const std::string & handler,
            const char *operation ) -> numeric_callback {
                if( handler.empty() )
            {
                return {};
            }
            return [owner = this->owner, enchantment = source.id, scope = modifier.kind + operation,
                    target = modifier.target, part = modifier.part, handler,
                    load_skills = modifier.load_skills, load_spell_levels = modifier.load_spell_levels,
                    load_character_inputs = source.load_character_inputs]( const const_dialogue & dialogue )
            {
                return invoke_enchantment_number_handler( owner, enchantment, scope, target, part,
                    handler, dialogue, load_skills, load_spell_levels, load_character_inputs ).value_or( 0.0 );
                };
            };
            numeric_callback add = callback( modifier.add_handler, ":add" );
            numeric_callback multiply = callback( modifier.multiply_handler, ":multiply" );
            const auto native_value = [&]( const std::optional<double> number,
            const numeric_callback & evaluate ) -> std::optional<dbl_or_var> {
                if( source.item_instance && number && *number == 0.0 )
                {
                    return std::nullopt;
                }
                if( source.native_modifier_order && evaluate )
                {
                    dbl_or_var value;
                    value.min.val = runtime_dbl_provider{
                        [evaluate, number]( const const_dialogue & dialogue )
                        {
                            return number.value_or( 0.0 ) + evaluate( dialogue );
                        }
                    };
                    return value;
                }
                return number ? std::make_optional( dbl_or_var( *number ) ) : std::nullopt;
            };
            std::optional<dbl_or_var> native_add = native_value( modifier.add, add );
            std::optional<dbl_or_var> native_multiply = native_value( modifier.multiply, multiply );
            const auto bind_values = [&]( auto & add_map, auto & multiply_map, const auto & key ) {
                if( native_add ) {
                    add_map.emplace( key, std::move( *native_add ) );
                }
                if( native_multiply ) {
                    multiply_map.emplace( key, std::move( *native_multiply ) );
                }
            };
            if( modifier.kind == "value" ) {
                const enchant_vals::mod key =
                    *io::string_to_enum_optional<enchant_vals::mod>( modifier.target );
                bind_values( native.values_add, native.values_multiply, key );
            } else if( modifier.kind == "skill" ) {
                bind_values( native.skill_values_add, native.skill_values_multiply, skill_id( modifier.target ) );
            } else if( modifier.kind == "custom" ) {
                bind_values( native.custom_values_add, native.custom_values_multiply, modifier.target );
            } else if( modifier.kind == "encumbrance" ) {
                bind_values( native.encumbrance_values_add, native.encumbrance_values_multiply,
                             bodypart_str_id( modifier.target ) );
            } else if( modifier.kind == "max_hp" ) {
                bind_values( native.max_hp_values_add, native.max_hp_values_multiply,
                             bodypart_str_id( modifier.target ) );
            } else if( modifier.kind == "limb_score" ) {
                native.limb_score_mods.push_back( {
                    limb_score_id( modifier.target ),
                    modifier.part.empty() ? bodypart_str_id::NULL_ID() : bodypart_str_id( modifier.part ),
                    native_add.value_or( dbl_or_var( 0.0 ) ),
                    native_multiply.value_or( dbl_or_var( 0.0 ) )
                } );
            } else if( modifier.kind == "melee_damage" ) {
                bind_values( native.damage_values_add, native.damage_values_multiply,
                             damage_type_id( modifier.target ) );
            } else if( modifier.kind == "incoming_damage" ) {
                bind_values( native.armor_values_add, native.armor_values_multiply,
                             damage_type_id( modifier.target ) );
            } else if( modifier.kind == "post_armor_damage" ) {
                bind_values( native.extra_damage_add, native.extra_damage_multiply,
                             damage_type_id( modifier.target ) );
            }
            if( !source.native_modifier_order && ( add || multiply ) ) {
                native.platform_modifiers.push_back( {
                    modifier.kind, modifier.target, modifier.part, std::move( add ), std::move( multiply )
                } );
            }
        }

        const auto make_fake_spell = []( const enchantment_fake_spell_definition_data & source ) {
            fake_spell result( spell_id( source.spell ), source.self );
            if( source.max_level ) {
                result.max_level = static_cast < int >( *source.max_level );
            }
            result.level = static_cast < int >( source.level );
            result.trigger_once_in = static_cast < int >( source.trigger_once_in );
            result.trigger_message = source.trigger_message.native();
            result.npc_trigger_message = source.npc_trigger_message.native();
            return result;
        };
        for( const enchantment_fake_spell_definition_data &spell : source.hit_you_effects ) {
            native.hit_you_effect.push_back( make_fake_spell( spell ) );
        }
        for( const enchantment_fake_spell_definition_data &spell : source.hit_me_effects ) {
            native.hit_me_effect.push_back( make_fake_spell( spell ) );
        }
        for( const auto &[turns, spell] : source.intermittent_effects ) {
            native.add_activation(
                time_duration::from_turns( turns ), make_fake_spell( spell ) );
        }
        for( const enchantment_vision_definition_data &vision : source.visions ) {
            enchantment::special_vision value;
            value.range = dbl_or_var( vision.distance );
            value.precise = vision.precise;
            value.ignores_aiming_cone = vision.ignores_aiming_cone;
            const std::string owner = this->owner;
            const std::string enchantment_name = source.id;
            if( vision.condition_handler.empty() ) {
                value.condition = []( const const_dialogue & ) {
                    return true;
                };
            } else {
                const std::string handler = vision.condition_handler;
                value.condition = [owner, enchantment_name, handler, target_inputs = vision.target_inputs,
                                   load_character_inputs = source.load_character_inputs](
                const const_dialogue & dialogue ) {
                    return invoke_enchantment_condition_handler(
                               owner, enchantment_name, "vision", std::string_view(),
                               handler, dialogue, load_character_inputs, target_inputs ).value_or( false );
                };
            }
            if( !vision.distance_handler.empty() ) {
                const std::string handler = vision.distance_handler;
                value.platform_range = [owner, enchantment_name, handler,
                                        load_character_inputs = source.load_character_inputs](
                const const_dialogue & dialogue ) {
                    return std::max( 0.0, invoke_enchantment_number_handler(
                                         owner, enchantment_name, "vision_range",
                                         std::string_view(), std::string_view(), handler,
                                         dialogue, std::nullopt, std::nullopt, load_character_inputs ).value_or( 0.0 ) );
                };
            }
            for( const enchantment_vision_description_definition_data &description :
                 vision.descriptions ) {
                enchantment::special_vision_descriptions result;
                result.id = description.id;
                result.color = color_from_string(
                                   description.color, report_color_error::no );
                result.symbol = description.symbol;
                result.text = description.text.raw;
                result.description = description.text.native();
                if( description.condition_handler.empty() ) {
                    result.condition = []( const const_dialogue & ) {
                        return true;
                    };
                } else {
                    const std::string handler = description.condition_handler;
                    const std::string description_id = description.id;
                    result.condition = [owner, enchantment_name, handler, description_id,
                                        target_inputs = description.target_inputs ? description.target_inputs : vision.target_inputs,
                                        load_character_inputs = source.load_character_inputs](
                    const const_dialogue & dialogue ) {
                        return invoke_enchantment_condition_handler(
                                   owner, enchantment_name, "vision_description",
                                   description_id, handler, dialogue, load_character_inputs, target_inputs ).value_or( false );
                    };
                }
                value.special_vision_descriptions_vector.push_back( std::move( result ) );
            }
            native.special_vision_vector.push_back( std::move( value ) );
        }
        detail::enchantment_registry().restore( native );
    }
    if( !this->enchantments.empty() ) {
        detail::enchantment_registry().finalize();
    }
}

void character_content_transaction::impl::apply_bionic()
{
    for( const bionic_registration &entry : this->bionics ) {
        const bionic_id id( entry.definition->id );
        this->bionic_undo.emplace_back(
            id, id.is_valid() ? std::optional < bionic_data > ( id.obj() ) : std::nullopt );
        const bionic_definition_data &source = *entry.definition;
        bionic_data native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.name = source.name.native();
        native.description = source.description.native();
        if( source.cant_remove_reason ) {
            native.cant_remove_reason = source.cant_remove_reason->native();
        }
        native.power_activate = units::from_millijoule(
                                    source.activation_energy_millijoules );
        native.power_deactivate = units::from_millijoule(
                                      source.deactivation_energy_millijoules );
        native.power_over_time = units::from_millijoule(
                                     source.over_time_energy_millijoules );
        native.power_trigger = units::from_millijoule(
                                   source.trigger_energy_millijoules );
        native.capacity = units::from_millijoule(
                              source.capacity_energy_millijoules );
        native.charge_time = time_duration::from_turns( source.charge_time_turns );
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

        if( source.activation_spell ) {
            native.spell_on_activate = cata::make_value < fake_spell > (
                                           make_fake_spell( *source.activation_spell ) );
        }
        if( !source.power_gen_emission.empty() ) {
            native.power_gen_emission = emit_id( source.power_gen_emission );
        }
        native.fake_weapon = itype_id( source.fake_weapon );
        native.upgraded_bionic = bionic_id( source.upgraded_bionic );
        native.required_bionic = bionic_id( source.required_bionic );
        native.installation_requirement = requirement_id( source.installation_requirement );
        for( const std::string &material : source.fuel_options ) {
            native.fuel_opts.emplace_back( material );
        }
        for( const std::string &enchantment : source.enchantments ) {
            native.enchantments.emplace_back( enchantment );
        }
        for( const std::string &style : source.martial_arts ) {
            native.ma_styles.emplace_back( style );
        }
        for( const std::string &proficiency : source.proficiencies ) {
            native.proficiencies.emplace_back( proficiency );
        }
        for( const std::string &item : source.passive_pseudo_items ) {
            native.passive_pseudo_items.emplace_back( item );
        }
        for( const std::string &item : source.toggled_pseudo_items ) {
            native.toggled_pseudo_items.emplace_back( item );
        }
        for( const std::string &trait : source.canceled_mutations ) {
            native.canceled_mutations.emplace_back( trait );
        }
        for( const std::string &bionic : source.included_bionics ) {
            native.included_bionics.emplace_back( bionic );
        }
        for( const std::string &bionic : source.auto_deactivated_bionics ) {
            native.autodeactivated_bionics.emplace_back( bionic );
        }
        for( const std::string &flag : source.flags ) {
            native.flags.insert( json_character_flag( flag ) );
        }
        for( const std::string &flag : source.active_flags ) {
            native.active_flags.insert( json_character_flag( flag ) );
        }
        for( const std::string &flag : source.inactive_flags ) {
            native.inactive_flags.insert( json_character_flag( flag ) );
        }
        for( const auto &[bodypart, amount] : source.environment_protection ) {
            native.env_protec.emplace(
                bodypart_str_id( bodypart ), static_cast < std::size_t >( amount ) );
        }
        for( const bionic_protection_definition_data &protection : source.protection ) {
            native.protec[bodypart_str_id( protection.bodypart )].set_resist(
                damage_type_id( protection.damage_type ),
                static_cast < float >( protection.amount ) );
        }
        for( const auto &[bodypart, slots] : source.occupied_bodyparts ) {
            native.occupied_bodyparts.emplace(
                bodypart_str_id( bodypart ), static_cast < std::size_t >( slots ) );
        }
        for( const auto &[bodypart, amount] : source.encumbrance ) {
            native.encumbrance.emplace(
                bodypart_str_id( bodypart ), static_cast < int >( amount ) );
        }
        for( const std::string &flag : source.installable_weapon_flags ) {
            native.installable_weapon_flags.emplace( flag );
        }
        for( const std::string &bodypart : source.replaced_bodyparts ) {
            native.replaced_bodyparts.emplace( bodypart );
        }
        for( const std::string &trait : source.mutation_conflicts ) {
            native.mutation_conflicts.emplace( trait );
        }
        for( const std::string &trait : source.give_mutation_on_removal ) {
            native.give_mut_on_removal.emplace( trait );
        }
        for( const auto &[spell, level] : source.learned_spells ) {
            native.learned_spells.emplace( spell_id( spell ), static_cast < int >( level ) );
        }
        for( const std::string &bionic : source.available_upgrades ) {
            native.available_upgrades.emplace( bionic );
        }
        native.fuel_efficiency = static_cast < float >( source.fuel_efficiency );
        native.passive_fuel_efficiency = static_cast < float >( source.passive_fuel_efficiency );
        if( source.coverage_power_gen_penalty ) {
            native.coverage_power_gen_penalty = static_cast < float >(
                                                    *source.coverage_power_gen_penalty );
        }
        native.social_mods.lie = static_cast < int >( source.social_lie );
        native.social_mods.persuade = static_cast < int >( source.social_persuade );
        native.social_mods.intimidate = static_cast < int >( source.social_intimidate );
        native.dupes_allowed = source.dupes_allowed;
        native.activated_on_install = source.activated_on_install;
        native.included = source.included;
        native.activate_remove_cbm = source.activate_remove_cbm;
        native.is_remote_fueled = source.is_remote_fueled;
        native.exothermic_power_gen = source.exothermic_power_gen;
        native.activated_close_ui = source.activated_close_ui || source.activate_remove_cbm;
        native.deactivated_close_ui = source.deactivated_close_ui;
        native.activated = native.has_flag( json_flag_BIONIC_TOGGLED ) ||
                           native.has_flag( json_flag_BIONIC_REMOVABLE ) ||
                           native.has_flag( json_flag_BIONIC_GUN ) ||
                           native.power_activate > 0_kJ ||
                           native.spell_on_activate ||
                           native.charge_time > 0_turns;
        detail::bionic_registry().restore( native );
    }
    if( !this->bionics.empty() ) {
        detail::bionic_registry().finalize();
        detail::refresh_bionic_registry_cache();
    }
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
