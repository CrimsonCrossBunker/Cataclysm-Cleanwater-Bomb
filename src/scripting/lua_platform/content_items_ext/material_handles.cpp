#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void material_resistance( const std::shared_ptr<owner_token> &token,
                          material_definition_data &def,
                          const std::string &damage_id, const double value )
{
    require_building_handle( token, def, "material" );
    if( damage_id.empty() || !std::isfinite( value ) ) {
        throw std::runtime_error( "material resistance requires a damage id and finite value" );
    }
    def.resistances[damage_id] = value;
}

void material_vitamin( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                       const std::string &vitamin_id, const double value )
{
    require_building_handle( token, def, "material" );
    if( vitamin_id.empty() || !std::isfinite( value ) ) {
        throw std::runtime_error( "material vitamin requires an id and finite value" );
    }
    def.vitamins[vitamin_id] = value;
}

void material_damage_adjective( const std::shared_ptr<owner_token> &token,
                                material_definition_data &def,
                                const std::int64_t level, const sol::object &value )
{
    require_building_handle( token, def, "material" );
    authored_text parsed = read_singular_text( value, "", "material damage adjective" );
    if( level < 1 || level > 64 || parsed.empty() ) {
        throw std::runtime_error( "material damage adjective level is invalid" );
    }
    if( def.damage_adjectives.size() < static_cast<std::size_t>( level ) ) {
        def.damage_adjectives.resize( static_cast<std::size_t>( level ) );
    }
    def.damage_adjectives[static_cast<std::size_t>( level - 1 )] = std::move( parsed );
}

void material_burn( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                    const std::int64_t intensity, const bool immune,
                    const std::int64_t volume_ml_per_turn,
                    const double fuel, const double smoke, const double burned )
{
    require_building_handle( token, def, "material" );
    if( intensity < 1 || intensity > 64 || volume_ml_per_turn < 0 ||
        volume_ml_per_turn > std::numeric_limits<units::volume::value_type>::max() ||
        !std::isfinite( fuel ) || !std::isfinite( smoke ) || !std::isfinite( burned ) ) {
        throw std::runtime_error( "material burn data is outside the native range" );
    }
    if( def.burn_data.size() < static_cast<std::size_t>( intensity ) ) {
        def.burn_data.resize( static_cast<std::size_t>( intensity ) );
    }
    def.burn_data[static_cast<std::size_t>( intensity - 1 )] = {
        immune, volume_ml_per_turn, fuel, smoke, burned
    };
}

void material_burn_product( const std::shared_ptr<owner_token> &token,
                            material_definition_data &def,
                            const std::string &item_id, const double efficiency )
{
    require_building_handle( token, def, "material" );
    if( item_id.empty() || !std::isfinite( efficiency ) ) {
        throw std::runtime_error( "material burn product is invalid" );
    }
    def.burn_products.emplace_back( item_id, efficiency );
}

void material_fuel( const std::shared_ptr<owner_token> &token, material_definition_data &def,
                    const std::int64_t energy_kilojoules,
                    const sol::optional<std::string> &pump_terrain,
                    const sol::optional<bool> &perpetual )
{
    require_building_handle( token, def, "material" );
    if( energy_kilojoules < 0 ||
        energy_kilojoules > std::numeric_limits<std::int64_t>::max() / 1000000 ) {
        throw std::runtime_error( "material fuel energy is outside the native range" );
    }
    def.has_fuel = true;
    def.fuel_energy_kilojoules = energy_kilojoules;
    def.fuel_pump_terrain = pump_terrain.value_or( "t_null" );
    def.perpetual_fuel = perpetual.value_or( false );
}

void material_fuel_explosion( const std::shared_ptr<owner_token> &token,
                              material_definition_data &def,
                              const std::int64_t chance_hot, const std::int64_t chance_cold,
                              const double factor, const bool fiery, const double size_factor )
{
    require_building_handle( token, def, "material" );
    if( chance_hot < 0 || chance_hot > std::numeric_limits<int>::max() ||
        chance_cold < 0 || chance_cold > std::numeric_limits<int>::max() ||
        !std::isfinite( factor ) || !std::isfinite( size_factor ) ) {
        throw std::runtime_error( "material fuel explosion data is outside the native range" );
    }
    def.explosion_chance_hot = chance_hot;
    def.explosion_chance_cold = chance_cold;
    def.explosion_factor = factor;
    def.fiery_explosion = fiery;
    def.fuel_size_factor = size_factor;
}

std::shared_ptr<material_definition_data> build_material_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<material_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->copy_from = options.get_or( "copy_from", std::string() );
    if( !definition->copy_from.empty() ) {
        definition->damage_adjectives.clear();
    }
    const authored_text default_name{ definition->copy_from.empty() ? definition->id : "",
                                      std::nullopt };
    definition->name = read_text_option( options, "name", default_name, "material name" );
    definition->salvaged_into = options.get_or( "salvaged_into", std::string() );
    if( const sol::object rw = options["repaired_with"] ) {
        if( rw.is<sol::table>() ) {
            const std::size_t count = require_dense_array( rw.as<sol::table>(), "repaired_with", 1, 128 );
            for( std::size_t index = 1; index <= count; ++index ) {
                definition->repaired_with.push_back( rw.as<sol::table>().raw_get<std::string>( index ) );
            }
        } else {
            definition->repaired_with.push_back( rw.as<std::string>() );
        }
    }
    definition->repaired_with_name = read_text_option( options, "repaired_with_name", {},
        "material repair display name" );
    definition->bash_damage_verb = read_text_option( options, "bash_damage_verb", {},
        "material bash damage verb" );
    definition->cut_damage_verb = read_text_option( options, "cut_damage_verb", {},
        "material cut damage verb" );
    if( ( options.get<sol::object>( "bash_damage_verb" ).get_type() != sol::type::nil &&
          definition->bash_damage_verb.empty() ) ||
        ( options.get<sol::object>( "cut_damage_verb" ).get_type() != sol::type::nil &&
          definition->cut_damage_verb.empty() ) ) {
        throw std::runtime_error( "material damage verbs cannot be empty" );
    }
    definition->chip_resistance = options.get<std::optional<std::int64_t>>( "chip_resistance" );
    definition->breathability = options.get<std::optional<std::int64_t>>( "breathability" );
    definition->repair_difficulty = options.get<std::optional<std::int64_t>>( "repair_difficulty" );
    definition->density = options.get<std::optional<double>>( "density" );
    definition->sheet_thickness = options.get<std::optional<double>>( "sheet_thickness" );
    definition->specific_heat_liquid = options.get<std::optional<double>>( "specific_heat_liquid" );
    definition->specific_heat_solid = options.get<std::optional<double>>( "specific_heat_solid" );
    definition->latent_heat = options.get<std::optional<double>>( "latent_heat" );
    definition->freezing_point = options.get<std::optional<double>>( "freezing_point" );
    definition->rotting = options.get<std::optional<bool>>( "rotting" );
    definition->soft = options.get<std::optional<bool>>( "soft" );
    definition->uncomfortable = options.get<std::optional<bool>>( "uncomfortable" );
    definition->conductive = options.get<std::optional<bool>>( "conductive" );
    if( const sol::optional<std::int64_t> wind =
            options.get<sol::optional<std::int64_t>>( "wind_resistance" ) ) {
        definition->wind_resistance = *wind;
    }
    return definition;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
