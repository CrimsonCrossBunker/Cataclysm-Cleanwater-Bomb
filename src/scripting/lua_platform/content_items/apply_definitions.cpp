#include "scripting/lua_platform/content_items/impl.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::apply_item_basic_properties(
    const item_definition_data &definition, itype &native )
{
    if( definition.has_name ) {
        native.name = definition.translated_name ? definition.translated_name->native() :
                      no_translation( definition.name );
        if( definition.translated_name ) {
            native.name.make_plural();
        }
    }
    if( definition.has_description ) {
        native.description = definition.translated_description ?
                             definition.translated_description->native() :
                             no_translation( definition.description );
    }
    if( definition.has_symbol ) {
        native.sym = definition.symbol;
    }
    if( definition.has_mass ) {
        native.weight = definition.mass_milligrams ?
                        units::from_milligram<std::int64_t>( *definition.mass_milligrams ) :
                        units::from_gram<std::int64_t>( definition.mass_grams );
    }
    if( definition.has_volume ) {
        native.volume = units::from_milliliter<std::int64_t>( definition.volume_ml );
    }
    if( definition.longest_side ) {
        native.longest_side = *definition.longest_side;
    }
    if( definition.has_price ) {
        native.price = units::from_cent<std::int64_t>( definition.price_cents );
    }
    if( definition.has_price_postapoc ) {
        native.price_post = units::from_cent<std::int64_t>( definition.price_postapoc_cents );
    }
    if( definition.has_color ) {
        native.color = color_from_string( definition.color, report_color_error::no );
    }
    if( definition.color_grading ) {
        native.color_grading = definition.color_grading;
    }
    if( definition.has_category ) {
        native.category_force = item_category_id( definition.category );
    }
    if( definition.stackable ) {
        native.stackable_ = *definition.stackable;
    }
    if( definition.stack_size ) {
        native.stack_size = static_cast<int>( *definition.stack_size );
    }
    if( definition.light ) {
        native.light_emission = static_cast<unsigned>( *definition.light );
    }
    if( definition.max_worn ) {
        native.max_worn = static_cast<int>( *definition.max_worn );
    }
    if( definition.insulation ) {
        native.insulation_factor = static_cast<float>( *definition.insulation );
    }
    if( definition.phase ) {
        native.phase = *definition.phase;
    }
    if( definition.display_type ) {
        native.display_type = *definition.display_type;
    } else if( definition.copy_from.empty() && native.phase == phase_id::LIQUID &&
               native.volume > 0_ml &&
               options_manager::get_option<bool>(
                   DynamicDataLoader::get_instance().options(),
                   "SMART_DEFAULT_DISPLAY_TYPE" ) ) {
        native.display_type = item_display_type::BY_VOLUME;
    }
    if( definition.fall_damage_reduction ) {
        native.fall_damage_reduction = *definition.fall_damage_reduction;
    }
    if( definition.repair_like ) {
        native.repairs_like = *definition.repair_like;
    }
    if( definition.source_monster ) {
        native.source_monster = *definition.source_monster;
    }
    if( definition.field_emissions ) {
        native.emits.clear();
        for( const std::string &emission : *definition.field_emissions ) {
            native.emits.emplace( emission );
        }
    }
    if( definition.repair_materials ) {
        native.repairs_with.clear();
        for( const std::string &material : *definition.repair_materials ) {
            native.repairs_with.emplace( material );
        }
    }
    if( definition.expand_snippets ) {
        native.expand_snippets = *definition.expand_snippets;
    }
    native.set_degradation_multiplier( 1.0f );
}

void items_content_transaction::impl::apply_item_display_and_measurements(
    const item_definition_data &definition, itype &native )
{
    if( definition.has_looks_like ) {
        // Tileset fallback keys can name sprites without registered item types.
        native.looks_like = itype_id( definition.looks_like );
    }
    if( definition.ascii_picture ) {
        native.picture_id = ascii_art_id( *definition.ascii_picture );
    }
    if( definition.snippet_category ) {
        native.snippet_category = *definition.snippet_category;
    }
    if( definition.melee_to_hit ) {
        native.m_to_hit = static_cast<int>( *definition.melee_to_hit );
        native.using_legacy_to_hit = false;
    }
    apply_item_adjustment( native.weight, definition.measurements.mass );
    apply_item_adjustment( native.volume, definition.measurements.volume );
    apply_item_adjustment( native.longest_side, definition.measurements.length );
    apply_item_adjustment( native.price, definition.measurements.price );
    apply_item_adjustment( native.price_post, definition.measurements.postapoc_price );
    if( definition.measurements.accuracy ) {
        native.m_to_hit = apply_item_adjustment( native.m_to_hit,
                          *definition.measurements.accuracy );
    }
    if( definition.mounted_charge || definition.clear_mounted_charge ) {
        native.mounted_charge = definition.mounted_charge;
    }
    for( const auto &[fault, weight] : definition.faults ) {
        native.faults.add( fault, weight );
    }
    native.fault_groups.insert( native.fault_groups.end(), definition.fault_groups.begin(),
                                definition.fault_groups.end() );
    if( definition.electronic_size_kb ) {
        native.ememory_size = units::from_kilobytes(
                                  static_cast<units::ememory::value_type>( *definition.electronic_size_kb ) );
    }
    if( definition.throwing_damage ) {
        native.thrown_damage = *definition.throwing_damage;
    }
    if( definition.throwing_recovery_chance ) {
        native.thrown_recovery_chance = *definition.throwing_recovery_chance;
    }
    if( definition.replace_throw_correction ) {
        native.throw_correction = definition.throw_correction;
    }
    if( definition.minimum_skills ) {
        native.min_skills = *definition.minimum_skills;
    }
    if( definition.conditional_names ) {
        native.conditional_names.clear();
        native.conditional_names.reserve( definition.conditional_names->size() );
        for( const auto &rule : *definition.conditional_names ) {
            translation label = rule.name.native();
            label.make_plural();
            native.conditional_names.push_back( {
                rule.kind, rule.key, rule.value, std::move( label )
            } );
        }
    }
    if( definition.variant_kind ) {
        native.variant_kind = *definition.variant_kind;
    }
    if( definition.variants ) {
        native.variants.clear();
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
            native.variants.push_back( std::move( value ) );
        }
    }
    if( definition.default_container ) {
        native.default_container = itype_id( *definition.default_container );
        native.default_container_variant.reset();
    }
}

void items_content_transaction::impl::apply_item_materials_qualities_and_flags(
    const item_definition_data &definition, itype &native )
{
    if( !definition.materials.empty() ) {
        native.materials.clear();
        native.mat_portion_total = 0;
        for( const material_part &material : definition.materials ) {
            native.materials[material_id( material.id )] += static_cast<int>( material.portions );
            native.mat_portion_total += static_cast<int>( material.portions );
        }
        native.default_mat = native.materials.begin()->first;
    }
    if( native.materials.empty() ) {
        native.default_mat = material_id::NULL_ID();
    }
    if( definition.replace_qualities ) {
        native.qualities.clear();
    }
    for( const quality_level &quality : definition.qualities ) {
        native.qualities[quality_id( quality.id )] = {
            static_cast<int>( quality.level ), quality.speed
        };
    }
    if( definition.charged_qualities ) {
        native.charged_qualities.clear();
        for( const quality_level &quality : *definition.charged_qualities ) {
            native.charged_qualities.emplace(
                quality_id( quality.id ),
                itype::item_quality{ static_cast<int>( quality.level ), quality.speed } );
        }
    }
    for( const auto &[quality, offset] : definition.quality_adjustments ) {
        const auto existing_quality = native.qualities.find( quality );
        if( existing_quality == native.qualities.end() ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' cannot adjust missing quality '" + quality.str() + "'" );
        }
        int &level = existing_quality->second.level;
        level = item_option_int( static_cast<std::int64_t>( level ) + offset,
                                 "adjusted quality level" );
    }
    if( definition.removed_qualities ) {
        for( const std::string &quality : *definition.removed_qualities ) {
            if( native.qualities.erase( quality_id( quality ) ) == 0 ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' cannot remove missing quality '" + quality + "'" );
            }
        }
    }
    if( definition.techniques ) {
        native.techniques.clear();
        for( const std::string &tech_id : *definition.techniques ) {
            native.techniques.emplace( tech_id );
        }
    }
    if( definition.removed_techniques ) {
        for( const std::string &technique : *definition.removed_techniques ) {
            if( native.techniques.erase( matec_id( technique ) ) == 0 ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' cannot remove missing technique '" + technique + "'" );
            }
        }
    }
    if( definition.weapon_categories ) {
        native.weapon_category.clear();
        for( const std::string &cat_id : *definition.weapon_categories ) {
            native.weapon_category.emplace( cat_id );
        }
    }
    if( definition.clear_flags ) {
        native.item_tags.clear();
    }
    for( const std::string &flag : definition.flags ) {
        native.item_tags.insert( flag_id( flag ) );
    }
}

void items_content_transaction::impl::apply_item_tool_pockets_and_armor(
    const item_definition_data &definition, itype &native )
{
    if( definition.has_tool && !native.tool ) {
        native.tool = cata::make_value<islot_tool>();
        native.tool->was_loaded = true;
    }
    if( definition.tool ) {
        const auto &tool = *definition.tool;
        if( tool.ammo_types ) {
            native.tool->ammo_id.clear();
            for( const std::string &ammo : *tool.ammo_types ) {
                native.tool->ammo_id.insert( ammotype( ammo ) );
            }
        }
        for( const auto &setting : item_definition_data::tool_data::charge_settings ) {
            if( const auto &charge = tool.*setting.authored ) {
                ( *native.tool ).*setting.native = *charge;
            }
        }
        if( tool.power_draw ) {
            native.tool->power_draw = *tool.power_draw;
        }
        if( tool.subtype ) {
            native.tool->subtype = *tool.subtype;
        }
        if( tool.revert_message ) {
            native.tool->revert_msg = tool.revert_message->native();
        }
    }
    if( definition.replace_pockets ) {
        native.pockets.clear();
    }
    for( const auto &pocket : definition.pockets ) {
        native.pockets.push_back( pocket.native );
    }
    if( definition.has_armor && !native.armor ) {
        native.armor = cata::make_value<islot_armor>();
        native.armor->was_loaded = true;
    }
    if( definition.armor ) {
        if( definition.armor->warmth ) {
            native.armor->warmth = static_cast<int>( *definition.armor->warmth );
        }
        if( definition.armor->max_worn ) {
            native.max_worn = static_cast<int>( *definition.armor->max_worn );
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
        native.armor->sub_data.push_back( std::move( data ) );
    }
    if( !definition.ammo_pocket.empty() ) {
        pocket_data pocket( pocket_type::MAGAZINE );
        pocket.was_loaded = true;
        for( const auto &[ammo, capacity] : definition.ammo_pocket ) {
            pocket.ammo_restriction.emplace( ammotype( ammo ), static_cast<int>( capacity ) );
        }
        native.pockets.push_back( std::move( pocket ) );
    }
}

void items_content_transaction::impl::apply_item_enchantments_and_slots(
    const item_definition_data &definition, itype &native )
{
    for( const std::string &name : definition.passive_enchantments ) {
        const enchantment_id ench_id( name );
        if( !ench_id.is_valid() ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references unknown passive enchantment '" + name + "'" );
        }
        if( !native.relic_data ) {
            native.relic_data = cata::make_value<relic>();
            // Fresh authored relics use the same activation cost as relic::load.
            native.relic_data->moves = 100;
            native.relic_data->was_loaded = true;
        }
        // Match relic::finalize, including anonymous passives stored on each item.
        if( ench_id->item_instance ) {
            native.relic_data->add_passive_effect(
                enchant_cache::from_item_definition( ench_id.obj() ) );
        } else {
            native.relic_data->add_passive_effect( ench_id.obj() );
        }
    }
    if( definition.ammunition ) {
        const item_definition_data::ammunition_data &ammo = *definition.ammunition;
        if( !native.ammo ) {
            native.ammo = cata::make_value<islot_ammo>();
        }
        native.ammo->type = ammotype( ammo.type );
        if( ammo.count ) {
            native.ammo->def_charges = static_cast<int>( *ammo.count );
        }
        if( ammo.stack_size ) {
            native.ammo->stack_size = static_cast<int>( *ammo.stack_size );
        }
        if( ammo.damage ) {
            native.ammo->damage = *ammo.damage;
        }
        if( ammo.dispersion ) {
            native.ammo->dispersion = *ammo.dispersion;
        }
        if( ammo.loudness ) {
            native.ammo->loudness = *ammo.loudness;
        }
        if( ammo.recovery_chance ) {
            native.ammo->recovery_chance = *ammo.recovery_chance;
        }
        native.ammo->was_loaded = true;
    }
    if( definition.comestible ) {
        const item_definition_data::comestible_data &source = *definition.comestible;
        native.book.reset();
        native.comestible = cata::make_value<islot_comestible>();
        native.comestible->was_loaded = true;
        native.comestible->comesttype = source.type;
        native.comestible->def_charges = static_cast<int>( source.charges );
        native.comestible->stack_size = static_cast<int>( source.stack_size );
        native.comestible->quench = static_cast<int>( source.quench );
        native.comestible->healthy = static_cast<int>( source.healthy );
        native.comestible->freeze_point = static_cast<float>( source.freezing_point_celsius );
        native.comestible->spoils = time_duration::from_turns(
                                        static_cast<int>( source.spoils_in_turns ) );
        native.comestible->set_fun( static_cast<int>( source.fun ) );
        nutrients nutrition;
        nutrition.calories = source.calories * 1000;
        for( const auto &[vitamin_key, amount] : source.vitamins ) {
            nutrition.set_vitamin( vitamin_id( vitamin_key ), static_cast<int>( amount ) );
        }
        native.comestible->set_default_nutrition( std::move( nutrition ) );
    }
    if( definition.book ) {
        const item_definition_data::book_data &source = *definition.book;
        native.comestible.reset();
        native.book = cata::make_value<islot_book>();
        native.book->was_loaded = true;
        native.book->skill = source.skill.empty() ? skill_id::NULL_ID() : skill_id( source.skill );
        native.book->martial_art = source.martial_art.empty() ? matype_id::NULL_ID() :
                                   matype_id( source.martial_art );
        native.book->req = static_cast<int>( source.required_level );
        native.book->level = static_cast<int>( source.maximum_level );
        native.book->intel = static_cast<int>( source.intelligence );
        native.book->time = time_duration::from_turns( static_cast<int>( source.read_time_turns ) );
        native.book->fun = static_cast<int>( source.fun );
        native.book->chapters = static_cast<int>( source.chapters );
        native.book->is_scannable = source.scannable;
        native.book->generic = source.generic;
        native.book->proficiencies = source.proficiencies;
    }
}

void items_content_transaction::impl::apply_item_core_fields(
    const item_registration &entry, const itype_id &id, itype &native ) const
{
    const item_definition_data &definition = *entry.definition;
    apply_item_basic_properties( definition, native );
    apply_item_display_and_measurements( definition, native );
    native.was_loaded = true;
    native.src.clear();
    native.src.emplace_back( id, mod_id( owner ) );
    apply_item_materials_qualities_and_flags( definition, native );
    apply_item_tool_pockets_and_armor( definition, native );
    apply_item_enchantments_and_slots( definition, native );
}

void items_content_transaction::impl::apply_definitions()
{
    generic_factory<itype> &factory = item_controller->get_generic_factory();
    std::vector<std::size_t> item_order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order( items,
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
        const item_registration &entry = items[index];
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
        apply_item_core_fields( entry, id, *native );
        apply_item_actions( definition, *native );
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
