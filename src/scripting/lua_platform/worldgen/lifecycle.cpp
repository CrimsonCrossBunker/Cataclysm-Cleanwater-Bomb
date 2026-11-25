#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool worldgen_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "worldgen content transaction for '" + pimpl_->owner + "' is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "worldgen content finalization for '" + pimpl_->owner +
                "' was already validated";
        return false;
    }
    for( const region_settings_ravine_registration &entry : pimpl_->region_settings_ravines ) {
        if( !region_settings_ravine_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings ravine '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_lake_registration &entry : pimpl_->region_settings_lakes ) {
        if( !region_settings_lake_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings lake '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_ocean_registration &entry : pimpl_->region_settings_oceans ) {
        if( !region_settings_ocean_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings ocean '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_forest_registration &entry : pimpl_->region_settings_forests ) {
        if( !region_settings_forest_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings forest '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_river_registration &entry : pimpl_->region_settings_rivers ) {
        if( !region_settings_river_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings river '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_forest_mapgen_registration &entry :
         pimpl_->region_settings_forest_mapgens ) {
        if( !region_settings_forest_mapgen_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings forest mapgen '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_map_extras_registration &entry : pimpl_->region_settings_map_extrases ) {
        if( !region_settings_map_extras_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings map extras '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_terrain_furniture_registration &entry :
         pimpl_->region_settings_terrain_furnitures ) {
        if( !region_settings_terrain_furniture_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings terrain furniture '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_forest_trail_registration &entry :
         pimpl_->region_settings_forest_trails ) {
        if( !region_settings_forest_trail_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings forest trail '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_highway_registration &entry :
         pimpl_->region_settings_highways ) {
        if( !region_settings_highway_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings highway '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_registration &entry : pimpl_->region_settings ) {
        if( !region_settings_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
        // Concrete overmap terrain variants are generated during global finalization.
        for( const std::string &terrain : entry.definition->default_oter ) {
            if( !oter_str_id( terrain ).is_valid() ) {
                error = "Lua-first region settings '" + entry.definition->id +
                        "' references unknown default overmap terrain '" + terrain + "'";
                return false;
            }
        }
    }
    for( const option_slider_registration &entry : pimpl_->option_sliders ) {
        if( !option_slider_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first option slider '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const dimension_region_layout_registration &entry :
         pimpl_->dimension_region_layouts ) {
        if( !dimension_region_layout_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first dimension region layout '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const dimension_registration &entry : pimpl_->dimensions ) {
        if( !dimension_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first dimension '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const omt_placeholder_registration &entry : pimpl_->omt_placeholders ) {
        if( !string_id<map_data_summary>( entry.definition->id ).is_valid() ) {
            error = "Lua-first overmap terrain placeholder '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_terrain_furniture_registration &entry :
         pimpl_->region_terrain_furnitures ) {
        if( !region_terrain_furniture_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region terrain furniture '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const forest_biome_component_registration &entry :
         pimpl_->forest_biome_components ) {
        if( !forest_biome_component_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first forest biome component '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const city_registration &entry : pimpl_->cities ) {
        if( !city_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first city '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const faction_mission_registration &entry : pimpl_->faction_missions ) {
        if( !faction_mission_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first faction mission '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const region_settings_city_registration &entry : pimpl_->region_settings_cities ) {
        if( !region_settings_city_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first region settings city '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    for( const forest_biome_mapgen_registration &entry : pimpl_->forest_biome_mapgens ) {
        if( !forest_biome_mapgen_id( entry.definition->id ).is_valid() ) {
            error = "Lua-first forest biome mapgen '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void worldgen_content_transaction::rollback()
{
    for( auto it = pimpl_->omt_placeholder_undo.rbegin();
         it != pimpl_->omt_placeholder_undo.rend(); ++it ) {
        if( it->second ) {
            detail::omt_placeholder_registry().restore( *it->second );
        } else {
            detail::omt_placeholder_registry().erase( it->first );
        }
    }
    if( !pimpl_->omt_placeholder_undo.empty() ) {
        detail::omt_placeholder_registry().finalize();
    }
    pimpl_->omt_placeholder_undo.clear();

    for( auto it = pimpl_->dimension_undo.rbegin();
         it != pimpl_->dimension_undo.rend(); ++it ) {
        if( it->second ) {
            detail::dimension_registry().restore( *it->second );
        } else {
            detail::dimension_registry().erase( it->first );
        }
    }
    pimpl_->dimension_undo.clear();

    for( auto it = pimpl_->dimension_region_layout_undo.rbegin();
         it != pimpl_->dimension_region_layout_undo.rend(); ++it ) {
        if( it->second ) {
            detail::dimension_region_layout_registry().restore( *it->second );
        } else {
            detail::dimension_region_layout_registry().erase( it->first );
        }
    }
    pimpl_->dimension_region_layout_undo.clear();

    for( auto it = pimpl_->option_slider_undo.rbegin();
         it != pimpl_->option_slider_undo.rend(); ++it ) {
        if( it->second ) {
            detail::option_slider_registry().restore( *it->second );
        } else {
            detail::option_slider_registry().erase( it->first );
        }
    }
    if( !pimpl_->option_slider_undo.empty() ) {
        detail::option_slider_registry().finalize();
    }
    pimpl_->option_slider_undo.clear();

    for( auto it = pimpl_->region_settings_undo.rbegin();
         it != pimpl_->region_settings_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_registry().restore( *it->second );
        } else {
            detail::region_settings_registry().erase( it->first );
        }
    }
    pimpl_->region_settings_undo.clear();

    for( auto it = pimpl_->region_settings_ravine_undo.rbegin();
         it != pimpl_->region_settings_ravine_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_ravine_registry().restore( *it->second );
        } else {
            detail::region_settings_ravine_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_ravine_undo.empty() ) {
        detail::region_settings_ravine_registry().finalize();
    }
    pimpl_->region_settings_ravine_undo.clear();

    for( auto it = pimpl_->region_settings_lake_undo.rbegin();
         it != pimpl_->region_settings_lake_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_lake_registry().restore( *it->second );
        } else {
            detail::region_settings_lake_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_lake_undo.empty() ) {
        detail::region_settings_lake_registry().finalize();
    }
    pimpl_->region_settings_lake_undo.clear();

    for( auto it = pimpl_->region_settings_ocean_undo.rbegin();
         it != pimpl_->region_settings_ocean_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_ocean_registry().restore( *it->second );
        } else {
            detail::region_settings_ocean_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_ocean_undo.empty() ) {
        detail::region_settings_ocean_registry().finalize();
    }
    pimpl_->region_settings_ocean_undo.clear();

    for( auto it = pimpl_->region_settings_forest_undo.rbegin();
         it != pimpl_->region_settings_forest_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_forest_registry().restore( *it->second );
        } else {
            detail::region_settings_forest_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_forest_undo.empty() ) {
        detail::region_settings_forest_registry().finalize();
    }
    pimpl_->region_settings_forest_undo.clear();

    for( auto it = pimpl_->region_settings_river_undo.rbegin();
         it != pimpl_->region_settings_river_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_river_registry().restore( *it->second );
        } else {
            detail::region_settings_river_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_river_undo.empty() ) {
        detail::region_settings_river_registry().finalize();
    }
    pimpl_->region_settings_river_undo.clear();

    for( auto it = pimpl_->region_settings_forest_mapgen_undo.rbegin();
         it != pimpl_->region_settings_forest_mapgen_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_forest_mapgen_registry().restore( *it->second );
        } else {
            detail::region_settings_forest_mapgen_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_forest_mapgen_undo.empty() ) {
        detail::region_settings_forest_mapgen_registry().finalize();
    }
    pimpl_->region_settings_forest_mapgen_undo.clear();

    for( auto it = pimpl_->region_settings_map_extras_undo.rbegin();
         it != pimpl_->region_settings_map_extras_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_map_extras_registry().restore( *it->second );
        } else {
            detail::region_settings_map_extras_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_map_extras_undo.empty() ) {
        detail::region_settings_map_extras_registry().finalize();
    }
    pimpl_->region_settings_map_extras_undo.clear();

    for( auto it = pimpl_->region_settings_terrain_furniture_undo.rbegin();
         it != pimpl_->region_settings_terrain_furniture_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_terrain_furniture_registry().restore( *it->second );
        } else {
            detail::region_settings_terrain_furniture_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_settings_terrain_furniture_undo.empty() ) {
        detail::region_settings_terrain_furniture_registry().finalize();
    }
    pimpl_->region_settings_terrain_furniture_undo.clear();

    for( auto it = pimpl_->region_settings_forest_trail_undo.rbegin();
         it != pimpl_->region_settings_forest_trail_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_forest_trail_registry().restore( *it->second );
        } else {
            detail::region_settings_forest_trail_registry().erase( it->first );
        }
    }
    pimpl_->region_settings_forest_trail_undo.clear();

    for( auto it = pimpl_->region_settings_highway_undo.rbegin();
         it != pimpl_->region_settings_highway_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_highway_registry().restore( *it->second );
        } else {
            detail::region_settings_highway_registry().erase( it->first );
        }
    }
    pimpl_->region_settings_highway_undo.clear();

    for( auto it = pimpl_->region_terrain_furniture_undo.rbegin();
         it != pimpl_->region_terrain_furniture_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_terrain_furniture_registry().restore( *it->second );
        } else {
            detail::region_terrain_furniture_registry().erase( it->first );
        }
    }
    if( !pimpl_->region_terrain_furniture_undo.empty() ) {
        detail::region_terrain_furniture_registry().finalize();
    }
    pimpl_->region_terrain_furniture_undo.clear();

    for( auto it = pimpl_->forest_biome_component_undo.rbegin();
         it != pimpl_->forest_biome_component_undo.rend(); ++it ) {
        if( it->second ) {
            detail::forest_biome_component_registry().restore( *it->second );
        } else {
            detail::forest_biome_component_registry().erase( it->first );
        }
    }
    if( !pimpl_->forest_biome_component_undo.empty() ) {
        detail::forest_biome_component_registry().finalize();
    }
    pimpl_->forest_biome_component_undo.clear();

    for( auto it = pimpl_->city_undo.rbegin();
         it != pimpl_->city_undo.rend(); ++it ) {
        if( it->second ) {
            detail::city_registry().restore( *it->second );
        } else {
            detail::city_registry().erase( it->first );
        }
    }
    if( !pimpl_->city_undo.empty() ) {
        detail::city_registry().finalize();
    }
    pimpl_->city_undo.clear();

    for( auto it = pimpl_->faction_mission_undo.rbegin();
         it != pimpl_->faction_mission_undo.rend(); ++it ) {
        if( it->second ) {
            detail::faction_mission_registry().restore( *it->second );
        } else {
            detail::faction_mission_registry().erase( it->first );
        }
    }
    if( !pimpl_->faction_mission_undo.empty() ) {
        detail::faction_mission_registry().finalize();
    }
    pimpl_->faction_mission_undo.clear();

    for( auto it = pimpl_->region_settings_city_undo.rbegin();
         it != pimpl_->region_settings_city_undo.rend(); ++it ) {
        if( it->second ) {
            detail::region_settings_city_registry().restore( *it->second );
        } else {
            detail::region_settings_city_registry().erase( it->first );
        }
    }
    pimpl_->region_settings_city_undo.clear();

    for( auto it = pimpl_->forest_biome_mapgen_undo.rbegin();
         it != pimpl_->forest_biome_mapgen_undo.rend(); ++it ) {
        if( it->second ) {
            detail::forest_biome_mapgen_registry().restore( *it->second );
        } else {
            detail::forest_biome_mapgen_registry().erase( it->first );
        }
    }
    if( !pimpl_->forest_biome_mapgen_undo.empty() ) {
        detail::forest_biome_mapgen_registry().finalize();
    }
    pimpl_->forest_biome_mapgen_undo.clear();
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

void worldgen_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->region_settings_ravine_undo.clear();
    pimpl_->region_settings_lake_undo.clear();
    pimpl_->region_settings_ocean_undo.clear();
    pimpl_->region_settings_forest_undo.clear();
    pimpl_->region_settings_river_undo.clear();
    pimpl_->region_settings_forest_mapgen_undo.clear();
    pimpl_->region_settings_map_extras_undo.clear();
    pimpl_->region_settings_terrain_furniture_undo.clear();
    pimpl_->region_settings_forest_trail_undo.clear();
    pimpl_->region_settings_highway_undo.clear();
    pimpl_->region_settings_undo.clear();
    pimpl_->option_slider_undo.clear();
    pimpl_->dimension_region_layout_undo.clear();
    pimpl_->dimension_undo.clear();
    pimpl_->omt_placeholder_undo.clear();
    pimpl_->region_terrain_furniture_undo.clear();
    pimpl_->forest_biome_component_undo.clear();
    pimpl_->city_undo.clear();
    pimpl_->faction_mission_undo.clear();
    pimpl_->region_settings_city_undo.clear();
    pimpl_->forest_biome_mapgen_undo.clear();
    pimpl_->token->lifecycle = handle_lifecycle::committed;
}

void worldgen_content_transaction::seal()
{
    if( !pimpl_->applied ) {
        return;
    }
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::committed;
    }
}

void worldgen_content_transaction::discard()
{
    rollback();
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_worldgen.h"

namespace cata::lua_platform
{

bool worldgen_content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void worldgen_content_transaction::rollback() {}
void worldgen_content_transaction::commit() {}
void worldgen_content_transaction::seal() {}
void worldgen_content_transaction::discard() {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
