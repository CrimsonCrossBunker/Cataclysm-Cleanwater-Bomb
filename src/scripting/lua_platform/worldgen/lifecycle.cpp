#include "scripting/lua_platform/worldgen/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

template<typename IdType, typename Registration>
bool check_finalized_registrations(
    const std::vector<Registration> &entries, const char *kind, std::string &error )
{
    for( const Registration &entry : entries ) {
        if( !IdType( entry.definition->id ).is_valid() ) {
            error = std::string( "Lua-first " ) + kind + " '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    return true;
}

bool check_finalized_region_settings(
    const std::vector<region_settings_registration> &entries, std::string &error )
{
    for( const region_settings_registration &entry : entries ) {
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
    return true;
}

template<bool Finalize, typename UndoVec, typename Registry>
void rollback_registry_undo( UndoVec &undo, Registry &registry )
{
    for( auto it = undo.rbegin(); it != undo.rend(); ++it ) {
        if( it->second ) {
            registry.restore( *it->second );
        } else {
            registry.erase( it->first );
        }
    }
    if constexpr( Finalize ) {
        if( !undo.empty() ) {
            registry.finalize();
        }
    }
    undo.clear();
}

} // namespace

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
    if( !check_finalized_registrations<region_settings_ravine_id>(
            pimpl_->region_settings_ravines, "region settings ravine", error ) ||
        !check_finalized_registrations<region_settings_lake_id>(
            pimpl_->region_settings_lakes, "region settings lake", error ) ||
        !check_finalized_registrations<region_settings_ocean_id>(
            pimpl_->region_settings_oceans, "region settings ocean", error ) ||
        !check_finalized_registrations<region_settings_forest_id>(
            pimpl_->region_settings_forests, "region settings forest", error ) ||
        !check_finalized_registrations<region_settings_river_id>(
            pimpl_->region_settings_rivers, "region settings river", error ) ||
        !check_finalized_registrations<region_settings_forest_mapgen_id>(
            pimpl_->region_settings_forest_mapgens, "region settings forest mapgen", error ) ||
        !check_finalized_registrations<region_settings_map_extras_id>(
            pimpl_->region_settings_map_extrases, "region settings map extras", error ) ||
        !check_finalized_registrations<region_settings_terrain_furniture_id>(
            pimpl_->region_settings_terrain_furnitures, "region settings terrain furniture", error ) ||
        !check_finalized_registrations<region_settings_forest_trail_id>(
            pimpl_->region_settings_forest_trails, "region settings forest trail", error ) ||
        !check_finalized_registrations<region_settings_highway_id>(
            pimpl_->region_settings_highways, "region settings highway", error ) ||
        !check_finalized_region_settings( pimpl_->region_settings, error ) ||
        !check_finalized_registrations<option_slider_id>(
            pimpl_->option_sliders, "option slider", error ) ||
        !check_finalized_registrations<dimension_region_layout_id>(
            pimpl_->dimension_region_layouts, "dimension region layout", error ) ||
        !check_finalized_registrations<dimension_id>(
            pimpl_->dimensions, "dimension", error ) ||
        !check_finalized_registrations<string_id<map_data_summary>>(
            pimpl_->omt_placeholders, "overmap terrain placeholder", error ) ||
        !check_finalized_registrations<region_terrain_furniture_id>(
            pimpl_->region_terrain_furnitures, "region terrain furniture", error ) ||
        !check_finalized_registrations<forest_biome_component_id>(
            pimpl_->forest_biome_components, "forest biome component", error ) ||
        !check_finalized_registrations<city_id>(
            pimpl_->cities, "city", error ) ||
        !check_finalized_registrations<faction_mission_id>(
            pimpl_->faction_missions, "faction mission", error ) ||
        !check_finalized_registrations<region_settings_city_id>(
            pimpl_->region_settings_cities, "region settings city", error ) ||
        !check_finalized_registrations<forest_biome_mapgen_id>(
            pimpl_->forest_biome_mapgens, "forest biome mapgen", error ) ) {
        return false;
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void worldgen_content_transaction::rollback()
{
    rollback_registry_undo<true>(
        pimpl_->omt_placeholder_undo, detail::omt_placeholder_registry() );
    rollback_registry_undo<false>(
        pimpl_->dimension_undo, detail::dimension_registry() );
    rollback_registry_undo<false>(
        pimpl_->dimension_region_layout_undo, detail::dimension_region_layout_registry() );
    rollback_registry_undo<true>(
        pimpl_->option_slider_undo, detail::option_slider_registry() );
    rollback_registry_undo<false>(
        pimpl_->region_settings_undo, detail::region_settings_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_ravine_undo, detail::region_settings_ravine_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_lake_undo, detail::region_settings_lake_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_ocean_undo, detail::region_settings_ocean_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_forest_undo, detail::region_settings_forest_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_river_undo, detail::region_settings_river_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_forest_mapgen_undo,
        detail::region_settings_forest_mapgen_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_map_extras_undo,
        detail::region_settings_map_extras_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_settings_terrain_furniture_undo,
        detail::region_settings_terrain_furniture_registry() );
    rollback_registry_undo<false>(
        pimpl_->region_settings_forest_trail_undo,
        detail::region_settings_forest_trail_registry() );
    rollback_registry_undo<false>(
        pimpl_->region_settings_highway_undo,
        detail::region_settings_highway_registry() );
    rollback_registry_undo<true>(
        pimpl_->region_terrain_furniture_undo,
        detail::region_terrain_furniture_registry() );
    rollback_registry_undo<true>(
        pimpl_->forest_biome_component_undo,
        detail::forest_biome_component_registry() );
    rollback_registry_undo<true>(
        pimpl_->city_undo, detail::city_registry() );
    rollback_registry_undo<true>(
        pimpl_->faction_mission_undo, detail::faction_mission_registry() );
    rollback_registry_undo<false>(
        pimpl_->region_settings_city_undo, detail::region_settings_city_registry() );
    rollback_registry_undo<true>(
        pimpl_->forest_biome_mapgen_undo, detail::forest_biome_mapgen_registry() );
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

#include "scripting/lua_platform/lua_platform_content_worldgen.h"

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
