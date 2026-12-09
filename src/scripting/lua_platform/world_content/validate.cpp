#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void validate_factions(
    const std::vector<registration<faction_data>> &factions,
    const runtime &owner_runtime )
{
    for( const registration<faction_data> &entry : factions ) {
        const faction_data &faction = *entry.definition;
        if( faction.food_calories < 0 || faction.food_calories >
            std::numeric_limits<std::int64_t>::max() / 1000 ) {
            throw std::runtime_error( "faction '" + faction.id +
                                      "' has invalid food calories" );
        }
        for( const auto &[vitamin, amount] : faction.food_vitamins ) {
            if( vitamin.empty() || amount < 0 ) {
                throw std::runtime_error( "faction '" + faction.id +
                                          "' has invalid food vitamins" );
            }
        }
        for( const auto &[target, flags] : faction.relations ) {
            if( target.empty() ) {
                throw std::runtime_error( "faction '" + faction.id +
                                          "' has an empty relation target" );
            }
            for( const std::string &flag : flags ) {
                if( npc_factions::relation_strs.count( flag ) == 0 ) {
                    throw std::runtime_error( "faction '" + faction.id +
                                              "' has unknown relation flag '" + flag + "'" );
                }
            }
        }
        for( const faction_epilogue_data_definition &epilogue : faction.epilogues ) {
            if( epilogue.id.empty() ) {
                throw std::runtime_error( "faction '" + faction.id +
                                          "' has an epilogue without an id" );
            }
            for( const faction_epilogue_condition_data &condition : epilogue.dynamic ) {
                if( condition.faction.empty() ||
                    ( !condition.power_min && !condition.power_max ) ) {
                    throw std::runtime_error( "faction '" + faction.id +
                                              "' has an invalid dynamic epilogue condition" );
                }
            }
        }
        for( const price_rule_data &rule : faction.price_rules ) {
            if( !rule.condition_handler.empty() &&
                !runtime_has_handler( owner_runtime, rule.condition_handler ) ) {
                throw std::runtime_error( "faction '" + faction.id +
                                          "' price rule references missing handler '" +
                                          rule.condition_handler + "'" );
            }
        }
    }
}

void validate_npc_classes_and_npcs(
    const std::vector<registration<npc_class_data>> &npc_classes,
    const std::vector<registration<npc_data>> &npcs,
    const runtime &owner_runtime )
{
    for( const registration<npc_class_data> &entry : npc_classes ) {
        const npc_class_data &npc_class = *entry.definition;
        if( !std::isfinite( npc_class.common_spawn_weight ) ||
            npc_class.common_spawn_weight <= 0.0 ) {
            throw std::runtime_error( "NPC class '" + npc_class.id +
                                      "' has invalid common spawn weight" );
        }
        if( npc_class.restock_minutes < 0 || npc_class.restock_minutes >
            std::numeric_limits<int>::max() / 60 ||
            npc_class.work_hours.first < 0 || npc_class.work_hours.first > 24 ||
            npc_class.work_hours.second < 0 || npc_class.work_hours.second > 24 ) {
            throw std::runtime_error( "NPC class '" + npc_class.id +
                                      "' has invalid schedule values" );
        }
        for( const auto &[bionic, chance] : npc_class.bionics ) {
            if( bionic.empty() || chance < 0 || chance > 100 ) {
                throw std::runtime_error( "NPC class '" + npc_class.id +
                                          "' has invalid bionic chance" );
            }
        }
        for( const shop_group_data &group : npc_class.shop_groups ) {
            if( !group.condition_handler.empty() &&
                !runtime_has_handler( owner_runtime, group.condition_handler ) ) {
                throw std::runtime_error( "NPC class '" + npc_class.id +
                                          "' shop group references missing handler '" +
                                          group.condition_handler + "'" );
            }
        }
        for( const price_rule_data &rule : npc_class.price_rules ) {
            if( !rule.condition_handler.empty() &&
                !runtime_has_handler( owner_runtime, rule.condition_handler ) ) {
                throw std::runtime_error( "NPC class '" + npc_class.id +
                                          "' price rule references missing handler '" +
                                          rule.condition_handler + "'" );
            }
        }
    }
    for( const registration<npc_data> &entry : npcs ) {
        const npc_data &definition = *entry.definition;
        if( !definition.death_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.death_handler ) ) {
            throw std::runtime_error( "NPC '" + definition.id +
                                      "' references missing death handler '" +
                                      definition.death_handler + "'" );
        }
    }
}

void validate_overmap_terrains(
    const std::vector<registration<overmap_terrain_data>> &overmap_terrains,
    const runtime &owner_runtime )
{
    for( const registration<overmap_terrain_data> &entry : overmap_terrains ) {
        if( UTF8_getch( entry.definition->symbol ) == UNKNOWN_UNICODE ||
            color_from_string( entry.definition->color, report_color_error::no ) == c_unset ) {
            throw std::runtime_error( "overmap terrain '" + entry.definition->id +
                                      "' has an invalid symbol or color" );
        }
        static_cast<void>( io::string_to_enum<oter_type_t::see_costs>(
                               entry.definition->see_cost ) );
        static_cast<void>( io::string_to_enum<oter_travel_cost_type>(
                               entry.definition->travel_cost ) );
        if( entry.definition->static_spawns &&
            ( entry.definition->static_spawns->group.empty() ||
              entry.definition->static_spawns->population.minimum < 0 ||
              entry.definition->static_spawns->population.maximum <
              entry.definition->static_spawns->population.minimum ||
              entry.definition->static_spawns->chance < 0 ||
              entry.definition->static_spawns->chance > 100 ) ) {
            throw std::runtime_error( "overmap terrain '" + entry.definition->id +
                                      "' has invalid static spawns" );
        }
        for( const std::string *handler : {
                 &entry.definition->entry_handler, &entry.definition->exit_handler
             } ) {
            if( !handler->empty() && !runtime_has_handler( owner_runtime, *handler ) ) {
                throw std::runtime_error( "overmap terrain '" + entry.definition->id +
                                          "' references missing handler '" + *handler + "'" );
            }
        }
    }
}

void validate_mutable_overmap_special( const overmap_special_data &special )
{
    if( special.root.empty() || special.mutable_terrains.count( special.root ) == 0 ) {
        throw std::runtime_error( "mutable overmap special '" + special.id +
                                  "' has an unknown root" );
    }
    std::set<std::string> join_ids;
    for( const special_join_data &join : special.joins ) {
        if( join.id.empty() || !join_ids.insert( join.id ).second ) {
            throw std::runtime_error( "mutable overmap special '" + special.id +
                                      "' has an empty or duplicate join id" );
        }
    }
    for( const special_join_data &join : special.joins ) {
        if( !join.opposite.empty() && join_ids.count( join.opposite ) == 0 ) {
            throw std::runtime_error( "mutable overmap special '" + special.id +
                                      "' has an unknown opposite join '" +
                                      join.opposite + "'" );
        }
    }
    for( const auto &[terrain_id, terrain] : special.mutable_terrains ) {
        if( terrain_id.empty() || terrain.terrain.empty() ||
            terrain.camp_owner.has_value() != !terrain.camp_name.empty() ) {
            throw std::runtime_error( "mutable overmap special '" + special.id +
                                      "' has invalid terrain '" + terrain_id + "'" );
        }
        for( const auto &[direction, join] : terrain.joins ) {
            static_cast<void>( read_cube_direction( direction ) );
            if( join_ids.count( join.id ) == 0 ||
                ( join.type != "mandatory" && join.type != "available" ) ) {
                throw std::runtime_error( "mutable overmap special '" + special.id +
                                          "' terrain has an invalid join" );
            }
            for( const std::string &alternative : join.alternatives ) {
                if( join_ids.count( alternative ) == 0 ) {
                    throw std::runtime_error( "mutable overmap special '" +
                                              special.id +
                                              "' terrain has an unknown alternative join" );
                }
            }
        }
        for( const auto &[direction, connection] : terrain.connections ) {
            static_cast<void>( read_cube_direction( direction ) );
            if( connection.empty() ) {
                throw std::runtime_error( "mutable overmap special '" + special.id +
                                          "' terrain has an empty connection" );
            }
        }
    }
    if( special.phases.empty() ) {
        throw std::runtime_error( "mutable overmap special '" + special.id +
                                  "' has no phases" );
    }
    for( const std::vector<mutable_special_rule_data> &phase : special.phases ) {
        if( phase.empty() ) {
            throw std::runtime_error( "mutable overmap special '" + special.id +
                                      "' has an empty phase" );
        }
        for( const mutable_special_rule_data &rule : phase ) {
            if( rule.pieces.empty() || ( !rule.maximum && !rule.weight ) ||
                ( rule.weight && *rule.weight < 0 ) ||
                ( rule.maximum &&
                  rule.maximum->type == integer_distribution_data::kind::fixed &&
                  rule.maximum->fixed < 0 ) ) {
                throw std::runtime_error( "mutable overmap special '" + special.id +
                                          "' has an invalid placement rule" );
            }
            std::set<std::tuple<int, int, int>> positions;
            for( const mutable_special_piece_data &piece : rule.pieces ) {
                if( special.mutable_terrains.count( piece.overmap ) == 0 ||
                    !positions.emplace( piece.position.x, piece.position.y, piece.position.z ).second ) {
                    throw std::runtime_error( "mutable overmap special '" +
                                              special.id +
                                              "' rule has an invalid piece" );
                }
                static_cast<void>( read_rotation( piece.rotation ) );
            }
        }
    }
}

void validate_overmap_specials(
    const std::vector<registration<overmap_special_data>> &overmap_specials,
    const runtime &owner_runtime )
{
    for( const registration<overmap_special_data> &entry : overmap_specials ) {
        const overmap_special_data &special = *entry.definition;
        for( const std::string *handler : {
                 &special.condition_handler, &special.placement_handler
             } ) {
            if( !handler->empty() && !runtime_has_handler( owner_runtime, *handler ) ) {
                throw std::runtime_error( "overmap special '" + special.id +
                                          "' references missing handler '" + *handler + "'" );
            }
        }
        if( special.city_size.minimum < 0 ||
            special.city_size.maximum < special.city_size.minimum ||
            special.city_distance.minimum < 0 ||
            special.city_distance.maximum < special.city_distance.minimum ||
            special.occurrences.minimum < 0 ||
            special.occurrences.maximum < special.occurrences.minimum ) {
            throw std::runtime_error( "overmap special '" + special.id +
                                      "' has invalid placement constraints" );
        }
        if( special.spawns &&
            ( special.spawns->group.empty() ||
              special.spawns->population.minimum < 0 ||
              special.spawns->population.maximum < special.spawns->population.minimum ||
              special.spawns->radius.minimum < 0 ||
              special.spawns->radius.maximum < special.spawns->radius.minimum ) ) {
            throw std::runtime_error( "overmap special '" + special.id +
                                      "' has invalid monster spawns" );
        }
        if( special.subtype == "fixed" ) {
            std::set<std::tuple<int, int, int>> points;
            for( const special_terrain_data &terrain : special.terrains ) {
                if( !points.emplace( terrain.position.x, terrain.position.y, terrain.position.z ).second ) {
                    throw std::runtime_error( "overmap special '" + special.id +
                                              "' has duplicate terrain coordinates" );
                }
                if( terrain.camp_owner.has_value() != !terrain.camp_name.empty() ) {
                    throw std::runtime_error( "overmap special '" + special.id +
                                              "' terrain camp needs both owner and name" );
                }
            }
        } else if( special.subtype == "mutable" ) {
            validate_mutable_overmap_special( special );
        } else {
            throw std::runtime_error( "overmap special '" + special.id +
                                      "' has an unknown subtype" );
        }
    }
}

void validate_vehicle_part_set_patch(
    const vehicle_part_data &part,
    const std::optional<std::set<std::string>> &replacement,
    const std::optional<std::set<std::string>> &extend,
    const std::optional<std::set<std::string>> &remove,
    const char *field )
{
    if( ( extend || remove ) && part.copy_from.empty() ) {
        throw std::runtime_error( std::string( "vehicle part '" ) + part.id +
                                  "' patch." + field +
                                  " requires copy_from" );
    }
    if( replacement && ( extend || remove ) ) {
        throw std::runtime_error( std::string( "vehicle part '" ) + part.id +
                                  "' cannot replace and patch " + field +
                                  " in one definition" );
    }
    if( extend && remove ) {
        for( const std::string &value : *extend ) {
            if( remove->count( value ) != 0 ) {
                throw std::runtime_error(
                    std::string( "vehicle part '" ) + part.id +
                    "' has conflicting patch." + field + " operations for '" +
                    value + "'" );
            }
        }
    }
    for( const std::optional<std::set<std::string>> *values : {
             &extend, &remove
         } ) {
        if( *values ) {
            for( const std::string &value : **values ) {
                if( value.empty() ) {
                    throw std::runtime_error(
                        std::string( "vehicle part '" ) + part.id +
                        "' patch." + field + " contains an empty id" );
                }
            }
        }
    }
}

void validate_vehicle_parts(
    const std::vector<registration<vehicle_part_data>> &vehicle_parts,
    const runtime &owner_runtime,
    const bool check_engine_state )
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
    [check_engine_state]( const std::string & id ) {
        return !check_engine_state || vpart_id( id ).is_valid();
    },
    vehicle_part_order, inheritance_error, "vehicle part" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : vehicle_part_order ) {
        const registration<vehicle_part_data> &entry = vehicle_parts[index];
        const vehicle_part_data &part = *entry.definition;
        validate_vehicle_part_set_patch( part, part.categories, part.extend_categories,
                                         part.delete_categories, "categories" );
        validate_vehicle_part_set_patch( part, part.flags, part.extend_flags,
                                         part.delete_flags, "flags" );
        validate_vehicle_part_set_patch( part, part.emissions, part.extend_emissions,
                                         part.delete_emissions, "emissions" );
        validate_vehicle_part_set_patch( part, part.exhaust, part.extend_exhaust,
                                         part.delete_exhaust, "exhaust" );
        if( ( part.color && color_from_string( *part.color,
                                               report_color_error::no ) == c_unset ) ||
            ( part.broken_color && color_from_string( *part.broken_color,
                    report_color_error::no ) == c_unset ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has an invalid color" );
        }
        if( part.light_color && std::any_of( part.light_color->begin(),
        part.light_color->end(), []( const int channel ) {
        return channel < 0 || channel > 255;
    } ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has an invalid light color" );
        }
        if( ( part.size_ml && *part.size_ml < 0 ) ||
            ( part.folded_volume_ml && *part.folded_volume_ml < 0 ) ||
            ( part.folding_time_seconds && *part.folding_time_seconds < 0 ) ||
            ( part.unfolding_time_seconds && *part.unfolding_time_seconds < 0 ) ||
            ( part.balloon_height && ( !std::isfinite( *part.balloon_height ) ||
                                       *part.balloon_height < 0.0f ) ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid size or duration values" );
        }
        if( part.wheel &&
            ( !std::isfinite( part.wheel->rolling_resistance ) ||
              !std::isfinite( part.wheel->offroad_rating ) ||
              part.wheel->rolling_resistance < 0.0f || part.wheel->contact_area <= 0 ||
              ( part.wheel->tire && !part.wheel->tire->is_valid() ) ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid wheel data" );
        }
        if( ( part.powertrain.hardness && *part.powertrain.hardness < 0 ) ||
            ( part.powertrain.sub_size &&
              ( ( *part.powertrain.sub_size )[0] < 1 || ( *part.powertrain.sub_size )[1] < 1 ) ) ||
            ( part.powertrain.max_flight_altitude_m &&
              *part.powertrain.max_flight_altitude_m <= 0 ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid subtile or altitude metadata" );
        }
        if( ( part.rotor_diameter && *part.rotor_diameter <= 0 ) ||
            ( part.propeller_diameter && *part.propeller_diameter <= 0 ) ||
            ( part.ladder_length && *part.ladder_length < 0 ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid dimensional slot data" );
        }
        if( part.workbench &&
            ( !std::isfinite( part.workbench->multiplier ) ||
              part.workbench->multiplier <= 0.0f || part.workbench->mass_grams < 0 ||
              part.workbench->volume_ml < 0 ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid workbench data" );
        }
        if( part.terrain_transform && part.terrain_transform->post_field &&
            ( part.terrain_transform->post_field_intensity <= 0 ||
              part.terrain_transform->post_field_age_seconds < 0 ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' has invalid terrain transform field data" );
        }
        if( !part.activation_handler.empty() &&
            !runtime_has_handler( owner_runtime, part.activation_handler ) ) {
            throw std::runtime_error( "vehicle part '" + part.id +
                                      "' references missing handler '" +
                                      part.activation_handler + "'" );
        }
    }
}

void validate_vehicle_powertrain( const vehicle_data &vehicle )
{
    const vehicle_powertrain_data &pt = vehicle.powertrain;
    if( pt.grid_scale && ( *pt.grid_scale < 1 || *pt.grid_scale > 8 ) ) {
        throw std::runtime_error( "vehicle '" + vehicle.id + "' has invalid grid_scale" );
    }
    if( pt.curb_mass_grams && *pt.curb_mass_grams < 0 ) {
        throw std::runtime_error( "vehicle '" + vehicle.id + "' has negative curb_mass_grams" );
    }
    if( pt.drive_layout && !pt.drive_layout->empty() &&
        *pt.drive_layout != "FWD" && *pt.drive_layout != "RWD" && *pt.drive_layout != "AWD" ) {
        throw std::runtime_error( "vehicle '" + vehicle.id + "' has invalid drive_layout" );
    }
    if( pt.engine_orientation && !pt.engine_orientation->empty() &&
        *pt.engine_orientation != "longitudinal" && *pt.engine_orientation != "transverse" ) {
        throw std::runtime_error( "vehicle '" + vehicle.id + "' has invalid engine_orientation" );
    }
    if( pt.gear_selector && !pt.gear_selector->empty() &&
        *pt.gear_selector != "floor" && *pt.gear_selector != "column" ) {
        throw std::runtime_error( "vehicle '" + vehicle.id + "' has invalid gear_selector" );
    }
}

void validate_vehicles(
    const std::vector<registration<vehicle_data>> &vehicles,
    const bool check_engine_state )
{
    std::vector<std::size_t> vehicle_order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order(
            vehicles,
    []( const registration<vehicle_data> &entry ) {
    return entry.definition->id;
    },
    []( const registration<vehicle_data> &entry ) {
        return entry.definition->copy_from;
    },
    [check_engine_state]( const std::string & id ) {
        return !check_engine_state || vproto_id( id ).is_valid();
    },
    vehicle_order, inheritance_error, "vehicle" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    std::set<std::string> staged_vehicles;
    for( const std::size_t index : vehicle_order ) {
        const registration<vehicle_data> &entry = vehicles[index];
        const vehicle_data &vehicle = *entry.definition;
        validate_vehicle_powertrain( vehicle );
        if( ( vehicle.extend_parts || vehicle.delete_parts ) &&
            vehicle.copy_from.empty() ) {
            throw std::runtime_error( "vehicle '" + vehicle.id +
                                      " collection patch requires copy_from" );
        }
        if( vehicle.delete_parts && !vehicle.parts.empty() ) {
            throw std::runtime_error( "vehicle '" + vehicle.id +
                                      " cannot combine direct parts with delete_parts" );
        }
        if( vehicle.extend_parts && vehicle.delete_parts ) {
            for( const vehicle_part_placement_data &removed : *vehicle.delete_parts ) {
                if( std::any_of( vehicle.extend_parts->begin(),
                                 vehicle.extend_parts->end(),
                [&removed]( const vehicle_part_placement_data & added ) {
                return same_vehicle_part_placement( added, removed );
            } ) ) {
                    throw std::runtime_error( "vehicle '" + vehicle.id +
                                              " has conflicting extend_parts/delete_parts" );
                }
            }
        }
        // Native turret parts and deferred JSON parts do not exist until global
        // finalization.  Validate placement values now, and resolved part ids in
        // validate_finalized(), after the native part registry is complete.
        for( const vehicle_part_placement_data &part : vehicle.parts ) {
            if( part.part.empty() ||
                !std::isfinite( part.direction ) || part.direction < 0 || part.direction >= 360 ||
                part.with_ammo < 0 || part.with_ammo > 100 ||
                ( part.ammo_quantity.first >= 0 &&
                  part.ammo_quantity.second < part.ammo_quantity.first ) ) {
                throw std::runtime_error( "vehicle '" + vehicle.id +
                                          "' has an invalid part placement '" + part.part +
                                          "' at (" + std::to_string( part.position.x ) + ", " +
                                          std::to_string( part.position.y ) + ")" );
            }
        }
        for( const std::optional<std::vector<vehicle_part_placement_data>> *patch : {
                 &vehicle.extend_parts, &vehicle.delete_parts
             } ) {
            if( *patch ) {
                for( const vehicle_part_placement_data &part : **patch ) {
                    if( part.part.empty() ||
                        !std::isfinite( part.direction ) || part.direction < 0 || part.direction >= 360 ||
                        part.with_ammo < 0 || part.with_ammo > 100 ||
                        ( part.ammo_quantity.first >= 0 &&
                          part.ammo_quantity.second < part.ammo_quantity.first ) ) {
                        throw std::runtime_error( "vehicle '" + vehicle.id +
                                                  "' has an invalid collection patch for part '" + part.part +
                                                  "' at (" + std::to_string( part.position.x ) + ", " +
                                                  std::to_string( part.position.y ) + ")" );
                    }
                }
            }
        }
        for( const vehicle_item_data &spawn : vehicle.items ) {
            if( spawn.chance < 0 || spawn.chance > 100 ||
                spawn.with_ammo < 0 || spawn.with_ammo > 100 ||
                spawn.with_magazine < 0 || spawn.with_magazine > 100 ) {
                throw std::runtime_error( "vehicle '" + vehicle.id +
                                          "' has an invalid item spawn" );
            }
        }
        staged_vehicles.insert( vehicle.id );
    }
}

} // namespace

bool world_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state, std::string &error ) const
{
    try {
        const auto faction_exists = []( const std::string & id ) {
            const auto &values = detail::faction_template_registry();
            return std::any_of( values.begin(), values.end(), [&id]( const faction_template & value ) {
                return value.id == faction_id( id );
            } );
        };
        validate_registrations( pimpl_->factions, "faction", check_engine_state, faction_exists );
        validate_registrations( pimpl_->npc_classes, "NPC class", check_engine_state,
        []( const std::string & id ) {
            return npc_class_id( id ).is_valid();
        } );
        validate_registrations( pimpl_->npcs, "NPC", check_engine_state,
        []( const std::string & id ) {
            return npc_template_id( id ).is_valid();
        } );
        validate_registrations( pimpl_->overmap_terrains, "overmap terrain", check_engine_state,
        []( const std::string & id ) {
            return oter_type_str_id( id ).is_valid() ||
                   detail::overmap_terrain_type_is_pending( id );
        } );
        validate_registrations( pimpl_->overmap_specials, "overmap special", check_engine_state,
        []( const std::string & id ) {
            return overmap_special_id( id ).is_valid();
        } );
        validate_registrations( pimpl_->vehicle_parts, "vehicle part", check_engine_state,
        []( const std::string & id ) {
            return vpart_id( id ).is_valid();
        } );
        validate_registrations( pimpl_->vehicles, "vehicle", check_engine_state,
        []( const std::string & id ) {
            return vproto_id( id ).is_valid();
        } );
        validate_factions( pimpl_->factions, owner_runtime );
        validate_npc_classes_and_npcs( pimpl_->npc_classes, pimpl_->npcs, owner_runtime );
        validate_overmap_terrains( pimpl_->overmap_terrains, owner_runtime );
        validate_overmap_specials( pimpl_->overmap_specials, owner_runtime );
        validate_vehicle_parts( pimpl_->vehicle_parts, owner_runtime, check_engine_state );
        validate_vehicles( pimpl_->vehicles, check_engine_state );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_world_content.h"

namespace cata::lua_platform
{

bool world_content_transaction::validate( const runtime &, bool, std::string &error ) const
{
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
