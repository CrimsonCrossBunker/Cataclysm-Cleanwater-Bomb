#include "scripting/lua_platform/camps/camps_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::camps_service_detail
{

basecamp_platform_resource_work read_resource_work_descriptor(
    const sol::table &descriptor )
{
    basecamp_platform_resource_work work;
    for( const auto &entry : descriptor ) {
        if( !entry.first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.camps.tasks.create resource_work descriptor keys must be named" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "resource_inputs" && key != "resource_outputs" &&
            key != "food_input_kcal" && key != "food_output_kcal" &&
            key != "duration_turns" ) {
            throw std::invalid_argument(
                "services.camps.tasks.create resource_work descriptor contains an unknown field" );
        }
    }

    const auto read_amounts = []( const sol::object & raw, const char *field ) {
        std::vector<basecamp_platform_resource_change> result;
        if( !raw.valid() || raw.get_type() == sol::type::nil ) {
            return result;
        }
        if( !raw.is<sol::table>() ) {
            throw std::invalid_argument(
                std::string( "services.camps.tasks.create " ) + field +
                " must be a dense typed array" );
        }
        const sol::table values = raw.as<sol::table>();
        for( const auto &entry : values ) {
            if( !entry.first.is<lua_Integer>() ||
                entry.first.as<lua_Integer>() !=
                ( static_cast<lua_Integer>( result.size() ) + 1 ) ) {
                throw std::invalid_argument(
                    std::string( "services.camps.tasks.create " ) + field +
                    " must be a dense array" );
            }
            if( !entry.second.is<sol::table>() ) {
                throw std::invalid_argument(
                    std::string( "services.camps.tasks.create " ) + field +
                    " entries must be typed descriptors" );
            }
            const sol::table change = entry.second.as<sol::table>();
            const sol::object raw_id = change["id"];
            const sol::object raw_amount = change["amount"];
            if( !raw_id.is<script_game_id>() || !raw_amount.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    std::string( "services.camps.tasks.create " ) + field +
                    " entries require GameId<item> id and integer amount" );
            }
            const script_game_id &id = raw_id.as<script_game_id>();
            const lua_Integer amount = raw_amount.as<lua_Integer>();
            if( id.kind() != "item" || !id.is_valid() || amount <= 0 ||
                amount > 1000000000 ) {
                throw std::invalid_argument(
                    std::string( "services.camps.tasks.create " ) + field +
                    " contains an invalid or out-of-bound entry" );
            }
            result.push_back( { itype_id( id.value() ), static_cast<std::int64_t>( amount ) } );
        }
        if( result.size() > maximum_resource_changes ) {
            throw std::invalid_argument(
                std::string( "services.camps.tasks.create " ) + field +
                " is limited to 64 entries" );
        }
        return result;
    };

    work.resource_inputs = read_amounts(
                               descriptor["resource_inputs"], "resource_inputs" );
    work.resource_outputs = read_amounts(
                                descriptor["resource_outputs"], "resource_outputs" );

    const auto read_food = [&descriptor]( const char *field ) -> std::optional<std::int64_t> {
        const sol::object raw = descriptor[field];
        if( !raw.valid() || raw.get_type() == sol::type::nil )
        {
            return std::nullopt;
        }
        if( !raw.is<lua_Integer>() )
        {
            throw std::invalid_argument(
                std::string( "services.camps.tasks.create " ) + field +
                " must be an integer" );
        }
        const lua_Integer value = raw.as<lua_Integer>();
        if( value <= 0 || value > 1000000000 )
        {
            throw std::invalid_argument(
                std::string( "services.camps.tasks.create " ) + field +
                " must be positive and bounded" );
        }
        return static_cast<std::int64_t>( value );
    };
    work.food_input_kcal = read_food( "food_input_kcal" );
    work.food_output_kcal = read_food( "food_output_kcal" );

    const sol::object raw_duration = descriptor["duration_turns"];
    if( !raw_duration.is<lua_Integer>() ) {
        throw std::invalid_argument(
            "services.camps.tasks.create resource_work requires duration_turns" );
    }
    const lua_Integer duration = raw_duration.as<lua_Integer>();
    if( duration <= 0 || duration > maximum_task_duration_turns ) {
        throw std::invalid_argument(
            "services.camps.tasks.create resource_work duration is outside its bound" );
    }
    work.duration_turns = static_cast<std::int64_t>( duration );
    std::string error;
    if( !validate_basecamp_platform_resource_work( work, error ) ) {
        throw std::invalid_argument( error );
    }
    return work;
}

bool recipe_holder_equals( const basecamp_platform_recipe_holder &lhs,
                           const basecamp_platform_recipe_holder &rhs )
{
    return lhs.kind == rhs.kind && lhs.character == rhs.character &&
           lhs.identity_generation == rhs.identity_generation &&
           lhs.slot == rhs.slot;
}

static basecamp_platform_recipe_holder read_recipe_holder_descriptor(
    const sol::table &requested, const std::string_view api_name,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    for( const auto &field : requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " holder keys must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "kind" && key != "character" && key != "slot" ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " holder has an unknown field '" + key + "'" );
        }
    }
    const sol::object raw_kind = requested["kind"];
    const sol::object raw_character = requested["character"];
    const sol::object raw_slot = requested["slot"];
    if( !raw_kind.is<std::string>() || raw_kind.as<std::string>() != "character" ||
        !raw_character.is<game_handle>() || !raw_slot.is<std::string>() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " requires a character GameHandle and slot" );
    }
    const game_handle &character_handle = raw_character.as<game_handle>();
    const std::string slot = raw_slot.as<std::string>();
    if( slot != "inventory" && slot != "worn" && slot != "wielded" ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " holder.slot must be inventory, worn, or wielded" );
    }
    if( character_handle.identity_generation() == 0 ||
        ( character_handle.subtype_name() != "avatar" &&
          character_handle.subtype_name() != "npc" ) ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " holder.character must be an exact avatar or NPC handle" );
    }
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               character_handle, runtime, world_generation, error );
    if( character == nullptr ) {
        throw std::invalid_argument( std::string( api_name ) + " holder.character: " +
                                     ( error ? error->message : "handle is not live" ) );
    }
    if( !character->capabilities().requires_prompts && character->as_npc() == nullptr ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " holder.character has an unsupported subtype" );
    }
    basecamp_platform_recipe_holder result;
    result.character = character->getID();
    result.identity_generation = character_handle.identity_generation();
    result.slot = slot;
    return result;
}

basecamp_platform_recipe_work read_recipe_work_descriptor(
    const sol::table &descriptor, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.camps.tasks.create";
    for( const auto &field : descriptor ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument( "services.camps.tasks.create recipe_work descriptor keys must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "recipe_id" && key != "batch" && key != "duration_turns" &&
            key != "source_holders" && key != "destination_holder" ) {
            throw std::invalid_argument( "services.camps.tasks.create recipe_work descriptor has an unknown field '"
                                         +
                                         key + "'" );
        }
    }
    const sol::object raw_recipe = descriptor["recipe_id"];
    if( !raw_recipe.is<script_game_id>() ||
        raw_recipe.as<script_game_id>().kind() != "recipe" ||
        !raw_recipe.as<script_game_id>().is_valid() ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work requires GameId<recipe> recipe_id" );
    }
    const sol::object raw_batch = descriptor["batch"];
    const sol::object raw_duration = descriptor["duration_turns"];
    if( !raw_batch.is<lua_Integer>() || !raw_duration.is<lua_Integer>() ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work requires integer batch and duration_turns" );
    }
    const lua_Integer batch = raw_batch.as<lua_Integer>();
    const lua_Integer duration = raw_duration.as<lua_Integer>();
    if( batch <= 0 || batch > 1000 || duration <= 0 || duration > maximum_task_duration_turns ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work batch or duration is outside its bound" );
    }
    const sol::object raw_sources = descriptor["source_holders"];
    if( !raw_sources.is<sol::table>() ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work requires source_holders" );
    }
    const sol::table source_tables = raw_sources.as<sol::table>();
    basecamp_platform_recipe_work result;
    result.recipe_id = raw_recipe.as<script_game_id>().value();
    result.batch = static_cast<int>( batch );
    result.duration_turns = static_cast<std::int64_t>( duration );
    for( const auto &entry : source_tables ) {
        if( !entry.first.is<lua_Integer>() ||
            entry.first.as<lua_Integer>() !=
            ( static_cast<lua_Integer>( result.source_holders.size() ) + 1 ) ||
            !entry.second.is<sol::table>() ) {
            throw std::invalid_argument( "services.camps.tasks.create recipe_work source_holders must be a dense typed array" );
        }
        result.source_holders.push_back( read_recipe_holder_descriptor(
                                             entry.second.as<sol::table>(), api_name,
                                             runtime, world_generation ) );
    }
    if( result.source_holders.empty() ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work requires at least one source holder" );
    }
    const sol::object raw_destination = descriptor["destination_holder"];
    if( !raw_destination.is<sol::table>() ) {
        throw std::invalid_argument( "services.camps.tasks.create recipe_work requires destination_holder" );
    }
    result.destination_holder = read_recipe_holder_descriptor(
                                    raw_destination.as<sol::table>(), api_name,
                                    runtime, world_generation );
    std::string error;
    if( !validate_basecamp_platform_recipe_work( result, error ) ) {
        throw std::invalid_argument( error );
    }
    return result;
}

static mapgen_arguments read_upgrade_mapgen_arguments( const sol::object &requested )
{
    constexpr std::string_view api_name = "services.camps.tasks.create upgrade_work";
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " requires a typed mapgen_args table" );
    }
    const sol::table values = requested.as<sol::table>();
    if( values.size() > 64 ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " mapgen_args is limited to 64 named values" );
    }
    mapgen_arguments result;
    for( const auto &entry : values ) {
        if( !entry.first.is<std::string>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " mapgen_args keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key.empty() || key.size() > 64 || key.find( '\0' ) != std::string::npos ||
            !entry.second.is<sol::table>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " mapgen_args values must be bounded typed values" );
        }
        const sol::table typed = entry.second.as<sol::table>();
        for( const auto &field : typed ) {
            if( !field.first.is<std::string>() ||
                ( field.first.as<std::string>() != "type" &&
                  field.first.as<std::string>() != "value" ) ) {
                throw std::invalid_argument( std::string( api_name ) +
                                             " mapgen_args values have an unknown field" );
            }
        }
        const sol::object raw_type = typed["type"];
        const sol::object raw_value = typed["value"];
        if( !raw_type.is<std::string>() || !raw_value.valid() ||
            raw_value.get_type() == sol::type::nil ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " mapgen_args values require type and value" );
        }
        const std::string type = raw_type.as<std::string>();
        if( type == "int" ) {
            if( !raw_value.is<lua_Integer>() ||
                raw_value.as<lua_Integer>() < std::numeric_limits<int>::min() ||
                raw_value.as<lua_Integer>() > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( std::string( api_name ) +
                                             " int mapgen_args values are out of bounds" );
            }
            result.add( key, cata_variant::make<cata_variant_type::int_>(
                            static_cast<int>( raw_value.as<lua_Integer>() ) ) );
        } else if( type == "bool" ) {
            if( !raw_value.is<bool>() ) {
                throw std::invalid_argument( std::string( api_name ) +
                                             " bool mapgen_args values require booleans" );
            }
            result.add( key, cata_variant::make<cata_variant_type::bool_>(
                            raw_value.as<bool>() ) );
        } else if( type == "string" ) {
            if( !raw_value.is<std::string>() || raw_value.as<std::string>().size() > 256 ) {
                throw std::invalid_argument( std::string( api_name ) +
                                             " string mapgen_args values are out of bounds" );
            }
            result.add( key, cata_variant::make<cata_variant_type::string>(
                            raw_value.as<std::string>() ) );
        } else {
            throw std::invalid_argument( std::string( api_name ) +
                                         " supports only int, bool, and string values" );
        }
    }
    return result;
}

basecamp_platform_upgrade_work read_upgrade_work_descriptor(
    const sol::table &descriptor, const game_handle_runtime &runtime,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.camps.tasks.create upgrade_work";
    for( const auto &field : descriptor ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " descriptor keys must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "upgrade_id" && key != "blueprint_id" && key != "target" &&
            key != "duration_turns" && key != "source_holders" &&
            key != "destination_holder" ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " descriptor has an unknown field '" + key + "'" );
        }
    }
    const sol::object raw_upgrade = descriptor["upgrade_id"];
    const sol::object raw_blueprint = descriptor["blueprint_id"];
    const sol::object raw_duration = descriptor["duration_turns"];
    const sol::object raw_sources = descriptor["source_holders"];
    const sol::object raw_destination = descriptor["destination_holder"];
    const sol::object raw_target = descriptor["target"];
    if( !raw_upgrade.is<script_game_id>() ||
        raw_upgrade.as<script_game_id>().kind() != "recipe" ||
        !raw_upgrade.as<script_game_id>().is_valid() ||
        !raw_blueprint.is<std::string>() || !raw_duration.is<lua_Integer>() ||
        !raw_sources.is<sol::table>() || !raw_destination.is<sol::table>() ||
        !raw_target.is<sol::table>() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " requires upgrade_id, blueprint_id, target, duration_turns, source_holders, and destination_holder" );
    }
    const lua_Integer duration = raw_duration.as<lua_Integer>();
    if( duration <= 0 || duration > maximum_task_duration_turns ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " duration_turns is outside its bound" );
    }

    basecamp_platform_upgrade_work result;
    result.upgrade_id = raw_upgrade.as<script_game_id>().value();
    result.blueprint_id = raw_blueprint.as<std::string>();
    result.duration_turns = static_cast<std::int64_t>( duration );

    const sol::table target = raw_target.as<sol::table>();
    for( const auto &field : target ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " target keys must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key != "kind" && key != "expansion" && key != "generation" &&
            key != "position" && key != "terrain" && key != "mapgen_args" ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " target has an unknown field '" + key + "'" );
        }
    }
    const sol::object raw_target_kind = target["kind"];
    const sol::object raw_generation = target["generation"];
    const sol::object raw_position = target["position"];
    const sol::object raw_terrain = target["terrain"];
    const sol::object raw_mapgen_args = target["mapgen_args"];
    if( !raw_target_kind.is<std::string>() || !raw_position.is<script_tripoint_coord>() ||
        !raw_terrain.is<std::string>() || !raw_mapgen_args.is<sol::table>() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " target requires kind, position, terrain, and mapgen_args" );
    }
    const std::string target_kind = raw_target_kind.as<std::string>();
    if( target_kind == "camp_core" ) {
        result.target_kind = basecamp_platform_upgrade_target_kind::camp_core;
        if( !raw_generation.is<lua_Integer>() || raw_generation.as<lua_Integer>() <= 0 ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " camp_core target requires a positive generation" );
        }
        result.target_core_generation = static_cast<std::uint64_t>(
                                            raw_generation.as<lua_Integer>() );
        if( target["expansion"].valid() &&
            target["expansion"].get_type() != sol::type::nil ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " camp_core target cannot include expansion" );
        }
    } else if( target_kind == "expansion" ) {
        const sol::object raw_expansion = target["expansion"];
        if( !raw_expansion.is<camp_expansion_token>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " expansion target requires CampExpansionToken" );
        }
        const camp_expansion_token &token = raw_expansion.as<camp_expansion_token>();
        if( !token.belongs_to( runtime ) || token.world_generation() != world_generation ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " target expansion token is stale" );
        }
        result.target_kind = basecamp_platform_upgrade_target_kind::expansion;
        if( raw_generation.valid() && raw_generation.get_type() != sol::type::nil ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " expansion target cannot include core generation" );
        }
        result.target_expansion_id = token.expansion_id();
        result.target_expansion_generation = token.identity_generation();
    } else {
        throw std::invalid_argument( std::string( api_name ) +
                                     " target.kind must be camp_core or expansion" );
    }
    result.target_position = require_omt(
                                 raw_position.as<script_tripoint_coord>(),
                                 "services.camps.tasks.create upgrade_work target.position" );
    result.target_terrain = raw_terrain.as<std::string>();
    result.mapgen_args = read_upgrade_mapgen_arguments( raw_mapgen_args );

    const sol::table source_tables = raw_sources.as<sol::table>();
    for( const auto &entry : source_tables ) {
        if( !entry.first.is<lua_Integer>() ||
            entry.first.as<lua_Integer>() !=
            ( static_cast<lua_Integer>( result.source_holders.size() ) + 1 ) ||
            !entry.second.is<sol::table>() ) {
            throw std::invalid_argument( std::string( api_name ) +
                                         " source_holders must be a dense typed array" );
        }
        result.source_holders.push_back( read_recipe_holder_descriptor(
                                             entry.second.as<sol::table>(), api_name,
                                             runtime, world_generation ) );
    }
    if( result.source_holders.empty() ) {
        throw std::invalid_argument( std::string( api_name ) +
                                     " requires at least one source holder" );
    }
    result.destination_holder = read_recipe_holder_descriptor(
                                    raw_destination.as<sol::table>(), api_name,
                                    runtime, world_generation );
    std::string error;
    if( !validate_basecamp_platform_upgrade_work( result, error ) ) {
        throw std::invalid_argument( error );
    }
    return result;
}

std::vector<platform_recipe_item_request> read_recipe_item_requests(
    const sol::object &requested )
{
    constexpr std::string_view api_name = "services.camps.tasks.start";
    if( !requested.is<sol::table>() ) {
        throw std::invalid_argument( "services.camps.tasks.start recipe_work requires typed item requests" );
    }
    const sol::table values = requested.as<sol::table>();
    std::vector<platform_recipe_item_request> result;
    result.reserve( values.size() );
    for( const auto &entry : values ) {
        if( !entry.first.is<lua_Integer>() ||
            entry.first.as<lua_Integer>() !=
            ( static_cast<lua_Integer>( result.size() ) + 1 ) ||
            !entry.second.is<sol::table>() ) {
            throw std::invalid_argument( "services.camps.tasks.start item requests must be a dense typed array" );
        }
        const sol::table request = entry.second.as<sol::table>();
        for( const auto &field : request ) {
            if( !field.first.is<std::string>() ) {
                throw std::invalid_argument( "services.camps.tasks.start item request keys must be strings" );
            }
            const std::string key = field.first.as<std::string>();
            if( key != "item" && key != "source_holder" && key != "quantity" && key != "tool" ) {
                throw std::invalid_argument( "services.camps.tasks.start item request has an unknown field '" +
                                             key + "'" );
            }
        }
        const sol::object raw_item = request["item"];
        const sol::object raw_holder = request["source_holder"];
        const sol::object raw_quantity = request["quantity"];
        const sol::object raw_tool = request["tool"];
        if( !raw_item.is<game_handle>() || !raw_holder.is<sol::table>() ||
            !raw_quantity.is<lua_Integer>() || !raw_tool.is<bool>() ) {
            throw std::invalid_argument( "services.camps.tasks.start item request requires item, source_holder, quantity, and tool" );
        }
        result.push_back( {
            raw_item.as<game_handle>(), raw_holder.as<sol::table>(),
            static_cast<std::int64_t>( raw_quantity.as<lua_Integer>() ),
            raw_tool.as<bool>()
        } );
    }
    if( result.empty() || result.size() > 256 ) {
        throw std::invalid_argument( "services.camps.tasks.start requires 1..256 item requests" );
    }
    static_cast<void>( api_name );
    return result;
}

} // namespace cata::lua_platform::camps_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
