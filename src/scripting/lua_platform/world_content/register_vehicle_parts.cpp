#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

std::map<std::string, int> read_vpart_integer_map( const sol::table &source,
        const char *description )
{
    std::map<std::string, int> result;
    for( const auto &entry : source ) {
        if( entry.first.get_type() != sol::type::string ||
            !entry.second.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " must map string ids to integers" );
        }
        result[entry.first.as<std::string>()] = entry.second.as<int>();
    }
    return result;
}

void read_vpart_requirement( const sol::optional<sol::table> &source,
                             vpart_requirement_data &target )
{
    if( !source ) {
        return;
    }
    target.id = source->get_or( "id", std::string() );
    target.multiplier = source->get_or( "multiplier", 1 );
    if( const sol::optional<sol::table> requirements =
            source->get<sol::optional<sol::table>>( "using" ) ) {
        for( const sol::table &requirement : read_dense_array<sol::table>(
                 *requirements, "vehicle part requirements" ) ) {
            target.using_requirements.emplace_back(
                requirement.get_or( "id", std::string() ),
                requirement.get_or( "multiplier", 1 ) );
        }
    }
    target.time_minutes = source->get_or( "time_minutes", -1 );
    if( const sol::optional<sol::table> skills =
            source->get<sol::optional<sol::table>>( "skills" ) ) {
        for( const auto &entry : *skills ) {
            target.skills[entry.first.as<std::string>()] = entry.second.as<int>();
        }
    }
}

void read_vpart_scalars_and_patches( const sol::table &options, vehicle_part_data &value )
{
    value.id = options.get_or( "id", std::string() );
    value.copy_from = options.get_or( "copy_from", std::string() );
    value.name = read_optional_authored_text( options, "name" );
    value.description = read_optional_authored_text( options, "description" );
    value.item = read_optional<std::string>( options, "item" );
    value.remove_as = read_optional<std::string>( options, "remove_as" );
    value.location = read_optional<std::string>( options, "location" );
    value.looks_like = read_optional<std::string>( options, "looks_like" );
    value.color = read_optional<std::string>( options, "color" );
    value.broken_color = read_optional<std::string>( options, "broken_color" );
    value.fuel_type = read_optional<std::string>( options, "fuel_type" );
    value.default_ammo = read_optional<std::string>( options, "default_ammo" );
    value.durability = read_optional<int>( options, "durability" );
    value.size_ml = read_optional<int>( options, "size_ml" );
    value.folded_volume_ml = read_optional<int>( options, "folded_volume_ml" );
    value.damage_modifier = read_optional<int>( options, "damage_modifier" );
    value.power_watts = read_optional<int>( options, "power_watts" );
    value.epower_watts = read_optional<int>( options, "epower_watts" );
    value.energy_consumption_watts =
        read_optional<int>( options, "energy_consumption_watts" );
    value.balloon_height = read_optional<float>( options, "balloon_height" );
    value.backfire_threshold = read_optional<float>( options, "backfire_threshold" );
    value.backfire_frequency = read_optional<int>( options, "backfire_frequency" );
    value.damaged_power_factor = read_optional<float>( options, "damaged_power_factor" );
    value.noise_factor = read_optional<int>( options, "noise_factor" );
    value.m2c = read_optional<int>( options, "m2c" );
    value.muscle_power_factor = read_optional<int>( options, "muscle_power_factor" );
    value.bonus = read_optional<int>( options, "bonus" );
    value.cargo_weight_modifier = read_optional<int>( options, "cargo_weight_modifier" );
    value.cargo_spoil_multiplier = read_optional<int>( options, "cargo_spoil_multiplier" );
    value.comfort = read_optional<int>( options, "comfort" );
    value.floor_bedding_warmth_celsius = read_optional<double>(
            options, "floor_bedding_warmth_celsius" );
    value.bonus_fire_warmth_feet_celsius = read_optional<double>(
            options, "bonus_fire_warmth_feet_celsius" );
    value.default_tint_color = read_optional<std::string>(
                                   options, "default_tint_color" );
    value.activation_handler = options.get_or( "on_activate", std::string() );
    if( const sol::optional<sol::table> light_color =
            options.get<sol::optional<sol::table>>( "light_color" ) ) {
        const std::vector<int> channels = read_dense_array<int>(
                                              *light_color, "vehicle part light color" );
        if( channels.size() != 3 ) {
            throw std::invalid_argument(
                "vehicle part light_color must have red, green, and blue channels" );
        }
        value.light_color = std::array<int, 3> { channels[0], channels[1], channels[2] };
    }
    if( const sol::optional<sol::table> categories =
            options.get<sol::optional<sol::table>>( "categories" ) ) {
        value.categories = read_string_set( categories, "vehicle part categories" );
    }
    if( const sol::optional<sol::table> flags =
            options.get<sol::optional<sol::table>>( "flags" ) ) {
        value.flags = read_string_set( flags, "vehicle part flags" );
    }
    if( const sol::optional<sol::table> emissions =
            options.get<sol::optional<sol::table>>( "emissions" ) ) {
        value.emissions = read_string_set( emissions, "vehicle part emissions" );
    }
    if( const sol::optional<sol::table> exhaust =
            options.get<sol::optional<sol::table>>( "exhaust" ) ) {
        value.exhaust = read_string_set( exhaust, "vehicle part exhaust emissions" );
    }
    if( const sol::optional<sol::table> patch =
            options.get<sol::optional<sol::table>>( "patch" ) ) {
        static const std::set<std::string> patch_fields = {
            "extend_categories", "delete_categories", "extend_flags",
            "delete_flags", "extend_emissions", "delete_emissions",
            "extend_exhaust", "delete_exhaust"
        };
        require_known_table_keys( *patch, patch_fields, "vehicle part patch" );
        value.extend_categories = read_string_set(
                                      patch->get<sol::optional<sol::table>>(
                                          "extend_categories" ),
                                      "vehicle part patch.extend_categories" );
        value.delete_categories = read_string_set(
                                      patch->get<sol::optional<sol::table>>(
                                          "delete_categories" ),
                                      "vehicle part patch.delete_categories" );
        value.extend_flags = read_string_set(
                                 patch->get<sol::optional<sol::table>>(
                                     "extend_flags" ),
                                 "vehicle part patch.extend_flags" );
        value.delete_flags = read_string_set(
                                 patch->get<sol::optional<sol::table>>(
                                     "delete_flags" ),
                                 "vehicle part patch.delete_flags" );
        value.extend_emissions = read_string_set(
                                     patch->get<sol::optional<sol::table>>(
                                         "extend_emissions" ),
                                     "vehicle part patch.extend_emissions" );
        value.delete_emissions = read_string_set(
                                     patch->get<sol::optional<sol::table>>(
                                         "delete_emissions" ),
                                     "vehicle part patch.delete_emissions" );
        value.extend_exhaust = read_string_set(
                                   patch->get<sol::optional<sol::table>>(
                                       "extend_exhaust" ),
                                   "vehicle part patch.extend_exhaust" );
        value.delete_exhaust = read_string_set(
                                   patch->get<sol::optional<sol::table>>(
                                       "delete_exhaust" ),
                                   "vehicle part patch.delete_exhaust" );
    }
}

void read_vpart_variants_and_tools( const sol::table &options, vehicle_part_data &value )
{
    if( const sol::optional<sol::table> fuel_options =
            options.get<sol::optional<sol::table>>( "fuel_options" ) ) {
        value.fuel_options = read_string_vector(
                                 fuel_options, "vehicle part fuel options" );
        value.fuel_options_set = true;
    }
    if( const sol::optional<sol::table> exclusions =
            options.get<sol::optional<sol::table>>( "engine_exclusions" ) ) {
        value.engine_exclusions = read_string_set(
                                      exclusions, "vehicle part engine exclusions" );
    }
    value.breaks_into = options.get_or( "breaks_into", std::string() );
    if( const sol::optional<sol::table> reductions =
            options.get<sol::optional<sol::table>>( "damage_reduction" ) ) {
        value.damage_reduction_set = true;
        for( const auto &entry : *reductions ) {
            value.damage_reduction[entry.first.as<std::string>()] = entry.second.as<float>();
        }
    }
    if( const sol::optional<sol::table> variants =
            options.get<sol::optional<sol::table>>( "variants" ) ) {
        value.variants.emplace();
        for( const sol::table &variant : read_dense_array<sol::table>( *variants,
                "vehicle part variants" ) ) {
            value.variants->push_back( {
                variant.get_or( "id", std::string() ),
                variant.get_or( "label", std::string() ),
                variant.get_or( "symbols", std::string( "?" ) ),
                variant.get_or( "broken_symbols", std::string( "?" ) )
            } );
        }
    }
    if( const sol::optional<sol::table> bases =
            options.get<sol::optional<sol::table>>( "variant_bases" ) ) {
        value.variant_bases.emplace();
        for( const sol::table &base : read_dense_array<sol::table>(
                 *bases, "vehicle part variant bases" ) ) {
            value.variant_bases->emplace_back(
                base.get_or( "id", std::string() ),
                base.get_or( "label", std::string() ) );
        }
    }
    if( const sol::optional<sol::table> enchantments =
            options.get<sol::optional<sol::table>>( "enchantments" ) ) {
        value.enchantments = read_string_vector(
                                 enchantments, "vehicle part enchantments" );
    }
    if( const sol::optional<sol::table> qualities =
            options.get<sol::optional<sol::table>>( "qualities" ) ) {
        value.qualities = read_vpart_integer_map( *qualities, "vehicle part qualities" );
    }
    if( const sol::optional<sol::table> tools =
            options.get<sol::optional<sol::table>>( "pseudo_tools" ) ) {
        value.pseudo_tools.emplace();
        for( const sol::table &tool : read_dense_array<sol::table>(
                 *tools, "vehicle part pseudo tools" ) ) {
            const std::string hotkey = tool.get_or( "hotkey", std::string() );
            value.pseudo_tools->push_back( {
                tool.get_or( "id", std::string() ),
                hotkey.empty() ? -1 : static_cast<unsigned char>( hotkey.front() )
            } );
        }
    }
    if( const sol::optional<sol::table> tools =
            options.get<sol::optional<sol::table>>( "folding_tools" ) ) {
        value.folding_tools = read_string_vector(
                                  tools, "vehicle part folding tools" );
    }
    if( const sol::optional<sol::table> tools =
            options.get<sol::optional<sol::table>>( "unfolding_tools" ) ) {
        value.unfolding_tools = read_string_vector(
                                    tools, "vehicle part unfolding tools" );
    }
    value.folding_time_seconds = read_optional<std::int64_t>(
                                     options, "folding_time_seconds" );
    value.unfolding_time_seconds = read_optional<std::int64_t>(
                                       options, "unfolding_time_seconds" );
}

void read_vpart_fuel_economy( const sol::table &options, vpart_powertrain_data &target )
{
    const auto economy = read_optional<sol::table>( options, "typical_fuel_economy" );
    if( !economy ) {
        return;
    }
    require_known_table_keys( *economy, { "mass_kg", "litres_per_100km" },
                              "vehicle part typical fuel economy" );
    const auto mass = read_optional<double>( *economy, "mass_kg" );
    const auto consumption = read_optional<double>( *economy, "litres_per_100km" );
    if( !mass || *mass <= 0 || *mass > std::numeric_limits<int>::max() ||
        std::trunc( *mass ) != *mass || !consumption ||
        !std::isfinite( *consumption ) || *consumption <= 0 ) {
        throw std::invalid_argument(
            "vehicle part typical fuel economy requires a positive integer mass_kg "
            "and positive finite litres_per_100km" );
    }
    target.typical_fuel_economy =
        engine_fuel_economy{ static_cast<int>( *mass ), *consumption };
}

void read_vpart_acceleration_ref( const sol::table &options, vpart_powertrain_data &target )
{
    const auto reference = read_optional<sol::table>( options, "typical_acceleration" );
    if( !reference ) {
        return;
    }
    require_known_table_keys(
        *reference, { "mass_kg", "zero_to_100_kmh_seconds", "vehicle", "transmission", "source" },
        "acceleration reference" );
    engine_acceleration_reference ref;
    const double mass = reference->get_or( "mass_kg", 0.0 );
    if( !std::isfinite( mass ) || mass <= 0 || mass > std::numeric_limits<int>::max() ||
        std::trunc( mass ) != mass ) {
        throw std::invalid_argument( "acceleration reference mass_kg must be a positive integer" );
    }
    ref.mass_kg = static_cast<int>( mass );
    ref.zero_to_100_kmh_seconds = reference->get_or( "zero_to_100_kmh_seconds", 0.0 );
    ref.vehicle = reference->get_or( "vehicle", std::string() );
    ref.transmission = reference->get_or( "transmission", std::string() );
    ref.source = reference->get_or( "source", std::string() );
    if( ref.mass_kg <= 0 || !std::isfinite( ref.zero_to_100_kmh_seconds ) ||
        ref.zero_to_100_kmh_seconds <= 0 || ref.transmission.empty() ) {
        throw std::invalid_argument(
            "acceleration reference requires positive mass/time and transmission" );
    }
    target.typical_acceleration = std::move( ref );
}

void read_vpart_transmission( const sol::table &options, vpart_powertrain_data &target )
{
    const auto gearbox = read_optional<sol::table>( options, "transmission" );
    if( !gearbox ) {
        return;
    }
    require_known_table_keys(
        *gearbox,
        { "type", "ratios", "final_drive", "reverse_ratio", "efficiency",
          "shift_seconds", "cvt_min_ratio", "cvt_max_ratio" },
        "transmission" );
    vpslot_transmission box;
    box.type = gearbox->get_or( "type", box.type );
    if( const auto ratios = read_optional<sol::table>( *gearbox, "ratios" ) ) {
        box.ratios = read_dense_array<double>( *ratios, "transmission ratios" );
    }
    box.final_drive = gearbox->get_or( "final_drive", box.final_drive );
    box.reverse_ratio = gearbox->get_or( "reverse_ratio", box.reverse_ratio );
    box.efficiency = gearbox->get_or( "efficiency", box.efficiency );
    box.shift_seconds = gearbox->get_or( "shift_seconds", box.shift_seconds );
    box.cvt_min_ratio = gearbox->get_or( "cvt_min_ratio", box.cvt_min_ratio );
    box.cvt_max_ratio = gearbox->get_or( "cvt_max_ratio", box.cvt_max_ratio );
    const auto positive = []( const double n ) {
        return std::isfinite( n ) && n > 0;
    };
    if( ( box.type != "MT" && box.type != "AT" && box.type != "DCT" &&
          box.type != "AMT" && box.type != "CVT" ) ||
        box.ratios.empty() || box.ratios.size() > 18 || !positive( box.final_drive ) ||
        !positive( box.reverse_ratio ) || !positive( box.efficiency ) || box.efficiency > 1 ||
        !std::isfinite( box.shift_seconds ) || box.shift_seconds < 0 ||
        box.shift_seconds > 1 || !positive( box.cvt_min_ratio ) ||
        !positive( box.cvt_max_ratio ) || box.cvt_min_ratio > box.cvt_max_ratio ) {
        throw std::invalid_argument(
            "invalid transmission type, ratios, efficiency or shift duration" );
    }
    double previous = std::numeric_limits<double>::max();
    for( const double ratio : box.ratios ) {
        if( !positive( ratio ) || ratio >= previous ) {
            throw std::invalid_argument(
                "transmission ratios must be positive, finite and strictly descending" );
        }
        previous = ratio;
    }
    target.transmission = std::move( box );
}

void read_vpart_shell( const sol::table &options, vpart_powertrain_data &target )
{
    const auto shell_opt = read_optional<sol::table>( options, "shell" );
    if( !shell_opt ) {
        return;
    }
    require_known_table_keys(
        *shell_opt, { "drag_coeff", "frontal_height_m", "crumple_absorption", "hardness" },
        "vehicle part shell" );
    vpslot_shell shell;
    shell.was_loaded = true;
    shell.drag_coeff = shell_opt->get_or( "drag_coeff", shell.drag_coeff );
    shell.frontal_height_m = shell_opt->get_or( "frontal_height_m", shell.frontal_height_m );
    shell.crumple_absorption = shell_opt->get_or( "crumple_absorption", shell.crumple_absorption );
    shell.hardness = shell_opt->get_or( "hardness", shell.hardness );
    if( !std::isfinite( shell.drag_coeff ) || !std::isfinite( shell.frontal_height_m ) ||
        !std::isfinite( shell.crumple_absorption ) ) {
        throw std::invalid_argument( "vehicle part shell parameters must be finite" );
    }
    shell.drag_coeff = std::clamp( shell.drag_coeff, 0.12f, 1.50f );
    shell.frontal_height_m = std::clamp( shell.frontal_height_m, 0.5f, 5.0f );
    shell.crumple_absorption = std::clamp( shell.crumple_absorption, 0.0f, 0.85f );
    shell.hardness = std::clamp( shell.hardness, 1, 120 );
    target.shell = shell;
}

void read_vpart_powertrain( const sol::table &options, vpart_powertrain_data &target )
{
    read_vpart_fuel_economy( options, target );
    read_vpart_acceleration_ref( options, target );
    read_vpart_transmission( options, target );
    read_vpart_shell( options, target );
    target.displacement_ml = read_optional<int>( options, "displacement_ml" );
    target.rated_rpm = read_optional<int>( options, "rated_rpm" );
    target.idle_rpm = read_optional<int>( options, "idle_rpm" );
    target.redline_rpm = read_optional<int>( options, "redline_rpm" );
    target.continuous_rpm = read_optional<int>( options, "continuous_rpm" );
    target.peak_torque_nm = read_optional<int>( options, "peak_torque_nm" );
    target.peak_torque_rpm = read_optional<int>( options, "peak_torque_rpm" );
    target.altitude_compensation_m = read_optional<int>( options, "altitude_compensation_m" );
    target.fuel_model_turbine = read_optional<bool>( options, "fuel_model_turbine" );
    target.max_flight_altitude_m = read_optional<int>( options, "max_flight_altitude_m" );
    target.hardness = read_optional<int>( options, "hardness" );
    if( const sol::optional<sol::table> sub =
            options.get<sol::optional<sol::table>>( "sub_size" ) ) {
        const std::vector<int> dims = read_dense_array<int>( *sub, "vehicle part sub_size" );
        if( dims.size() != 2 || dims[0] < 1 || dims[1] < 1 ) {
            throw std::invalid_argument(
                "vehicle part sub_size must be a 2-element positive integer array [length, width]" );
        }
        target.sub_size = std::array<int, 2> { dims[0], dims[1] };
    }
}

void read_vpart_wheel_tire( const sol::table &wheel, vpart_wheel_data &parsed )
{
    const sol::optional<sol::table> tire = wheel.get<sol::optional<sol::table>>( "tire" );
    if( !tire ) {
        return;
    }
    require_known_table_keys(
        *tire,
        { "width_mm", "aspect_ratio", "rim_diameter_in", "type", "rolling_coefficient",
          "dry_grip", "wet_grip", "offroad_grip", "ice_grip" },
        "vehicle wheel tire" );
    vpslot_tire spec;
    spec.width_mm = tire->get<int>( "width_mm" );
    spec.aspect_ratio = tire->get<int>( "aspect_ratio" );
    spec.rim_diameter_in = tire->get<int>( "rim_diameter_in" );
    spec.type = tire->get_or( "type", std::string( "all_season" ) );
    spec.rolling_coefficient = tire->get_or( "rolling_coefficient", 0.012f );
    spec.dry_grip = tire->get_or( "dry_grip", 0.95f );
    spec.wet_grip = tire->get_or( "wet_grip", 0.75f );
    spec.offroad_grip = tire->get_or( "offroad_grip", 0.55f );
    spec.ice_grip = tire->get_or( "ice_grip", 0.12f );
    if( !spec.is_valid() ) {
        throw std::invalid_argument(
            "Invalid tire dimensions, type, rolling coefficient or grip" );
    }
    parsed.tire = std::move( spec );
}

void read_vpart_modules_and_control( const sol::table &options, vehicle_part_data &value )
{
    if( const sol::optional<sol::table> wheel =
            options.get<sol::optional<sol::table>>( "wheel" ) ) {
        vpart_wheel_data parsed;
        parsed.rolling_resistance = wheel->get_or( "rolling_resistance", 1.0f );
        parsed.contact_area = wheel->get_or( "contact_area", 1 );
        parsed.offroad_rating = wheel->get_or( "offroad_rating", 0.5f );
        read_vpart_wheel_tire( *wheel, parsed );
        if( const sol::optional<sol::table> modifiers =
                wheel->get<sol::optional<sol::table>>( "terrain_modifiers" ) ) {
            for( const auto &modifier : *modifiers ) {
                if( modifier.first.get_type() != sol::type::string ||
                    modifier.second.get_type() != sol::type::table ) {
                    throw std::invalid_argument(
                        "vehicle wheel terrain modifiers must map flags to pairs" );
                }
                const std::vector<int> values = read_dense_array<int>(
                                                    modifier.second.as<sol::table>(),
                                                    "vehicle wheel terrain modifier" );
                if( values.size() != 2 ) {
                    throw std::invalid_argument(
                        "vehicle wheel terrain modifier needs override and penalty" );
                }
                parsed.terrain_modifiers.push_back( {
                    modifier.first.as<std::string>(), values[0], values[1]
                } );
            }
        }
        value.wheel = std::move( parsed );
    }
    value.rotor_diameter = read_optional<int>( options, "rotor_diameter" );
    value.propeller_diameter = read_optional<int>( options, "propeller_diameter" );
    value.ladder_length = read_optional<int>( options, "ladder_length" );
    if( const sol::optional<sol::table> workbench =
            options.get<sol::optional<sol::table>>( "workbench" ) ) {
        value.workbench = vpart_workbench_data {
            workbench->get_or( "multiplier", 1.0f ),
            workbench->get_or<std::int64_t>( "mass_grams", 0 ),
            workbench->get_or<std::int64_t>( "volume_ml", 0 )
        };
    }
    if( const sol::optional<sol::table> toolkit =
            options.get<sol::optional<sol::table>>( "toolkit_allowed_tools" ) ) {
        value.toolkit_allowed_tools = read_string_set(
                                          toolkit, "vehicle part toolkit tools" );
    }
    if( const sol::optional<sol::table> transform =
            options.get<sol::optional<sol::table>>( "terrain_transform" ) ) {
        vpart_terrain_transform_data parsed;
        parsed.pre_flags = read_string_set(
                               transform->get<sol::optional<sol::table>>( "pre_flags" ),
                               "vehicle terrain transform pre-flags" );
        parsed.post_terrain = read_optional<std::string>( *transform, "post_terrain" );
        parsed.post_furniture = read_optional<std::string>(
                                    *transform, "post_furniture" );
        parsed.post_field = read_optional<std::string>( *transform, "post_field" );
        parsed.post_field_intensity = transform->get_or( "post_field_intensity", 0 );
        parsed.post_field_age_seconds = transform->get_or<std::int64_t>(
                                            "post_field_age_seconds", 0 );
        value.terrain_transform = std::move( parsed );
    }
    read_vpart_powertrain( options, value.powertrain );
    read_vpart_requirement( options.get<sol::optional<sol::table>>( "install" ), value.install );
    read_vpart_requirement( options.get<sol::optional<sol::table>>( "removal" ), value.removal );
    read_vpart_requirement( options.get<sol::optional<sol::table>>( "repair" ), value.repair );
    if( const sol::optional<sol::table> control =
            options.get<sol::optional<sol::table>>( "control" ) ) {
        if( const sol::optional<sol::table> proficiencies =
                control->get<sol::optional<sol::table>>( "air_proficiencies" ) ) {
            value.air_proficiencies = read_string_set(
                                          proficiencies, "air control proficiencies" );
        }
        if( const sol::optional<sol::table> proficiencies =
                control->get<sol::optional<sol::table>>( "land_proficiencies" ) ) {
            value.land_proficiencies = read_string_set(
                                           proficiencies, "land control proficiencies" );
        }
        if( const sol::optional<sol::table> skills =
                control->get<sol::optional<sol::table>>( "air_skills" ) ) {
            value.air_skills = read_vpart_integer_map( *skills, "air control skills" );
        }
        if( const sol::optional<sol::table> skills =
                control->get<sol::optional<sol::table>>( "land_skills" ) ) {
            value.land_skills = read_vpart_integer_map( *skills, "land control skills" );
        }
    }
}

} // namespace

void world_content_transaction::impl::install_vehicle_part_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "VehiclePart", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<vehicle_part_data>();
        read_vpart_scalars_and_patches( options, *value );
        read_vpart_variants_and_tools( options, *value );
        read_vpart_modules_and_control( options, *value );
        return vpart_handle{ std::move( value ), owner };
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
