#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_content_detail
{

namespace
{

void hash_vpart_requirement( std::uint64_t &state, const vpart_requirement_data &value )
{
    hash_part( state, value.id );
    hash_number( state, value.multiplier );
    for( const auto &[requirement, multiplier] : value.using_requirements ) {
        hash_part( state, requirement );
        hash_number( state, multiplier );
    }
    hash_number( state, value.time_minutes );
    for( const auto &[skill, level] : value.skills ) {
        hash_part( state, skill );
        hash_number( state, level );
    }
}

void hash_vehicle_part_core( std::uint64_t &state, const vehicle_part_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.copy_from );
    hash_optional_authored_text( state, value.name );
    hash_optional_authored_text( state, value.description );
    hash_optional_string( state, value.item );
    hash_optional_string( state, value.remove_as );
    hash_optional_string( state, value.location );
    hash_optional_string( state, value.looks_like );
    hash_optional_string( state, value.color );
    hash_optional_string( state, value.broken_color );
    hash_optional_string( state, value.fuel_type );
    hash_optional_string( state, value.default_ammo );
    hash_optional_number( state, value.durability );
    hash_optional_number( state, value.size_ml );
    hash_optional_number( state, value.folded_volume_ml );
    hash_optional_number( state, value.damage_modifier );
    hash_optional_number( state, value.power_watts );
    hash_optional_number( state, value.epower_watts );
    hash_optional_number( state, value.energy_consumption_watts );
    hash_optional_number( state, value.balloon_height );
    hash_optional_number( state, value.backfire_threshold );
    hash_optional_number( state, value.backfire_frequency );
    hash_optional_number( state, value.damaged_power_factor );
    hash_optional_number( state, value.noise_factor );
    hash_optional_number( state, value.m2c );
    hash_optional_number( state, value.muscle_power_factor );
    hash_optional_number( state, value.bonus );
    hash_part( state, value.light_color ? "present" : "absent" );
    if( value.light_color ) {
        for( const int channel : *value.light_color ) {
            hash_number( state, channel );
        }
    }
    hash_optional_number( state, value.cargo_weight_modifier );
    hash_optional_number( state, value.cargo_spoil_multiplier );
    hash_optional_number( state, value.comfort );
    hash_optional_number( state, value.floor_bedding_warmth_celsius );
    hash_optional_number( state, value.bonus_fire_warmth_feet_celsius );
    hash_optional_string( state, value.default_tint_color );
    hash_part( state, value.activation_handler );
    hash_optional_strings( state, value.categories );
    hash_optional_strings( state, value.flags );
    hash_optional_strings( state, value.emissions );
    hash_optional_strings( state, value.exhaust );
    hash_optional_strings( state, value.extend_categories );
    hash_optional_strings( state, value.delete_categories );
    hash_optional_strings( state, value.extend_flags );
    hash_optional_strings( state, value.delete_flags );
    hash_optional_strings( state, value.extend_emissions );
    hash_optional_strings( state, value.delete_emissions );
    hash_optional_strings( state, value.extend_exhaust );
    hash_optional_strings( state, value.delete_exhaust );
}

void hash_vehicle_part_variants_and_fuel( std::uint64_t &state, const vehicle_part_data &value )
{
    hash_part( state, value.variants ? "present" : "absent" );
    if( value.variants ) {
        for( const vpart_variant_data &variant : *value.variants ) {
            hash_part( state, variant.id );
            hash_part( state, variant.label );
            hash_part( state, variant.symbols );
            hash_part( state, variant.broken_symbols );
        }
    }
    hash_part( state, value.variant_bases ? "present" : "absent" );
    if( value.variant_bases ) {
        for( const auto &[id, label] : *value.variant_bases ) {
            hash_part( state, id );
            hash_part( state, label );
        }
    }
    hash_part( state, value.enchantments ? "present" : "absent" );
    if( value.enchantments ) {
        hash_strings( state, *value.enchantments );
    }
    hash_part( state, value.qualities ? "present" : "absent" );
    if( value.qualities ) {
        for( const auto &[quality, level] : *value.qualities ) {
            hash_part( state, quality );
            hash_number( state, level );
        }
    }
    hash_part( state, value.pseudo_tools ? "present" : "absent" );
    if( value.pseudo_tools ) {
        for( const vpart_pseudo_tool_data &tool : *value.pseudo_tools ) {
            hash_part( state, tool.id );
            hash_number( state, tool.hotkey );
        }
    }
    hash_bool( state, value.fuel_options_set );
    hash_strings( state, value.fuel_options );
    hash_optional_strings( state, value.engine_exclusions );
    hash_bool( state, value.damage_reduction_set );
    for( const auto &[damage, amount] : value.damage_reduction ) {
        hash_part( state, damage );
        hash_number( state, amount );
    }
    hash_part( state, value.breaks_into );
    hash_part( state, value.folding_tools ? "present" : "absent" );
    if( value.folding_tools ) {
        hash_strings( state, *value.folding_tools );
    }
    hash_part( state, value.unfolding_tools ? "present" : "absent" );
    if( value.unfolding_tools ) {
        hash_strings( state, *value.unfolding_tools );
    }
    hash_optional_number( state, value.folding_time_seconds );
    hash_optional_number( state, value.unfolding_time_seconds );
}

void hash_vehicle_part_subsystems( std::uint64_t &state, const vehicle_part_data &value )
{
    hash_part( state, value.wheel ? "present" : "absent" );
    if( value.wheel ) {
        hash_number( state, value.wheel->rolling_resistance );
        hash_number( state, value.wheel->contact_area );
        hash_number( state, value.wheel->offroad_rating );
        hash_bool( state, value.wheel->tire.has_value() );
        if( value.wheel->tire ) {
            const vpslot_tire &tire = *value.wheel->tire;
            hash_number( state, tire.width_mm );
            hash_number( state, tire.aspect_ratio );
            hash_number( state, tire.rim_diameter_in );
            hash_part( state, tire.type );
            hash_number( state, tire.rolling_coefficient );
            hash_number( state, tire.dry_grip );
            hash_number( state, tire.wet_grip );
            hash_number( state, tire.offroad_grip );
            hash_number( state, tire.ice_grip );
        }
        for( const vpart_wheel_terrain_modifier_data &modifier :
             value.wheel->terrain_modifiers ) {
            hash_part( state, modifier.flag );
            hash_number( state, modifier.move_override );
            hash_number( state, modifier.move_penalty );
        }
    }
    hash_optional_number( state, value.rotor_diameter );
    hash_optional_number( state, value.propeller_diameter );
    hash_optional_number( state, value.ladder_length );
    hash_part( state, value.workbench ? "present" : "absent" );
    if( value.workbench ) {
        hash_number( state, value.workbench->multiplier );
        hash_number( state, value.workbench->mass_grams );
        hash_number( state, value.workbench->volume_ml );
    }
    hash_optional_strings( state, value.toolkit_allowed_tools );
    hash_part( state, value.terrain_transform ? "present" : "absent" );
    if( value.terrain_transform ) {
        hash_strings( state, value.terrain_transform->pre_flags );
        hash_optional_string( state, value.terrain_transform->post_terrain );
        hash_optional_string( state, value.terrain_transform->post_furniture );
        hash_optional_string( state, value.terrain_transform->post_field );
        hash_number( state, value.terrain_transform->post_field_intensity );
        hash_number( state, value.terrain_transform->post_field_age_seconds );
    }
    hash_vpart_requirement( state, value.install );
    hash_vpart_requirement( state, value.removal );
    hash_vpart_requirement( state, value.repair );
    hash_optional_strings( state, value.air_proficiencies );
    hash_optional_strings( state, value.land_proficiencies );
    hash_part( state, value.air_skills ? "present" : "absent" );
    if( value.air_skills ) {
        for( const auto &[skill, level] : *value.air_skills ) {
            hash_part( state, skill );
            hash_number( state, level );
        }
    }
    hash_part( state, value.land_skills ? "present" : "absent" );
    if( value.land_skills ) {
        for( const auto &[skill, level] : *value.land_skills ) {
            hash_part( state, skill );
            hash_number( state, level );
        }
    }
}

void hash_vehicle_part_powertrain( std::uint64_t &state, const vpart_powertrain_data &value )
{
    hash_optional_number( state, value.hardness );
    hash_bool( state, value.sub_size.has_value() );
    if( value.sub_size ) {
        hash_number( state, ( *value.sub_size )[0] );
        hash_number( state, ( *value.sub_size )[1] );
    }
    hash_optional_number( state, value.max_flight_altitude_m );
    hash_optional_number( state, value.displacement_ml );
    hash_optional_number( state, value.rated_rpm );
    hash_optional_number( state, value.idle_rpm );
    hash_optional_number( state, value.redline_rpm );
    hash_optional_number( state, value.continuous_rpm );
    hash_optional_number( state, value.peak_torque_nm );
    hash_optional_number( state, value.peak_torque_rpm );
    hash_optional_number( state, value.altitude_compensation_m );
    hash_bool( state, value.fuel_model_turbine.has_value() );
    if( value.fuel_model_turbine ) {
        hash_bool( state, *value.fuel_model_turbine );
    }
    hash_bool( state, value.typical_fuel_economy.has_value() );
    if( value.typical_fuel_economy ) {
        hash_number( state, value.typical_fuel_economy->mass_kg );
        hash_number( state, value.typical_fuel_economy->litres_per_100km );
    }
    hash_bool( state, value.typical_acceleration.has_value() );
    if( value.typical_acceleration ) {
        hash_number( state, value.typical_acceleration->mass_kg );
        hash_number( state, value.typical_acceleration->zero_to_100_kmh_seconds );
        hash_part( state, value.typical_acceleration->vehicle );
        hash_part( state, value.typical_acceleration->transmission );
        hash_part( state, value.typical_acceleration->source );
    }
    hash_bool( state, value.transmission.has_value() );
    if( value.transmission ) {
        hash_part( state, value.transmission->type );
        hash_number( state, value.transmission->ratios.size() );
        for( const double ratio : value.transmission->ratios ) {
            hash_number( state, ratio );
        }
        hash_number( state, value.transmission->final_drive );
        hash_number( state, value.transmission->reverse_ratio );
        hash_number( state, value.transmission->efficiency );
        hash_number( state, value.transmission->shift_seconds );
        hash_number( state, value.transmission->cvt_min_ratio );
        hash_number( state, value.transmission->cvt_max_ratio );
    }
    hash_bool( state, value.shell.has_value() );
    if( value.shell ) {
        hash_number( state, value.shell->drag_coeff );
        hash_number( state, value.shell->frontal_height_m );
        hash_number( state, value.shell->crumple_absorption );
        hash_number( state, value.shell->hardness );
    }
}

void hash_vehicle_part_placement( std::uint64_t &state, const vehicle_part_placement_data &part )
{
    hash_number( state, part.position.x );
    hash_number( state, part.position.y );
    hash_part( state, part.part );
    hash_part( state, part.variant );
    hash_number( state, part.direction );
    hash_number( state, part.with_ammo );
    hash_strings( state, part.ammo_types );
    hash_number( state, part.ammo_quantity.first );
    hash_number( state, part.ammo_quantity.second );
    hash_part( state, part.fuel );
    hash_strings( state, part.tools );
}

} // namespace

void hash_definition( std::uint64_t &state, const vehicle_part_data &value )
{
    hash_vehicle_part_core( state, value );
    hash_vehicle_part_variants_and_fuel( state, value );
    hash_vehicle_part_subsystems( state, value );
    hash_vehicle_part_powertrain( state, value.powertrain );
}

void hash_definition( std::uint64_t &state, const vehicle_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.copy_from );
    hash_optional_number( state, value.powertrain.grid_scale );
    hash_optional_number( state, value.powertrain.curb_mass_grams );
    hash_optional_string( state, value.powertrain.drive_layout );
    hash_optional_string( state, value.powertrain.engine_orientation );
    hash_optional_string( state, value.powertrain.gear_selector );
    hash_optional_string( state, value.powertrain.front_tire );
    hash_optional_string( state, value.powertrain.rear_tire );
    hash_optional_authored_text( state, value.name );
    hash_bool( state, value.color_palette_set );
    hash_part( state, value.color_palette );
    for( const vehicle_part_placement_data &part : value.parts ) {
        hash_vehicle_part_placement( state, part );
    }
    hash_part( state, value.extend_parts ? "extend_parts" : "no_extend_parts" );
    if( value.extend_parts ) {
        for( const vehicle_part_placement_data &part : *value.extend_parts ) {
            hash_vehicle_part_placement( state, part );
        }
    }
    hash_part( state, value.delete_parts ? "delete_parts" : "no_delete_parts" );
    if( value.delete_parts ) {
        for( const vehicle_part_placement_data &part : *value.delete_parts ) {
            hash_vehicle_part_placement( state, part );
        }
    }
    for( const vehicle_item_data &item : value.items ) {
        hash_number( state, item.position.x );
        hash_number( state, item.position.y );
        hash_number( state, item.chance );
        hash_number( state, item.with_ammo );
        hash_number( state, item.with_magazine );
        for( const auto &[id, variant] : item.items ) {
            hash_part( state, id );
            hash_part( state, variant );
        }
        hash_strings( state, item.groups );
    }
    hash_bool( state, value.items_set );
    for( const vehicle_zone_data &zone : value.zones ) {
        hash_number( state, zone.position.x );
        hash_number( state, zone.position.y );
        hash_part( state, zone.type );
        hash_part( state, zone.name );
        hash_part( state, zone.filter );
    }
    hash_bool( state, value.zones_set );
}

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM
