#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_content_detail
{

void hash_part( std::uint64_t &state, const std::string_view value )
{
    for( const unsigned char byte : value ) {
        state ^= byte;
        state *= 1099511628211ULL;
    }
    state ^= 0xff;
    state *= 1099511628211ULL;
}

void hash_part( std::uint64_t &state, const authored_text &value )
{
    hash_part( state, value.raw );
    hash_part( state, value.translated ? "localized" : "literal" );
    if( value.translated ) {
        hash_part( state, value.translated->context ? "context" : "no_context" );
        if( value.translated->context ) {
            hash_part( state, *value.translated->context );
        }
        hash_part( state, value.translated->plural ? "plural" : "singular" );
        if( value.translated->plural ) {
            hash_part( state, *value.translated->plural );
        }
    }
}

void hash_bool( std::uint64_t &state, const bool value )
{
    hash_part( state, value ? "true" : "false" );
}


void hash_optional_string( std::uint64_t &state, const std::optional<std::string> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_part( state, *value );
    }
}

void hash_optional_authored_text( std::uint64_t &state,
                                  const std::optional<authored_text> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_part( state, *value );
    }
}


void hash_distribution( std::uint64_t &state, const distribution_data &value )
{
    hash_number( state, static_cast<int>( value.type ) );
    hash_number( state, value.first );
    hash_number( state, value.second );
    hash_number( state, value.add );
    hash_number( state, value.terms.size() );
    for( const distribution_data &term : value.terms ) {
        hash_distribution( state, term );
    }
}

void hash_integer_distribution( std::uint64_t &state,
                                const integer_distribution_data &value )
{
    hash_number( state, static_cast<int>( value.type ) );
    hash_number( state, value.fixed );
    hash_number( state, value.bounds.minimum );
    hash_number( state, value.bounds.maximum );
    hash_number( state, value.parameter );
    hash_number( state, value.trials );
}

void hash_interval( std::uint64_t &state, const interval_data &value )
{
    hash_number( state, value.minimum );
    hash_number( state, value.maximum );
}

void hash_definition( std::uint64_t &state, const faction_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.description );
    hash_number( state, value.likes );
    hash_number( state, value.respects );
    hash_number( state, value.trusts );
    hash_bool( state, value.known );
    hash_number( state, value.size );
    hash_number( state, value.power );
    hash_number( state, value.wealth );
    hash_part( state, value.steal_persist ?
               ( *value.steal_persist ? "always" : "never" ) : "ask" );
    hash_number( state, value.food_calories );
    for( const auto &[vitamin, amount] : value.food_vitamins ) {
        hash_part( state, vitamin );
        hash_number( state, amount );
    }
    hash_bool( state, value.consumes_food );
    hash_bool( state, value.lone_wolf );
    hash_bool( state, value.limited_area );
    hash_part( state, value.currency );
    hash_part( state, value.monster_faction );
    for( const price_rule_data &rule : value.price_rules ) {
        hash_part( state, rule.item );
        hash_part( state, rule.group );
        hash_part( state, rule.category );
        hash_part( state, rule.message );
        hash_number( state, rule.markup );
        hash_number( state, rule.premium );
        hash_optional_number( state, rule.fixed_adjustment );
        hash_optional_number( state, rule.price );
        hash_part( state, rule.condition_handler );
    }
    for( const auto &[faction, flags] : value.relations ) {
        hash_part( state, faction );
        hash_strings( state, flags );
    }
    for( const faction_epilogue_data_definition &epilogue : value.epilogues ) {
        hash_part( state, epilogue.id );
        hash_optional_number( state, epilogue.power_min );
        hash_optional_number( state, epilogue.power_max );
        for( const faction_epilogue_condition_data &condition : epilogue.dynamic ) {
            hash_part( state, condition.faction );
            hash_optional_number( state, condition.power_min );
            hash_optional_number( state, condition.power_max );
        }
    }
}

void hash_definition( std::uint64_t &state, const npc_class_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.job_description );
    hash_bool( state, value.common );
    hash_number( state, value.common_spawn_weight );
    hash_bool( state, value.sells_belongings );
    hash_part( state, value.worn );
    hash_part( state, value.carry );
    hash_part( state, value.weapon );
    hash_optional_string( state, value.bye_message );
    hash_part( state, value.traits );
    hash_part( state, value.consumption_rates );
    hash_part( state, value.blacklist );
    hash_part( state, value.whitelist );
    hash_number( state, value.restock_minutes );
    hash_number( state, value.work_hours.first );
    hash_number( state, value.work_hours.second );
    hash_distribution( state, value.strength );
    hash_distribution( state, value.dexterity );
    hash_distribution( state, value.intelligence );
    hash_distribution( state, value.perception );
    hash_distribution( state, value.aggression );
    hash_distribution( state, value.bravery );
    hash_distribution( state, value.collector );
    hash_distribution( state, value.altruism );
    for( const auto &[category, rounds] : value.mutation_rounds ) {
        hash_part( state, category );
        hash_distribution( state, rounds );
    }
    for( const auto &[skill, distribution] : value.skills ) {
        hash_part( state, skill );
        hash_distribution( state, distribution );
    }
    for( const auto &[skill, distribution] : value.bonus_skills ) {
        hash_part( state, skill );
        hash_distribution( state, distribution );
    }
    for( const auto &[spell, level] : value.spells ) {
        hash_part( state, spell );
        hash_number( state, level );
    }
    for( const auto &[bionic, chance] : value.bionics ) {
        hash_part( state, bionic );
        hash_number( state, chance );
    }
    hash_strings( state, value.proficiencies );
    for( const shop_group_data &group : value.shop_groups ) {
        hash_part( state, group.id );
        hash_number( state, group.trust );
        hash_bool( state, group.strict );
        hash_bool( state, group.rigid );
        hash_part( state, group.refusal );
        hash_part( state, group.condition_handler );
    }
    for( const price_rule_data &rule : value.price_rules ) {
        hash_part( state, rule.item );
        hash_part( state, rule.group );
        hash_part( state, rule.category );
        hash_part( state, rule.message );
        hash_number( state, rule.markup );
        hash_number( state, rule.premium );
        hash_optional_number( state, rule.fixed_adjustment );
        hash_optional_number( state, rule.price );
        hash_part( state, rule.condition_handler );
    }
}

void hash_definition( std::uint64_t &state, const npc_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.unique_name );
    hash_part( state, value.suffix );
    hash_part( state, value.temporary_suffix );
    hash_part( state, value.gender );
    hash_part( state, value.npc_class );
    hash_part( state, value.faction );
    hash_number( state, value.attitude );
    hash_part( state, value.mission );
    hash_part( state, value.chat );
    hash_part( state, value.stole_item_chat );
    hash_strings( state, value.missions_offered );
    for( const auto &[topic, id] : value.dialogue_topics ) {
        hash_part( state, topic );
        hash_part( state, id );
    }
    for( const auto &[name, text] : value.snippets ) {
        hash_part( state, name );
        hash_part( state, text );
    }
    hash_optional_number( state, value.age );
    hash_optional_number( state, value.height );
    hash_optional_number( state, value.strength );
    hash_optional_number( state, value.dexterity );
    hash_optional_number( state, value.intelligence );
    hash_optional_number( state, value.perception );
    hash_part( state, value.personality ? "present" : "absent" );
    if( value.personality ) {
        for( const int component : *value.personality ) {
            hash_number( state, component );
        }
    }
    hash_strings( state, value.death_eocs );
    hash_part( state, value.death_handler );
}

void hash_definition( std::uint64_t &state, const overmap_terrain_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.symbol );
    hash_part( state, value.color );
    hash_part( state, value.see_cost );
    hash_part( state, value.travel_cost );
    hash_part( state, value.default_map_data );
    hash_part( state, value.vision_levels );
    hash_part( state, value.land_use_code );
    hash_part( state, value.extras );
    hash_part( state, value.connect_group );
    hash_part( state, value.entry_eoc );
    hash_part( state, value.exit_eoc );
    hash_part( state, value.entry_handler );
    hash_part( state, value.exit_handler );
    hash_optional_string( state, value.uniform_terrain );
    hash_strings( state, value.looks_like );
    hash_strings( state, value.post_process_generators );
    hash_number( state, value.monster_density );
    hash_part( state, value.static_spawns ? "present" : "absent" );
    if( value.static_spawns ) {
        hash_part( state, value.static_spawns->group );
        hash_interval( state, value.static_spawns->population );
        hash_number( state, value.static_spawns->chance );
    }
    hash_strings( state, value.flags );
}

void hash_definition( std::uint64_t &state, const overmap_special_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.subtype );
    hash_part( state, value.eoc );
    hash_part( state, value.condition_handler );
    hash_part( state, value.placement_handler );
    hash_part( state, value.spawns ? "present" : "absent" );
    if( value.spawns ) {
        hash_part( state, value.spawns->group );
        hash_interval( state, value.spawns->population );
        hash_interval( state, value.spawns->radius );
    }
    for( const special_terrain_data &terrain : value.terrains ) {
        hash_number( state, terrain.position.x );
        hash_number( state, terrain.position.y );
        hash_number( state, terrain.position.z );
        hash_part( state, terrain.terrain );
        hash_strings( state, terrain.locations );
        hash_strings( state, terrain.flags );
        hash_optional_string( state, terrain.camp_owner );
        hash_part( state, terrain.camp_name );
    }
    for( const special_connection_data &connection : value.connections ) {
        hash_number( state, connection.position.x );
        hash_number( state, connection.position.y );
        hash_number( state, connection.position.z );
        hash_part( state, connection.from ? "present" : "absent" );
        if( connection.from ) {
            for( const int coordinate : *connection.from ) {
                hash_number( state, coordinate );
            }
        }
        hash_part( state, connection.terrain );
        hash_part( state, connection.connection );
        hash_bool( state, connection.existing );
    }
    for( const special_location_data &location : value.check_for_locations ) {
        hash_number( state, location.position.x );
        hash_number( state, location.position.y );
        hash_number( state, location.position.z );
        hash_strings( state, location.locations );
    }
    for( const special_join_data &join : value.joins ) {
        hash_part( state, join.id );
        hash_part( state, join.opposite );
        hash_strings( state, join.into_locations );
    }
    for( const auto &[id, terrain] : value.mutable_terrains ) {
        hash_part( state, id );
        hash_part( state, terrain.terrain );
        hash_strings( state, terrain.locations );
        for( const auto &[direction, join] : terrain.joins ) {
            hash_part( state, direction );
            hash_part( state, join.id );
            hash_part( state, join.type );
            hash_strings( state, join.alternatives );
        }
        for( const auto &[direction, connection] : terrain.connections ) {
            hash_part( state, direction );
            hash_part( state, connection );
        }
        hash_optional_string( state, terrain.camp_owner );
        hash_part( state, terrain.camp_name );
    }
    hash_part( state, value.root );
    for( const std::vector<mutable_special_rule_data> &phase : value.phases ) {
        hash_number( state, phase.size() );
        for( const mutable_special_rule_data &rule : phase ) {
            hash_part( state, rule.name );
            hash_part( state, rule.maximum ? "present" : "absent" );
            if( rule.maximum ) {
                hash_integer_distribution( state, *rule.maximum );
            }
            hash_optional_number( state, rule.weight );
            for( const mutable_special_piece_data &piece : rule.pieces ) {
                hash_part( state, piece.overmap );
                hash_number( state, piece.position.x );
                hash_number( state, piece.position.y );
                hash_number( state, piece.position.z );
                hash_part( state, piece.rotation );
            }
        }
    }
    hash_strings( state, value.default_locations );
    hash_strings( state, value.flags );
    hash_interval( state, value.city_size );
    hash_interval( state, value.city_distance );
    hash_interval( state, value.occurrences );
    hash_number( state, value.priority );
    hash_bool( state, value.rotate );
}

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

namespace
{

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
    hash_optional_string( state, value.activatable_eoc );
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
