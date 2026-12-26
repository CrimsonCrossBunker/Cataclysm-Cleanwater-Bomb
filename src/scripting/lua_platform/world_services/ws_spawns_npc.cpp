#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const trait_id trait_HALLUCINATION( "HALLUCINATION" );

namespace cata::lua_platform::world_services_detail
{

namespace
{

struct npc_spawn_options {
    int min_radius = 0;
    int max_radius = 0;
    bool outdoor_only = false;
    bool indoor_only = false;
    bool open_air_allowed = false;
    bool hallucination = false;
    std::string unique_id;
    std::vector<trait_id> traits;
    std::optional<time_duration> lifespan;
    std::optional<time_duration> maximum_lifespan;
};

struct hallucination_options {
    std::optional<mtype_id> monster_type;
    std::optional<time_duration> lifespan;
};

} // namespace

static npc_spawn_options read_npc_spawn_options(
    const sol::optional<sol::table> &requested )
{
    npc_spawn_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.spawns.npc option keys must be strings" );
        }
        const std::string key =
            entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "min_radius" || key == "max_radius" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.spawns.npc radius options must be integers" );
            }
            const lua_Integer radius = value.as<lua_Integer>();
            if( radius < 0 || radius > maximum_npc_spawn_radius ) {
                throw std::invalid_argument(
                    "services.spawns.npc radii must be within 0..60" );
            }
            if( key == "min_radius" ) {
                result.min_radius = static_cast<int>( radius );
            } else {
                result.max_radius = static_cast<int>( radius );
            }
        } else if( key == "outdoor_only" ||
                   key == "indoor_only" ||
                   key == "open_air_allowed" ||
                   key == "hallucination" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    "services.spawns.npc boolean options must be booleans" );
            }
            const bool enabled = value.as<bool>();
            if( key == "outdoor_only" ) {
                result.outdoor_only = enabled;
            } else if( key == "indoor_only" ) {
                result.indoor_only = enabled;
            } else if( key == "open_air_allowed" ) {
                result.open_air_allowed = enabled;
            } else {
                result.hallucination = enabled;
            }
        } else if( key == "unique_id" ) {
            if( !value.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.spawns.npc unique_id must be a string" );
            }
            result.unique_id = value.as<std::string>();
            if( result.unique_id.size() > maximum_npc_unique_id_bytes ||
                result.unique_id.find( '\0' ) != std::string::npos ) {
                throw std::invalid_argument(
                    "services.spawns.npc unique_id exceeds its bounded string contract" );
            }
        } else if( key == "lifespan" ) {
            if( value.get_type() == sol::type::table ) {
                const sol::table range = value.as<sol::table>();
                for( const auto &endpoint : range ) {
                    if( endpoint.first.get_type() != sol::type::string ||
                        ( endpoint.first.as<std::string>() != "minimum" &&
                          endpoint.first.as<std::string>() != "maximum" ) ) {
                        throw std::invalid_argument( "services.spawns.npc lifespan range accepts only minimum and maximum" );
                    }
                }
                const sol::object minimum = range.raw_get<sol::object>( "minimum" );
                const sol::object maximum = range.raw_get<sol::object>( "maximum" );
                if( !minimum.is<script_time_duration>() || !maximum.is<script_time_duration>() ) {
                    throw std::invalid_argument( "services.spawns.npc lifespan range requires TimeDuration endpoints" );
                }
                result.lifespan = minimum.as<script_time_duration>().to_native();
                result.maximum_lifespan = maximum.as<script_time_duration>().to_native();
                if( *result.lifespan < 0_turns || *result.maximum_lifespan < *result.lifespan ||
                    *result.maximum_lifespan > maximum_hallucination_lifespan ) {
                    throw std::invalid_argument( "services.spawns.npc lifespan range must have ordered endpoints within 0 turns..10000 days" );
                }
                continue;
            }
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.spawns.npc lifespan must be a TimeDuration" );
            }
            const time_duration lifespan =
                value.as<script_time_duration>().to_native();
            if( lifespan <= 0_turns ||
                lifespan > maximum_hallucination_lifespan ) {
                throw std::invalid_argument(
                    "services.spawns.npc lifespan must be within 1 turn..10000 days" );
            }
            result.lifespan = lifespan;
        } else if( key == "traits" ) {
            if( !value.is<sol::table>() ) {
                throw std::invalid_argument(
                    "services.spawns.npc traits must be a dense GameId array" );
            }
            const sol::table traits = value.as<sol::table>();
            if( traits.size() > maximum_npc_spawn_traits ) {
                throw std::invalid_argument(
                    "services.spawns.npc accepts at most 128 traits" );
            }
            for( std::size_t index = 1;
                 index <= traits.size(); ++index ) {
                const sol::object trait_object = traits[index];
                if( !trait_object.is<script_game_id>() ) {
                    throw std::invalid_argument(
                        "services.spawns.npc traits must be a dense GameId array" );
                }
                const script_game_id &trait =
                    trait_object.as<script_game_id>();
                require_game_id(
                    trait, "mutation", "services.spawns.npc" );
                result.traits.emplace_back( trait.value() );
            }
        } else {
            throw std::invalid_argument(
                "services.spawns.npc received unknown option '" +
                key + "'" );
        }
    }
    if( result.min_radius > result.max_radius ) {
        throw std::invalid_argument(
            "services.spawns.npc min_radius cannot exceed max_radius" );
    }
    if( result.indoor_only && result.outdoor_only ) {
        throw std::invalid_argument(
            "services.spawns.npc cannot be both indoor_only and outdoor_only" );
    }
    if( result.hallucination ) {
        if( std::find(
                result.traits.begin(), result.traits.end(),
                trait_HALLUCINATION ) == result.traits.end() ) {
            result.traits.push_back( trait_HALLUCINATION );
        }
        result.unique_id.clear();
    }
    return result;
}

static sol::table spawn_npc(
    sol::this_state lua,
    const script_game_id &requested_template,
    const script_tripoint_coord &requested_position,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.spawns.npc";
    require_game_id(
        requested_template, "npc_template", api_name );
    const npc_spawn_options options =
        read_npc_spawn_options( requested_options );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms target = require_loaded_position(
                                       here, requested_position, api_name );
    ccb::protocol::world_coord spawn_wc;
    const bool found = world->sim_ops() != nullptr &&
                       world->sim_ops()->find_nearby_spawn_point(
                           ccb::protocol::world_coord{ target.x(), target.y(), target.z() },
                           std::string_view{},
                           options.min_radius, options.max_radius, spawn_wc,
                           options.outdoor_only, options.indoor_only,
                           options.open_air_allowed );
    sol::state_view state( lua );
    if( !found ) {
        return make_game_error_result( state, {
            "blocked",
            "No valid NPC spawn position was available"
        } );
    }
    const tripoint_bub_ms spawn_point( spawn_wc.x, spawn_wc.y, spawn_wc.z );
    std::string unique_id = options.unique_id;
    std::vector<std::string> traits;
    traits.reserve( options.traits.size() );
    for( const trait_id &entry : options.traits ) {
        traits.push_back( entry.str() );
    }
    std::optional<time_duration> lifespan = options.lifespan;
    if( options.maximum_lifespan ) {
        lifespan = time_duration::from_turns( ccb::sim::random::range( here.world(),
                                              to_turns<int>( *options.lifespan ),
                                              to_turns<int>( *options.maximum_lifespan ) ) );
        if( *lifespan == 0_turns ) {
            lifespan.reset();
        }
    }
    const std::optional<std::int64_t> lifespan_turns =
        lifespan ? std::optional<std::int64_t>( to_turns<std::int64_t>( *lifespan ) ) : std::nullopt;
    if( !world->sim_ops()->spawn_npc(
            spawn_wc, requested_template.value(),
            unique_id, traits, lifespan_turns ) ) {
        return make_game_error_result( state, {
            "spawn_rejected",
            "Native NPC spawning rejected the request"
        } );
    }
    npc *spawned = ( *world->creatures() ).creature_at<npc>(
                       spawn_point, true );
    if( spawned == nullptr ) {
        return make_game_error_result( state, {
            "spawn_unavailable",
            "The spawned NPC was not loaded into the active creature tracker"
        } );
    }
    sol::table value = state.create_table();
    value["handle"] = make_creature_handle(
                          *spawned, runtime_generation,
                          world_generation );
    value["template"] = requested_template;
    value["id"] = spawned->getID().get_value();
    value["unique_id"] = spawned->get_unique_id();
    value["position"] = absolute_position( *spawned );
    value["hallucination"] = spawned->is_hallucination();
    const Creature *tracked = ( *world->creatures() ).creature_at( spawn_point );
    value["tracked"] = tracked != nullptr;
    value["visible"] = tracked &&
                       ( here.world() != nullptr ? here.world()->u() : world->u() ).sees( here, *tracked );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

static hallucination_options read_hallucination_options(
    const sol::optional<sol::table> &requested )
{
    hallucination_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.spawns.hallucination option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "monster" ) {
            if( !entry.second.is<script_game_id>() ) {
                throw std::invalid_argument(
                    "services.spawns.hallucination option 'monster' "
                    "must be a GameId" );
            }
            const script_game_id id =
                entry.second.as<script_game_id>();
            require_game_id(
                id, "monster", "services.spawns.hallucination" );
            result.monster_type = mtype_id( id.value() );
        } else if( key == "lifespan" ) {
            if( !entry.second.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.spawns.hallucination option 'lifespan' "
                    "must be a TimeDuration" );
            }
            const time_duration lifespan =
                entry.second.as<script_time_duration>().to_native();
            if( lifespan <= 0_turns ||
                lifespan > maximum_hallucination_lifespan ) {
                throw std::invalid_argument(
                    "services.spawns.hallucination lifespan must be "
                    "within 1 turn..10000 days" );
            }
            result.lifespan = lifespan;
        } else {
            throw std::invalid_argument(
                "services.spawns.hallucination received unknown option '" +
                key + "'" );
        }
    }
    if( result.lifespan && !result.monster_type ) {
        throw std::invalid_argument(
            "services.spawns.hallucination lifespan requires a monster id" );
    }
    return result;
}

static sol::table spawn_hallucination(
    sol::this_state lua,
    const script_tripoint_coord &requested_position,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.spawns.hallucination";
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms position = require_loaded_position(
                                         here, requested_position, api_name );
    const hallucination_options options =
        read_hallucination_options( requested_options );
    const ccb::protocol::world_coord pos_wc{
        position.x(), position.y(), position.z() };
    const std::optional<std::int64_t> lifespan_turns = options.lifespan
            ? std::optional<std::int64_t>( to_turns<std::int64_t>( *options.lifespan ) )
            : std::nullopt;
    const bool spawned = world->sim_ops() != nullptr &&
                         ( options.monster_type ?
                           world->sim_ops()->spawn_hallucination(
                               pos_wc, options.monster_type->str(), lifespan_turns ) :
                           world->sim_ops()->spawn_hallucination(
                               pos_wc, std::string_view{}, std::nullopt ) );

    sol::state_view state( lua );
    sol::table value = state.create_table();
    value["spawned"] = spawned;
    value["position"] = script_tripoint_coord::from_native(
                            coords::origin::abs,
                            coords::scale::map_square,
                            here.get_abs( position ).raw() );
    if( spawned ) {
        Creature *creature =
            ( *world->creatures() ).creature_at<Creature>(
                position, true );
        if( creature != nullptr ) {
            value["handle"] = make_creature_handle(
                                  *creature, runtime_generation,
                                  world_generation );
            value["kind"] = creature_scope( *creature );
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void register_spawn_services(
    sol::state_view state,
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    sol::table spawns = state.create_table();
    register_monster_spawn_services(
        spawns, current_runtime_generation, current_world_generation,
        require_read, require_write, has_active_callback );
    spawns.set_function(
        "npc",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
            const script_game_id & npc_template,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.spawns.npc" );
        return spawn_npc(
                   lua, npc_template, position, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spawns.set_function(
        "hallucination",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback,
            "services.spawns.hallucination" );
        return spawn_hallucination(
                   lua, position, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    services["spawns"] = std::move( spawns );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
