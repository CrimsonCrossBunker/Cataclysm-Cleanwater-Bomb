#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_HANDLES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_HANDLES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/worldgen/types.h"

namespace cata::lua_platform::worldgen_detail
{

template<typename Data, typename Member, typename Value>
void set_building_field( const std::shared_ptr<owner_token> &token, Data &definition,
                         const char *kind, Member member, Value &&value )
{
    require_building_handle( token, definition, kind );
    definition.*member = std::forward<Value>( value );
}

template<typename Data>
std::string read_handle_id( const std::shared_ptr<owner_token> &token, const Data &definition,
                            const char *kind )
{
    require_readable_handle( token, definition, kind );
    return definition.id;
}

template<typename Registrations>
auto clone_staged_for_edit( const std::shared_ptr<owner_token> &token,
                            const Registrations &registrations, const std::string &id,
                            const char *kind )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const auto found = std::find_if(
                           registrations.rbegin(), registrations.rend(),
    [&id]( const auto & entry ) {
        return entry.definition->id == id;
    } );
    if( found == registrations.rend() ) {
        throw std::runtime_error( std::string( "edit_" ) + kind +
                                  " requires a definition staged earlier by this Mod" );
    }
    auto definition = std::make_shared < std::decay_t < decltype( *found->definition ) >> (
                          *found->definition );
    definition->registered = false;
    return definition;
}

template<typename Handle, typename Member, typename Value>
Handle &set_handle_field( Handle &self, Member member, Value &&value )
{
    set_building_field( self.token, *self.definition, Handle::kind_name, member,
                        std::forward<Value>( value ) );
    return self;
}

template<typename Handle, typename Entries>
void stage_handle_definition( const std::shared_ptr<owner_token> &tx_token,
                              const Handle &handle, Entries &entries,
                              const definition_operation operation )
{
    const char *kind = Handle::kind_name;
    if( handle.token != tx_token ) {
        throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                  " definition owned by another Mod" );
    }
    require_building_handle( handle.token, *handle.definition, kind );
    handle.definition->registered = true;
    if( operation == definition_operation::edit ) {
        const auto target = std::find_if( entries.rbegin(), entries.rend(),
        [&handle]( const auto & entry ) {
            return entry.definition->id == handle.definition->id;
        } );
        if( target == entries.rend() ) {
            handle.definition->registered = false;
            throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                      " staged earlier by this Mod" );
        }
        target->definition = handle.definition;
        return;
    }
    entries.push_back( { operation, handle.definition } );
}

// Region handle operations
void lake_noise_threshold( const std::shared_ptr<owner_token> &token,
                           region_settings_lake_definition_data &def, double value );
void lake_ter( const std::shared_ptr<owner_token> &token,
               region_settings_lake_definition_data &def,
               std::string region_settings_lake_definition_data::*member,
               const char *err, const std::string &value );
void lake_shore_extendable_terrain( const std::shared_ptr<owner_token> &token,
                                    region_settings_lake_definition_data &def, const std::string &value );
void lake_shore_extendable_alias( const std::shared_ptr<owner_token> &token,
                                  region_settings_lake_definition_data &def,
                                  const sol::object &om_terrain_or_options,
                                  sol::optional<std::string> alias,
                                  const sol::optional<std::string> &match_type );

void ocean_noise_threshold( const std::shared_ptr<owner_token> &token,
                            region_settings_ocean_definition_data &def, double value );
void ocean_start_edge( const std::shared_ptr<owner_token> &token,
                       region_settings_ocean_definition_data &def,
                       std::optional<std::int64_t> region_settings_ocean_definition_data::*member,
                       const char *field, const sol::object &value );

void forest_finite_threshold( const std::shared_ptr<owner_token> &token,
                              region_settings_forest_definition_data &def,
                              double region_settings_forest_definition_data::*member,
                              const char *err, double value );
void forest_threshold_increase( const std::shared_ptr<owner_token> &token,
                                region_settings_forest_definition_data &def,
                                const sol::table &values );

void river_scale_val( const std::shared_ptr<owner_token> &token,
                      region_settings_river_definition_data &def, std::int64_t value );
void river_finite( const std::shared_ptr<owner_token> &token,
                   region_settings_river_definition_data &def,
                   double region_settings_river_definition_data::*member,
                   const char *err, double value );

void forest_mapgen_biome( const std::shared_ptr<owner_token> &token,
                          region_settings_forest_mapgen_definition_data &def,
                          const std::string &value );
void forest_mapgen_biomes( const std::shared_ptr<owner_token> &token,
                           region_settings_forest_mapgen_definition_data &def,
                           const sol::table &values );

void map_extras_extra( const std::shared_ptr<owner_token> &token,
                       region_settings_map_extras_definition_data &def,
                       const std::string &value );
void map_extras_extras( const std::shared_ptr<owner_token> &token,
                        region_settings_map_extras_definition_data &def,
                        const sol::table &values );

void terrain_furniture_entry( const std::shared_ptr<owner_token> &token,
                              region_settings_terrain_furniture_definition_data &def,
                              const std::string &value );
void terrain_furniture_table( const std::shared_ptr<owner_token> &token,
                              region_settings_terrain_furniture_definition_data &def,
                              const sol::table &values );

void forest_trail_trailhead( const std::shared_ptr<owner_token> &token,
                             region_settings_forest_trail_definition_data &def,
                             const std::string &special_id, std::int64_t weight );

void highway_straightness( const std::shared_ptr<owner_token> &token,
                           region_settings_highway_definition_data &def, double value );
void highway_weighted( const std::shared_ptr<owner_token> &token,
                       region_settings_highway_definition_data &def,
                       std::vector<std::pair<std::string, std::int64_t>>
                       region_settings_highway_definition_data::*member,
                       const char *err, const std::string &special_id, std::int64_t weight );

void region_settings_default_oter( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def, const sol::table &values );
void region_settings_default_groundcover( const std::shared_ptr<owner_token> &token,
        region_settings_definition_data &def, const sol::table &values );
void region_settings_groundcover( const std::shared_ptr<owner_token> &token,
                                  region_settings_definition_data &def,
                                  const std::string &terrain_id, std::int64_t weight );
void region_settings_feature_flag( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def,
                                   std::vector<std::string> region_settings_definition_data::*member,
                                   const std::string &flag );
void region_settings_profile( const std::shared_ptr<owner_token> &token,
                              region_settings_definition_data &def,
                              std::optional<std::string> region_settings_definition_data::*member,
                              const char *field, const sol::object &value );
void region_settings_max_urbanity( const std::shared_ptr<owner_token> &token,
                                   region_settings_definition_data &def, double value );
void region_settings_urbanity_increase( const std::shared_ptr<owner_token> &token,
                                        region_settings_definition_data &def,
                                        const sol::table &values );

// World handle operations
void option_slider_levels( const std::shared_ptr<owner_token> &token,
                           detail::option_slider_native_definition &def, const sol::table &values );
void option_slider_level( const std::shared_ptr<owner_token> &token,
                          detail::option_slider_native_definition &def, const sol::table &value );
void omt_placeholder_grid( const std::shared_ptr<owner_token> &token,
                           omt_placeholder_definition_data &def, const sol::table &values );
void rtf_replace_terrain( const std::shared_ptr<owner_token> &token,
                          region_terrain_furniture_definition_data &def,
                          const std::string &terrain_id, std::int64_t weight );
void rtf_replace_furniture( const std::shared_ptr<owner_token> &token,
                            region_terrain_furniture_definition_data &def,
                            const std::string &furniture_id, std::int64_t weight );
void fbc_type( const std::shared_ptr<owner_token> &token,
               forest_biome_component_definition_data &def,
               const std::string &ter_furn_id, std::int64_t weight );
void city_database_id( const std::shared_ptr<owner_token> &token,
                       city_definition_data &def, std::int64_t value );
void city_population( const std::shared_ptr<owner_token> &token,
                      city_definition_data &def, std::int64_t value );
void city_size( const std::shared_ptr<owner_token> &token,
                city_definition_data &def, std::int64_t value );
void city_pos_om( const std::shared_ptr<owner_token> &token,
                  city_definition_data &def, std::int64_t x, std::int64_t y );
void city_pos_om_table( const std::shared_ptr<owner_token> &token,
                        city_definition_data &def, const sol::table &table );
void city_pos( const std::shared_ptr<owner_token> &token,
               city_definition_data &def, std::int64_t x, std::int64_t y );
void city_pos_table( const std::shared_ptr<owner_token> &token,
                     city_definition_data &def, const sol::table &table );
void fm_text( const std::shared_ptr<owner_token> &token,
              faction_mission_definition_data &def,
              detail::authored_text faction_mission_definition_data::*member,
              const char *field, const sol::object &value );
void fm_positions( const std::shared_ptr<owner_token> &token,
                   faction_mission_definition_data &def, std::int64_t value );
void fm_append_text( const std::shared_ptr<owner_token> &token,
                     faction_mission_definition_data &def,
                     std::vector<detail::authored_text> faction_mission_definition_data::*member,
                     const char *field, const char *empty_err, const char *limit_err,
                     const sol::object &value );
void fm_set_texts( const std::shared_ptr<owner_token> &token,
                   faction_mission_definition_data &def,
                   std::vector<detail::authored_text> faction_mission_definition_data::*member,
                   const char *desc, const sol::table &table );
void rsc_city_size( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def, std::int64_t value );
void rsc_city_spacing( const std::shared_ptr<owner_token> &token,
                       region_settings_city_definition_data &def, std::int64_t value );
void rsc_nonneg( const std::shared_ptr<owner_token> &token,
                 region_settings_city_definition_data &def,
                 std::optional<std::int64_t> region_settings_city_definition_data::*member,
                 const char *err, std::int64_t value );
void rsc_bin_entry( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def,
                    std::vector<std::pair<std::string, std::int64_t>>
                    region_settings_city_definition_data::*member,
                    const char *err, const std::string &special_id, std::int64_t weight );
void rsc_bin_table( const std::shared_ptr<owner_token> &token,
                    region_settings_city_definition_data &def,
                    std::vector<std::pair<std::string, std::int64_t>>
                    region_settings_city_definition_data::*member,
                    bool region_settings_city_definition_data::*replace_member,
                    const char *label, const sol::table &table );
void fbm_sparseness( const std::shared_ptr<owner_token> &token,
                     forest_biome_mapgen_definition_data &def, std::int64_t value );
void fbm_nonneg( const std::shared_ptr<owner_token> &token,
                 forest_biome_mapgen_definition_data &def,
                 std::int64_t forest_biome_mapgen_definition_data::*member,
                 const char *err, std::int64_t value );
void fbm_terrain( const std::shared_ptr<owner_token> &token,
                  forest_biome_mapgen_definition_data &def, const std::string &value );
void fbm_terrains( const std::shared_ptr<owner_token> &token,
                   forest_biome_mapgen_definition_data &def, const sol::table &table );
void fbm_component( const std::shared_ptr<owner_token> &token,
                    forest_biome_mapgen_definition_data &def, const std::string &value );
void fbm_components( const std::shared_ptr<owner_token> &token,
                     forest_biome_mapgen_definition_data &def, const sol::table &table );
void fbm_groundcover_entry( const std::shared_ptr<owner_token> &token,
                            forest_biome_mapgen_definition_data &def,
                            const std::string &ter_id, std::int64_t weight );
void fbm_groundcover( const std::shared_ptr<owner_token> &token,
                      forest_biome_mapgen_definition_data &def, const sol::table &table );
void fbm_terrain_furniture_entry( const std::shared_ptr<owner_token> &token,
                                  forest_biome_mapgen_definition_data &def,
                                  const std::string &ter_id, std::int64_t chance,
                                  const sol::table &furniture_table );
void fbm_terrain_furniture_table( const std::shared_ptr<owner_token> &token,
                                  forest_biome_mapgen_definition_data &def,
                                  const sol::table &table );

// Builders
std::shared_ptr<region_settings_ravine_definition_data> build_region_settings_ravine(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_lake_definition_data> build_region_settings_lake(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_ocean_definition_data> build_region_settings_ocean(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_forest_definition_data> build_region_settings_forest(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_river_definition_data> build_region_settings_river(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_forest_mapgen_definition_data> build_region_settings_forest_mapgen(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_map_extras_definition_data> build_region_settings_map_extras(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_terrain_furniture_definition_data>
build_region_settings_terrain_furniture(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_forest_trail_definition_data> build_region_settings_forest_trail(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_highway_definition_data> build_region_settings_highway(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_definition_data> build_region_settings(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<detail::option_slider_native_definition> build_option_slider(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<detail::dimension_region_layout_native_definition> build_dimension_region_layout(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<detail::dimension_native_definition> build_dimension(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<omt_placeholder_definition_data> build_omt_placeholder(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_terrain_furniture_definition_data> build_region_terrain_furniture(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<forest_biome_component_definition_data> build_forest_biome_component(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<city_definition_data> build_city(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<faction_mission_definition_data> build_faction_mission(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<region_settings_city_definition_data> build_region_settings_city(
    const std::shared_ptr<owner_token> &token, const sol::table &options );
std::shared_ptr<forest_biome_mapgen_definition_data> build_forest_biome_mapgen(
    const std::shared_ptr<owner_token> &token, const sol::table &options );

} // namespace cata::lua_platform::worldgen_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLDGEN_HANDLES_H
