#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void creatures_content_transaction::impl::apply_foundations()
{
    for( const monster_flag_registration &entry : this->monster_flags ) {
        const mon_flag_str_id id( entry.definition->id );
        this->monster_flag_undo.emplace_back(
            id, id.is_valid() ? std::optional<mon_flag>( id.obj() ) : std::nullopt );
        mon_flag native;
        native.id = id;
        native.was_loaded = true;
        detail::monster_flag_registry().restore( native );
    }
    if( !this->monster_flags.empty() ) {
        detail::monster_flag_registry().finalize();
    }

    for( const species_registration &entry : this->species ) {
        const species_id id( entry.definition->id );
        this->species_undo.emplace_back(
            id, id.is_valid() ? std::optional<species_type>( id.obj() ) : std::nullopt );
        const species_definition_data &source = *entry.definition;
        species_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.description = source.description.native();
        native.footsteps = source.footsteps.native();
        native.bleeds = field_type_str_id( source.bleeds );
        for( const std::string &flag : source.flags ) {
            native.flags.insert( mon_flag_str_id( flag ) );
        }
        for( const std::string &trigger : source.anger ) {
            native.anger.set( io::string_to_enum<mon_trigger>( trigger ) );
        }
        for( const std::string &trigger : source.fear ) {
            native.fear.set( io::string_to_enum<mon_trigger>( trigger ) );
        }
        for( const std::string &trigger : source.placate ) {
            native.placate.set( io::string_to_enum<mon_trigger>( trigger ) );
        }
        detail::species_registry().restore( native );
    }
    if( !this->species.empty() ) {
        detail::species_registry().finalize();
    }

    for( const emission_registration &entry : this->emissions ) {
        const std::string &id = entry.definition->id;
        const emit *const previous = detail::emission_registry_find( id );
        this->emission_undo.emplace_back(
            id, previous == nullptr ? std::optional<emit>() :
            std::optional<emit>( *previous ) );
        const emission_definition_data &source = *entry.definition;
        emit native;
        native.id_ = emit_id( id );
        native.native_profile_ = emit::native_profile{
            field_type_str_id( source.field ),
            static_cast<int>( source.intensity ),
            static_cast<int>( source.quantity ),
            static_cast<int>( source.chance )
        };
        detail::emission_registry_set( native );
    }

    for( const monster_faction_registration &entry : this->monster_factions ) {
        const mfaction_str_id id( entry.definition->id );
        this->monster_faction_undo.emplace_back(
            id, id.is_valid() ? std::optional<monfaction>( id.obj() ) : std::nullopt );
        const monster_faction_definition_data &source = *entry.definition;
        monfaction native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.base_faction = mfaction_str_id( source.base );
        for( const auto &[target, attitude] : source.attitudes ) {
            const mfaction_str_id target_id( target );
            if( attitude == "by_mood" ) {
                native._att_by_mood.insert( target_id );
            } else if( attitude == "neutral" ) {
                native._att_neutral.insert( target_id );
            } else if( attitude == "friendly" ) {
                native._att_friendly.insert( target_id );
            } else {
                native._att_hate.insert( target_id );
            }
        }
        native.rebuild_attitude_map();
        detail::monster_faction_registry().restore( native );
    }
    if( !this->monster_factions.empty() ) {
        monfactions::finalize();
    }

    for( const mutation_type_registration &entry : this->mutation_types ) {
        const std::string &id = entry.definition->id;
        this->mutation_type_undo.emplace_back(
            id, detail::mutation_type_registry_contains( id ) );
        detail::mutation_type_registry_set( id );
    }

    for( const connect_group_registration &entry : this->connect_groups ) {
        const std::string &id = entry.definition->id;
        const connect_group *const previous = detail::connect_group_registry_find( id );
        this->connect_group_undo.emplace_back(
            id, previous == nullptr ? std::optional<connect_group>() :
            std::optional<connect_group>( *previous ) );
        connect_group native;
        native.id = connect_group_id( id );
        native.index = 0;
        detail::connect_group_registry_set( native );
    }

    for( const mutation_category_registration &entry : this->mutation_categories ) {
        const std::string &id = entry.definition->id;
        const mutation_category_trait *const previous =
            detail::mutation_category_registry_find( id );
        this->mutation_category_undo.emplace_back(
            id, previous == nullptr ? std::optional<mutation_category_trait>() :
            std::optional<mutation_category_trait>( *previous ) );
        const mutation_category_definition_data &source = *entry.definition;
        mutation_category_trait native;
        native.id = mutation_category_id( id );
        native.raw_name = source.name.native();
        native.raw_mutagen_message = source.mutagen_message.native();
        native.raw_memorial_message = source.memorial_message;
        native.threshold_mut = trait_id( source.threshold_mutation );
        native.vitamin = vitamin_id( source.vitamin );
        native.threshold_min = static_cast<int>( source.threshold_minimum );
        native.base_removal_chance = static_cast<int>( source.base_removal_chance );
        native.base_removal_cost_mul = static_cast<float>(
                                           source.base_removal_cost_multiplier );
        native.wip = source.work_in_progress;
        native.skip_test = source.skip_consistency_test;
        detail::mutation_category_registry_set( native );
    }
    this->next_apply_phase = creatures_content_apply_phase::mutation;
}

void creatures_content_transaction::impl::apply_behavior()
{

    for( const behavior_registration &entry : this->behaviors ) {
        const string_id<behavior::node_t> id( entry.definition->id );
        this->behavior_undo.emplace_back(
            id, id.is_valid() ? std::optional<behavior::node_t>( id.obj() ) : std::nullopt );
        const behavior_definition_data &source = *entry.definition;
        behavior::node_t native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        if( !source.strategy.empty() ) {
            native.set_strategy( behavior::strategy_map.at( source.strategy ) );
        }
        if( !source.goal.empty() ) {
            native.set_goal( source.goal );
        }
        for( const std::string &child : source.children ) {
            native.add_child_id( child );
        }
        for( const behavior_condition_definition_data &condition : source.conditions ) {
            if( condition.native ) {
                native.add_predicate( behavior::predicate_map.at( condition.policy ),
                                      condition.argument, condition.inverted );
            } else {
                const std::string owner = this->owner;
                const std::string behavior_id = source.id;
                const std::string handler_id = condition.policy;
                native.add_predicate(
                    [owner, behavior_id, handler_id]( const behavior::oracle_t *oracle,
                const std::string_view argument ) {
                    const Creature *subject = oracle == nullptr ? nullptr : oracle->get_subject();
                    const std::optional<bool> result = invoke_behavior_condition_handler(
                                                           owner, behavior_id, handler_id, subject, argument );
                    return result.value_or( false ) ? behavior::status_t::running :
                           behavior::status_t::failure;
                }, condition.argument, condition.inverted );
            }
        }
        if( source.score ) {
            const behavior_score_definition_data &score = *source.score;
            if( score.native ) {
                native.set_score_function( behavior::score_predicate_map.at( score.policy ),
                                           score.argument );
            } else {
                const std::string owner = this->owner;
                const std::string behavior_id = source.id;
                const std::string handler_id = score.policy;
                native.set_score_function(
                    [owner, behavior_id, handler_id]( const behavior::oracle_t *oracle,
                const std::string_view argument ) {
                    const Creature *subject = oracle == nullptr ? nullptr : oracle->get_subject();
                    return static_cast<float>( invoke_behavior_score_handler(
                                                   owner, behavior_id, handler_id, subject, argument ).value_or( 0.0 ) );
                }, score.argument );
            }
        }
        detail::behavior_registry().restore( native );
    }
    if( !this->behaviors.empty() ) {
        behavior::finalize();
    }
    this->next_apply_phase = creatures_content_apply_phase::effect_type;
}

void creatures_content_transaction::impl::apply_effect_type()
{

    for( const effect_type_registration &entry : this->effect_types ) {
        const effect_type_definition_data &source = *entry.definition;
        const effect_type *const previous = detail::effect_type_registry_find( source.id );
        this->effect_type_undo.emplace_back(
            source.id, previous == nullptr ? std::optional<effect_type>() :
            std::optional<effect_type>( *previous ) );
        effect_type native;
        native.id = efftype_id( source.id );
        native.src.emplace_back( native.id, mod_id( this->owner ) );
        for( const authored_text &value : source.names ) {
            native.name.push_back( value.native() );
        }
        if( native.name.empty() ) {
            native.name.emplace_back();
        }
        if( !source.speed_name.empty() ) {
            native.speed_mod_name = source.speed_name.native();
        }
        for( const authored_text &value : source.descriptions ) {
            native.desc.push_back( value.native() );
        }
        if( native.desc.empty() ) {
            native.desc.emplace_back();
        }
        if( source.reduced_descriptions.empty() ) {
            native.reduced_desc = native.desc;
        } else {
            for( const authored_text &value : source.reduced_descriptions ) {
                native.reduced_desc.push_back( value.native() );
            }
        }
        native.remove_message = source.remove_message.empty() ? translation() :
                                source.remove_message.native();
        if( source.apply_messages.empty() ) {
            native.apply_msgs.emplace_back( source.apply_message.native(),
                                            effect_message_ratings.at( source.rating ) );
        } else {
            for( const auto &[text, rating] : source.apply_messages ) {
                native.apply_msgs.emplace_back( text.native(), rating );
            }
        }
        for( const auto &[text, rating] : source.decay_messages ) {
            native.decay_msgs.emplace_back( text.native(), rating );
        }
        for( const auto &[text, weight] : source.miss_messages ) {
            native.miss_msgs.emplace_back( text.native(), weight );
        }
        native.death_msg = source.death_message.empty() ? to_translation( "You died." ) :
                           source.death_message.native();
        if( !source.death_event.empty() ) {
            native.death_event = io::string_to_enum_optional<event_type>( source.death_event );
        }
        native.kill_chance = source.death_chances;
        native.red_kill_chance = source.resisted_death_chances;
        native.monster_only_death_roll = source.monster_only_death_roll;
        native.vitamin_data = source.vitamin_modifiers;
        native.limb_score_data = source.limb_score_modifiers;
        native.effect_dur_scaling = source.duration_modifiers;
        native.harmful_cough = source.harmful_cough;
        for( const auto &[key, value] : source.modifiers ) {
            native.mod_data[key.first][native.get_effect_modifier_key( key.second, 0 )] =
            { value.base, value.per_intensity };
            native.mod_data[key.first][native.get_effect_modifier_key( key.second, 1 )] =
            { value.resisted_base, value.resisted_per_intensity };
        }
        native.apply_memorial_log = source.apply_memorial_log;
        native.remove_memorial_log = source.remove_memorial_log;
        native.blood_analysis_description = source.blood_analysis_description.empty() ?
                                            translation() : source.blood_analysis_description.native();
        native.max_intensity = static_cast<int>( source.maximum_intensity );
        native.max_effective_intensity = static_cast<int>( source.maximum_effective_intensity );
        native.max_duration = time_duration::from_turns(
                                  static_cast<int>( source.maximum_duration_turns ) );
        native.int_dur_factor = time_duration::from_turns(
                                    static_cast<int>( source.intensity_duration_turns ) );
        native.dur_add_perc = static_cast<int>( source.duration_add_percent );
        native.int_add_val = static_cast<int>( source.intensity_add_value );
        native.int_decay_step = static_cast<int>( source.intensity_decay_step );
        native.int_decay_tick = static_cast<int>( source.intensity_decay_tick );
        native.int_decay_remove = source.intensity_decay_removes;
        native.main_parts_only = source.main_parts_only;
        native.pain_sizing = source.pain_sizing;
        native.hurt_sizing = source.hurt_sizing;
        native.pkill_addict_reduces = source.painkiller_addiction_reduces;
        native.update_movement_impairment();
        native.show_in_info = source.show_in_info;
        native.show_intensity = source.show_intensity;
        native.part_descs = source.part_descriptions;
        for( const std::string &id : source.flags ) {
            native.flags.emplace( id );
        }
        for( const std::string &id : source.immune_character_flags ) {
            native.immune_flags.insert( json_character_flag( id ) );
        }
        for( const std::string &id : source.immune_bodypart_flags ) {
            native.immune_bp_flags.insert( json_character_flag( id ) );
        }
        for( const std::string &id : source.resist_traits ) {
            native.resist_traits.emplace_back( id );
        }
        for( const auto &resistance : source.resist_effects ) {
            native.resist_effects.emplace_back( resistance.id );
        }
        for( const auto &removal : source.removes_effects ) {
            native.removes_effects.emplace_back( removal.id );
        }
        for( const auto &blocked : source.blocks_effects ) {
            native.blocks_effects.emplace_back( blocked.id );
        }
        for( const std::string &id : source.enchantments ) {
            native.enchantments.emplace_back( id );
        }
        detail::effect_type_registry_set( native );
    }
    this->next_apply_phase = creatures_content_apply_phase::sub_body_part;
}

void creatures_content_transaction::impl::apply_sub_body_part()
{
    static const std::map<std::string, side> platform_body_sides = {
        { "left", side::LEFT }, { "right", side::RIGHT }, { "both", side::BOTH }
    };
    for( const sub_body_part_registration &entry : this->sub_body_parts ) {
        const sub_bodypart_str_id id( entry.definition->id );
        this->sub_body_part_undo.emplace_back(
            id, id.is_valid() ? std::optional<sub_body_part_type>( id.obj() ) :
            std::nullopt );
        const sub_body_part_definition_data &source = *entry.definition;
        sub_body_part_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.opposite = sub_bodypart_str_id( source.opposite );
        native.was_loaded = true;
        native.name = source.name.native();
        native.name_multiple = source.plural_name.native();
        native.part_side = platform_body_sides.at( source.side );
        native.parent = bodypart_str_id( source.parent );
        native.secondary = source.secondary;
        native.max_coverage = static_cast<int>( source.maximum_coverage );
        if( source.locations_under ) {
            for( const std::string &location : *source.locations_under ) {
                native.locations_under.emplace_back( location );
            }
        } else {
            native.locations_under.push_back( id );
        }
        if( !source.similar_body_part.empty() ) {
            native.similar_bodypart = sub_bodypart_str_id( source.similar_body_part );
        }
        for( const auto &[damage_id, amount] : source.unarmed_damage ) {
            native.unarmed_damage.add_damage( damage_type_id( damage_id ),
                                              static_cast<float>( amount ) );
        }
        detail::sub_body_part_registry().restore( native ).finalize();
    }
    if( !this->sub_body_parts.empty() ) {
        detail::refresh_sub_body_part_similarity_cache();
    }
    this->next_apply_phase = creatures_content_apply_phase::wound_type;
}

void creatures_content_transaction::impl::apply_wound_type()
{
    for( const wound_type_registration &entry : this->wound_types ) {
        const wound_type_id id( entry.definition->id );
        this->wound_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<wound_type>( id.obj() ) : std::nullopt );
        const wound_type_definition_data &source = *entry.definition;
        wound_type native;
        native.id = id;
        native.was_loaded = true;
        native.name_ = native_counted_name( source.name, source.plural_name );
        native.description_ = source.description.native();
        native.pain_ = { static_cast<int>( source.pain_min ),
                         static_cast<int>( source.pain_max )
                       };
        native.healing_time_ = {
            time_duration::from_turns( static_cast<int>( source.healing_min_turns ) ),
            time_duration::from_turns( static_cast<int>( source.healing_max_turns ) )
        };
        native.damage_required = { static_cast<int>( source.damage_min ),
                                   static_cast<int>( source.damage_max )
                                 };
        native.weight = static_cast<int>( source.weight );
        native.limit = static_cast<unsigned int>( source.per_part_limit );
        if( !source.required_body_part_flag.empty() ) {
            native.whitelist_bp_with_flag = json_character_flag(
                                                source.required_body_part_flag );
        }
        if( !source.forbidden_body_part_flag.empty() ) {
            native.blacklist_bp_with_flag = json_character_flag(
                                                source.forbidden_body_part_flag );
        }
        for( const std::string &damage_id : source.damage_types ) {
            native.damage_types.emplace_back( damage_id );
        }
        for( const wound_limb_score_definition_data &score : source.limb_scores ) {
            native.limb_scores.push_back( { limb_score_id( score.id ),
                                            static_cast<float>( score.penalty ) } );
        }
        for( const wound_progression_definition_data &progression : source.progressions ) {
            native.wound_progression.push_back( {
                wound_type_id( progression.id ), static_cast<int>( progression.chance )
            } );
        }
        for( const std::string &kind : source.required_body_part_types ) {
            native.whitelist_body_part_types.push_back( io::string_to_enum<bp_type>( kind ) );
        }
        for( const std::string &kind : source.forbidden_body_part_types ) {
            native.blacklist_body_part_types.push_back( io::string_to_enum<bp_type>( kind ) );
        }
        detail::wound_type_registry().restore( native ).finalize();
    }
    if( !this->wound_types.empty() ) {
        detail::refresh_body_part_wound_cache();
    }
    this->next_apply_phase = creatures_content_apply_phase::body_part;
}

void creatures_content_transaction::impl::apply_body_part()
{

    static const std::map<std::string, side> platform_body_sides = {
        { "left", side::LEFT }, { "right", side::RIGHT }, { "both", side::BOTH }
    };
    static const std::map<std::string, bp_type> platform_body_part_types = {
        { "head", bp_type::head }, { "torso", bp_type::torso },
        { "sensor", bp_type::sensor }, { "mouth", bp_type::mouth },
        { "arm", bp_type::arm }, { "hand", bp_type::hand },
        { "leg", bp_type::leg }, { "foot", bp_type::foot },
        { "wing", bp_type::wing }, { "tail", bp_type::tail },
        { "other", bp_type::other }
    };
    for( const body_part_registration &entry : this->body_parts ) {
        const bodypart_str_id id( entry.definition->id );
        this->body_part_undo.emplace_back(
            id, id.is_valid() ? std::optional<body_part_type>( id.obj() ) :
            std::nullopt );
        const body_part_definition_data &source = *entry.definition;
        body_part_type native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native.set_legacy_body_part( source.legacy_id );
        native.name = source.name.native();
        native.name_multiple = source.plural_name.native();
        native.accusative = source.accusative.native();
        native.accusative_multiple = source.plural_accusative.native();
        native.name_as_heading = source.heading.native();
        native.name_as_heading_multiple = source.plural_heading.native();
        native.encumb_text = source.encumbrance_text.native();
        native.hp_bar_ui_text = source.hp_bar_text.native();
        native.main_part = bodypart_str_id( source.main_part );
        native.connected_to = bodypart_str_id( source.connected_to );
        native.opposite_part = bodypart_str_id( source.opposite );
        native.part_side = platform_body_sides.at( source.side );
        native.hit_size = static_cast<float>( source.hit_size );
        native.hit_difficulty = static_cast<float>( source.hit_difficulty );
        native.base_hp = static_cast<int>( source.base_health );
        native.drench_max = static_cast<int>( source.drench_capacity );
        native.is_limb = source.limb;
        native.is_vital = source.vital;
        native.smash_message = source.smash_message.native();
        native.hp_mods = source.health_scaling;
        native.heal_bonus = source.heal_bonus;
        native.mend_rate = static_cast<float>( source.mend_rate );
        native.drench_increment = source.drench_increment;
        native.drying_rate = static_cast<float>( source.drying_rate );
        native.wet_morale = source.wet_morale;
        native.ugliness = source.ugliness;
        native.ugliness_mandatory = source.ugliness_mandatory;
        native.env_protection = source.environmental_protection;
        native.fire_warmth_bonus = units::from_celsius_delta( source.fire_warmth_c );
        native.temp_min = units::from_celsius_delta( source.minimum_temperature_c );
        native.temp_max = units::from_celsius_delta( source.maximum_temperature_c );
        native.smash_efficiency = static_cast<float>( source.smash_efficiency );
        native.pain_mod = static_cast<float>( source.pain_multiplier );
        native.hot_morale_mod = static_cast<float>( source.hot_morale );
        native.cold_morale_mod = static_cast<float>( source.cold_morale );
        native.feels_discomfort = source.feels_discomfort;
        native.squeamish_penalty = source.squeamish_penalty;
        native.bionic_slots_ = source.bionic_slots;
        native.encumbrance_threshold = source.encumbrance_threshold;
        native.encumbrance_limit = source.encumbrance_limit;
        native.health_limit = source.health_limit;
        native.technique_enc_limit = source.technique_encumbrance_limit;
        native.bmi_encumbrance_threshold = source.bmi_encumbrance_threshold;
        native.bmi_encumbrance_scalar = static_cast<float>( source.bmi_encumbrance_scalar );
        native.power_efficiency = source.power_efficiency;
        native.encumbrance_per_weight = source.encumbrance_per_weight;
        native.techniques = source.techniques;
        native.effects_on_hit = source.hit_effects;
        if( !source.similar_body_part.empty() ) {
            native.similar_bodypart = bodypart_str_id( source.similar_body_part );
        }
        native.windage_effect = source.winded_effect.empty() ?
                                efftype_id::NULL_ID() : efftype_id( source.winded_effect );
        native.no_power_effect = source.no_power_effect.empty() ?
                                 efftype_id::NULL_ID() : efftype_id( source.no_power_effect );
        for( const std::string &flag : source.conditional_flags ) {
            native.conditional_flags.insert( json_character_flag( flag ) );
        }
        for( const std::string &sub_part : source.sub_parts ) {
            native.sub_parts.emplace_back( sub_part );
        }
        float highest_weight = -1.0f;
        for( const auto &[kind, weight] : source.limb_types ) {
            const bp_type type = platform_body_part_types.at( kind );
            const float native_weight = static_cast<float>( weight );
            native.limbtypes[type] = native_weight;
            if( native_weight > highest_weight ) {
                highest_weight = native_weight;
                native._primary_limb_type = type;
            }
        }
        for( const auto &[damage_id, amount] : source.armor ) {
            native.armor.set_resist( damage_type_id( damage_id ),
                                     static_cast<float>( amount ) );
        }
        for( const damage_unit &damage : source.unarmed_damage ) {
            native.damage.add_damage( damage.type, damage.amount, damage.res_pen );
        }
        for( const std::string &flag : source.flags ) {
            native.flags.insert( json_character_flag( flag ) );
        }
        for( const auto &[score_id, score] : source.limb_scores ) {
            native.limb_scores[limb_score_id( score_id )] = {
                static_cast<float>( score.score ), static_cast<float>( score.maximum )
            };
        }
        for( const body_part_quality_definition_data &quality : source.qualities ) {
            native.qualities.push_back( {
                quality_id( quality.id ), static_cast<int>( quality.level ),
                static_cast<float>( quality.disable_fraction )
            } );
        }
        body_part_type &installed = detail::body_part_registry().restore( native );
        // The core null body part is installed before the game damage types.
        if( !damage_type::get_all().empty() ) {
            installed.finalize();
        }
    }
    if( !this->body_parts.empty() ) {
        detail::refresh_body_part_similarity_cache();
    }
    this->next_apply_phase = creatures_content_apply_phase::anatomy;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
