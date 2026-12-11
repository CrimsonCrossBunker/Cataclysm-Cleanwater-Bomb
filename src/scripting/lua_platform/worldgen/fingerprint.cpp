#include "scripting/lua_platform/worldgen/impl.h" // IWYU pragma: keep

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

template<typename Optional>
void hash_optional( std::uint64_t &state, const Optional &value )
{
    hash_part( state, value ? "specified" : "inherit" );
    if( value ) {
        if constexpr( std::is_same_v<std::decay_t<decltype( *value )>, std::string> ) {
            hash_part( state, *value );
        } else {
            hash_part( state, std::to_string( *value ) );
        }
    }
}

template<typename Impl>
void hash_terrain_feature_regions( const Impl &self, std::uint64_t &state )
{
    for( const region_settings_ravine_registration &entry : self.region_settings_ravines ) {
        hash_part( state, "region_settings_ravine" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->num_ravines ) );
        hash_part( state, std::to_string( entry.definition->ravine_range ) );
        hash_part( state, std::to_string( entry.definition->ravine_width ) );
        hash_part( state, std::to_string( entry.definition->ravine_depth ) );
    }
    for( const region_settings_lake_registration &entry : self.region_settings_lakes ) {
        hash_part( state, "region_settings_lake" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->noise_threshold_lake ) );
        hash_part( state, std::to_string( entry.definition->lake_size_min ) );
        hash_part( state, std::to_string( entry.definition->lake_depth ) );
        hash_part( state, entry.definition->invert_lakes ? "invert" : "no_invert" );
        hash_part( state, entry.definition->surface );
        hash_part( state, entry.definition->shore );
        hash_part( state, entry.definition->interior );
        hash_part( state, entry.definition->bed );
        hash_part( state, "shore_extendable_overmap_terrain" );
        hash_part( state, std::to_string(
                       entry.definition->shore_extendable_overmap_terrain.size() ) );
        for( const std::string &oter : entry.definition->shore_extendable_overmap_terrain ) {
            hash_part( state, oter );
        }
        hash_part( state, "shore_extendable_overmap_terrain_aliases" );
        hash_part( state, std::to_string(
                       entry.definition->shore_extendable_overmap_terrain_aliases.size() ) );
        for( const region_settings_lake_alias_data &alias :
             entry.definition->shore_extendable_overmap_terrain_aliases ) {
            hash_part( state, alias.om_terrain );
            hash_part( state, alias.alias );
            hash_part( state, alias.match_type );
        }
    }
    for( const region_settings_ocean_registration &entry : self.region_settings_oceans ) {
        hash_part( state, "region_settings_ocean" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->noise_threshold_ocean ) );
        hash_part( state, std::to_string( entry.definition->ocean_size_min ) );
        hash_part( state, std::to_string( entry.definition->ocean_depth ) );
        const auto hash_optional_distance = [&state]( const std::string_view name,
        const std::optional<std::int64_t> &value ) {
            hash_part( state, name );
            hash_part( state, value ? std::to_string( *value ) : "nil" );
        };
        hash_optional_distance( "ocean_start_north", entry.definition->ocean_start_north );
        hash_optional_distance( "ocean_start_east", entry.definition->ocean_start_east );
        hash_optional_distance( "ocean_start_west", entry.definition->ocean_start_west );
        hash_optional_distance( "ocean_start_south", entry.definition->ocean_start_south );
        hash_part( state, std::to_string( entry.definition->sandy_beach_width ) );
    }
    for( const region_settings_forest_registration &entry : self.region_settings_forests ) {
        hash_part( state, "region_settings_forest" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->noise_threshold_forest ) );
        hash_part( state, std::to_string( entry.definition->noise_threshold_forest_thick ) );
        hash_part( state, std::to_string( entry.definition->noise_threshold_swamp_adjacent_water ) );
        hash_part( state, std::to_string( entry.definition->noise_threshold_swamp_isolated ) );
        hash_part( state, std::to_string( entry.definition->river_floodplain_buffer_distance_min ) );
        hash_part( state, std::to_string( entry.definition->river_floodplain_buffer_distance_max ) );
        hash_part( state, std::to_string( entry.definition->forest_threshold_limit ) );
        for( const float inc : entry.definition->forest_threshold_increase ) {
            hash_part( state, std::to_string( inc ) );
        }
    }
    for( const region_settings_river_registration &entry : self.region_settings_rivers ) {
        hash_part( state, "region_settings_river" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->river_scale ) );
        hash_part( state, std::to_string( entry.definition->river_frequency ) );
        hash_part( state, std::to_string( entry.definition->river_branch_chance ) );
        hash_part( state, std::to_string( entry.definition->river_branch_remerge_chance ) );
        hash_part( state, std::to_string( entry.definition->river_branch_scale_decrease ) );
    }
}

template<typename Impl>
void hash_mapgen_and_highway_regions( const Impl &self, std::uint64_t &state )
{
    for( const region_settings_forest_mapgen_registration &entry :
         self.region_settings_forest_mapgens ) {
        hash_part( state, "region_settings_forest_mapgen" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, "biomes" );
        hash_part( state, std::to_string( entry.definition->biomes.size() ) );
        for( const std::string &biome_id : entry.definition->biomes ) {
            hash_part( state, biome_id );
        }
    }
    for( const region_settings_map_extras_registration &entry : self.region_settings_map_extrases ) {
        hash_part( state, "region_settings_map_extras" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, "extras" );
        hash_part( state, std::to_string( entry.definition->extras.size() ) );
        for( const std::string &extra_id : entry.definition->extras ) {
            hash_part( state, extra_id );
        }
    }
    for( const region_settings_terrain_furniture_registration &entry :
         self.region_settings_terrain_furnitures ) {
        hash_part( state, "region_settings_terrain_furniture" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, "ter_furn" );
        hash_part( state, std::to_string( entry.definition->ter_furn.size() ) );
        for( const std::string &tf_id : entry.definition->ter_furn ) {
            hash_part( state, tf_id );
        }
    }
    for( const region_settings_forest_trail_registration &entry :
         self.region_settings_forest_trails ) {
        hash_part( state, "region_settings_forest_trail" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->chance ) );
        hash_part( state, std::to_string( entry.definition->border_point_chance ) );
        hash_part( state, std::to_string( entry.definition->minimum_forest_size ) );
        hash_part( state, std::to_string( entry.definition->random_point_min ) );
        hash_part( state, std::to_string( entry.definition->random_point_max ) );
        hash_part( state, std::to_string( entry.definition->random_point_size_scalar ) );
        hash_part( state, std::to_string( entry.definition->trailhead_chance ) );
        hash_part( state, std::to_string( entry.definition->trailhead_road_distance ) );
        hash_part( state, "trailheads" );
        hash_part( state, std::to_string( entry.definition->trailheads.size() ) );
        for( const auto &[special, weight] : entry.definition->trailheads ) {
            hash_part( state, special );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const region_settings_highway_registration &entry :
         self.region_settings_highways ) {
        hash_part( state, "region_settings_highway" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->width_of_segments ) );
        hash_part( state, std::to_string( entry.definition->straightness_chance ) );
        hash_part( state, entry.definition->reserved_terrain_id );
        hash_part( state, entry.definition->reserved_terrain_water_id );
        hash_part( state, entry.definition->segment_flat_special );
        hash_part( state, entry.definition->segment_ramp_special );
        hash_part( state, entry.definition->segment_road_bridge_special );
        hash_part( state, entry.definition->segment_bridge_special );
        hash_part( state, entry.definition->segment_bridge_supports_special );
        hash_part( state, entry.definition->segment_overpass_special );
        hash_part( state, entry.definition->clockwise_slant_special );
        hash_part( state, entry.definition->counterclockwise_slant_special );
        hash_part( state, entry.definition->fallback_onramp_special );
        hash_part( state, entry.definition->fallback_bend_special );
        hash_part( state, entry.definition->fallback_three_way_intersection_special );
        hash_part( state, entry.definition->fallback_four_way_intersection_special );
        hash_part( state, entry.definition->fallback_supports );

        const auto hash_building_bin = [&state]( const char *name,
        const std::vector<std::pair<std::string, std::int64_t>> &bin ) {
            hash_part( state, name );
            hash_part( state, std::to_string( bin.size() ) );
            for( const auto &[special, weight] : bin ) {
                hash_part( state, special );
                hash_part( state, std::to_string( weight ) );
            }
        };
        hash_building_bin( "four_way_intersections", entry.definition->four_way_intersections );
        hash_building_bin( "three_way_intersections", entry.definition->three_way_intersections );
        hash_building_bin( "bends", entry.definition->bends );
        hash_building_bin( "road_connections", entry.definition->road_connections );
        hash_building_bin( "interchanges", entry.definition->interchanges );
    }
}

template<typename Impl>
void hash_region_settings_and_dimensions( const Impl &self, std::uint64_t &state )
{
    for( const region_settings_registration &entry : self.region_settings ) {
        const region_settings_definition_data &value = *entry.definition;
        hash_part( state, "region_settings" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.extends );
        hash_part( state, "default_oter" );
        hash_part( state, std::to_string( value.default_oter.size() ) );
        for( const std::string &terrain : value.default_oter ) {
            hash_part( state, terrain );
        }
        hash_part( state, "default_groundcover" );
        hash_part( state, value.default_groundcover_set ? "set" : "default" );
        hash_part( state, std::to_string( value.default_groundcover.size() ) );
        for( const auto &[terrain, weight] : value.default_groundcover ) {
            hash_part( state, terrain );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, value.cities );
        hash_part( state, value.forest_composition );
        hash_optional( state, value.forest_trails );
        hash_part( state, value.weather );
        hash_optional( state, value.forests );
        hash_optional( state, value.rivers );
        hash_optional( state, value.lakes );
        hash_optional( state, value.ocean );
        hash_optional( state, value.highways );
        hash_optional( state, value.ravines );
        hash_part( state, value.map_extras );
        hash_part( state, value.terrain_furniture );
        hash_part( state, "feature_blacklist" );
        hash_part( state, value.replace_blacklist ? "replace" : "extend" );
        hash_part( state, std::to_string( value.feature_blacklist.size() ) );
        for( const std::string &flag : value.feature_blacklist ) {
            hash_part( state, flag );
        }
        hash_part( state, "feature_whitelist" );
        hash_part( state, value.replace_whitelist ? "replace" : "extend" );
        hash_part( state, std::to_string( value.feature_whitelist.size() ) );
        for( const std::string &flag : value.feature_whitelist ) {
            hash_part( state, flag );
        }
        hash_part( state, value.replace_connections ? "replace" : "extend" );
        hash_part( state, value.trail_connection );
        hash_part( state, value.sewer_connection );
        hash_part( state, value.subway_connection );
        hash_part( state, value.rail_connection );
        hash_part( state, value.intra_city_road_connection );
        hash_part( state, value.inter_city_road_connection );
        hash_optional( state, value.place_swamps );
        hash_optional( state, value.place_roads );
        hash_optional( state, value.place_railroads );
        hash_optional( state, value.place_railroads_before_roads );
        hash_optional( state, value.place_specials );
        hash_optional( state, value.neighbor_connections );
        hash_optional( state, value.max_urbanity );
        hash_optional( state, value.npc_spawn_time );
        hash_part( state, value.urbanity_increase ? "specified" : "inherit" );
        if( value.urbanity_increase ) {
            for( const float increase : *value.urbanity_increase ) {
                hash_part( state, std::to_string( increase ) );
            }
        }
    }
    for( const option_slider_registration &entry : self.option_sliders ) {
        const detail::option_slider_native_definition &value = *entry.definition;
        hash_part( state, "option_slider" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, value.id );
        hash_part( state, value.name );
        hash_part( state, value.context );
        hash_part( state, std::to_string( value.default_level ) );
        hash_part( state, std::to_string( value.levels.size() ) );
        for( const detail::option_slider_native_level &level : value.levels ) {
            hash_part( state, std::to_string( level.level ) );
            hash_part( state, level.name );
            hash_part( state, level.description );
            hash_part( state, std::to_string( level.options.size() ) );
            for( const detail::option_slider_native_option &option : level.options ) {
                hash_part( state, option.option );
                hash_part( state, option.type );
                hash_part( state, option.value );
            }
        }
    }
    for( const dimension_region_layout_registration &entry :
         self.dimension_region_layouts ) {
        hash_part( state, "dimension_region_layout" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->generation_mode );
        hash_part( state, entry.definition->uniform_region );
    }
    for( const dimension_registration &entry : self.dimensions ) {
        hash_part( state, "dimension" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->region_layout );
    }
    for( const omt_placeholder_registration &entry : self.omt_placeholders ) {
        hash_part( state, "omt_placeholder" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->grid_set ? "set" : "unset" );
        for( const std::string &row : entry.definition->grid ) {
            hash_part( state, row );
        }
    }
}

template<typename Impl>
void hash_biomes_cities_and_missions( const Impl &self, std::uint64_t &state )
{
    for( const region_terrain_furniture_registration &entry :
         self.region_terrain_furnitures ) {
        hash_part( state, "region_terrain_furniture" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->ter_id );
        hash_part( state, entry.definition->furn_id );
        hash_part( state, "replace_with_terrain" );
        hash_part( state, std::to_string( entry.definition->replace_with_terrain.size() ) );
        for( const auto &[terrain, weight] : entry.definition->replace_with_terrain ) {
            hash_part( state, terrain );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, "replace_with_furniture" );
        hash_part( state, std::to_string( entry.definition->replace_with_furniture.size() ) );
        for( const auto &[furniture, weight] : entry.definition->replace_with_furniture ) {
            hash_part( state, furniture );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const forest_biome_component_registration &entry :
         self.forest_biome_components ) {
        hash_part( state, "forest_biome_component" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->chance ) );
        hash_part( state, std::to_string( entry.definition->sequence ) );
        hash_part( state, "types" );
        hash_part( state, std::to_string( entry.definition->types.size() ) );
        for( const auto &[type, weight] : entry.definition->types ) {
            hash_part( state, type );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const city_registration &entry : self.cities ) {
        hash_part( state, "city" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->database_id ) );
        hash_part( state, entry.definition->name );
        hash_part( state, std::to_string( entry.definition->population ) );
        hash_part( state, std::to_string( entry.definition->size ) );
        hash_part( state, std::to_string( entry.definition->pos_om[0] ) );
        hash_part( state, std::to_string( entry.definition->pos_om[1] ) );
        hash_part( state, std::to_string( entry.definition->pos[0] ) );
        hash_part( state, std::to_string( entry.definition->pos[1] ) );
    }
    for( const faction_mission_registration &entry : self.faction_missions ) {
        hash_part( state, "faction_mission" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->name );
        hash_part( state, entry.definition->description );
        hash_part( state, entry.definition->skill );
        hash_part( state, entry.definition->difficulty );
        hash_part( state, entry.definition->risk );
        hash_part( state, entry.definition->activity );
        hash_part( state, entry.definition->time );
        hash_part( state, std::to_string( entry.definition->positions ) );
        hash_part( state, entry.definition->items_label );
        hash_part( state, "items_possibilities" );
        hash_part( state, std::to_string( entry.definition->items_possibilities.size() ) );
        for( const detail::authored_text &item : entry.definition->items_possibilities ) {
            hash_part( state, item );
        }
        hash_part( state, "effects" );
        hash_part( state, std::to_string( entry.definition->effects.size() ) );
        for( const detail::authored_text &eff : entry.definition->effects ) {
            hash_part( state, eff );
        }
        hash_part( state, entry.definition->footer );
    }
}

template<typename Impl>
void hash_city_settings_and_forest_mapgens( const Impl &self, std::uint64_t &state )
{
    for( const region_settings_city_registration &entry : self.region_settings_cities ) {
        hash_part( state, "region_settings_city" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, entry.definition->extends );
        hash_optional( state, entry.definition->is_megacity );
        hash_optional( state, entry.definition->city_size );
        hash_optional( state, entry.definition->city_spacing );
        hash_optional( state, entry.definition->shop_radius );
        hash_optional( state, entry.definition->shop_sigma );
        hash_optional( state, entry.definition->park_radius );
        hash_optional( state, entry.definition->park_sigma );
        hash_optional( state, entry.definition->name_snippet );
        hash_part( state, "houses" );
        hash_part( state, entry.definition->replace_houses ? "replace" : "extend" );
        hash_part( state, std::to_string( entry.definition->houses.size() ) );
        for( const auto &[special, weight] : entry.definition->houses ) {
            hash_part( state, special );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, "shops" );
        hash_part( state, entry.definition->replace_shops ? "replace" : "extend" );
        hash_part( state, std::to_string( entry.definition->shops.size() ) );
        for( const auto &[special, weight] : entry.definition->shops ) {
            hash_part( state, special );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, "parks" );
        hash_part( state, entry.definition->replace_parks ? "replace" : "extend" );
        hash_part( state, std::to_string( entry.definition->parks.size() ) );
        for( const auto &[special, weight] : entry.definition->parks ) {
            hash_part( state, special );
            hash_part( state, std::to_string( weight ) );
        }
    }
    for( const forest_biome_mapgen_registration &entry : self.forest_biome_mapgens ) {
        hash_part( state, "forest_biome_mapgen" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        hash_part( state, std::to_string( entry.definition->sparseness_adjacency_factor ) );
        hash_part( state, entry.definition->item_group );
        hash_part( state, std::to_string( entry.definition->item_group_chance ) );
        hash_part( state, std::to_string( entry.definition->item_spawn_iterations ) );
        hash_part( state, "terrains" );
        hash_part( state, std::to_string( entry.definition->terrains.size() ) );
        for( const std::string &terrain : entry.definition->terrains ) {
            hash_part( state, terrain );
        }
        hash_part( state, "components" );
        hash_part( state, std::to_string( entry.definition->components.size() ) );
        for( const std::string &component : entry.definition->components ) {
            hash_part( state, component );
        }
        hash_part( state, "groundcover" );
        hash_part( state, std::to_string( entry.definition->groundcover.size() ) );
        for( const auto &[ter, weight] : entry.definition->groundcover ) {
            hash_part( state, ter );
            hash_part( state, std::to_string( weight ) );
        }
        hash_part( state, "terrain_furniture" );
        hash_part( state, std::to_string( entry.definition->terrain_furniture.size() ) );
        for( const auto &tdf : entry.definition->terrain_furniture ) {
            hash_part( state, tdf.ter_id );
            hash_part( state, std::to_string( tdf.chance ) );
            hash_part( state, std::to_string( tdf.furniture.size() ) );
            for( const auto &[furn, weight] : tdf.furniture ) {
                hash_part( state, furn );
                hash_part( state, std::to_string( weight ) );
            }
        }
    }
}

} // namespace

void worldgen_content_transaction::append_fingerprint( std::uint64_t &state ) const
{
    hash_terrain_feature_regions( *pimpl_, state );
    hash_mapgen_and_highway_regions( *pimpl_, state );
    hash_region_settings_and_dimensions( *pimpl_, state );
    hash_biomes_cities_and_missions( *pimpl_, state );
    hash_city_settings_and_forest_mapgens( *pimpl_, state );
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_worldgen.h"

namespace cata::lua_platform
{

void worldgen_content_transaction::append_fingerprint( std::uint64_t & ) const {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
