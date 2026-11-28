#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::apply_ammunition_effects()
{
    auto *pimpl_ = this;
    for( const ammo_effect_registration &entry : pimpl_->ammo_effects ) {
        const ammo_effect_str_id id( entry.definition->id );
        pimpl_->ammo_effect_undo.emplace_back(
            id, id.is_valid() ? std::optional<ammo_effect>( id.obj() ) : std::nullopt );
        const ammo_effect_definition_data &source = *entry.definition;
        ammo_effect native;
        native.id = id;
        native.src.emplace_back( id, mod_id( pimpl_->owner ) );
        native.was_loaded = true;
        native.trigger_chance = static_cast<int>( source.trigger_chance );
        for( const ammo_field_definition_data &field : source.field_bursts ) {
            aoe_field_effect value;
            value.field_type = field_type_str_id( field.field );
            value.intensity_min = static_cast<int>( field.intensity_min );
            value.intensity_max = static_cast<int>( field.intensity_max );
            value.radius = static_cast<int>( field.radius );
            value.radius_z = static_cast<int>( field.height );
            value.chance = static_cast<int>( field.chance );
            value.size = static_cast<int>( field.footprint );
            value.check_passable = field.passable_only;
            native.aoe_field_types.push_back( value );
        }
        for( const ammo_field_definition_data &field : source.trails ) {
            trail_field_effect value;
            value.field_type = field_type_str_id( field.field );
            value.intensity_min = static_cast<int>( field.intensity_min );
            value.intensity_max = static_cast<int>( field.intensity_max );
            value.chance = static_cast<int>( field.chance );
            native.trail_field_types.push_back( value );
        }
        for( const ammo_character_effect_definition_data &effect : source.on_hit_effects ) {
            on_hit_effect value;
            value.effect = efftype_id( effect.effect );
            value.duration = time_duration::from_turns(
                                 static_cast<int>( effect.duration_turns ) );
            value.intensity = static_cast<int>( effect.intensity_min );
            value.need_touch_skin = effect.touch_skin;
            native.on_hit_effects.push_back( value );
        }
        for( const ammo_character_effect_definition_data &effect : source.area_effects ) {
            aoe_effect value;
            value.effect = efftype_id( effect.effect );
            value.duration = time_duration::from_turns(
                                 static_cast<int>( effect.duration_turns ) );
            value.intensity_min = static_cast<int>( effect.intensity_min );
            value.intensity_max = static_cast<int>( effect.intensity_max );
            value.chance = static_cast<int>( effect.chance );
            value.radius = static_cast<int>( effect.radius );
            value.hits_amount = { static_cast<int>( effect.hits_min ),
                                  static_cast<int>( effect.hits_max )
                                };
            value.all_bp = effect.all_body_parts;
            native.aoe_effects.push_back( std::move( value ) );
        }
        if( source.has_explosion ) {
            native.aoe_explosion_data.power = static_cast<float>( source.explosion_power );
            native.aoe_explosion_data.distance_factor =
                static_cast<float>( source.explosion_distance_factor );
            native.aoe_explosion_data.max_noise = static_cast<int>( source.explosion_max_noise );
            native.aoe_explosion_data.fire = source.explosion_fire;
            native.aoe_explosion_data.light_effect = explosion_light_str_id( source.explosion_light );
            if( source.has_shrapnel ) {
                native.aoe_explosion_data.shrapnel = shrapnel_data(
                        static_cast<int>( source.casing_mass ),
                        static_cast<float>( source.fragment_mass ),
                        static_cast<int>( source.fragment_recovery ),
                        itype_id( source.fragment_drop ) );
            }
        }
        native.do_flashbang = source.flashbang;
        native.do_emp_blast = source.emp;
        native.foamcrete_build = source.foamcrete;
        native.always_cast_spell = source.cast_spells_on_miss;
        for( const ammo_spell_definition_data &spell_source : source.spells ) {
            fake_spell spell( spell_id( spell_source.spell ), spell_source.self );
            spell.level = static_cast<int>( spell_source.level );
            native.spell_data.push_back( std::move( spell ) );
        }
        get_all_ammo_effects().insert( native );
    }
    if( !pimpl_->ammo_effects.empty() ) {
        get_all_ammo_effects().finalize();
    }
}

void items_content_transaction::impl::apply_metadata()
{
    auto *pimpl_ = this;
    for( const scent_type_registration &entry : pimpl_->scent_types ) {
        const scenttype_id id( entry.definition->id );
        pimpl_->scent_type_undo.emplace_back(
            id, id.is_valid() ? std::optional<scent_type>( id.obj() ) : std::nullopt );
        scent_type native;
        native.id = id;
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( pimpl_->owner ) );
        for( const std::string &species : entry.definition->receptive_species ) {
            native.receptive_species.insert( species_id( species ) );
        }
        detail::scent_type_registry().restore( native );
    }
    for( const butchery_requirement_registration &entry : pimpl_->butchery_requirement_entries ) {
        const string_id<butchery_requirements> id( entry.definition->id );
        pimpl_->butchery_requirements_undo.emplace_back(
            id, id.is_valid() ? std::optional<butchery_requirements>( id.obj() ) : std::nullopt );
        butchery_requirements native;
        native.id = id;
        native.src.emplace_back( id, mod_id( pimpl_->owner ) );
        native.was_loaded = true;
        for( const auto &requirement : entry.definition->entries ) {
            native.requirements[static_cast<float>( requirement.speed )]
            [*platform_creature_size( requirement.size )]
            [*platform_butcher_type( requirement.butcher )] =
                requirement_id( requirement.requirement );
        }
        detail::butchery_requirements_registry().restore( native );
    }
    for( const item_action_registration &entry : pimpl_->item_actions ) {
        const item_action_definition_data &source = *entry.definition;
        const item_action *previous = detail::item_action_registry_find( source.id );
        pimpl_->item_action_undo.emplace_back(
            source.id, previous == nullptr ? std::optional<item_action>() :
            std::optional<item_action>( *previous ) );
        item_action native;
        native.id = source.id;
        native.name = source.name.native();
        detail::item_action_registry_set( native );
    }
}

void items_content_transaction::impl::apply_item_groups()
{
    auto *pimpl_ = this;
    for( const item_group_registration &entry : pimpl_->item_groups ) {
        const item_group_id id( entry.definition->id );
        auto previous = item_controller->m_template_groups.find( id );
        const item_group_definition_data &source = *entry.definition;
        const Item_group::Type kind = source.kind == "collection" ?
                                      Item_group::G_COLLECTION : Item_group::G_DISTRIBUTION;
        std::unique_ptr<Item_group> replacement;
        Item_spawn_data *native = nullptr;
        if( entry.operation == definition_operation::extend ) {
            native = previous == item_controller->m_template_groups.end() ?
                     nullptr : previous->second.get();
            const std::optional<bool> existing_is_collection =
                native == nullptr ? std::nullopt : native->is_collection_group();
            if( !existing_is_collection ||
                *existing_is_collection != ( kind == Item_group::G_COLLECTION ) ) {
                throw std::runtime_error( "cannot extend missing or mismatched item group '" +
                                          source.id + "'" );
            }
            pimpl_->item_group_extension_undo.emplace_back( id, native->entry_count() );
        } else {
            std::unique_ptr<Item_spawn_data> snapshot;
            if( previous != item_controller->m_template_groups.end() ) {
                snapshot = std::move( previous->second );
            }
            pimpl_->item_group_undo.emplace_back( id, std::move( snapshot ) );
            replacement = std::make_unique<Item_group>(
                              kind, 100, static_cast<int>( source.with_ammo ),
                              static_cast<int>( source.with_magazine ),
                              "Lua-first item group " + source.id );
            if( source.container ) {
                replacement->container_item = itype_id( *source.container );
            }
            replacement->container_item_variant = source.container_variant;
            replacement->on_overflow = source.overflow;
            replacement->sealed = source.sealed;
            native = replacement.get();
        }
        const auto load_reference = []( const item_group_reference & reference,
        const Item_spawn_data & parent, const std::string & context ) {
            auto result = std::make_unique<Single_item_creator>(
                              reference.id, reference.group ? Single_item_creator::S_ITEM_GROUP :
                              Single_item_creator::S_ITEM, 100, context );
            result->inherit_ammo_mag_chances( parent.group_ammo_chance(),
                                              parent.group_magazine_chance() );
            return result;
        };
        const auto load_contents = [&load_reference]( const std::vector<item_group_reference> &contents,
        const Item_spawn_data & parent ) -> std::unique_ptr<Item_spawn_data> {
            const std::string context = "contents of " + parent.context();
            if( contents.size() == 1 )
            {
                return load_reference( contents.front(), parent, context );
            }
            auto result = std::make_unique<Item_group>( Item_group::G_COLLECTION, 100,
                parent.group_ammo_chance(), parent.group_magazine_chance(), context );
            for( const item_group_reference &child : contents )
            {
                if( child.group ) {
                    result->add_group_entry( item_group_id( child.id ), 100 );
                } else {
                    result->add_item_entry( itype_id( child.id ), 100 );
                }
            }
            return result;
        };
        const auto append_entries = [&]( const auto & self, Item_spawn_data & parent,
        const std::vector<item_group_entry_definition_data> &entries ) -> void {
for( const item_group_entry_definition_data &source_entry : entries )
        {
            if( source_entry.subgroup ) {
                    auto subgroup = std::make_unique<Item_group>(
                        *source_entry.subgroup, static_cast<int>( source_entry.probability ),
                        parent.group_ammo_chance(), parent.group_magazine_chance(),
                        parent.context(), source_entry.event );
                    self( self, *subgroup, source_entry.children );
                    parent.add_entry( std::move( subgroup ) );
                    continue;
                }
                const Single_item_creator::Type entry_type = source_entry.group ?
                    Single_item_creator::S_ITEM_GROUP : Single_item_creator::S_ITEM;
                // The native finalizer applies blacklists and migrations after all Mods
                // have loaded. Replacing or skipping here would change the spawn pool.
                auto native_entry = std::make_unique<Single_item_creator>(
                                        source_entry.id, entry_type,
                                        static_cast<int>( source_entry.probability ),
                                        "Lua-first item-group entry " + source.id, source_entry.event );
                native_entry->active = source_entry.active;
                if( source_entry.artifact ) {
                    native_entry->artifact = cata::make_value<Item_spawn_data::relic_generator>(
                                                 *source_entry.artifact );
                }
                if( !source_entry.components.empty() ) {
                    auto &components = native_entry->components_items.emplace();
                    components.reserve( source_entry.components.size() );
                    for( const std::string &component : source_entry.components ) {
                        components.emplace_back( component );
                    }
                }
                if( source_entry.count_specified || source_entry.variant_specified ||
                    !source_entry.variant.empty() ||
                    source_entry.charges_specified || source_entry.container || source_entry.ammo ||
                    source_entry.sealed || source_entry.damage || source_entry.dirt ||
                    source_entry.variables || !source_entry.flags.empty() || !source_entry.contents.empty() ) {
                    native_entry->modifier.emplace();
                    native_entry->modifier->count = {
                        static_cast<int>( source_entry.count_min ),
                        static_cast<int>( source_entry.count_max )
                    };
                    native_entry->modifier->variant = source_entry.variant;
                    native_entry->modifier->charges = {
                        static_cast<int>( source_entry.charges_min ),
                        static_cast<int>( source_entry.charges_max )
                    };
                    if( source_entry.damage ) {
                        native_entry->modifier->damage = {
                            source_entry.damage->first *itype::damage_scale,
                            source_entry.damage->second *itype::damage_scale
                        };
                    }
                    if( source_entry.dirt ) {
                        native_entry->modifier->dirt = *source_entry.dirt;
                    }
                    if( !source_entry.contents.empty() ) {
                        native_entry->modifier->contents = load_contents( source_entry.contents, parent );
                    }
                    if( source_entry.container ) {
                        native_entry->modifier->container = load_reference( *source_entry.container, parent,
                            "container of " + parent.context() );
                    }
                    if( source_entry.ammo ) {
                        native_entry->modifier->ammo = load_reference( *source_entry.ammo, parent,
                            "ammo of " + parent.context() );
                    }
                    if( source_entry.sealed ) {
                        native_entry->modifier->sealed = *source_entry.sealed;
                    }
                    for( const std::string &flag : source_entry.flags ) {
                        native_entry->modifier->custom_flags.emplace_back( flag );
                    }
                    if( source_entry.variables ) {
                        native_entry->modifier->item_vars.insert( source_entry.variables->begin(),
                                source_entry.variables->end() );
                    }
                }
                if( source_entry.wrapper ) {
                    native_entry->container_item = itype_id( *source_entry.wrapper );
                    native_entry->container_item_variant = source_entry.wrapper_variant;
                }
                parent.add_entry( std::move( native_entry ) );
            }
        };
        append_entries( append_entries, *native, source.entries );
        if( replacement ) {
            item_controller->m_template_groups[id] = std::move( replacement );
        }
    }
}

void items_content_transaction::impl::apply_requirements()
{
    auto *pimpl_ = this;
    pimpl_->requirement_changes = !pimpl_->requirements.empty();
    for( const requirement_registration &entry : pimpl_->requirements ) {
        const requirement_id id( entry.definition->id );
        const auto previous = requirement_data::registry().find( id );
        pimpl_->requirement_undo.emplace_back(
            id, previous == requirement_data::registry().end() ?
            std::optional<requirement_data>() : std::optional<requirement_data>( previous->second ) );
        const requirement_definition_data &source = *entry.definition;
        requirement_source_layer native = native_requirement_layer( source, pimpl_->owner );
        native.definition.id_ = id;
        native.definition.name_ = source.name.native();
        requirement_data::register_requirement_layer( std::move( native ) );
    }
}

void items_content_transaction::impl::apply_recipe_groups()
{
    auto *pimpl_ = this;
    for( const recipe_group_registration &entry : pimpl_->recipe_groups ) {
        pimpl_->recipe_group_undo.emplace_back(
            entry.definition->id, detail::recipe_group_get( entry.definition->id ) );
        detail::recipe_group_native_definition native;
        native.id = entry.definition->id;
        native.building_type = entry.definition->building_type;
        native.sources.emplace_back( native.id, mod_id( pimpl_->owner ) );
        for( const recipe_group_recipe_data &recipe_entry : entry.definition->recipes ) {
            detail::recipe_group_recipe_definition native_recipe;
            native_recipe.id = recipe_entry.id;
            native_recipe.description = recipe_entry.description.native();
            for( const recipe_group_terrain_data &terrain : recipe_entry.terrains ) {
                detail::recipe_group_terrain_definition native_terrain;
                native_terrain.overmap_terrain = terrain.overmap_terrain;
                native_terrain.match_type = terrain.match_type;
                native_terrain.parameters = terrain.parameters;
                native_recipe.overmap_terrains.push_back( std::move( native_terrain ) );
            }
            native.recipes.push_back( std::move( native_recipe ) );
        }
        detail::recipe_group_set( native );
    }
}

void items_content_transaction::impl::apply_recipes()
{
    auto *pimpl_ = this;
    const DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    const auto owner_order = loader.source_load_order( pimpl_->owner );
    for( recipe_registration &entry : pimpl_->recipes ) {
        const bool targets_uncraft = entry.definition->uncraft;
        const recipe_id id( targets_uncraft ? recipe_id( entry.definition->result ) :
                            recipe_id( entry.definition->id ) );
        auto &native_dict = targets_uncraft ? recipe_dict.uncraft : recipe_dict.recipes;
        auto &undo_list = targets_uncraft ? pimpl_->uncraft_undo : pimpl_->recipe_undo;
        const auto previous = native_dict.find( id );
        // Lua transactions follow JSON loading. A retirement must keep the normal Mod precedence.
        entry.shadowed_by_later_source = entry.definition->obsolete &&
                                         entry.operation == definition_operation::upsert &&
                                         previous != native_dict.end() && !previous->second.src.empty() &&
                                         loader.source_load_order( previous->second.src.back().second.str() ) > owner_order;
        if( entry.shadowed_by_later_source ) {
            continue;
        }
        undo_list.emplace_back(
            id, previous == native_dict.end() ? std::optional<recipe>() :
            std::optional<recipe>( previous->second ) );
        recipe native;
        native.id = id;
        if( entry.definition->obsolete ) {
            native.result_ = itype_id( entry.definition->result );
            native.obsolete = true;
            native.was_loaded = true;
            native.src.emplace_back( id, mod_id( pimpl_->owner ) );
            native_dict[id] = std::move( native );
            continue;
        }
        native.difficulty = static_cast<int>( entry.definition->difficulty );
        native.skill_used = entry.definition->skill.empty() ? skill_id::NULL_ID() :
                            skill_id( entry.definition->skill );
        for( const auto &[skill, level] : entry.definition->required_skills ) {
            native.required_skills[skill_id( skill )] = static_cast<int>( level );
        }
        if( entry.definition->nested_category ) {
            native.name_ = entry.definition->name.native();
            native.description = entry.definition->description.empty() ? translation() :
                                 entry.definition->description.native();
            native.category = crafting_category_id( entry.definition->category );
            native.subcategory = entry.definition->subcategory;
            native.exertion = static_cast<float>( entry.definition->activity_level );
            native.never_learn = true;
            for( const auto &member : entry.definition->nested_recipes ) {
                native.nested_category_data.emplace( member.first );
            }
            native.was_loaded = true;
            native.src.emplace_back( id, mod_id( pimpl_->owner ) );
            recipe_dict.recipes[id] = std::move( native );
            continue;
        }
        if( !entry.definition->result.empty() ) {
            native.result_ = itype_id( entry.definition->result );
        }
        native.name_ = entry.definition->name.native();
        native.description = entry.definition->description.native();
        native.flags = entry.definition->flags;
        if( entry.definition->result_charges ) {
            native.charges = static_cast<int>( *entry.definition->result_charges );
        }
        native.result_mult = static_cast<int>( entry.definition->result_multiplier );
        native.time = entry.definition->time_moves;
        if( !entry.definition->category.empty() ) {
            native.category = crafting_category_id( entry.definition->category );
        }
        native.subcategory = entry.definition->subcategory;
        native.autolearn = entry.definition->autolearn;
        native.never_learn = entry.definition->never_learn;
        for( const auto &[skill, level] : entry.definition->autolearn_skills ) {
            native.autolearn_requirements.emplace( skill_id( skill ), level );
        }
        native.reversible = entry.definition->reversible;
        native.uncraft_time = entry.definition->disassembly_moves;
        native.variant_ = entry.definition->variant;
        native.contained = entry.definition->contained;
        native.sealed = entry.definition->sealed;
        if( !entry.definition->container.empty() ) {
            native.container = itype_id( entry.definition->container );
        }
        native.container_variant = entry.definition->container_variant;
        native.batch_info = entry.definition->batching;
        for( const auto &[byproduct, count] : entry.definition->byproducts ) {
            native.byproducts.emplace( itype_id( byproduct ), count );
        }
        if( !entry.definition->byproduct_group.empty() ) {
            native.byproduct_group = item_group_id( entry.definition->byproduct_group );
        }
        for( const std::string &flag : entry.definition->removed_result_flags ) {
            native.flags_to_delete.emplace( flag );
        }
        native.morale_modifier = { entry.definition->morale_bonus, entry.definition->morale_duration };
        native.practice_data = entry.definition->practice;
        native.character_resources = entry.definition->character_resources;
        native.character_requirements_ = entry.definition->required_stats;
        for( const auto &[skill, level] : entry.definition->disassembly_learning ) {
            native.learn_by_disassembly[skill_id( skill )] = static_cast<int>( level );
        }
        native.exertion = static_cast<float>( entry.definition->activity_level );
        native.was_loaded = true;
        native.src.emplace_back( id, mod_id( pimpl_->owner ) );
        native.lua_platform_mod = pimpl_->owner;
        native.lua_platform_result_handler = entry.definition->result_handler;
        native.lua_platform_scripted_output = entry.definition->scripted_output;
        for( const recipe_proficiency_data &source : entry.definition->proficiencies ) {
            native.proficiencies.push_back( make_recipe_proficiency( source ) );
        }
        for( const auto &[book, properties] : entry.definition->books ) {
            native.booksets.emplace( itype_id( book ), book_recipe_data{
                properties.level,
                properties.name.empty() ? std::nullopt : std::make_optional( properties.name.native() ),
                properties.hidden
            } );
        }
        const requirement_id inline_id = recipe_root_requirement_id( id, *entry.definition );
        const auto stage_requirements = [&]( const requirement_id & req_id,
        requirement_data inline_requirements ) {
            const auto old_requirements = requirement_data::registry().find( req_id );
            pimpl_->recipe_requirement_undo.emplace_back(
                req_id, old_requirements == requirement_data::registry().end() ?
                std::nullopt : std::make_optional( old_requirements->second ) );
            inline_requirements.id_ = req_id;
            requirement_data::register_requirement_layer( {
                std::move( inline_requirements ), std::nullopt, pimpl_->owner, !targets_uncraft
            } );
            pimpl_->requirement_changes = true;
        };
        const auto assign_requirement_sets = []( auto & destination,
        const recipe_requirement_sets & source ) {
            for( const auto &[requirement, multiplier] : source ) {
                destination.emplace_back( requirement_id( requirement ), static_cast<int>( multiplier ) );
            }
        };
        stage_requirements( inline_id, make_recipe_requirements(
                                entry.definition->tools, entry.definition->qualities, entry.definition->components ) );
        native.reqs_internal.emplace_back( inline_id, 1 );
        assign_requirement_sets( native.reqs_external, entry.definition->external_requirements );
        for( const recipe_step_definition_data &source : entry.definition->steps ) {
            const requirement_id step_id( inline_id.str() + "_step_" +
                                          std::to_string( native.steps_.size() ) );
            stage_requirements( step_id, make_recipe_requirements( source.tools, source.qualities ) );
            recipe_step &step = native.steps_.emplace_back();
            step.name = source.name.native();
            step.time = source.moves;
            step.exertion = static_cast<float>( source.activity );
            step.attention = source.attention;
            step.max_time = source.max_time;
            step.grace_period = source.grace_period;
            step.unattend_message = source.unattended_message.native();
            step.batch_info = source.batching;
            step.reqs_internal.emplace_back( step_id, 1 );
            assign_requirement_sets( step.reqs_external, source.requirements );
            for( const recipe_proficiency_data &proficiency : source.proficiencies ) {
                step.proficiencies.push_back( make_recipe_proficiency( proficiency ) );
            }
        }
        if( const auto &blueprint = entry.definition->blueprint ) {
            native.blueprint = update_mapgen_id( blueprint->update );
            native.bp_name = blueprint->name.native();
            for( const std::string &resource : blueprint->resources ) {
                native.bp_resources.emplace_back( resource );
            }
            native.bp_provides = blueprint->provides;
            native.bp_provides.emplace_back( native.result_.str(), 1 );
            native.bp_requires = blueprint->requires_tokens;
            native.bp_excludes.emplace_back( native.result_.str(), 1 );
            native.bp_excludes.insert( native.bp_excludes.end(), blueprint->excludes.begin(),
                                       blueprint->excludes.end() );
            for( const auto &[parameter, labels] : blueprint->parameter_labels ) {
                auto &translations = native.bp_parameter_names[parameter];
                for( const auto &[value, label] : labels ) {
                    translations.emplace( value, label.native() );
                }
            }
            native.check_blueprint_needs = blueprint->check_needs;
            native.bp_autocalc = blueprint->check_needs && !blueprint->needs;
            if( native.bp_parameter_names.empty() ) {
                native.bp_build_reqs = cata::make_value<parameterized_build_reqs>();
                build_reqs &requirements = native.bp_build_reqs->reqs_by_parameters.emplace().first->second;
                if( const auto &needs = blueprint->needs ) {
                    requirements.time = needs->time;
                    for( const auto &[skill, level] : needs->skills ) {
                        requirements.skills.emplace( skill_id( skill ), level );
                    }
                    if( !needs->tools.empty() || !needs->qualities.empty() || !needs->components.empty() ) {
                        const requirement_id needs_id( "inline_blueprint_recipe_" + id.str() );
                        stage_requirements( needs_id, make_recipe_requirements( needs->tools, needs->qualities,
                                needs->components ) );
                        requirements.raw_reqs.emplace( needs_id, 1 );
                    }
                }
            }
        }
        native_dict[id] = std::move( native );
    }
    for( const plant_lifecycle_registration &entry : pimpl_->plant_lifecycles ) {
        // Plant lifecycle definitions are consumed by the Lua
        // lookup path and deliberately have no native registry.
        static_cast<void>( entry );
    }
}

bool items_content_transaction::apply_phase( const items_content_apply_phase phase,
        std::string & error )
{
    if( pimpl_->applied ) {
        error = "items content transaction for '" + pimpl_->owner + "' was already applied";
        return false;
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        error = "items content transaction for '" + pimpl_->owner + "' is no longer building";
        return false;
    }
    if( static_cast<int>( phase ) != pimpl_->applied_phase_count ) {
        error = "items content phases must be applied in declaration order";
        return false;
    }
    try {
        switch( phase ) {
            case items_content_apply_phase::foundations:
                pimpl_->apply_foundations();
                break;
            case items_content_apply_phase::materials:
                pimpl_->apply_materials();
                break;
            case items_content_apply_phase::catalogs:
                pimpl_->apply_catalogs();
                break;
            case items_content_apply_phase::ammunition_effects:
                pimpl_->apply_ammunition_effects();
                break;
            case items_content_apply_phase::metadata:
                pimpl_->apply_metadata();
                break;
            case items_content_apply_phase::item_groups:
                pimpl_->apply_item_groups();
                break;
            case items_content_apply_phase::requirements:
                pimpl_->apply_requirements();
                break;
            case items_content_apply_phase::recipe_groups:
                pimpl_->apply_recipe_groups();
                break;
            case items_content_apply_phase::definitions:
                pimpl_->apply_definitions();
                break;
            case items_content_apply_phase::recipes:
                pimpl_->apply_recipes();
                break;
        }
        ++pimpl_->applied_phase_count;
        pimpl_->next_apply_phase = pimpl_->applied_phase_count == 10 ?
                                   items_content_apply_phase::recipes :
                                   static_cast<items_content_apply_phase>( pimpl_->applied_phase_count );
        if( pimpl_->applied_phase_count == 10 ) {
            pimpl_->applied = true;
        }
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback_phase( static_cast<items_content_rollback_phase>( static_cast<int>( phase ) ) );
        rollback_all();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_items.h"

namespace cata::lua_platform
{

bool items_content_transaction::apply_phase( items_content_apply_phase, std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
