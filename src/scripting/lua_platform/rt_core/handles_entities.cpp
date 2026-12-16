#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_bindings_values.h"

namespace cata::lua_platform::rt_core_detail
{

void scenario_location( const std::shared_ptr<owner_token> &token,
                        scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario location id cannot be empty" );
    }
    def.locations.push_back( id );
    def.has_locations = true;
}

void scenario_profession( const std::shared_ptr<owner_token> &token,
                          scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario profession id cannot be empty" );
    }
    def.professions.push_back( id );
    def.has_professions = true;
}

void scenario_allowed_trait( const std::shared_ptr<owner_token> &token,
                             scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario trait id cannot be empty" );
    }
    def.allowed_traits.push_back( id );
    def.has_allowed_traits = true;
}

void scenario_forced_trait( const std::shared_ptr<owner_token> &token,
                            scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario trait id cannot be empty" );
    }
    def.forced_traits.push_back( id );
    def.has_forced_traits = true;
}

void scenario_forbidden_trait( const std::shared_ptr<owner_token> &token,
                               scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario trait id cannot be empty" );
    }
    def.forbidden_traits.push_back( id );
    def.has_forbidden_traits = true;
}

void scenario_flag( const std::shared_ptr<owner_token> &token,
                    scenario_definition_data &def, const std::string &name )
{
    require_building_handle( token, def, "scenario" );
    if( name.empty() ) {
        throw std::runtime_error( "scenario flag cannot be empty" );
    }
    def.flags.push_back( name );
    def.has_flags = true;
}

void scenario_requirement( const std::shared_ptr<owner_token> &token,
                           scenario_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scenario" );
    if( id.empty() ) {
        throw std::runtime_error( "scenario requirement id cannot be empty" );
    }
    def.requirement = id;
}

void scenario_on_start( const std::shared_ptr<owner_token> &token,
                        scenario_definition_data &def, const std::string &handler_id )
{
    require_building_handle( token, def, "scenario" );
    if( handler_id.empty() ) {
        throw std::runtime_error(
            "scenario start handler id cannot be empty" );
    }
    def.start_handler = handler_id;
}

void vehicle_color_palette_group( const std::shared_ptr<owner_token> &token,
                                  vehicle_color_palette_definition_data &def,
                                  const sol::table &fuzzy_ids, const sol::table &colors )
{
    require_building_handle( token, def, "vehicle color palette" );
    const std::size_t fuzzy_count = require_dense_array(
                                        fuzzy_ids, "vehicle color palette fuzzy ids", 1, 4096 );
    const std::size_t color_count = require_dense_array(
                                        colors, "vehicle color palette colors", 1, 4096 );
    if( color_count == 0 ) {
        throw std::runtime_error(
            "vehicle color palette groups require at least one color" );
    }
    vehicle_color_palette_group_data group;
    for( std::size_t index = 1; index <= fuzzy_count; ++index ) {
        const std::string fuzzy = fuzzy_ids.raw_get<std::string>( index );
        if( fuzzy.empty() ) {
            throw std::runtime_error(
                "vehicle color palette fuzzy ids cannot be empty" );
        }
        group.fuzzy_ids.push_back( fuzzy );
    }
    for( std::size_t index = 1; index <= color_count; ++index ) {
        const sol::table entry = colors.raw_get<sol::table>( index );
        require_dense_array( entry, "vehicle color palette color entry", 2, 2 );
        const std::string name = entry.raw_get<std::string>( 1 );
        const std::int64_t weight = entry.raw_get<std::int64_t>( 2 );
        if( name.empty() || weight <= 0 ) {
            throw std::runtime_error(
                "vehicle color palette colors require a name and a positive weight" );
        }
        group.colors.emplace_back( name, weight );
    }
    def.groups.push_back( std::move( group ) );
}

static void append_monster_group_entry( monster_group_definition_data &def,
                                        monster_group_entry_definition_data value,
                                        const sol::optional<sol::table> &options )
{
    if( options ) {
        if( const auto starts = options->get<sol::optional<script_time_duration>>( "starts" ) ) {
            value.starts = starts->to_native();
        }
        if( const auto ends = options->get<sol::optional<script_time_duration>>( "ends" ) ) {
            value.ends = ends->to_native();
        }
        if( const auto event = options->get<sol::optional<std::string>>( "event" ) ) {
            const auto parsed = io::string_to_enum_optional<holiday>( *event );
            if( !parsed ) {
                throw std::runtime_error( "unknown monster group holiday '" + *event + "'" );
            }
            value.event = *parsed;
        }
        if( const auto conditions = options->get<sol::optional<sol::table>>( "conditions" ) ) {
            const std::size_t count = require_dense_array(
                                          *conditions, "monster group spawn conditions", 0, 1024 );
            for( std::size_t i = 1; i <= count; ++i ) {
                value.conditions.push_back( conditions->raw_get<std::string>( i ) );
            }
        }
        if( const auto ammo = options->get<sol::optional<sol::table>>( "ammo" ) ) {
            const std::size_t count = require_dense_array( *ammo, "monster group spawn ammo", 0, 1024 );
            for( std::size_t i = 1; i <= count; ++i ) {
                const sol::table item = ammo->raw_get<sol::table>( i );
                const std::string id = item.get<std::string>( "id" );
                const std::int64_t minimum = item.get<std::int64_t>( "minimum" );
                const std::int64_t maximum = item.get_or( "maximum", minimum );
                if( id.empty() || minimum < 0 || maximum < minimum ||
                    maximum > std::numeric_limits<int16_t>::max() ) {
                    throw std::runtime_error( "invalid monster group spawn ammo range" );
                }
                value.data.ammo.emplace( itype_id( id ), jmapgen_int( static_cast<int>( minimum ),
                        static_cast<int>( maximum ) ) );
            }
        }
        value.resolve_after_finalization = options->get_or( "resolve_after_finalization", false );
    }
    def.entries.push_back( std::move( value ) );
}

void monster_group_monster( const std::shared_ptr<owner_token> &token,
                            monster_group_definition_data &def,
                            const std::string &id, const std::int64_t weight,
                            const std::int64_t cost, const std::int64_t pack_minimum,
                            const std::int64_t pack_maximum,
                            const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "monster group" );
    validate_monster_group_entry( id, weight, cost, pack_minimum, pack_maximum );
    append_monster_group_entry( def, monster_group_entry_definition_data{
        id, std::string(), weight, cost, pack_minimum, pack_maximum
    }, options );
}

void monster_group_group( const std::shared_ptr<owner_token> &token,
                          monster_group_definition_data &def,
                          const std::string &id, const std::int64_t weight,
                          const std::int64_t cost, const std::int64_t pack_minimum,
                          const std::int64_t pack_maximum,
                          const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "monster group" );
    validate_monster_group_entry( id, weight, cost, pack_minimum, pack_maximum );
    append_monster_group_entry( def, monster_group_entry_definition_data{
        std::string(), id, weight, cost, pack_minimum, pack_maximum
    }, options );
}

void vehicle_group_vehicle( const std::shared_ptr<owner_token> &token,
                            vehicle_group_definition_data &def,
                            const std::string &vehicle_id, const std::int64_t weight )
{
    require_building_handle( token, def, "vehicle group" );
    if( vehicle_id.empty() || weight <= 0 ) {
        throw std::runtime_error( "vehicle-group entries need an id and positive weight" );
    }
    def.entries.emplace_back( vehicle_id, weight );
}

std::pair<std::int64_t, std::int64_t> vehicle_coordinate_range(
    const sol::object &value, const std::string_view axis )
{
    if( value.is<std::int64_t>() ) {
        const std::int64_t coordinate = value.as<std::int64_t>();
        return { coordinate, coordinate };
    }
    if( value.is<sol::table>() ) {
        const sol::table range = value.as<sol::table>();
        require_dense_array( range, "vehicle placement " + std::string( axis ) + " range",
                             2, 2 );
        return { range.raw_get<std::int64_t>( 1 ), range.raw_get<std::int64_t>( 2 ) };
    }
    throw std::runtime_error( "vehicle placement " + std::string( axis ) +
                              " must be an integer or two-value range" );
}

std::vector<std::int64_t> vehicle_facing_values( const sol::object &facing )
{
    std::vector<std::int64_t> result;
    if( facing.is<std::int64_t>() ) {
        result.push_back( facing.as<std::int64_t>() );
        return result;
    }
    if( facing.is<sol::table>() ) {
        const sol::table facings = facing.as<sol::table>();
        const std::size_t count = require_dense_array(
                                      facings, "vehicle facings", 1, 64 );
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            result.push_back( facings.raw_get<std::int64_t>( index ) );
        }
        return result;
    }
    throw std::runtime_error( "vehicle facings must be an integer or dense array" );
}

void vehicle_placement_location( const std::shared_ptr<owner_token> &token,
                                 vehicle_placement_definition_data &def,
                                 const sol::table &options )
{
    require_building_handle( token, def, "vehicle placement" );
    if( def.locations.size() >= 1024 ) {
        throw std::runtime_error( "vehicle placement exceeds the Platform location limit" );
    }
    const auto [x_min, x_max] = vehicle_coordinate_range(
                                    options.raw_get<sol::object>( "x" ), "x" );
    const auto [y_min, y_max] = vehicle_coordinate_range(
                                    options.raw_get<sol::object>( "y" ), "y" );
    vehicle_placement_location_definition_data value;
    value.x_min = x_min;
    value.x_max = x_max;
    value.y_min = y_min;
    value.y_max = y_max;
    value.facings = vehicle_facing_values( options.raw_get<sol::object>( "facings" ) );
    def.locations.push_back( std::move( value ) );
}

void vehicle_spawn_builtin( const std::shared_ptr<owner_token> &token,
                            vehicle_spawn_definition_data &def,
                            const std::string &function_id, const double weight )
{
    require_building_handle( token, def, "vehicle spawn" );
    vehicle_spawn_entry_definition_data value;
    value.builtin = true;
    value.weight = weight;
    value.builtin_id = function_id;
    def.entries.push_back( std::move( value ) );
}

void vehicle_spawn_vehicle( const std::shared_ptr<owner_token> &token,
                            vehicle_spawn_definition_data &def,
                            const std::string &group_id, const double weight,
                            const sol::table &options )
{
    require_building_handle( token, def, "vehicle spawn" );
    vehicle_spawn_entry_definition_data value;
    value.weight = weight;
    value.vehicle_group = group_id;
    const sol::object number = options.raw_get<sol::object>( "number" );
    if( number.valid() && number.get_type() != sol::type::lua_nil &&
        number.get_type() != sol::type::none ) {
        const auto [minimum, maximum] =
            vehicle_coordinate_range( number, "number" );
        value.number_min = minimum;
        value.number_max = maximum;
    }
    value.fuel = options.get_or<std::int64_t>( "fuel", -1 );
    value.status = options.get_or<std::int64_t>( "status", -1 );
    value.placement = options.get_or( "placement", std::string() );
    if( const sol::optional<sol::table> location =
            options.get<sol::optional<sol::table>>( "location" ) ) {
        vehicle_placement_location_definition_data position;
        const auto [x_min, x_max] =
            vehicle_coordinate_range(
                location->raw_get<sol::object>( "x" ), "x" );
        const auto [y_min, y_max] =
            vehicle_coordinate_range(
                location->raw_get<sol::object>( "y" ), "y" );
        position.x_min = x_min;
        position.x_max = x_max;
        position.y_min = y_min;
        position.y_max = y_max;
        position.facings = vehicle_facing_values(
                               location->raw_get<sol::object>( "facings" ) );
        value.location = std::move( position );
    }
    def.entries.push_back( std::move( value ) );
}

void fault_group_fault( const std::shared_ptr<owner_token> &token,
                        fault_group_definition_data &def,
                        const std::string &fault_id, const std::int64_t weight )
{
    require_building_handle( token, def, "fault group" );
    if( fault_id.empty() || weight <= 0 ) {
        throw std::runtime_error( "fault-group entries need an id and positive weight" );
    }
    def.entries.emplace_back( fault_id, weight );
}

void fault_flag( const std::shared_ptr<owner_token> &token,
                 fault_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "fault" );
    if( value.empty() ) {
        throw std::runtime_error( "fault flag id cannot be empty" );
    }
    def.flags.insert( value );
}

void fault_block_fault( const std::shared_ptr<owner_token> &token,
                        fault_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "fault" );
    if( value.empty() ) {
        throw std::runtime_error( "fault block id cannot be empty" );
    }
    def.block_faults.push_back( value );
}

void fault_fix( const std::shared_ptr<owner_token> &token,
                fault_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "fault" );
    if( value.empty() ) {
        throw std::runtime_error( "fault fix id cannot be empty" );
    }
    def.fixes.push_back( value );
}

void fault_fix_requires_skill( const std::shared_ptr<owner_token> &token,
                               fault_fix_definition_data &def,
                               const std::string &skill, const std::int64_t level )
{
    require_building_handle( token, def, "fault fix" );
    if( skill.empty() || level < 0 ) {
        throw std::runtime_error( "fault-fix skill requirement must be non-negative" );
    }
    def.skills.emplace_back( skill, level );
}

void fault_fix_removes_fault( const std::shared_ptr<owner_token> &token,
                              fault_fix_definition_data &def,
                              const std::string &value )
{
    require_building_handle( token, def, "fault fix" );
    if( value.empty() ) {
        throw std::runtime_error( "fault-fix removed fault id cannot be empty" );
    }
    def.faults_removed.push_back( value );
}

void fault_fix_adds_fault( const std::shared_ptr<owner_token> &token,
                           fault_fix_definition_data &def,
                           const std::string &value )
{
    require_building_handle( token, def, "fault fix" );
    if( value.empty() ) {
        throw std::runtime_error( "fault-fix added fault id cannot be empty" );
    }
    def.faults_added.push_back( value );
}

void addiction_type_tick_policy( const std::shared_ptr<owner_token> &token,
                                 addiction_type_definition_data &def,
                                 const std::string &handler_id )
{
    require_building_handle( token, def, "addiction type" );
    def.tick_handler = handler_id;
}

void character_modifier_evaluate_with( const std::shared_ptr<owner_token> &token,
                                       character_modifier_definition_data &def,
                                       const std::string &handler_id )
{
    require_building_handle( token, def, "character modifier" );
    def.evaluator_handler = handler_id;
}

void start_location_terrain( const std::shared_ptr<owner_token> &token,
                             start_location_definition_data &def,
                             const std::string &terrain_id,
                             const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "start location" );
    start_location_target_definition_data value;
    value.terrain = terrain_id;
    if( options ) {
        value.match = options->get_or( "match", std::string( "type" ) );
        const sol::object raw_parameters = options->raw_get<sol::object>( "parameters" );
        if( raw_parameters.valid() && raw_parameters.get_type() != sol::type::nil ) {
            if( raw_parameters.get_type() != sol::type::table ) {
                throw std::runtime_error( "start-location parameters must be a string table" );
            }
            for( const auto &entry : raw_parameters.as<sol::table>() ) {
                if( !entry.first.is<std::string>() || !entry.second.is<std::string>() ) {
                    throw std::runtime_error(
                        "start-location parameter keys and values must be strings" );
                }
                value.parameters.emplace( entry.first.as<std::string>(),
                                          entry.second.as<std::string>() );
            }
        }
    }
    def.targets.push_back( std::move( value ) );
}

void start_location_flag( const std::shared_ptr<owner_token> &token,
                          start_location_definition_data &def,
                          const std::string &flag_id )
{
    require_building_handle( token, def, "start location" );
    if( flag_id.empty() || !def.flags.insert( flag_id ).second ) {
        throw std::runtime_error( "start-location flags must be non-empty and unique" );
    }
}

void start_location_city_size( const std::shared_ptr<owner_token> &token,
                               start_location_definition_data &def,
                               const std::int64_t minimum, const std::int64_t maximum )
{
    require_building_handle( token, def, "start location" );
    def.city_size_min = minimum;
    def.city_size_max = maximum;
}

void start_location_city_distance( const std::shared_ptr<owner_token> &token,
                                   start_location_definition_data &def,
                                   const std::int64_t minimum, const std::int64_t maximum )
{
    require_building_handle( token, def, "start location" );
    def.city_distance_min = minimum;
    def.city_distance_max = maximum;
}

void start_location_z_levels( const std::shared_ptr<owner_token> &token,
                              start_location_definition_data &def,
                              const std::int64_t minimum, const std::int64_t maximum )
{
    require_building_handle( token, def, "start location" );
    def.z_min = minimum;
    def.z_max = maximum;
}

void climbing_aid_available_when( const std::shared_ptr<owner_token> &token,
                                  climbing_aid_definition_data &def,
                                  const sol::table &options )
{
    require_building_handle( token, def, "climbing aid" );
    def.category = options.get_or( "category", std::string() );
    def.flag = options.get_or( "flag", std::string() );
    def.uses = options.get_or<std::int64_t>( "uses", 0 );
    def.range = options.get_or<std::int64_t>( "range", 1 );
}

void climbing_aid_descent( const std::shared_ptr<owner_token> &token,
                           climbing_aid_definition_data &def,
                           const sol::table &options )
{
    require_building_handle( token, def, "climbing aid" );
    def.max_height = options.get_or<std::int64_t>( "max_height", 1 );
    def.easy_climb_back_up = options.get_or<std::int64_t>(
                                 "easy_climb_back_up", 0 );
    def.allow_remaining_height = options.get_or(
                                     "allow_remaining_height", true );
    def.menu_text = detail::read_singular_text(
                        options["menu_text"], {}, "ClimbingAid.menu_text" );
    def.unavailable_text = detail::read_singular_text(
                               options["unavailable_text"], {}, "ClimbingAid.unavailable_text" );
    def.hotkey = options.get_or( "hotkey", std::string() );
    def.confirm_text = detail::read_singular_text(
                           options["confirm_text"], {}, "ClimbingAid.confirm_text" );
    def.before_message = detail::read_singular_text(
                             options["before_message"], {}, "ClimbingAid.before_message" );
    def.after_message = detail::read_singular_text(
                            options["after_message"], {}, "ClimbingAid.after_message" );
}

void climbing_aid_cost( const std::shared_ptr<owner_token> &token,
                        climbing_aid_definition_data &def,
                        const sol::table &options )
{
    require_building_handle( token, def, "climbing aid" );
    def.pain = options.get_or<std::int64_t>( "pain", 0 );
    def.damage = options.get_or<std::int64_t>( "damage", 0 );
    def.kilocalories = options.get_or<std::int64_t>( "kilocalories", 0 );
    def.thirst = options.get_or<std::int64_t>( "thirst", 0 );
}

void climbing_aid_deploy( const std::shared_ptr<owner_token> &token,
                          climbing_aid_definition_data &def,
                          const std::string &furniture_id )
{
    require_building_handle( token, def, "climbing aid" );
    def.deploy_furniture = furniture_id;
}

void attack_vector_limb( const std::shared_ptr<owner_token> &token,
                         attack_vector_definition_data &def,
                         const std::string &body_part )
{
    require_building_handle( token, def, "attack vector" );
    if( body_part.empty() ) {
        throw std::runtime_error( "attack-vector limb id cannot be empty" );
    }
    def.limbs.push_back( body_part );
}

void attack_vector_contact( const std::shared_ptr<owner_token> &token,
                            attack_vector_definition_data &def,
                            const std::string &sub_body_part )
{
    require_building_handle( token, def, "attack vector" );
    if( sub_body_part.empty() ) {
        throw std::runtime_error( "attack-vector contact id cannot be empty" );
    }
    def.contacts.push_back( sub_body_part );
}

void attack_vector_requires_limb( const std::shared_ptr<owner_token> &token,
                                  attack_vector_definition_data &def,
                                  const std::string &kind, const std::int64_t count )
{
    require_building_handle( token, def, "attack vector" );
    if( kind.empty() || count <= 0 ) {
        throw std::runtime_error( "attack-vector limb requirement must be positive" );
    }
    def.limb_requirements.emplace_back( kind, count );
}

void attack_vector_requires_flag( const std::shared_ptr<owner_token> &token,
                                  attack_vector_definition_data &def,
                                  const std::string &flag )
{
    require_building_handle( token, def, "attack vector" );
    if( flag.empty() ) {
        throw std::runtime_error( "attack-vector required flag cannot be empty" );
    }
    def.required_flags.insert( flag );
}

void attack_vector_forbids_flag( const std::shared_ptr<owner_token> &token,
                                 attack_vector_definition_data &def,
                                 const std::string &flag )
{
    require_building_handle( token, def, "attack vector" );
    if( flag.empty() ) {
        throw std::runtime_error( "attack-vector forbidden flag cannot be empty" );
    }
    def.forbidden_flags.insert( flag );
}

void trait_group_trait( const std::shared_ptr<owner_token> &token,
                        trait_group_definition_data &def,
                        const std::string &trait, const std::int64_t weight,
                        const sol::optional<std::string> &variant )
{
    require_building_handle( token, def, "trait group" );
    if( trait.empty() || weight <= 0 ) {
        throw std::runtime_error( "trait-group entry must be positive" );
    }
    def.entries.push_back( {
        trait, weight, false, variant.value_or( std::string() )
    } );
}

void trait_group_group( const std::shared_ptr<owner_token> &token,
                        trait_group_definition_data &def,
                        const std::string &group, const std::int64_t weight )
{
    require_building_handle( token, def, "trait group" );
    if( group.empty() || weight <= 0 ) {
        throw std::runtime_error( "trait-group subgroup must be positive" );
    }
    def.entries.push_back( { group, weight, true, std::string() } );
}

void shopkeeper_entry( const std::shared_ptr<owner_token> &token,
                       shopkeeper_blacklist_definition_data &def,
                       const std::string &item, const std::string &category,
                       const std::string &item_group, const sol::object &message,
                       const sol::optional<std::int64_t> &rate,
                       const sol::optional<std::string> &condition_handler )
{
    require_building_handle( token, def, "shopkeeper entry" );
    def.entries.push_back( shopkeeper_entry_definition_data{
        item, category, item_group,
        detail::read_singular_text( message, {}, "shopkeeper entry message" ),
        rate.value_or( 0 ),
        condition_handler.value_or( std::string() )
    } );
}

} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM
