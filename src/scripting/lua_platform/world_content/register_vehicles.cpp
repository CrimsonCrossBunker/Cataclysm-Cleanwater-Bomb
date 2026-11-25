#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void world_content_transaction::impl::install_vehicle_part_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "VehiclePart", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<vehicle_part_data>();
        value->id = options.get_or( "id", std::string() );
        value->copy_from = options.get_or( "copy_from", std::string() );
        value->name = read_optional_authored_text( options, "name" );
        value->description = read_optional_authored_text( options, "description" );
        value->item = read_optional<std::string>( options, "item" );
        value->remove_as = read_optional<std::string>( options, "remove_as" );
        value->location = read_optional<std::string>( options, "location" );
        value->looks_like = read_optional<std::string>( options, "looks_like" );
        value->color = read_optional<std::string>( options, "color" );
        value->broken_color = read_optional<std::string>( options, "broken_color" );
        value->fuel_type = read_optional<std::string>( options, "fuel_type" );
        value->default_ammo = read_optional<std::string>( options, "default_ammo" );
        value->durability = read_optional<int>( options, "durability" );
        value->size_ml = read_optional<int>( options, "size_ml" );
        value->folded_volume_ml = read_optional<int>( options, "folded_volume_ml" );
        value->damage_modifier = read_optional<int>( options, "damage_modifier" );
        value->power_watts = read_optional<int>( options, "power_watts" );
        value->epower_watts = read_optional<int>( options, "epower_watts" );
        value->energy_consumption_watts =
            read_optional<int>( options, "energy_consumption_watts" );
        value->balloon_height = read_optional<float>( options, "balloon_height" );
        value->backfire_threshold = read_optional<float>( options, "backfire_threshold" );
        value->backfire_frequency = read_optional<int>( options, "backfire_frequency" );
        value->damaged_power_factor = read_optional<float>( options, "damaged_power_factor" );
        value->noise_factor = read_optional<int>( options, "noise_factor" );
        value->m2c = read_optional<int>( options, "m2c" );
        value->muscle_power_factor = read_optional<int>( options, "muscle_power_factor" );
        value->bonus = read_optional<int>( options, "bonus" );
        value->cargo_weight_modifier = read_optional<int>( options, "cargo_weight_modifier" );
        value->cargo_spoil_multiplier = read_optional<int>( options, "cargo_spoil_multiplier" );
        value->comfort = read_optional<int>( options, "comfort" );
        value->floor_bedding_warmth_celsius = read_optional<double>(
                options, "floor_bedding_warmth_celsius" );
        value->bonus_fire_warmth_feet_celsius = read_optional<double>(
                options, "bonus_fire_warmth_feet_celsius" );
        value->default_tint_color = read_optional<std::string>(
                                        options, "default_tint_color" );
        value->activatable_eoc = read_optional<std::string>( options, "activatable_eoc" );
        value->activation_handler = options.get_or( "on_activate", std::string() );
        if( const sol::optional<sol::table> light_color =
                options.get<sol::optional<sol::table>>( "light_color" ) ) {
            const std::vector<int> channels = read_dense_array<int>(
                                                  *light_color, "vehicle part light color" );
            if( channels.size() != 3 ) {
                throw std::invalid_argument(
                    "vehicle part light_color must have red, green, and blue channels" );
            }
            value->light_color = std::array<int, 3> { channels[0], channels[1], channels[2] };
        }
        if( const sol::optional<sol::table> categories =
                options.get<sol::optional<sol::table>>( "categories" ) ) {
            value->categories = read_string_set( categories, "vehicle part categories" );
        }
        if( const sol::optional<sol::table> flags =
                options.get<sol::optional<sol::table>>( "flags" ) ) {
            value->flags = read_string_set( flags, "vehicle part flags" );
        }
        if( const sol::optional<sol::table> emissions =
                options.get<sol::optional<sol::table>>( "emissions" ) ) {
            value->emissions = read_string_set( emissions, "vehicle part emissions" );
        }
        if( const sol::optional<sol::table> exhaust =
                options.get<sol::optional<sol::table>>( "exhaust" ) ) {
            value->exhaust = read_string_set( exhaust, "vehicle part exhaust emissions" );
        }
        if( const sol::optional<sol::table> patch =
                options.get<sol::optional<sol::table>>( "patch" ) ) {
            static const std::set<std::string> patch_fields = {
                "extend_categories", "delete_categories", "extend_flags",
                "delete_flags", "extend_emissions", "delete_emissions",
                "extend_exhaust", "delete_exhaust"
            };
            require_known_table_keys( *patch, patch_fields, "vehicle part patch" );
            value->extend_categories = read_string_set(
                                           patch->get<sol::optional<sol::table>>(
                                               "extend_categories" ),
                                           "vehicle part patch.extend_categories" );
            value->delete_categories = read_string_set(
                                           patch->get<sol::optional<sol::table>>(
                                               "delete_categories" ),
                                           "vehicle part patch.delete_categories" );
            value->extend_flags = read_string_set(
                                      patch->get<sol::optional<sol::table>>(
                                          "extend_flags" ),
                                      "vehicle part patch.extend_flags" );
            value->delete_flags = read_string_set(
                                      patch->get<sol::optional<sol::table>>(
                                          "delete_flags" ),
                                      "vehicle part patch.delete_flags" );
            value->extend_emissions = read_string_set(
                                          patch->get<sol::optional<sol::table>>(
                                              "extend_emissions" ),
                                          "vehicle part patch.extend_emissions" );
            value->delete_emissions = read_string_set(
                                          patch->get<sol::optional<sol::table>>(
                                              "delete_emissions" ),
                                          "vehicle part patch.delete_emissions" );
            value->extend_exhaust = read_string_set(
                                        patch->get<sol::optional<sol::table>>(
                                            "extend_exhaust" ),
                                        "vehicle part patch.extend_exhaust" );
            value->delete_exhaust = read_string_set(
                                        patch->get<sol::optional<sol::table>>(
                                            "delete_exhaust" ),
                                        "vehicle part patch.delete_exhaust" );
        }
        if( const sol::optional<sol::table> fuel_options =
                options.get<sol::optional<sol::table>>( "fuel_options" ) ) {
            value->fuel_options = read_string_vector(
                                      fuel_options, "vehicle part fuel options" );
            value->fuel_options_set = true;
        }
        if( const sol::optional<sol::table> exclusions =
                options.get<sol::optional<sol::table>>( "engine_exclusions" ) ) {
            value->engine_exclusions = read_string_set(
                                           exclusions, "vehicle part engine exclusions" );
        }
        value->breaks_into = options.get_or( "breaks_into", std::string() );
        if( const sol::optional<sol::table> reductions =
                options.get<sol::optional<sol::table>>( "damage_reduction" ) ) {
            value->damage_reduction_set = true;
            for( const auto &entry : *reductions ) {
                value->damage_reduction[entry.first.as<std::string>()] = entry.second.as<float>();
            }
        }
        if( const sol::optional<sol::table> variants =
                options.get<sol::optional<sol::table>>( "variants" ) ) {
            value->variants.emplace();
            for( const sol::table &variant : read_dense_array<sol::table>( *variants,
                    "vehicle part variants" ) ) {
                value->variants->push_back( {
                    variant.get_or( "id", std::string() ),
                    variant.get_or( "label", std::string() ),
                    variant.get_or( "symbols", std::string( "?" ) ),
                    variant.get_or( "broken_symbols", std::string( "?" ) )
                } );
            }
        }
        if( const sol::optional<sol::table> bases =
                options.get<sol::optional<sol::table>>( "variant_bases" ) ) {
            value->variant_bases.emplace();
            for( const sol::table &base : read_dense_array<sol::table>(
                     *bases, "vehicle part variant bases" ) ) {
                value->variant_bases->emplace_back(
                    base.get_or( "id", std::string() ),
                    base.get_or( "label", std::string() ) );
            }
        }
        if( const sol::optional<sol::table> enchantments =
                options.get<sol::optional<sol::table>>( "enchantments" ) ) {
            value->enchantments = read_string_vector(
                                      enchantments, "vehicle part enchantments" );
        }
        const auto read_integer_map = []( const sol::table & source,
        const char *description ) {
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
        };
        if( const sol::optional<sol::table> qualities =
                options.get<sol::optional<sol::table>>( "qualities" ) ) {
            value->qualities = read_integer_map( *qualities, "vehicle part qualities" );
        }
        if( const sol::optional<sol::table> tools =
                options.get<sol::optional<sol::table>>( "pseudo_tools" ) ) {
            value->pseudo_tools.emplace();
            for( const sol::table &tool : read_dense_array<sol::table>(
                     *tools, "vehicle part pseudo tools" ) ) {
                const std::string hotkey = tool.get_or( "hotkey", std::string() );
                value->pseudo_tools->push_back( {
                    tool.get_or( "id", std::string() ),
                    hotkey.empty() ? -1 : static_cast<unsigned char>( hotkey.front() )
                } );
            }
        }
        if( const sol::optional<sol::table> tools =
                options.get<sol::optional<sol::table>>( "folding_tools" ) ) {
            value->folding_tools = read_string_vector(
                                       tools, "vehicle part folding tools" );
        }
        if( const sol::optional<sol::table> tools =
                options.get<sol::optional<sol::table>>( "unfolding_tools" ) ) {
            value->unfolding_tools = read_string_vector(
                                         tools, "vehicle part unfolding tools" );
        }
        value->folding_time_seconds = read_optional<std::int64_t>(
                                          options, "folding_time_seconds" );
        value->unfolding_time_seconds = read_optional<std::int64_t>(
                                            options, "unfolding_time_seconds" );
        if( const sol::optional<sol::table> wheel =
                options.get<sol::optional<sol::table>>( "wheel" ) ) {
            vpart_wheel_data parsed;
            parsed.rolling_resistance = wheel->get_or( "rolling_resistance", 1.0f );
            parsed.contact_area = wheel->get_or( "contact_area", 1 );
            parsed.offroad_rating = wheel->get_or( "offroad_rating", 0.5f );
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
            value->wheel = std::move( parsed );
        }
        value->rotor_diameter = read_optional<int>( options, "rotor_diameter" );
        value->propeller_diameter = read_optional<int>( options, "propeller_diameter" );
        value->ladder_length = read_optional<int>( options, "ladder_length" );
        if( const sol::optional<sol::table> workbench =
                options.get<sol::optional<sol::table>>( "workbench" ) ) {
            value->workbench = vpart_workbench_data {
                workbench->get_or( "multiplier", 1.0f ),
                workbench->get_or<std::int64_t>( "mass_grams", 0 ),
                workbench->get_or<std::int64_t>( "volume_ml", 0 )
            };
        }
        if( const sol::optional<sol::table> toolkit =
                options.get<sol::optional<sol::table>>( "toolkit_allowed_tools" ) ) {
            value->toolkit_allowed_tools = read_string_set(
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
            value->terrain_transform = std::move( parsed );
        }
        const auto read_requirement = []( const sol::optional<sol::table> &source,
        vpart_requirement_data & target ) {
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
        };
        read_requirement( options.get<sol::optional<sol::table>>( "install" ), value->install );
        read_requirement( options.get<sol::optional<sol::table>>( "removal" ), value->removal );
        read_requirement( options.get<sol::optional<sol::table>>( "repair" ), value->repair );
        if( const sol::optional<sol::table> control =
                options.get<sol::optional<sol::table>>( "control" ) ) {
            if( const sol::optional<sol::table> proficiencies =
                    control->get<sol::optional<sol::table>>( "air_proficiencies" ) ) {
                value->air_proficiencies = read_string_set(
                                               proficiencies, "air control proficiencies" );
            }
            if( const sol::optional<sol::table> proficiencies =
                    control->get<sol::optional<sol::table>>( "land_proficiencies" ) ) {
                value->land_proficiencies = read_string_set(
                                                proficiencies, "land control proficiencies" );
            }
            if( const sol::optional<sol::table> skills =
                    control->get<sol::optional<sol::table>>( "air_skills" ) ) {
                value->air_skills = read_integer_map( *skills, "air control skills" );
            }
            if( const sol::optional<sol::table> skills =
                    control->get<sol::optional<sol::table>>( "land_skills" ) ) {
                value->land_skills = read_integer_map( *skills, "land control skills" );
            }
        }
        return vpart_handle{ std::move( value ), owner };
    } );
}

void world_content_transaction::impl::install_vehicle_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "Vehicle", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<vehicle_data>();
        value->id = options.get_or( "id", std::string() );
        value->copy_from = options.get_or( "copy_from", std::string() );
        value->name = read_optional_authored_text( options, "name" );
        if( const std::optional<std::string> palette = read_optional<std::string>(
                options, "color_palette" ) ) {
            value->color_palette = *palette;
            value->color_palette_set = true;
        }
        const auto read_part_placement = []( const sol::table & part ) {
            static const std::set<std::string> placement_fields = {
                "x", "y", "part", "variant", "with_ammo", "ammo_types",
                "ammo_quantity", "fuel", "tools"
            };
            require_known_table_keys( part, placement_fields,
                                      "vehicle part placement" );
            vehicle_part_placement_data parsed;
            parsed.position.x = part.get_or( "x", 0 );
            parsed.position.y = part.get_or( "y", 0 );
            parsed.part = part.get_or( "part", std::string() );
            parsed.variant = part.get_or( "variant", std::string() );
            parsed.with_ammo = part.get_or( "with_ammo", 0 );
            parsed.ammo_types = read_string_set(
                                    part.get<sol::optional<sol::table>>( "ammo_types" ),
                                    "vehicle part ammo types" );
            if( const sol::optional<sol::table> quantity =
                    part.get<sol::optional<sol::table>>( "ammo_quantity" ) ) {
                const std::vector<int> range = read_dense_array<int>(
                                                   *quantity, "vehicle part ammo quantity" );
                if( range.size() != 2 ) {
                    throw std::invalid_argument(
                        "vehicle part ammo quantity needs two integers" );
                }
                parsed.ammo_quantity = { range[0], range[1] };
            }
            parsed.fuel = part.get_or( "fuel", std::string() );
            parsed.tools = read_string_vector(
                               part.get<sol::optional<sol::table>>( "tools" ),
                               "vehicle part tools" );
            return parsed;
        };
        if( const sol::optional<sol::table> parts =
                options.get<sol::optional<sol::table>>( "parts" ) ) {
            for( const sol::table &part : read_dense_array<sol::table>( *parts,
                "vehicle parts" ) ) {
                value->parts.push_back( read_part_placement( part ) );
            }
        }
        if( const sol::optional<sol::table> patch =
                options.get<sol::optional<sol::table>>( "patch" ) ) {
            static const std::set<std::string> patch_fields = {
                "extend_parts", "delete_parts"
            };
            require_known_table_keys( *patch, patch_fields, "vehicle patch" );
            if( const sol::optional<sol::table> extend =
                    patch->get<sol::optional<sol::table>>( "extend_parts" ) ) {
                value->extend_parts.emplace();
                for( const sol::table &part : read_dense_array<sol::table>(
                         *extend, "vehicle patch.extend_parts" ) ) {
                    value->extend_parts->push_back( read_part_placement( part ) );
                }
            }
            if( const sol::optional<sol::table> remove =
                    patch->get<sol::optional<sol::table>>( "delete_parts" ) ) {
                value->delete_parts.emplace();
                for( const sol::table &part : read_dense_array<sol::table>(
                         *remove, "vehicle patch.delete_parts" ) ) {
                    value->delete_parts->push_back( read_part_placement( part ) );
                }
            }
        }
        if( const sol::optional<sol::table> items =
                options.get<sol::optional<sol::table>>( "items" ) ) {
            value->items_set = true;
            for( const sol::table &item : read_dense_array<sol::table>( *items,
                    "vehicle item spawns" ) ) {
                vehicle_item_data parsed;
                parsed.position.x = item.get_or( "x", 0 );
                parsed.position.y = item.get_or( "y", 0 );
                parsed.chance = item.get_or( "chance", 0 );
                parsed.with_ammo = item.get_or( "with_ammo", 0 );
                parsed.with_magazine = item.get_or( "with_magazine", 0 );
                if( const sol::optional<sol::table> spawned =
                        item.get<sol::optional<sol::table>>( "items" ) ) {
                    for( const sol::object &spawn : read_dense_array<sol::object>(
                             *spawned, "vehicle spawn items" ) ) {
                        if( spawn.get_type() == sol::type::string ) {
                            parsed.items.emplace_back( spawn.as<std::string>(), std::string() );
                        } else if( spawn.get_type() == sol::type::table ) {
                            const sol::table descriptor = spawn.as<sol::table>();
                            parsed.items.emplace_back(
                                descriptor.get_or( "id", std::string() ),
                                descriptor.get_or( "variant", std::string() ) );
                        } else {
                            throw std::invalid_argument(
                                "vehicle spawn item must be a string or table" );
                        }
                    }
                }
                parsed.groups = read_string_vector(
                                    item.get<sol::optional<sol::table>>( "groups" ),
                                    "vehicle spawn groups" );
                value->items.push_back( std::move( parsed ) );
            }
        }
        if( const sol::optional<sol::table> zones =
                options.get<sol::optional<sol::table>>( "zones" ) ) {
            value->zones_set = true;
            for( const sol::table &zone : read_dense_array<sol::table>( *zones,
                    "vehicle zones" ) ) {
                value->zones.push_back( {
                    point( zone.get_or( "x", 0 ), zone.get_or( "y", 0 ) ),
                    zone.get_or( "type", std::string() ),
                    zone.get_or( "name", std::string() ),
                    zone.get_or( "filter", std::string() )
                } );
            }
        }
        return vehicle_handle{ std::move( value ), owner };
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
