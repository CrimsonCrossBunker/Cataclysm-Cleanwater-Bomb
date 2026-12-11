#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void apply_vehicle_part_slots( const vehicle_part_data &source, vpart_info &native )
{
    if( source.fuel_options_set || source.backfire_threshold ||
        source.backfire_frequency || source.damaged_power_factor ||
        source.noise_factor || source.m2c || source.muscle_power_factor ||
        source.engine_exclusions ) {
        if( !native.engine_info ) {
            native.engine_info.emplace();
        }
        native.engine_info->was_loaded = true;
        if( source.backfire_threshold ) {
            native.engine_info->backfire_threshold = *source.backfire_threshold;
        }
        if( source.backfire_frequency ) {
            native.engine_info->backfire_freq = *source.backfire_frequency;
        }
        if( source.damaged_power_factor ) {
            native.engine_info->damaged_power_factor = *source.damaged_power_factor;
        }
        if( source.noise_factor ) {
            native.engine_info->noise_factor = *source.noise_factor;
        }
        if( source.m2c ) {
            native.engine_info->m2c = *source.m2c;
        }
        if( source.muscle_power_factor ) {
            native.engine_info->muscle_power_factor = *source.muscle_power_factor;
        }
        if( source.engine_exclusions ) {
            native.engine_info->exclusions.assign(
                source.engine_exclusions->begin(), source.engine_exclusions->end() );
        }
        if( source.fuel_options_set ) {
            native.engine_info->fuel_opts.clear();
            for( const std::string &fuel : source.fuel_options ) {
                native.engine_info->fuel_opts.emplace_back( fuel );
            }
        }
    }
    if( source.wheel ) {
        native.wheel_info.emplace();
        native.wheel_info->was_loaded = true;
        native.wheel_info->rolling_resistance = source.wheel->rolling_resistance;
        native.wheel_info->contact_area = source.wheel->contact_area;
        native.wheel_info->offroad_rating = source.wheel->offroad_rating;
        native.wheel_info->tire = source.wheel->tire;
        native.wheel_info->terrain_modifiers.clear();
        for( const vpart_wheel_terrain_modifier_data &modifier :
             source.wheel->terrain_modifiers ) {
            native.wheel_info->terrain_modifiers.push_back( {
                modifier.flag, modifier.move_override, modifier.move_penalty
            } );
        }
    }
    if( source.rotor_diameter ) {
        native.rotor_info = vpslot_rotor{ true, *source.rotor_diameter };
    }
    if( source.propeller_diameter ) {
        native.propeller_info = vpslot_propeller{ true, *source.propeller_diameter };
    }
    if( source.ladder_length ) {
        native.ladder_info = vpslot_ladder{ *source.ladder_length };
    }
    if( source.workbench ) {
        native.workbench_info.emplace();
        native.workbench_info->multiplier = source.workbench->multiplier;
        native.workbench_info->allowed_mass = units::from_gram( source.workbench->mass_grams );
        native.workbench_info->allowed_volume = units::from_milliliter(
                source.workbench->volume_ml );
    }
    if( source.toolkit_allowed_tools ) {
        native.toolkit_info.emplace();
        native.toolkit_info->was_loaded = true;
        native.toolkit_info->allowed_types.clear();
        for( const std::string &tool : *source.toolkit_allowed_tools ) {
            native.toolkit_info->allowed_types.emplace( tool );
        }
    }
    if( source.terrain_transform ) {
        native.transform_terrain_info.emplace();
        native.transform_terrain_info->pre_flags = source.terrain_transform->pre_flags;
        if( source.terrain_transform->post_terrain ) {
            native.transform_terrain_info->post_terrain = ter_str_id(
                    *source.terrain_transform->post_terrain );
        }
        if( source.terrain_transform->post_furniture ) {
            native.transform_terrain_info->post_furniture = furn_str_id(
                    *source.terrain_transform->post_furniture );
        }
        if( source.terrain_transform->post_field ) {
            native.transform_terrain_info->post_field = field_type_str_id(
                    *source.terrain_transform->post_field );
            native.transform_terrain_info->post_field_intensity =
                source.terrain_transform->post_field_intensity;
            native.transform_terrain_info->post_field_age =
                time_duration::from_seconds( source.terrain_transform->post_field_age_seconds );
        }
    }
}

void apply_vehicle_part_engine_powertrain(
    const vpart_powertrain_data &pt, vpart_info &native )
{
    const bool has_engine_fields =
        pt.typical_fuel_economy || pt.typical_acceleration ||
        pt.displacement_ml || pt.rated_rpm || pt.idle_rpm || pt.redline_rpm ||
        pt.continuous_rpm || pt.peak_torque_nm || pt.peak_torque_rpm ||
        pt.altitude_compensation_m || pt.fuel_model_turbine;
    if( !has_engine_fields ) {
        return;
    }
    if( !native.engine_info ) {
        native.engine_info.emplace();
    }
    native.engine_info->was_loaded = true;
    if( pt.displacement_ml ) {
        native.engine_info->displacement_ml = *pt.displacement_ml;
    }
    if( pt.rated_rpm ) {
        native.engine_info->rated_rpm = *pt.rated_rpm;
    }
    if( pt.idle_rpm ) {
        native.engine_info->idle_rpm = *pt.idle_rpm;
    }
    if( pt.redline_rpm ) {
        native.engine_info->redline_rpm = *pt.redline_rpm;
    }
    if( pt.continuous_rpm ) {
        native.engine_info->continuous_rpm = *pt.continuous_rpm;
    }
    if( pt.peak_torque_nm ) {
        native.engine_info->peak_torque_nm = *pt.peak_torque_nm;
    }
    if( pt.peak_torque_rpm ) {
        native.engine_info->peak_torque_rpm = *pt.peak_torque_rpm;
    }
    if( pt.altitude_compensation_m ) {
        native.engine_info->altitude_compensation_m = *pt.altitude_compensation_m;
    }
    if( pt.fuel_model_turbine ) {
        native.engine_info->turbine = *pt.fuel_model_turbine;
    }
    if( pt.typical_acceleration ) {
        native.engine_info->typical_acceleration = pt.typical_acceleration;
    }
    if( pt.typical_fuel_economy ) {
        native.engine_info->typical_fuel_economy = pt.typical_fuel_economy;
    }
    const vpslot_engine &engine = *native.engine_info;
    if( engine.idle_rpm <= 0 || engine.rated_rpm < 0 || engine.redline_rpm < 0 ||
        engine.continuous_rpm < 0 || ( engine.redline_rpm > 0 && engine.redline_rpm <= engine.idle_rpm ) ||
        ( engine.continuous_rpm > 0 && engine.redline_rpm > 0 &&
          engine.continuous_rpm > engine.redline_rpm ) ) {
        throw std::invalid_argument( "invalid engine idle, continuous or redline RPM" );
    }
}

void apply_vehicle_part_powertrain( const vehicle_part_data &source, vpart_info &native )
{
    const vpart_powertrain_data &pt = source.powertrain;
    if( pt.hardness ) {
        native.hardness = *pt.hardness;
    }
    if( pt.sub_size ) {
        native.sub_size = point( ( *pt.sub_size )[0], ( *pt.sub_size )[1] );
    }
    if( pt.max_flight_altitude_m ) {
        if( native.rotor_info ) {
            native.rotor_info->max_flight_altitude_m = *pt.max_flight_altitude_m;
        }
        if( native.balloon_info ) {
            native.balloon_info->max_flight_altitude_m = *pt.max_flight_altitude_m;
        }
    }
    apply_vehicle_part_engine_powertrain( pt, native );
    if( pt.transmission ) {
        native.transmission_info = pt.transmission;
    }
    if( pt.shell ) {
        native.shell_info = pt.shell;
        native.set_flag( "VEHICLE_SHELL" );
    } else if( native.has_flag( "VEHICLE_SHELL" ) && !native.shell_info ) {
        native.shell_info.emplace();
    }
}

void apply_vehicle_powertrain_fields( const vehicle_data &source, vehicle_prototype &native )
{
    const vehicle_powertrain_data &pt = source.powertrain;
    if( pt.grid_scale ) {
        native.grid_scale = std::clamp( *pt.grid_scale, 1, 8 );
    }
    if( pt.curb_mass_grams ) {
        native.target_curb_mass = units::from_gram( *pt.curb_mass_grams );
    }
    if( pt.drive_layout ) {
        native.drive_layout = *pt.drive_layout;
    }
    if( pt.engine_orientation ) {
        native.engine_orientation = *pt.engine_orientation;
    }
    if( pt.gear_selector ) {
        native.gear_selector = *pt.gear_selector;
    }
    if( pt.front_tire ) {
        native.front_tire = *pt.front_tire;
    }
    if( pt.rear_tire ) {
        native.rear_tire = *pt.rear_tire;
    }
}

void apply_vehicle_part_requirement( const vpart_requirement_data &value,
                                     std::vector<std::pair<requirement_id, int>> &requirements,
                                     std::map<skill_id, int> &skills, time_duration &time )
{
    if( !value.id.empty() ) {
        requirements = { { requirement_id( value.id ), value.multiplier } };
    }
    if( !value.using_requirements.empty() ) {
        requirements.clear();
        for( const auto &[id, multiplier] : value.using_requirements ) {
            requirements.emplace_back( requirement_id( id ), multiplier );
        }
    }
    for( const auto &[skill, level] : value.skills ) {
        skills[skill_id( skill )] = level;
    }
    if( value.time_minutes >= 0 ) {
        time = time_duration::from_minutes( value.time_minutes );
    }
}

vehicle_prototype::part_def make_native_vehicle_part( const vehicle_part_placement_data &part )
{
    vehicle_prototype::part_def native_part;
    native_part.pos = point_rel_ms( part.position.x, part.position.y );
    native_part.part = vpart_id( part.part );
    native_part.variant = part.variant;
    native_part.direction = part.direction;
    native_part.with_ammo = part.with_ammo;
    for( const std::string &ammo : part.ammo_types ) {
        native_part.ammo_types.emplace( ammo );
    }
    native_part.ammo_qty = part.ammo_quantity;
    if( !part.fuel.empty() ) {
        native_part.fuel = itype_id( part.fuel );
    }
    for( const std::string &tool : part.tools ) {
        native_part.tools.emplace_back( tool );
    }
    return native_part;
}

bool matches_vehicle_placement( const vehicle_prototype::part_def &existing,
                                const vehicle_part_placement_data &requested, const bool exact )
{
    if( existing.mount_level != 0 ||
        existing.pos != point_rel_ms( requested.position.x, requested.position.y ) ||
        existing.part != vpart_id( requested.part ) ||
        existing.variant != requested.variant ) {
        return false;
    }
    if( !exact ) {
        return true;
    }
    if( existing.direction != requested.direction || existing.with_ammo != requested.with_ammo ||
        existing.ammo_qty != requested.ammo_quantity ||
        existing.fuel != itype_id( requested.fuel ) ||
        existing.ammo_types.size() != requested.ammo_types.size() ||
        existing.tools.size() != requested.tools.size() ) {
        return false;
    }
    for( const std::string &ammo : requested.ammo_types ) {
        if( existing.ammo_types.count( itype_id( ammo ) ) == 0 ) {
            return false;
        }
    }
    for( std::size_t index = 0; index < requested.tools.size(); ++index ) {
        if( existing.tools[index] != itype_id( requested.tools[index] ) ) {
            return false;
        }
    }
    return true;
}

void apply_vehicle_parts_and_spawns( const vehicle_data &source, vehicle_prototype &native )
{
    for( const vehicle_part_placement_data &part : source.parts ) {
        native.parts.push_back( make_native_vehicle_part( part ) );
    }
    if( source.extend_parts ) {
        for( const vehicle_part_placement_data &part : *source.extend_parts ) {
            if( std::any_of( native.parts.begin(), native.parts.end(),
            [&part]( const vehicle_prototype::part_def & existing ) {
                return matches_vehicle_placement( existing, part, false );
            } ) ) {
                throw std::runtime_error( "vehicle '" + source.id +
                                          "' extend_parts conflicts with an existing placement" );
            }
            native.parts.push_back( make_native_vehicle_part( part ) );
        }
    }
    if( source.delete_parts ) {
        for( const vehicle_part_placement_data &part : *source.delete_parts ) {
            const auto found = std::find_if( native.parts.begin(), native.parts.end(),
            [&part]( const vehicle_prototype::part_def & existing ) {
                return matches_vehicle_placement( existing, part, true );
            } );
            if( found == native.parts.end() ) {
                throw std::runtime_error( "vehicle '" + source.id +
                                          "' delete_parts references an absent placement" );
            }
            native.parts.erase( found );
        }
    }
    if( source.items_set ) {
        native.item_spawns.clear();
    }
    for( const vehicle_item_data &spawn : source.items ) {
        vehicle_item_spawn native_spawn;
        native_spawn.pos = point_rel_ms( spawn.position.x, spawn.position.y );
        native_spawn.chance = spawn.chance;
        native_spawn.with_ammo = spawn.with_ammo;
        native_spawn.with_magazine = spawn.with_magazine;
        for( const auto &[item, variant] : spawn.items ) {
            native_spawn.item_ids.emplace_back( itype_id( item ), variant );
        }
        for( const std::string &group : spawn.groups ) {
            native_spawn.item_groups.emplace_back( group );
        }
        native.item_spawns.push_back( std::move( native_spawn ) );
    }
    if( source.zones_set ) {
        native.zone_defs.clear();
    }
    for( const vehicle_zone_data &zone : source.zones ) {
        native.zone_defs.push_back( {
            zone_type_id( zone.type ), zone.name, zone.filter,
            point_rel_ms( zone.position.x, zone.position.y )
        } );
    }
}

} // namespace

void world_content_transaction::impl::apply_vehicle_part_basic_fields(
    const vehicle_part_data &source, vpart_info &native )
{
    if( source.name ) {
        native.name_ = source.name->native();
    }
    if( source.description ) {
        native.description = source.description->native();
    }
    if( source.item ) {
        native.base_item = itype_id( *source.item );
    }
    if( source.remove_as ) {
        native.removed_item = itype_id( *source.remove_as );
    }
    if( source.location ) {
        native.location = vpart_location_id( *source.location );
    }
    if( source.looks_like ) {
        native.looks_like = *source.looks_like;
    }
    if( source.color ) {
        native.color = color_from_string( *source.color, report_color_error::no );
    }
    if( source.broken_color ) {
        native.color_broken = color_from_string( *source.broken_color, report_color_error::no );
    }
    if( source.fuel_type ) {
        native.fuel_type = itype_id( *source.fuel_type );
    }
    if( source.default_ammo ) {
        native.default_ammo = itype_id( *source.default_ammo );
    }
    if( source.durability ) {
        native.durability = *source.durability;
    }
    if( source.size_ml ) {
        native.size = units::from_milliliter( *source.size_ml );
    }
    if( source.folded_volume_ml ) {
        native.folded_volume = units::from_milliliter( *source.folded_volume_ml );
    }
    if( source.damage_modifier ) {
        native.dmg_mod = *source.damage_modifier;
    }
    if( source.power_watts ) {
        native.power = units::from_watt( static_cast<std::int64_t>( *source.power_watts ) );
    }
    if( source.epower_watts ) {
        native.epower = units::from_watt( static_cast<std::int64_t>( *source.epower_watts ) );
    }
    if( source.energy_consumption_watts ) {
        native.energy_consumption = units::from_watt(
                                        static_cast<std::int64_t>( *source.energy_consumption_watts ) );
    }
    if( source.bonus ) {
        native.bonus = *source.bonus;
    }
    if( source.light_color ) {
        native.light_color = {
            ( *source.light_color )[0] / 255.0f,
            ( *source.light_color )[1] / 255.0f,
            ( *source.light_color )[2] / 255.0f
        };
    }
    if( source.cargo_weight_modifier ) {
        native.cargo_weight_modifier = *source.cargo_weight_modifier;
    }
    if( source.cargo_spoil_multiplier ) {
        native.cargo_spoil_multiplier = *source.cargo_spoil_multiplier;
    }
    if( source.comfort ) {
        native.comfort = *source.comfort;
    }
    if( source.floor_bedding_warmth_celsius ) {
        native.floor_bedding_warmth = units::from_celsius_delta(
                                          *source.floor_bedding_warmth_celsius );
    }
    if( source.bonus_fire_warmth_feet_celsius ) {
        native.bonus_fire_warmth_feet = units::from_celsius_delta(
                                            *source.bonus_fire_warmth_feet_celsius );
    }
    if( source.default_tint_color ) {
        native.default_tint_color_string = *source.default_tint_color;
    }
    if( source.activatable_eoc ) {
        native.activatable_eoc = effect_on_condition_id( *source.activatable_eoc );
    }
}

void world_content_transaction::impl::apply_vehicle_part_collections_and_flags(
    const vehicle_part_data &source, vpart_info &native, std::string &error )
{
    if( source.emissions ) {
        native.emissions.clear();
        for( const std::string &emission : *source.emissions ) {
            native.emissions.emplace( emission );
        }
    }
    if( source.exhaust ) {
        native.exhaust.clear();
        for( const std::string &emission : *source.exhaust ) {
            native.exhaust.emplace( emission );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.emissions,
            source.extend_emissions ? &*source.extend_emissions : nullptr,
            source.delete_emissions ? &*source.delete_emissions : nullptr,
    []( const std::string & value ) {
        return emit_id( value );
    },
    "vehicle part emissions", error ) ) {
        throw std::runtime_error( error );
    }
    if( !detail::apply_platform_collection_patch(
            native.exhaust,
            source.extend_exhaust ? &*source.extend_exhaust : nullptr,
            source.delete_exhaust ? &*source.delete_exhaust : nullptr,
    []( const std::string & value ) {
        return emit_id( value );
    },
    "vehicle part exhaust", error ) ) {
        throw std::runtime_error( error );
    }
    if( source.enchantments ) {
        native.enchantments.clear();
        for( const std::string &enchantment : *source.enchantments ) {
            native.enchantments.emplace_back( enchantment );
        }
    }
    if( source.balloon_height ) {
        native.balloon_info = vpslot_balloon{ true, *source.balloon_height };
    }
    if( source.categories ) {
        native.categories = *source.categories;
    }
    if( !detail::apply_platform_collection_patch(
            native.categories,
            source.extend_categories ? &*source.extend_categories : nullptr,
            source.delete_categories ? &*source.delete_categories : nullptr,
    []( const std::string & value ) {
        return value;
    },
    "vehicle part categories", error ) ) {
        throw std::runtime_error( error );
    }
    if( source.flags ) {
        native.flags.clear();
        native.bitflags.reset();
        for( const std::string &flag : *source.flags ) {
            native.set_flag( flag );
        }
    }
    if( !detail::apply_platform_collection_patch(
            native.flags,
            source.extend_flags ? &*source.extend_flags : nullptr,
            source.delete_flags ? &*source.delete_flags : nullptr,
    []( const std::string & value ) {
        return value;
    },
    "vehicle part flags", error ) ) {
        throw std::runtime_error( error );
    }
    native.bitflags.reset();
    for( const std::string &flag : native.flags ) {
        native.set_flag( flag );
    }
    if( !source.activation_handler.empty() ) {
        native.set_flag( "EOC_ACTIVATION" );
    }
}

void world_content_transaction::impl::apply_vehicle_part_variants_and_tools(
    const vehicle_part_data &source, vpart_info &native )
{
    if( source.variants ) {
        native.variants.clear();
        native.variant_default.clear();
        for( const vpart_variant_data &variant : *source.variants ) {
            vpart_variant native_variant;
            native_variant.id = variant.id;
            native_variant.label_ = variant.label;
            native_variant.symbols = read_variant_symbols( variant.symbols, source.id );
            native_variant.symbols_broken = read_variant_symbols(
                                                variant.broken_symbols, source.id );
            if( native.variants.empty() ) {
                native.variant_default = native_variant.id;
            }
            native.variants[native_variant.id] = std::move( native_variant );
        }
    }
    if( source.variant_bases ) {
        native.variants_bases = *source.variant_bases;
    }
    if( source.qualities ) {
        native.qualities.clear();
        for( const auto &[quality, level] : *source.qualities ) {
            native.qualities[quality_id( quality )] = level;
        }
    }
    if( source.pseudo_tools ) {
        native.pseudo_tools.clear();
        for( const vpart_pseudo_tool_data &tool : *source.pseudo_tools ) {
            native.pseudo_tools.emplace( itype_id( tool.id ), tool.hotkey );
        }
    }
    if( source.folding_tools ) {
        native.folding_tools.clear();
        for( const std::string &tool : *source.folding_tools ) {
            native.folding_tools.emplace_back( tool );
        }
    }
    if( source.unfolding_tools ) {
        native.unfolding_tools.clear();
        for( const std::string &tool : *source.unfolding_tools ) {
            native.unfolding_tools.emplace_back( tool );
        }
    }
    if( source.folding_time_seconds ) {
        native.folding_time = time_duration::from_seconds( *source.folding_time_seconds );
    }
    if( source.unfolding_time_seconds ) {
        native.unfolding_time = time_duration::from_seconds( *source.unfolding_time_seconds );
    }
}

void world_content_transaction::impl::apply_vehicle_part_damage_and_controls(
    const vehicle_part_data &source, vpart_info &native )
{
    if( !source.breaks_into.empty() ) {
        native.breaks_into_group = item_group_id( source.breaks_into );
    }
    if( source.damage_reduction_set ) {
        native.damage_reduction.clear();
    }
    for( const auto &[damage, amount] : source.damage_reduction ) {
        native.damage_reduction[damage_type_id( damage )] = amount;
    }
    apply_vehicle_part_requirement( source.install, native.install_reqs,
                                    native.install_skills, native.install_moves );
    apply_vehicle_part_requirement( source.removal, native.removal_reqs,
                                    native.removal_skills, native.removal_moves );
    apply_vehicle_part_requirement( source.repair, native.repair_reqs,
                                    native.repair_skills, native.repair_moves );
    if( source.air_proficiencies ) {
        native.control_air.proficiencies.clear();
        for( const std::string &proficiency : *source.air_proficiencies ) {
            native.control_air.proficiencies.emplace( proficiency );
        }
    }
    if( source.land_proficiencies ) {
        native.control_land.proficiencies.clear();
        for( const std::string &proficiency : *source.land_proficiencies ) {
            native.control_land.proficiencies.emplace( proficiency );
        }
    }
    if( source.air_skills ) {
        native.control_air.skills.clear();
        for( const auto &[skill, level] : *source.air_skills ) {
            native.control_air.skills.emplace( skill_id( skill ), level );
        }
    }
    if( source.land_skills ) {
        native.control_land.skills.clear();
        for( const auto &[skill, level] : *source.land_skills ) {
            native.control_land.skills.emplace( skill_id( skill ), level );
        }
    }
}

void world_content_transaction::impl::apply_vehicle_part( std::string &error )
{
    std::vector<std::size_t> vehicle_part_order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order(
            vehicle_parts,
    []( const registration<vehicle_part_data> &entry ) {
        return entry.definition->id;
    },
    []( const registration<vehicle_part_data> &entry ) {
        return entry.definition->copy_from;
    },
    []( const std::string & id ) {
        return vpart_id( id ).is_valid();
    },
    vehicle_part_order, inheritance_error, "vehicle part" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : vehicle_part_order ) {
        const registration<vehicle_part_data> &entry = vehicle_parts[index];
        const vehicle_part_data &source = *entry.definition;
        const vpart_id id( source.id );
        vehicle_part_undo.emplace_back(
            id, id.is_valid() ? std::optional<vpart_info>( id.obj() ) : std::nullopt );
        vpart_info native = source.copy_from.empty() ? vpart_info() :
                            vpart_id( source.copy_from ).obj();
        native.id = id;
        native.src.clear();
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        apply_vehicle_part_basic_fields( source, native );
        apply_vehicle_part_collections_and_flags( source, native, error );
        apply_vehicle_part_variants_and_tools( source, native );
        apply_vehicle_part_slots( source, native );
        apply_vehicle_part_powertrain( source, native );
        apply_vehicle_part_damage_and_controls( source, native );
        detail::vehicle_part_registry().restore( native );
    }
}

void world_content_transaction::impl::apply_vehicle()
{
    std::string inheritance_error;
    std::vector<std::size_t> vehicle_order;
    if( !detail::resolve_platform_inheritance_order(
            vehicles,
    []( const registration<vehicle_data> &entry ) {
        return entry.definition->id;
    },
    []( const registration<vehicle_data> &entry ) {
        return entry.definition->copy_from;
    },
    []( const std::string & id ) {
        return vproto_id( id ).is_valid();
    },
    vehicle_order, inheritance_error, "vehicle" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : vehicle_order ) {
        const registration<vehicle_data> &entry = vehicles[index];
        const vehicle_data &source = *entry.definition;
        const vproto_id id( source.id );
        vehicle_undo.emplace_back(
            id, id.is_valid() ? std::optional<vehicle_prototype>( id.obj() ) : std::nullopt );
        vehicle_prototype native = source.copy_from.empty() ? vehicle_prototype() :
                                   vproto_id( source.copy_from ).obj();
        native.id = id;
        if( source.name ) {
            native.name = source.name->native();
        } else if( source.copy_from.empty() ) {
            native.name = no_translation( source.id );
        }
        native.src.clear();
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.blueprint.reset();
        apply_vehicle_powertrain_fields( source, native );
        if( source.color_palette_set ) {
            native.color_palette = vpalette_id( source.color_palette );
        }
        apply_vehicle_parts_and_spawns( source, native );
        const VehicleGroup *previous_group = detail::vehicle_group_registry_find( source.id );
        vehicle_self_group_undo.emplace_back(
            source.id, previous_group ? std::optional<VehicleGroup>( *previous_group ) :
            std::nullopt );
        VehicleGroup self_group = previous_group ? *previous_group : VehicleGroup();
        self_group.add_vehicle( id, 100 );
        detail::vehicle_group_registry_set( source.id, self_group );
        detail::vehicle_prototype_registry().restore( native );
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
