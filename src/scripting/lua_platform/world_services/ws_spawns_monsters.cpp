#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_pet( "pet" );

namespace cata::lua_platform::world_services_detail
{

namespace
{

struct monster_spawn_options {
    int min_radius = 0;
    int max_radius = 0;
    bool outdoor_only = false;
    bool indoor_only = false;
    bool open_air_allowed = false;
    bool friendly = false;
    bool pet = false;
    bool pacified = false;
    bool hallucination = false;
    bool temporary_drop_items = false;
    bool upgrade = true;
    std::string unique_name;
    std::optional<time_duration> lifespan;
    std::optional<game_handle> summoner;
};

} // namespace

static sol::table spawn_monster(
    sol::this_state lua, const script_game_id &requested_type,
    const script_tripoint_coord &requested_position,
    const sol::optional<int> &requested_radius, const bool upgrade,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.spawns.monster";
    require_game_id( requested_type, "monster", api_name );
    const int radius = requested_radius.value_or( 0 );
    if( radius < 0 || radius > maximum_monster_spawn_radius ) {
        throw std::invalid_argument(
            "services.spawns.monster radius must be within 0..60" );
    }
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms position = require_loaded_position(
                                         here, requested_position, api_name );
    monster *placed = world->sim_ops() != nullptr
                      ? world->sim_ops()->place_critter_around(
                          requested_type.value(),
                          ccb::protocol::world_coord{ position.x(), position.y(), position.z() },
                          radius )
                      : nullptr;

    sol::state_view state( lua );
    if( placed == nullptr ) {
        return make_game_error_result(
        state, {
            "blocked",
            "No valid monster spawn position was available"
        } );
    }
    if( upgrade ) {
        placed->try_upgrade( true );
    }

    sol::table value = state.create_table();
    value["handle"] = make_creature_handle(
                          *placed, runtime_generation, world_generation );
    value["monster"] = script_game_id(
                           "monster", placed->type->id.str() );
    value["position"] = absolute_position( *placed );
    value["hallucination"] = placed->is_hallucination();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static monster_spawn_options read_monster_spawn_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name = "services.spawns.monster_configured" )
{
    monster_spawn_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "min_radius" || key == "max_radius" ) {
            if( !value.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    api_name + " radii must be integers" );
            }
            const lua_Integer requested_radius = value.as<lua_Integer>();
            if( requested_radius < 0 || requested_radius > maximum_monster_spawn_radius ) {
                throw std::invalid_argument(
                    api_name + " radii must be within 0..60" );
            }
            const int radius = static_cast<int>( requested_radius );
            if( key == "min_radius" ) {
                result.min_radius = radius;
            } else {
                result.max_radius = radius;
            }
        } else if( key == "outdoor_only" || key == "indoor_only" ||
                   key == "open_air_allowed" || key == "friendly" ||
                   key == "pet" || key == "pacified" ||
                   key == "hallucination" ||
                   key == "temporary_drop_items" || key == "upgrade" ) {
            if( !value.is<bool>() ) {
                throw std::invalid_argument(
                    api_name + " boolean options must be booleans" );
            }
            const bool enabled = value.as<bool>();
            if( key == "outdoor_only" ) {
                result.outdoor_only = enabled;
            } else if( key == "indoor_only" ) {
                result.indoor_only = enabled;
            } else if( key == "open_air_allowed" ) {
                result.open_air_allowed = enabled;
            } else if( key == "friendly" ) {
                result.friendly = enabled;
            } else if( key == "pet" ) {
                result.pet = enabled;
            } else if( key == "pacified" ) {
                result.pacified = enabled;
            } else if( key == "hallucination" ) {
                result.hallucination = enabled;
            } else if( key == "temporary_drop_items" ) {
                result.temporary_drop_items = enabled;
            } else {
                result.upgrade = enabled;
            }
        } else if( key == "lifespan" ) {
            if( !value.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    api_name + " lifespan must be a TimeDuration" );
            }
            const time_duration lifespan =
                value.as<script_time_duration>().to_native();
            if( lifespan <= 0_turns ||
                lifespan > maximum_hallucination_lifespan ) {
                throw std::invalid_argument(
                    api_name + " lifespan must be within 1 turn..10000 days" );
            }
            result.lifespan = lifespan;
        } else if( key == "summoner" ) {
            if( !value.is<game_handle>() ) {
                throw std::invalid_argument(
                    api_name + " summoner must be a GameHandle" );
            }
            result.summoner = value.as<game_handle>();
        } else if( key == "name" ) {
            if( !value.is<std::string>() ) {
                throw std::invalid_argument(
                    api_name + " name must be a string" );
            }
            result.unique_name = value.as<std::string>();
            if( result.unique_name.size() >
                maximum_monster_unique_name_bytes ) {
                throw std::invalid_argument(
                    api_name + " name exceeds 256 bytes" );
            }
        } else {
            throw std::invalid_argument(
                api_name + " received unknown option '" +
                key + "'" );
        }
    }
    if( result.min_radius > result.max_radius ) {
        throw std::invalid_argument(
            api_name + " min_radius cannot exceed max_radius" );
    }
    if( result.indoor_only && result.outdoor_only ) {
        throw std::invalid_argument(
            api_name + " cannot require both indoor and outdoor tiles" );
    }
    return result;
}

namespace
{

struct population_spawn_request {
    monster_spawn_options options;
    int real_count = 1;
    sol::protected_function count_provider;
    int hallucination_count = 0;
    time_duration minimum_lifespan = 0_turns;
    time_duration maximum_lifespan = 0_turns;
    bool ranged_lifespan = false;
};

int read_population_count( const sol::object &value )
{
    if( !value.is<lua_Integer>() || value.as<lua_Integer>() < 0 ||
        value.as<lua_Integer>() > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.spawns.population counts must be nonnegative native integers" );
    }
    return value.as<int>();
}

population_spawn_request read_population_spawn_request(
    sol::state_view state, const sol::optional<sol::table> &requested,
    const std::string_view api_name )
{
    population_spawn_request parsed;
    sol::table placement = state.create_table();
    placement["min_radius"] = 1;
    placement["max_radius"] = 10;
    if( requested ) {
        for( const auto &entry : *requested ) {
            if( entry.first.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.spawns.population option keys must be strings" );
            }
            const std::string key = entry.first.as<std::string>();
            const sol::object value = entry.second;
            if( key == "count" ) {
                if( value.get_type() == sol::type::function ) {
                    parsed.count_provider = value.as<sol::protected_function>();
                } else {
                    parsed.real_count = read_population_count( value );
                }
            } else if( key == "hallucinations" ) {
                parsed.hallucination_count = read_population_count( value );
            } else if( key == "lifespan" ) {
                if( value.is<script_time_duration>() ) {
                    parsed.minimum_lifespan = value.as<script_time_duration>().to_native();
                } else if( value.get_type() == sol::type::table ) {
                    const sol::table range = value.as<sol::table>();
                    for( const auto &endpoint : range ) {
                        if( endpoint.first.get_type() != sol::type::string ||
                            ( endpoint.first.as<std::string>() != "minimum" &&
                              endpoint.first.as<std::string>() != "maximum" ) ) {
                            throw std::invalid_argument(
                                "services.spawns.population lifespan range accepts only "
                                "minimum and maximum" );
                        }
                    }
                    const sol::object minimum = range.raw_get<sol::object>( "minimum" );
                    const sol::object maximum = range.raw_get<sol::object>( "maximum" );
                    if( !minimum.is<script_time_duration>() ||
                        !maximum.is<script_time_duration>() ) {
                        throw std::invalid_argument(
                            "services.spawns.population lifespan range requires "
                            "TimeDuration endpoints" );
                    }
                    parsed.minimum_lifespan = minimum.as<script_time_duration>().to_native();
                    parsed.maximum_lifespan = maximum.as<script_time_duration>().to_native();
                    parsed.ranged_lifespan = true;
                } else {
                    throw std::invalid_argument(
                        "services.spawns.population lifespan must be a TimeDuration or range" );
                }
            } else if( key == "min_radius" || key == "max_radius" || key == "outdoor_only" ||
                       key == "indoor_only" || key == "open_air_allowed" || key == "friendly" ||
                       key == "temporary_drop_items" ) {
                placement[key] = value;
            } else {
                throw std::invalid_argument(
                    "services.spawns.population received unknown option '" + key + "'" );
            }
        }
    }
    parsed.options = read_monster_spawn_options(
                         sol::optional<sol::table>( placement ), std::string( api_name ) );
    if( parsed.minimum_lifespan < 0_turns ||
        parsed.minimum_lifespan > maximum_hallucination_lifespan ||
        ( parsed.ranged_lifespan && ( parsed.maximum_lifespan < parsed.minimum_lifespan ||
                                      parsed.maximum_lifespan > maximum_hallucination_lifespan ) ) ) {
        throw std::invalid_argument(
            "services.spawns.population lifespan must be within 0 turns..10000 days "
            "with ordered endpoints" );
    }
    return parsed;
}

} // namespace

static sol::table spawn_monster_population(
    sol::this_state lua, ccb::sim::WorldRuntime *world,
    const script_game_id &requested_type,
    const script_tripoint_coord &requested_position, const sol::optional<sol::table> &requested )
{
    constexpr std::string_view api_name = "services.spawns.population";
    const bool from_group = requested_type.kind() == "monster_group";
    require_game_id( requested_type, from_group ? "monster_group" : "monster", api_name );
    sol::state_view state( lua );
    population_spawn_request request = read_population_spawn_request( state, requested, api_name );
    const monster_spawn_options &options = request.options;
    map *here = &require_active_map( world, api_name );
    tripoint_bub_ms target = require_loaded_position( *here, requested_position, api_name );
    // Native construction can roll special attack cooldowns before the population count.
    monster prototype;
    if( !from_group ) {
        prototype = monster( mtype_id( requested_type.value() ) );
    }
    if( request.count_provider.valid() ) {
        const sol::protected_function_result result = request.count_provider();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error(
                std::string( api_name ) + " count provider failed: " + error.what() );
        }
        if( result.return_count() == 0 ) {
            throw std::invalid_argument(
                "services.spawns.population count provider must return an integer" );
        }
        request.real_count = read_population_count( result.get<sol::object>() );
        here = &require_active_map( world, api_name );
        target = require_loaded_position( *here, requested_position, api_name );
    }
    const auto lifespan = [&]() -> std::optional<time_duration> {
        const time_duration duration = request.ranged_lifespan ? time_duration::from_turns(
            ccb::sim::random::range( here != nullptr ? here->world() : nullptr,
                                     to_turns<int>( request.minimum_lifespan ),
                                     to_turns<int>( request.maximum_lifespan ) ) ) :
        request.minimum_lifespan;
        return duration == 0_turns ? std::nullopt : std::optional<time_duration>( duration );
    };
    const auto placement_type = [&]() -> const mtype_id & {
        if( from_group )
        {
            prototype = monster( MonsterGroupManager::GetRandomMonsterFromGroup(
                                     mongroup_id( requested_type.value() ),
                                     here != nullptr ? here->world() : nullptr ) );
        }
        return prototype.type->id;
    };
    std::int64_t spawned = 0;
    std::int64_t visible = 0;
    for( int index = 0; index < request.hallucination_count; ++index ) {
        const mtype_id &type = placement_type();
        ccb::protocol::world_coord point_wc;
        const std::optional<time_duration> span = lifespan();
        const std::optional<std::int64_t> span_turns =
            span ? std::optional<std::int64_t>( to_turns<std::int64_t>( *span ) ) : std::nullopt;
        if( world->sim_ops() != nullptr &&
            world->sim_ops()->find_nearby_spawn_point(
                ccb::protocol::world_coord{ target.x(), target.y(), target.z() },
                type.str(), options.min_radius, options.max_radius, point_wc,
                options.outdoor_only, options.indoor_only, options.open_air_allowed ) &&
            world->sim_ops()->spawn_hallucination( point_wc, type.str(), span_turns ) ) {
            const tripoint_bub_ms point( point_wc.x, point_wc.y, point_wc.z );
            if( Creature *critter = ( *world->creatures() ).creature_at( point ) ) {
                if( options.friendly ) {
                    critter->make_friendly_to_player( -1 );
                }
                ++spawned;
                if( ( ( here != nullptr &&
                        here->world() != nullptr ) ? here->world()->u() : world->u() ).sees( *here, *critter ) ) {
                    ++visible;
                }
            }
        }
    }
    for( int index = 0; index < request.real_count; ++index ) {
        const mtype_id &type = placement_type();
        ccb::protocol::world_coord point_wc;
        if( world->sim_ops() == nullptr ||
            !world->sim_ops()->find_nearby_spawn_point(
                ccb::protocol::world_coord{ target.x(), target.y(), target.z() },
                type.str(), options.min_radius, options.max_radius, point_wc,
                options.outdoor_only, options.indoor_only, options.open_air_allowed ) ) {
            continue;
        }
        if( monster *critter = world->sim_ops()->place_critter_at( type.str(), point_wc ) ) {
            if( options.friendly ) {
                critter->friendly = -1;
            }
            ++spawned;
            if( ( ( here != nullptr &&
                    here->world() != nullptr ) ? here->world()->u() : world->u() ).sees( *here, *critter ) ) {
                ++visible;
            }
            const std::optional<time_duration> duration = lifespan();
            if( duration && *duration > 0_turns ) {
                critter->set_summon_time( *duration );
                critter->no_extra_death_drops = !options.temporary_drop_items;
                critter->no_corpse_quiet = !options.temporary_drop_items;
            }
        }
    }
    sol::table result = state.create_table();
    result["spawned"] = spawned;
    result["visible"] = visible;
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

static bool spawn_hostile_hallucination(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position, const int target_range,
    const script_time_duration &requested_lifespan )
{
    constexpr std::string_view api_name = "services.spawns.hostile_hallucination";
    const time_duration duration = requested_lifespan.to_native();
    if( duration < 0_turns || duration > maximum_hallucination_lifespan ) {
        throw std::invalid_argument(
            "services.spawns.hostile_hallucination lifespan must be within 0 turns..10000 days" );
    }
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms center = require_loaded_position( here, position, api_name );
    const Character &observer = ( here.world() != nullptr ? here.world()->u() : world->u() );
    const tripoint_bub_ms origin = observer.pos_bub();
    const std::vector<Creature *> candidates = ( *world->creatures() ).get_creatures_if(
    [&]( const Creature & candidate ) {
        return candidate.monster_type_id().has_value() && candidate.pos_bub() != origin &&
               std::round( rl_dist_exact( origin, candidate.pos_bub() ) ) <= target_range &&
               observer.attitude_to( candidate ) == Creature::Attitude::HOSTILE;
    } );
    if( candidates.empty() ) {
        return false;
    }
    const int choice = candidates.size() == 1 ? 0 : ccb::sim::random::range( here.world(),  0,
                       candidates.size() - 1 );
    const mtype_id type = *candidates[choice]->monster_type_id();
    const std::optional<std::int64_t> lifespan_turns = duration == 0_turns ?
            std::nullopt : std::optional<std::int64_t>( to_turns<std::int64_t>( duration ) );
    ccb::protocol::world_coord point_wc;
    return world->sim_ops() != nullptr &&
           world->sim_ops()->find_nearby_spawn_point(
               ccb::protocol::world_coord{ center.x(), center.y(), center.z() },
               type.str(), 1, 10, point_wc, false, false, false ) &&
           world->sim_ops()->spawn_hallucination( point_wc, type.str(), lifespan_turns );
}

static sol::table spawn_configured_monster(
    sol::this_state lua, const script_game_id &requested_type,
    const script_tripoint_coord &requested_position,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.spawns.monster_configured";
    require_game_id( requested_type, "monster", api_name );
    const monster_spawn_options options =
        read_monster_spawn_options( requested_options );
    ccb::sim::WorldRuntime *const world = runtime_generation.world_runtime();
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms target = require_loaded_position(
                                       here, requested_position, api_name );
    Creature *summoner = nullptr;
    sol::state_view state( lua );
    if( options.summoner ) {
        const native_handle_result<Creature> resolved =
            options.summoner->resolve_creature(
                runtime_generation, world_generation );
        if( !resolved ) {
            return make_game_error_result(
                       state, *resolved.error );
        }
        summoner = resolved.value;
    }
    const mtype_id type( requested_type.value() );
    ccb::protocol::world_coord spawn_wc;
    if( world->sim_ops() == nullptr ||
        !world->sim_ops()->find_nearby_spawn_point(
            ccb::protocol::world_coord{ target.x(), target.y(), target.z() },
            type.str(), options.min_radius, options.max_radius, spawn_wc,
            options.outdoor_only, options.indoor_only, options.open_air_allowed ) ) {
        return make_game_error_result( state, {
            "blocked",
            "No valid monster spawn position was available"
        } );
    }
    const tripoint_bub_ms spawn_point( spawn_wc.x, spawn_wc.y, spawn_wc.z );
    monster *placed = nullptr;
    if( options.hallucination ) {
        const std::optional<std::int64_t> span_turns = options.lifespan
                ? std::optional<std::int64_t>( to_turns<std::int64_t>( *options.lifespan ) )
                : std::nullopt;
        if( !world->sim_ops()->spawn_hallucination( spawn_wc, type.str(), span_turns ) ) {
            return make_game_error_result( state, {
                "spawn_rejected",
                "Native hallucination spawning rejected the request"
            } );
        }
        placed = ( *world->creatures() ).creature_at<monster>(
                     spawn_point, true );
    } else {
        placed = world->sim_ops()->place_critter_at( type.str(), spawn_wc );
    }
    if( placed == nullptr ) {
        return make_game_error_result( state, {
            "spawn_unavailable",
            "The spawned monster was not available in the creature tracker"
        } );
    }
    if( options.upgrade ) {
        placed->try_upgrade( true );
    }
    placed->friendly = options.friendly || options.pet ? -1 : 0;
    if( options.pet ) {
        placed->add_effect( effect_pet, 1_turns, true );
    }
    if( options.pacified ) {
        placed->add_effect( effect_pacified, 1_turns, true );
    }
    placed->unique_name = options.unique_name;
    placed->set_summoner( summoner );
    if( options.lifespan && !options.hallucination ) {
        placed->set_summon_time( *options.lifespan );
    }
    if( options.lifespan ) {
        placed->no_extra_death_drops =
            !options.temporary_drop_items;
        placed->no_corpse_quiet =
            !options.temporary_drop_items;
    }
    sol::table value = state.create_table();
    value["handle"] = make_creature_handle(
                          *placed, runtime_generation,
                          world_generation );
    value["monster"] = script_game_id(
                           "monster", placed->type->id.str() );
    value["position"] = absolute_position( *placed );
    value["hallucination"] = placed->is_hallucination();
    value["friendly"] = placed->friendly != 0;
    value["pet"] = placed->has_effect( effect_pet );
    value["pacified"] = placed->has_effect( effect_pacified );
    value["temporary"] = static_cast<bool>( options.lifespan );
    value["has_summoner"] = summoner != nullptr;
    value["name"] = placed->unique_name;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

static script_game_id random_monster_from_group(
    const script_game_id &requested_group,
    const ccb::sim::WorldRuntime *const world = nullptr )
{
    constexpr std::string_view api_name =
        "services.spawns.monster_from_group";
    require_game_id(
        requested_group, "monster_group", api_name );
    const mtype_id type =
        MonsterGroupManager::GetRandomMonsterFromGroup(
            mongroup_id( requested_group.value() ), world );
    if( type.is_null() || !type.is_valid() ) {
        throw std::runtime_error(
            "services.spawns.monster_from_group could not select a valid monster" );
    }
    return script_game_id( "monster", type.str() );
}

static sol::table monsters_from_group(
    sol::this_state lua, const script_game_id &requested_group )
{
    constexpr std::string_view api_name =
        "services.spawns.group_members";
    require_game_id(
        requested_group, "monster_group", api_name );
    std::vector<std::string> ids;
    for( const mtype_id &entry :
         MonsterGroupManager::GetMonstersFromGroup(
             mongroup_id( requested_group.value() ), true ) ) {
        if( !entry.is_null() && entry.is_valid() ) {
            ids.push_back( entry.str() );
        }
    }
    std::sort( ids.begin(), ids.end() );
    ids.erase( std::unique( ids.begin(), ids.end() ), ids.end() );

    sol::state_view state( lua );
    sol::table monsters = state.create_table(
                              static_cast<int>( ids.size() ), 0 );
    for( std::size_t index = 0; index < ids.size(); ++index ) {
        monsters[index + 1] = script_game_id(
                                  "monster", ids[index] );
    }
    sol::table value = state.create_table();
    value["group"] = requested_group;
    value["monsters"] = std::move( monsters );
    value["total"] = ids.size();
    return value;
}

void register_monster_spawn_services(
    sol::table &spawns,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write,
    const std::function<bool()> &has_active_callback )
{
    spawns.set_function(
        "group_members",
        [require_read]( sol::this_state lua,
    const script_game_id & monster_group ) {
        require_read();
        return monsters_from_group(
                   lua, monster_group );
    } );
    spawns.set_function(
        "choose_monster_from_group",
    [current_runtime_generation, require_read]( const script_game_id & monster_group ) {
        require_read();
        return random_monster_from_group(
                   monster_group,
                   require_active_map(
                       current_runtime_generation().world_runtime(),
                       "services.spawns.choose_monster_from_group" ).world() );
    } );
    spawns.set_function(
        "monster",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
            const script_game_id & monster_type,
            const script_tripoint_coord & position,
    const sol::optional<int> &radius, const sol::optional<bool> &upgrade ) {
        require_write();
        require_active_callback(
            has_active_callback, "services.spawns.monster" );
        return spawn_monster(
                   lua, monster_type, position, radius, upgrade.value_or( true ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spawns.set_function(
        "population",
        [current_runtime_generation, require_write, has_active_callback](
            sol::this_state lua, const script_game_id & type,
    const script_tripoint_coord & position, const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback( has_active_callback, "services.spawns.population" );
        return spawn_monster_population(
                   lua, current_runtime_generation().world_runtime(),
                   type, position, options );
    } );
    spawns.set_function(
        "hostile_hallucination",
        [current_runtime_generation, require_write, has_active_callback](
            const script_tripoint_coord & position, const int range,
    const script_time_duration & lifespan ) {
        require_write();
        require_active_callback( has_active_callback, "services.spawns.hostile_hallucination" );
        return spawn_hostile_hallucination(
                   current_runtime_generation().world_runtime(),
                   position, range, lifespan );
    } );
    spawns.set_function(
        "monster_configured",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
            const script_game_id & monster_type,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback,
            "services.spawns.monster_configured" );
        return spawn_configured_monster(
                   lua, monster_type, position, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    spawns.set_function(
        "monster_from_group",
        [current_runtime_generation,
         current_world_generation,
         require_write,
         has_active_callback](
            sol::this_state lua,
            const script_game_id & monster_group,
            const script_tripoint_coord & position,
    const sol::optional<sol::table> &options ) {
        require_write();
        require_active_callback(
            has_active_callback,
            "services.spawns.monster_from_group" );
        const game_handle_runtime runtime_generation = current_runtime_generation();
        return spawn_configured_monster(
                   lua,
                   random_monster_from_group(
                       monster_group,
                       require_active_map(
                           runtime_generation.world_runtime(),
                           "services.spawns.monster_from_group" ).world() ),
                   position, options,
                   runtime_generation,
                   current_world_generation() );
    } );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
