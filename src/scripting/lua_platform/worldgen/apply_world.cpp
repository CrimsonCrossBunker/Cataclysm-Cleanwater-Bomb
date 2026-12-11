#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void apply_sliders_dimensions_and_placeholders(
    const std::vector<option_slider_registration> &option_sliders,
    std::vector<std::pair<option_slider_id, std::optional<option_slider>>> &option_slider_undo,
    const std::vector<dimension_region_layout_registration> &dimension_region_layouts,
    std::vector<std::pair<dimension_region_layout_id,
    std::optional<dimension_region_layout>>> &dimension_region_layout_undo,
    const std::vector<dimension_registration> &dimensions,
    std::vector<std::pair<dimension_id, std::optional<dimension_world>>> &dimension_undo,
    const std::vector<omt_placeholder_registration> &omt_placeholders,
    std::vector<std::pair<string_id<map_data_summary>,
    std::optional<map_data_summary>>> &omt_placeholder_undo )
{
    for( const option_slider_registration &entry : option_sliders ) {
        const option_slider_id id( entry.definition->id );
        option_slider_undo.emplace_back(
            id, id.is_valid() ? std::optional<option_slider>( id.obj() ) : std::nullopt );
        detail::option_slider_registry().insert(
            detail::make_option_slider_native( *entry.definition ) );
    }
    if( !option_sliders.empty() ) {
        detail::option_slider_registry().finalize();
    }

    // Resolve dimension layouts in the global finalizer once all Mods are installed.
    for( const dimension_region_layout_registration &entry :
         dimension_region_layouts ) {
        const dimension_region_layout_id id( entry.definition->id );
        dimension_region_layout_undo.emplace_back(
            id, id.is_valid() ? std::optional<dimension_region_layout>( id.obj() ) :
            std::nullopt );
        detail::dimension_region_layout_registry().insert(
            detail::make_dimension_region_layout_native( *entry.definition ) );
    }

    for( const dimension_registration &entry : dimensions ) {
        const dimension_id id( entry.definition->id );
        dimension_undo.emplace_back(
            id, id.is_valid() ? std::optional<dimension_world>( id.obj() ) : std::nullopt );
        detail::dimension_registry().insert(
            detail::make_dimension_native( *entry.definition ) );
    }

    for( const omt_placeholder_registration &entry : omt_placeholders ) {
        const string_id<map_data_summary> id( entry.definition->id );
        omt_placeholder_undo.emplace_back(
            id, id.is_valid() ? std::optional<map_data_summary>( id.obj() ) : std::nullopt );
        map_data_summary native;
        native.id = id;
        native.placeholder = true;
        std::size_t cell = 0;
        for( const std::string &row : entry.definition->grid ) {
            for( const char value : row ) {
                native.passable.set( cell++, value == '1' );
            }
        }
        native.was_loaded = true;
        detail::omt_placeholder_registry().insert( native );
    }
    if( !omt_placeholders.empty() ) {
        detail::omt_placeholder_registry().finalize();
    }
}

void apply_region_terrain_components_and_cities(
    const std::vector<region_terrain_furniture_registration> &region_terrain_furnitures,
    std::vector<std::pair<region_terrain_furniture_id,
    std::optional<region_terrain_furniture>>> &region_terrain_furniture_undo,
    const std::vector<forest_biome_component_registration> &forest_biome_components,
    std::vector<std::pair<forest_biome_component_id,
    std::optional<forest_biome_component>>> &forest_biome_component_undo,
    const std::vector<city_registration> &cities,
    std::vector<std::pair<city_id, std::optional<city>>> &city_undo )
{
    for( const region_terrain_furniture_registration &entry :
         region_terrain_furnitures ) {
        const region_terrain_furniture_id id( entry.definition->id );
        region_terrain_furniture_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_terrain_furniture>( id.obj() ) : std::nullopt );
        region_terrain_furniture native;
        native.id = id;
        if( !entry.definition->ter_id.empty() ) {
            native.replaced_ter_id = ter_id( entry.definition->ter_id );
        }
        if( !entry.definition->furn_id.empty() ) {
            native.replaced_furn_id = furn_id( entry.definition->furn_id );
        }
        for( const auto &[terrain, weight] : entry.definition->replace_with_terrain ) {
            native.terrain.add( ter_id( terrain ), static_cast<int>( weight ) );
        }
        for( const auto &[furniture, weight] : entry.definition->replace_with_furniture ) {
            native.furniture.add( furn_id( furniture ), static_cast<int>( weight ) );
        }
        native.was_loaded = true;
        detail::region_terrain_furniture_registry().insert( native );
    }

    for( const forest_biome_component_registration &entry :
         forest_biome_components ) {
        const forest_biome_component_id id( entry.definition->id );
        forest_biome_component_undo.emplace_back(
            id, id.is_valid() ? std::optional<forest_biome_component>( id.obj() ) : std::nullopt );
        forest_biome_component native;
        native.id = id;
        native.chance = static_cast<int>( entry.definition->chance );
        native.sequence = static_cast<int>( entry.definition->sequence );
        for( const auto &[type, weight] : entry.definition->types ) {
            native.types.add( ter_furn_id( type ), static_cast<int>( weight ) );
        }
        native.was_loaded = true;
        detail::forest_biome_component_registry().insert( native );
    }

    for( const city_registration &entry : cities ) {
        const city_id id( entry.definition->id );
        city_undo.emplace_back(
            id, id.is_valid() ? std::optional<city>( id.obj() ) : std::nullopt );
        city native;
        native.id = id;
        native.database_id = static_cast<int>( entry.definition->database_id );
        native.name = entry.definition->name;
        native.population = static_cast<int>( entry.definition->population );
        native.size = static_cast<int>( entry.definition->size );
        native.pos_om = point_abs_om( static_cast<int>( entry.definition->pos_om[0] ),
                                      static_cast<int>( entry.definition->pos_om[1] ) );
        native.pos = point_om_omt( static_cast<int>( entry.definition->pos[0] ),
                                   static_cast<int>( entry.definition->pos[1] ) );
        native.was_loaded = true;
        detail::city_registry().insert( native );
    }
}

void assign_risk_diff_level( risk_diff_level &target, const std::string &raw )
{
    if( raw.empty() ) {
        target = risk_diff_level::NUM_RISK_DIFF_LEVELS;
    } else if( raw == "NONE" ) {
        target = risk_diff_level::NONE;
    } else if( raw == "VERY_LOW" ) {
        target = risk_diff_level::VERY_LOW;
    } else if( raw == "LOW" ) {
        target = risk_diff_level::LOW;
    } else if( raw == "MEDIUM" ) {
        target = risk_diff_level::MEDIUM;
    } else if( raw == "HIGH" ) {
        target = risk_diff_level::HIGH;
    } else if( raw == "VERY_HIGH" ) {
        target = risk_diff_level::VERY_HIGH;
    }
}

void apply_faction_missions(
    const std::vector<faction_mission_registration> &faction_missions,
    std::vector<std::pair<faction_mission_id,
    std::optional<faction_mission>>> &faction_mission_undo )
{
    for( const faction_mission_registration &entry : faction_missions ) {
        const faction_mission_id id( entry.definition->id );
        faction_mission_undo.emplace_back(
            id, id.is_valid() ? std::optional<faction_mission>( id.obj() ) : std::nullopt );
        faction_mission native;
        native.id = id;
        native.name = faction_mission_text( entry.definition->name );
        native.description = faction_mission_text( entry.definition->description );
        if( !entry.definition->skill.empty() ) {
            native.skill_used = skill_id( entry.definition->skill );
        } else {
            native.skill_used = skill_id::NULL_ID();
        }
        assign_risk_diff_level( native.difficulty, entry.definition->difficulty );
        assign_risk_diff_level( native.risk, entry.definition->risk );
        if( !entry.definition->activity.empty() ) {
            auto it = activity_levels_map.find( entry.definition->activity );
            if( it != activity_levels_map.end() ) {
                native.activity_level = it->second;
            }
        } else {
            native.activity_level = 0.0f;
        }
        native.time = faction_mission_text( entry.definition->time );
        native.positions = static_cast<uint16_t>( entry.definition->positions );
        native.items_label = faction_mission_text( entry.definition->items_label );
        for( const detail::authored_text &poss : entry.definition->items_possibilities ) {
            native.items_possibilities.push_back( faction_mission_text( poss ) );
        }
        for( const detail::authored_text &eff : entry.definition->effects ) {
            native.effects.push_back( faction_mission_text( eff ) );
        }
        native.footer = faction_mission_text( entry.definition->footer );
        native.was_loaded = true;
        detail::faction_mission_registry().insert( native );
    }
}

void apply_region_cities_and_biome_mapgens(
    const std::vector<region_settings_city_registration> &region_settings_cities,
    std::vector<std::pair<region_settings_city_id,
    std::optional<region_settings_city>>> &region_settings_city_undo,
    const std::vector<forest_biome_mapgen_registration> &forest_biome_mapgens,
    std::vector<std::pair<forest_biome_mapgen_id,
    std::optional<forest_biome_mapgen>>> &forest_biome_mapgen_undo )
{
    for( const region_settings_city_registration &entry : region_settings_cities ) {
        const region_settings_city_id id( entry.definition->id );
        region_settings_city_undo.emplace_back(
            id, id.is_valid() ? std::optional<region_settings_city>( id.obj() ) : std::nullopt );
        const region_settings_city_definition_data &definition = *entry.definition;
        region_settings_city native = definition.extends.empty() ?
                                      region_settings_city() : region_settings_city_id( definition.extends ).obj();
        native.id = id;
        assign_region_setting( native.is_megacity, definition.is_megacity );
        assign_region_setting( native.city_size, definition.city_size );
        assign_region_setting( native.city_spacing, definition.city_spacing );
        assign_region_setting( native.shop_radius, definition.shop_radius );
        assign_region_setting( native.shop_sigma, definition.shop_sigma );
        assign_region_setting( native.park_radius, definition.park_radius );
        assign_region_setting( native.park_sigma, definition.park_sigma );
        assign_region_setting( native.name_snippet, definition.name_snippet );
        const auto assign_bin = []( building_bin & destination, const auto & items,
        const bool replace ) {
            if( replace ) {
                destination.clear();
            }
            for( const auto &[special, weight] : items ) {
                destination.buildings.add_or_replace( overmap_special_id( special ), static_cast<int>( weight ) );
            }
        };
        assign_bin( native.houses, definition.houses, definition.replace_houses );
        assign_bin( native.shops, definition.shops, definition.replace_shops );
        assign_bin( native.parks, definition.parks, definition.replace_parks );
        native.was_loaded = true;
        detail::region_settings_city_registry().insert( native );
    }

    for( const forest_biome_mapgen_registration &entry : forest_biome_mapgens ) {
        const forest_biome_mapgen_id id( entry.definition->id );
        forest_biome_mapgen_undo.emplace_back(
            id, id.is_valid() ? std::optional<forest_biome_mapgen>( id.obj() ) : std::nullopt );
        forest_biome_mapgen native;
        native.id = id;
        for( const std::string &terrain : entry.definition->terrains ) {
            native.terrains.insert( oter_type_str_id( terrain ) );
        }
        for( const std::string &component : entry.definition->components ) {
            native.biome_components.insert( forest_biome_component_id( component ) );
        }
        for( const auto &[ter, weight] : entry.definition->groundcover ) {
            native.groundcover.add( ter_id( ter ), static_cast<int>( weight ) );
        }
        for( const auto &tdf : entry.definition->terrain_furniture ) {
            forest_biome_terrain_dependent_furniture_new ftdf;
            ftdf.chance = static_cast<int>( tdf.chance );
            for( const auto &[furn, weight] : tdf.furniture ) {
                ftdf.furniture.add( furn_id( furn ), static_cast<int>( weight ) );
            }
            native.terrain_dependent_furniture[ter_id( tdf.ter_id )] = std::move( ftdf );
        }
        native.sparseness_adjacency_factor = static_cast<int>
                                             ( entry.definition->sparseness_adjacency_factor );
        if( !entry.definition->item_group.empty() ) {
            native.item_group = item_group_id( entry.definition->item_group );
        }
        native.item_group_chance = static_cast<int>( entry.definition->item_group_chance );
        native.item_spawn_iterations = static_cast<int>( entry.definition->item_spawn_iterations );
        native.was_loaded = true;
        detail::forest_biome_mapgen_registry().insert( native );
    }
}

} // namespace

void worldgen_content_transaction::impl::apply_world()
{
    apply_sliders_dimensions_and_placeholders(
        option_sliders, option_slider_undo,
        dimension_region_layouts, dimension_region_layout_undo,
        dimensions, dimension_undo,
        omt_placeholders, omt_placeholder_undo );
    apply_region_terrain_components_and_cities(
        region_terrain_furnitures, region_terrain_furniture_undo,
        forest_biome_components, forest_biome_component_undo,
        cities, city_undo );
    apply_faction_missions( faction_missions, faction_mission_undo );
    apply_region_cities_and_biome_mapgens(
        region_settings_cities, region_settings_city_undo,
        forest_biome_mapgens, forest_biome_mapgen_undo );
}

bool worldgen_content_transaction::apply( std::string &error )
{
    if( pimpl_->applied ) {
        error = "worldgen content transaction for '" + pimpl_->owner + "' was already applied";
        return false;
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        error = "worldgen content transaction for '" + pimpl_->owner +
                "' is no longer building";
        return false;
    }
    try {
        pimpl_->apply_regions();
        pimpl_->apply_world();
        pimpl_->applied = true;
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_worldgen.h"

namespace cata::lua_platform
{

bool worldgen_content_transaction::apply( std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
