#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void apply_item_core_fields( const item_registration &entry, itype &native )
{
    const item_definition_data &definition = *entry.definition;
    itype *const native_ptr = &native;
    if( definition.has_name ) {
        native_ptr->name = definition.translated_name ? definition.translated_name->native() :
                           no_translation( definition.name );
        if( definition.translated_name ) {
            native_ptr->name.make_plural();
        }
    }
    if( definition.has_description ) {
        native_ptr->description = definition.translated_description ?
                                  definition.translated_description->native() : no_translation( definition.description );
    }
    if( definition.has_symbol ) {
        native_ptr->sym = definition.symbol;
    }
    if( definition.has_mass ) {
        native_ptr->weight = definition.mass_milligrams ?
                             units::from_milligram<std::int64_t>( *definition.mass_milligrams ) :
                             units::from_gram<std::int64_t>( definition.mass_grams );
    }
    if( definition.has_volume ) {
        native_ptr->volume = units::from_milliliter<std::int64_t>( definition.volume_ml );
    }
    if( definition.longest_side ) {
        native_ptr->longest_side = *definition.longest_side;
    }
    if( definition.has_price ) {
        native_ptr->price = units::from_cent<std::int64_t>( definition.price_cents );
    }
    if( definition.has_price_postapoc ) {
        native_ptr->price_post = units::from_cent<std::int64_t>( definition.price_postapoc_cents );
    }
    if( definition.has_color ) {
        native_ptr->color = color_from_string( definition.color, report_color_error::no );
    }
    if( definition.has_category ) {
        native_ptr->category_force = item_category_id( definition.category );
    }
    if( definition.stackable ) {
        native_ptr->stackable_ = *definition.stackable;
    }
    if( definition.stack_size ) {
        native_ptr->stack_size = static_cast<int>( *definition.stack_size );
    }
    if( definition.light ) {
        native_ptr->light_emission = static_cast<unsigned>( *definition.light );
    }
    if( definition.max_worn ) {
        native_ptr->max_worn = static_cast<int>( *definition.max_worn );
    }
    if( definition.insulation ) {
        native_ptr->insulation_factor = static_cast<float>( *definition.insulation );
    }
    if( definition.phase ) {
        native_ptr->phase = *definition.phase;
    }
    if( definition.display_type ) {
        native_ptr->display_type = *definition.display_type;
    } else if( definition.copy_from.empty() && native_ptr->phase == phase_id::LIQUID &&
               native_ptr->volume > 0_ml && get_option<bool>( "SMART_DEFAULT_DISPLAY_TYPE" ) ) {
        native_ptr->display_type = item_display_type::BY_VOLUME;
    }
    if( definition.fall_damage_reduction ) {
        native_ptr->fall_damage_reduction = *definition.fall_damage_reduction;
    }
    if( definition.repair_like ) {
        native_ptr->repairs_like = *definition.repair_like;
    }
    if( definition.source_monster ) {
        native_ptr->source_monster = *definition.source_monster;
    }
    if( definition.field_emissions ) {
        native_ptr->emits.clear();
        for( const std::string &emission : *definition.field_emissions ) {
            native_ptr->emits.emplace( emission );
        }
    }
    if( definition.repair_materials ) {
        native_ptr->repairs_with.clear();
        for( const std::string &material : *definition.repair_materials ) {
            native_ptr->repairs_with.emplace( material );
        }
    }
    if( definition.expand_snippets ) {
        native_ptr->expand_snippets = *definition.expand_snippets;
    }
    native_ptr->set_degradation_multiplier( 1.0f );
    if( definition.has_looks_like ) {
        // Tileset fallback keys can name sprites without registered item types.
        native_ptr->looks_like = itype_id( definition.looks_like );
    }
    if( definition.ascii_picture ) {
        native_ptr->picture_id = ascii_art_id( *definition.ascii_picture );
    }
    if( definition.snippet_category ) {
        native_ptr->snippet_category = *definition.snippet_category;
    }
    if( definition.melee_to_hit ) {
        native_ptr->m_to_hit = static_cast<int>( *definition.melee_to_hit );
        native_ptr->using_legacy_to_hit = false;
    }
    apply_item_adjustment( native_ptr->weight, definition.measurements.mass );
    apply_item_adjustment( native_ptr->volume, definition.measurements.volume );
    apply_item_adjustment( native_ptr->longest_side, definition.measurements.length );
    apply_item_adjustment( native_ptr->price, definition.measurements.price );
    apply_item_adjustment( native_ptr->price_post, definition.measurements.postapoc_price );
    if( definition.measurements.accuracy ) {
        native_ptr->m_to_hit = apply_item_adjustment( native_ptr->m_to_hit,
            *definition.measurements.accuracy );
    }
    if( definition.mounted_charge || definition.clear_mounted_charge ) {
        native_ptr->mounted_charge = definition.mounted_charge;
    }
    for( const auto &[fault, weight] : definition.faults ) {
        native_ptr->faults.add( fault, weight );
    }
    native_ptr->fault_groups.insert( native_ptr->fault_groups.end(), definition.fault_groups.begin(),
                                     definition.fault_groups.end() );
    if( definition.electronic_size_kb ) {
        native_ptr->ememory_size = units::from_kilobytes(
                                       static_cast<units::ememory::value_type>( *definition.electronic_size_kb ) );
    }
    if( definition.throwing_damage ) {
        native_ptr->thrown_damage = *definition.throwing_damage;
    }
    if( definition.throwing_recovery_chance ) {
        native_ptr->thrown_recovery_chance = *definition.throwing_recovery_chance;
    }
    if( definition.replace_throw_correction ) {
        native_ptr->throw_correction = definition.throw_correction;
    }
    if( definition.minimum_skills ) {
        native_ptr->min_skills = *definition.minimum_skills;
    }
    if( definition.conditional_names ) {
        native_ptr->conditional_names.clear();
        native_ptr->conditional_names.reserve( definition.conditional_names->size() );
        for( const auto &rule : *definition.conditional_names ) {
            translation label = rule.name.native();
            label.make_plural();
            native_ptr->conditional_names.push_back( {
                rule.kind, rule.key, rule.value, std::move( label )
            } );
        }
    }
    if( definition.variant_kind ) {
        native_ptr->variant_kind = *definition.variant_kind;
    }
    if( definition.variants ) {
        native_ptr->variants.clear();
        for( const auto &variant : *definition.variants ) {
            itype_variant_data value;
            value.id = variant.id;
            value.alt_name = variant.name.native();
            value.alt_name.make_plural();
            value.alt_description = variant.description.native();
            value.alt_sym = variant.symbol;
            if( variant.color ) {
                value.alt_color = color_from_string( *variant.color, report_color_error::no );
            }
            value.art = ascii_art_id( variant.ascii_picture );
            value.weight = static_cast<int>( variant.weight );
            value.append = variant.append;
            value.expand_snippets = variant.expand_snippets;
            native_ptr->variants.push_back( std::move( value ) );
        }
    }
    if( definition.default_container ) {
        native_ptr->default_container = itype_id( *definition.default_container );
        native_ptr->default_container_variant.reset();
    }
    native_ptr->was_loaded = true;
    native_ptr->src.clear();
    native_ptr->src.emplace_back( id, mod_id( pimpl_->owner ) );
    if( !definition.materials.empty() ) {
        native_ptr->materials.clear();
        native_ptr->mat_portion_total = 0;
        for( const material_part &material : definition.materials ) {
            native_ptr->materials[material_id( material.id )] += static_cast<int>( material.portions );
            native_ptr->mat_portion_total += static_cast<int>( material.portions );
        }
        native_ptr->default_mat = native_ptr->materials.begin()->first;
    }
    if( native_ptr->materials.empty() ) {
        native_ptr->default_mat = material_id::NULL_ID();
    }
    if( definition.replace_qualities ) {
        native_ptr->qualities.clear();
    }
    for( const quality_level &quality : definition.qualities ) {
        native_ptr->qualities[quality_id( quality.id )] = {
            static_cast<int>( quality.level ), quality.speed
        };
    }
    if( definition.charged_qualities ) {
        native_ptr->charged_qualities.clear();
        for( const quality_level &quality : *definition.charged_qualities ) {
            native_ptr->charged_qualities.emplace( quality_id( quality.id ),
                                                   itype::item_quality{ static_cast<int>( quality.level ), quality.speed } );
        }
    }
    for( const auto &[quality, offset] : definition.quality_adjustments ) {
        const auto existing_quality = native_ptr->qualities.find( quality );
        if( existing_quality == native_ptr->qualities.end() ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' cannot adjust missing quality '" + quality.str() + "'" );
        }
        int &level = existing_quality->second.level;
        level = item_option_int( static_cast<std::int64_t>( level ) + offset,
                                 "adjusted quality level" );
    }
    if( definition.removed_qualities ) {
        for( const std::string &quality : *definition.removed_qualities ) {
            if( native_ptr->qualities.erase( quality_id( quality ) ) == 0 ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' cannot remove missing quality '" + quality + "'" );
            }
        }
    }
    if( definition.techniques ) {
        native_ptr->techniques.clear();
        for( const std::string &id : *definition.techniques ) {
            native_ptr->techniques.emplace( id );
        }
    }
    if( definition.removed_techniques ) {
        for( const std::string &technique : *definition.removed_techniques ) {
            if( native_ptr->techniques.erase( matec_id( technique ) ) == 0 ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' cannot remove missing technique '" + technique + "'" );
            }
        }
    }
    if( definition.weapon_categories ) {
        native_ptr->weapon_category.clear();
        for( const std::string &id : *definition.weapon_categories ) {
            native_ptr->weapon_category.emplace( id );
        }
    }
    if( definition.clear_flags ) {
        native_ptr->item_tags.clear();
    }
    for( const std::string &flag : definition.flags ) {
        native_ptr->item_tags.insert( flag_id( flag ) );
    }
    if( definition.has_tool && !native_ptr->tool ) {
        native_ptr->tool = cata::make_value<islot_tool>();
        native_ptr->tool->was_loaded = true;
    }
    if( definition.tool ) {
        const auto &tool = *definition.tool;
        if( tool.ammo_types ) {
            native_ptr->tool->ammo_id.clear();
            for( const std::string &ammo : *tool.ammo_types ) {
                native_ptr->tool->ammo_id.insert( ammotype( ammo ) );
            }
        }
        for( const auto &setting : item_definition_data::tool_data::charge_settings ) {
            if( const auto &charge = tool.*setting.authored ) {
                ( *native_ptr->tool ).*setting.native = *charge;
            }
        }
        if( tool.power_draw ) {
            native_ptr->tool->power_draw = *tool.power_draw;
        }
        if( tool.subtype ) {
            native_ptr->tool->subtype = *tool.subtype;
        }
        if( tool.revert_message ) {
            native_ptr->tool->revert_msg = tool.revert_message->native();
        }
    }
    if( definition.replace_pockets ) {
        native_ptr->pockets.clear();
    }
    for( const auto &pocket : definition.pockets ) {
        native_ptr->pockets.push_back( pocket.native );
    }
    if( definition.has_armor && !native_ptr->armor ) {
        native_ptr->armor = cata::make_value<islot_armor>();
        native_ptr->armor->was_loaded = true;
    }
    if( definition.armor ) {
        if( definition.armor->warmth ) {
            native_ptr->armor->warmth = static_cast<int>( *definition.armor->warmth );
        }
        if( definition.armor->max_worn ) {
            native_ptr->max_worn = static_cast<int>( *definition.armor->max_worn );
        }
    }
    for( const auto &portion : definition.armor_portions ) {
        armor_portion_data data;
        data.covers = body_part_set();
        for( const std::string &part : portion.covers ) {
            data.covers->set( bodypart_str_id( part ) );
        }
        for( const std::string &part : portion.sub_parts ) {
            data.sub_coverage.insert( sub_bodypart_str_id( part ) );
        }
        data.encumber = static_cast<int>( portion.encumbrance );
        data.coverage = static_cast<int>( portion.coverage );
        data.cover_melee = data.coverage;
        data.cover_ranged = data.coverage;
        data.avg_thickness = static_cast<float>( portion.material_thickness );
        data.env_resist = static_cast<int>( portion.environmental_protection );
        for( const std::string &material : portion.materials ) {
            data.materials.emplace_back( material_id( material ), 100, 0.0f );
        }
        native_ptr->armor->sub_data.push_back( std::move( data ) );
    }
    if( !definition.ammo_pocket.empty() ) {
        pocket_data pocket( pocket_type::MAGAZINE );
        pocket.was_loaded = true;
        for( const auto &[ammo, capacity] : definition.ammo_pocket ) {
            pocket.ammo_restriction.emplace( ammotype( ammo ), static_cast<int>( capacity ) );
        }
        native_ptr->pockets.push_back( std::move( pocket ) );
    }
    for( const std::string &name : definition.passive_enchantments ) {
        const enchantment_id id( name );
        if( !id.is_valid() ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references unknown passive enchantment '" + name + "'" );
        }
        if( !native_ptr->relic_data ) {
            native_ptr->relic_data = cata::make_value<relic>();
            // Fresh authored relics use the same activation cost as relic::load.
            native_ptr->relic_data->moves = 100;
            native_ptr->relic_data->was_loaded = true;
        }
        // Match relic::finalize, including anonymous passives stored on each item.
        if( id->item_instance ) {
            native_ptr->relic_data->add_passive_effect( enchant_cache::from_item_definition( id.obj() ) );
        } else {
            native_ptr->relic_data->add_passive_effect( id.obj() );
        }
    }
    if( definition.ammunition ) {
        const item_definition_data::ammunition_data &ammo = *definition.ammunition;
        if( !native_ptr->ammo ) {
            native_ptr->ammo = cata::make_value<islot_ammo>();
        }
        native_ptr->ammo->type = ammotype( ammo.type );
        if( ammo.count ) {
            native_ptr->ammo->def_charges = static_cast<int>( *ammo.count );
        }
        if( ammo.stack_size ) {
            native_ptr->ammo->stack_size = static_cast<int>( *ammo.stack_size );
        }
        if( ammo.damage ) {
            native_ptr->ammo->damage = *ammo.damage;
        }
        if( ammo.dispersion ) {
            native_ptr->ammo->dispersion = *ammo.dispersion;
        }
        if( ammo.loudness ) {
            native_ptr->ammo->loudness = *ammo.loudness;
        }
        if( ammo.recovery_chance ) {
            native_ptr->ammo->recovery_chance = *ammo.recovery_chance;
        }
        native_ptr->ammo->was_loaded = true;
    }
    if( entry.definition->comestible ) {
        const item_definition_data::comestible_data &source =
            *entry.definition->comestible;
        native_ptr->book.reset();
        native_ptr->comestible = cata::make_value<islot_comestible>();
        native_ptr->comestible->was_loaded = true;
        native_ptr->comestible->comesttype = source.type;
        native_ptr->comestible->def_charges = static_cast<int>( source.charges );
        native_ptr->comestible->stack_size = static_cast<int>( source.stack_size );
        native_ptr->comestible->quench = static_cast<int>( source.quench );
        native_ptr->comestible->healthy = static_cast<int>( source.healthy );
        native_ptr->comestible->freeze_point = static_cast<float>( source.freezing_point_celsius );
        native_ptr->comestible->spoils = time_duration::from_turns(
                                             static_cast<int>( source.spoils_in_turns ) );
        native_ptr->comestible->set_fun( static_cast<int>( source.fun ) );
        nutrients nutrition;
        nutrition.calories = source.calories * 1000;
        for( const auto &[vitamin_key, amount] : source.vitamins ) {
            nutrition.set_vitamin( vitamin_id( vitamin_key ),
                                   static_cast<int>( amount ) );
        }
        native_ptr->comestible->set_default_nutrition( std::move( nutrition ) );
    }
    if( entry.definition->book ) {
        const item_definition_data::book_data &source = *entry.definition->book;
        native_ptr->comestible.reset();
        native_ptr->book = cata::make_value<islot_book>();
        native_ptr->book->was_loaded = true;
        native_ptr->book->skill = source.skill.empty() ? skill_id::NULL_ID() :
                                  skill_id( source.skill );
        native_ptr->book->martial_art = source.martial_art.empty() ? matype_id::NULL_ID() :
                                        matype_id( source.martial_art );
        native_ptr->book->req = static_cast<int>( source.required_level );
        native_ptr->book->level = static_cast<int>( source.maximum_level );
        native_ptr->book->intel = static_cast<int>( source.intelligence );
        native_ptr->book->time = time_duration::from_turns(
                                     static_cast<int>( source.read_time_turns ) );
        native_ptr->book->fun = static_cast<int>( source.fun );
        native_ptr->book->chapters = static_cast<int>( source.chapters );
        native_ptr->book->is_scannable = source.scannable;
        native_ptr->book->generic = source.generic;
        native_ptr->book->proficiencies = source.proficiencies;
    }
}

} // namespace cata::lua_platform::items_detail

namespace cata::lua_platform
{

void items_content_transaction::impl::apply_definitions()
{
    generic_factory<itype> &factory = item_controller->get_generic_factory();
    std::vector<std::size_t> item_order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order( pimpl_->items,
    []( const item_registration & entry ) {
    return entry.definition->id;
},
[]( const item_registration & entry ) {
    return entry.definition->copy_from;
},
[&factory]( const std::string & id ) {
    return factory.is_valid( itype_id( id ) ) || factory.find_abstract( id ) != nullptr;
    }, item_order, inheritance_error, "item" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : item_order ) {
        const item_registration &entry = pimpl_->items[index];
        const item_definition_data &definition = *entry.definition;
        const itype_id id( definition.id );
        std::unique_ptr<itype> native;
        if( definition.copy_from.empty() ) {
            native = std::make_unique<itype>();
        } else {
            const itype_id source_id( definition.copy_from );
            const itype *const source = factory.is_valid( source_id ) ?
                                        &factory.obj( source_id ) : factory.find_abstract( definition.copy_from );
            if( source == nullptr ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' lost its copy-from source '" +
                                          definition.copy_from + "' while being applied" );
            }
            native = std::make_unique<itype>( *source );
        }
        native->id = id;
        apply_item_core_fields( entry, *native );
        apply_item_actions( owner, definition, *native );
        if( definition.is_abstract ) {
            const itype *previous = factory.find_abstract( definition.id );
            item_abstract_undo.emplace_back(
                definition.id, previous ? std::optional<itype>( *previous ) : std::nullopt );
            factory.restore_abstract( *native );
        } else {
            item_undo.emplace_back(
                id, factory.is_valid( id ) ?
                std::optional<itype>( factory.obj( id ) ) : std::nullopt );
            // Match native inheritance, migration and item caches.
            factory.restore( *native );
            item_controller->m_runtimes_dirty = true;
            item_controller->templates_all_cache.clear();
            item_controller->armor_containers.clear();
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
