#include "domains/worldgen/regional_settings.h"

#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/map_extras.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"

class mapgendata;

/** SETTING FACTORY */
namespace
{
generic_factory<region_settings_river> region_settings_river_factory( "region_settings_river" );
generic_factory<region_settings_lake> region_settings_lake_factory( "region_settings_lake" );
generic_factory<region_settings_ocean> region_settings_ocean_factory( "region_settings_ocean" );
generic_factory<region_settings_ravine> region_settings_ravine_factory( "region_settings_ravine" );
generic_factory<region_settings_forest> region_settings_forest_factory( "region_settings_forest" );
generic_factory<region_settings_highway>
region_settings_highway_factory( "region_settings_highway" );
generic_factory<region_settings_forest_trail>
region_settings_forest_trail_factory( "region_settings_forest_trail" );
generic_factory<region_settings_city> region_settings_city_factory( "region_settings_city" );
generic_factory<region_settings_terrain_furniture>
region_settings_terrain_furniture_factory( "region_settings_terrain_furniture" );
generic_factory<region_terrain_furniture>
region_terrain_furniture_factory( "region_terrain_furniture" );
generic_factory<region_settings_forest_mapgen>
region_settings_forest_mapgen_factory( "region_settings_forest_mapgen" );
generic_factory<region_settings_map_extras>
region_settings_map_extras_factory( "region_settings_map_extras" );
generic_factory<forest_biome_component> forest_biome_feature_factory( "forest_biome_component" );
generic_factory<forest_biome_mapgen> forest_biome_mapgen_factory( "forest_biome_mapgen" );
generic_factory<map_extra_collection> map_extra_collection_factory( "map_extra_collection" );
generic_factory<region_settings> region_settings_factory( "region_settings_new" );
} // namespace

generic_factory<map_extra_collection> &
ccb::domains::registries::map_extra_collection_registry()
{
    return map_extra_collection_factory;
}

generic_factory<region_settings_ravine> &
ccb::domains::registries::region_settings_ravine_registry()
{
    return region_settings_ravine_factory;
}

generic_factory<region_settings_lake> &
ccb::domains::registries::region_settings_lake_registry()
{
    return region_settings_lake_factory;
}

generic_factory<region_settings_ocean> &
ccb::domains::registries::region_settings_ocean_registry()
{
    return region_settings_ocean_factory;
}

generic_factory<region_settings_forest> &
ccb::domains::registries::region_settings_forest_registry()
{
    return region_settings_forest_factory;
}

generic_factory<region_settings_river> &
ccb::domains::registries::region_settings_river_registry()
{
    return region_settings_river_factory;
}

generic_factory<region_settings_forest_mapgen> &
ccb::domains::registries::region_settings_forest_mapgen_registry()
{
    return region_settings_forest_mapgen_factory;
}

generic_factory<region_settings_map_extras> &
ccb::domains::registries::region_settings_map_extras_registry()
{
    return region_settings_map_extras_factory;
}

generic_factory<region_settings_terrain_furniture> &
ccb::domains::registries::region_settings_terrain_furniture_registry()
{
    return region_settings_terrain_furniture_factory;
}

generic_factory<region_settings_forest_trail> &
ccb::domains::registries::region_settings_forest_trail_registry()
{
    return region_settings_forest_trail_factory;
}

generic_factory<region_settings_highway> &
ccb::domains::registries::region_settings_highway_registry()
{
    return region_settings_highway_factory;
}

generic_factory<region_terrain_furniture> &
ccb::domains::registries::region_terrain_furniture_registry()
{
    return region_terrain_furniture_factory;
}

generic_factory<forest_biome_component> &
ccb::domains::registries::forest_biome_component_registry()
{
    return forest_biome_feature_factory;
}

generic_factory<region_settings_city> &
ccb::domains::registries::region_settings_city_registry()
{
    return region_settings_city_factory;
}

generic_factory<forest_biome_mapgen> &
ccb::domains::registries::forest_biome_mapgen_registry()
{
    return forest_biome_mapgen_factory;
}

generic_factory<region_settings> &
ccb::domains::registries::region_settings_registry()
{
    return region_settings_factory;
}

/** OBJ */
template<>
const region_settings_river &string_id<region_settings_river>::obj() const
{
    return region_settings_river_factory.obj( *this );
}
template<>
const region_settings_lake &string_id<region_settings_lake>::obj() const
{
    return region_settings_lake_factory.obj( *this );
}
template<>
const region_settings_ocean &string_id<region_settings_ocean>::obj() const
{
    return region_settings_ocean_factory.obj( *this );
}
template<>
const region_settings_ravine &string_id<region_settings_ravine>::obj() const
{
    return region_settings_ravine_factory.obj( *this );
}
template<>
const region_settings_forest &string_id<region_settings_forest>::obj() const
{
    return region_settings_forest_factory.obj( *this );
}
template<>
const region_settings_highway &string_id<region_settings_highway>::obj() const
{
    return region_settings_highway_factory.obj( *this );
}
template<>
const region_settings_forest_trail &string_id<region_settings_forest_trail>::obj() const
{
    return region_settings_forest_trail_factory.obj( *this );
}
template<>
const region_settings_city &string_id<region_settings_city>::obj() const
{
    return region_settings_city_factory.obj( *this );
}
template<>
const region_settings_terrain_furniture &string_id<region_settings_terrain_furniture>::obj() const
{
    return region_settings_terrain_furniture_factory.obj( *this );
}
template<>
const region_terrain_furniture &string_id<region_terrain_furniture>::obj() const
{
    return region_terrain_furniture_factory.obj( *this );
}
template<>
const region_settings_forest_mapgen &string_id<region_settings_forest_mapgen>::obj() const
{
    return region_settings_forest_mapgen_factory.obj( *this );
}
template<>
const region_settings_map_extras &string_id<region_settings_map_extras>::obj() const
{
    return region_settings_map_extras_factory.obj( *this );
}
template<>
const forest_biome_component &string_id<forest_biome_component>::obj() const
{
    return forest_biome_feature_factory.obj( *this );
}
template<>
const forest_biome_mapgen &string_id<forest_biome_mapgen>::obj() const
{
    return forest_biome_mapgen_factory.obj( *this );
}
template<>
const region_settings &string_id<region_settings>::obj() const
{
    return region_settings_factory.obj( *this );
}
template<>
const map_extra_collection &string_id<map_extra_collection>::obj() const
{
    return map_extra_collection_factory.obj( *this );
}

/** IS_VALID */
template<>
bool string_id<region_settings_river>::is_valid() const
{
    return region_settings_river_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_lake>::is_valid() const
{
    return region_settings_lake_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_ocean>::is_valid() const
{
    return region_settings_ocean_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_ravine>::is_valid() const
{
    return region_settings_ravine_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_forest>::is_valid() const
{
    return region_settings_forest_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_highway>::is_valid() const
{
    return region_settings_highway_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_forest_trail>::is_valid() const
{
    return region_settings_forest_trail_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_city>::is_valid() const
{
    return region_settings_city_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_terrain_furniture>::is_valid() const
{
    return region_settings_terrain_furniture_factory.is_valid( *this );
}
template<>
bool string_id<region_terrain_furniture>::is_valid() const
{
    return region_terrain_furniture_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_forest_mapgen>::is_valid() const
{
    return region_settings_forest_mapgen_factory.is_valid( *this );
}
template<>
bool string_id<region_settings_map_extras>::is_valid() const
{
    return region_settings_map_extras_factory.is_valid( *this );
}
template<>
bool string_id<forest_biome_component>::is_valid() const
{
    return forest_biome_feature_factory.is_valid( *this );
}
template<>
bool string_id<forest_biome_mapgen>::is_valid() const
{
    return forest_biome_mapgen_factory.is_valid( *this );
}
template<>
bool string_id<map_extra_collection>::is_valid() const
{
    return map_extra_collection_factory.is_valid( *this );
}
template<>
bool string_id<region_settings>::is_valid() const
{
    return region_settings_factory.is_valid( *this );
}

/** INIT LOAD */
void region_settings_river::load_region_settings_river( const JsonObject &jo,
        const std::string &src )
{
    region_settings_river_factory.load( jo, src );
}
void region_settings_lake::load_region_settings_lake( const JsonObject &jo, const std::string &src )
{
    region_settings_lake_factory.load( jo, src );
}
void region_settings_ocean::load_region_settings_ocean( const JsonObject &jo,
        const std::string &src )
{
    region_settings_ocean_factory.load( jo, src );
}
void region_settings_ravine::load_region_settings_ravine( const JsonObject &jo,
        const std::string &src )
{
    region_settings_ravine_factory.load( jo, src );
}
void region_settings_forest::load_region_settings_forest( const JsonObject &jo,
        const std::string &src )
{
    region_settings_forest_factory.load( jo, src );
}
void region_settings_highway::load_region_settings_highway( const JsonObject &jo,
        const std::string &src )
{
    region_settings_highway_factory.load( jo, src );
}
void region_settings_forest_trail::load_region_settings_forest_trail( const JsonObject &jo,
        const std::string &src )
{
    region_settings_forest_trail_factory.load( jo, src );
}
void region_settings_city::load_region_settings_city( const JsonObject &jo,
        const std::string &src )
{
    region_settings_city_factory.load( jo, src );
}
void region_settings_terrain_furniture::load_region_settings_terrain_furniture(
    const JsonObject &jo,
    const std::string &src )
{
    region_settings_terrain_furniture_factory.load( jo, src );
}
void region_terrain_furniture::load_region_terrain_furniture( const JsonObject &jo,
        const std::string &src )
{
    region_terrain_furniture_factory.load( jo, src );
}
void region_settings_forest_mapgen::load_region_settings_forest_mapgen( const JsonObject &jo,
        const std::string &src )
{
    region_settings_forest_mapgen_factory.load( jo, src );
}
void region_settings_map_extras::load_region_settings_map_extras( const JsonObject &jo,
        const std::string &src )
{
    region_settings_map_extras_factory.load( jo, src );
}
void forest_biome_component::load_forest_biome_feature( const JsonObject &jo,
        const std::string &src )
{
    forest_biome_feature_factory.load( jo, src );
}
void forest_biome_mapgen::load_forest_biome_mapgen( const JsonObject &jo,
        const std::string &src )
{
    forest_biome_mapgen_factory.load( jo, src );
}
void map_extra_collection::load_map_extra_collection( const JsonObject &jo,
        const std::string &src )
{
    map_extra_collection_factory.load( jo, src );
}
void region_settings::load_region_settings( const JsonObject &jo,
        const std::string &src )
{
    region_settings_factory.load( jo, src );
}

/** UNLOAD (RESET) */
void region_settings_river::reset()
{
    region_settings_river_factory.reset();
}
void region_settings_lake::reset()
{
    region_settings_lake_factory.reset();
}
void region_settings_ocean::reset()
{
    region_settings_ocean_factory.reset();
}
void region_settings_ravine::reset()
{
    region_settings_ravine_factory.reset();
}
void region_settings_forest::reset()
{
    region_settings_forest_factory.reset();
}
void region_settings_highway::reset()
{
    region_settings_highway_factory.reset();
}
void region_settings_forest_trail::reset()
{
    region_settings_forest_trail_factory.reset();
}
void region_settings_city::reset()
{
    region_settings_city_factory.reset();
}
void region_settings_terrain_furniture::reset()
{
    region_settings_terrain_furniture_factory.reset();
}
void region_terrain_furniture::reset()
{
    region_terrain_furniture_factory.reset();
}
void region_settings_forest_mapgen::reset()
{
    region_settings_forest_mapgen_factory.reset();
}
void region_settings_map_extras::reset()
{
    region_settings_map_extras_factory.reset();
}
void forest_biome_component::reset()
{
    forest_biome_feature_factory.reset();
}
void forest_biome_mapgen::reset()
{
    forest_biome_mapgen_factory.reset();
}
void map_extra_collection::reset()
{
    map_extra_collection_factory.reset();
}
void region_settings::reset()
{
    region_settings_factory.reset();
}

void region_settings::finalize()
{
    if( finalized ) {
        return;
    }
    // So the data definition goes from z = OVERMAP_HEIGHT to z = OVERMAP_DEPTH
    std::reverse( default_oter.begin(), default_oter.end() );
    finalized = true;
}

void region_settings::finalize_all()
{
    forest_biome_feature_factory.finalize();

    forest_biome_mapgen_factory.finalize();
    region_terrain_furniture_factory.finalize();
    map_extra_collection_factory.finalize();

    region_settings_river_factory.finalize();
    region_settings_lake_factory.finalize();
    region_settings_ocean_factory.finalize();
    region_settings_ravine_factory.finalize();
    region_settings_forest_factory.finalize();
    region_settings_highway_factory.finalize();
    region_settings_forest_trail_factory.finalize();
    region_settings_forest_mapgen_factory.finalize();
    region_settings_city_factory.finalize();
    region_settings_map_extras_factory.finalize();
    region_settings_terrain_furniture_factory.finalize();

    region_settings_factory.finalize();

    if( !DEFAULT_REGION.is_valid() ) {
        debugmsg( "id: `default` region settings were not loaded or failed to load" );
    }
}
