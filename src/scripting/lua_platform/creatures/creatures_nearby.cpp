#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/player_control.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

using namespace creatures_service_detail;

std::size_t detail::count_native_nearby_monsters( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_ms &origin, const int radius,
        const std::string_view attitude, const std::function<bool( const monster & )> &matches )
{
    std::size_t count = 0;
    if( world == nullptr || world->creatures() == nullptr ) {
        return count;
    }
    for( const Creature &creature : world->creatures()->all_creatures() ) {
        const monster *candidate = creature.as_monster();
        if( candidate != nullptr && rl_dist( candidate->pos_abs(), origin ) <= radius &&
            ( attitude == "both" || ( candidate->friendly != 0 ) == ( attitude == "friendly" ) ) &&
            matches( *candidate ) ) {
            ++count;
        }
    }
    return count;
}

namespace
{

enum class nearby_character_attitude {
    any,
    allies,
    not_allies,
    hostile
};

bool nearby_character_attitude_matches(
    const Character &observer, const Character &candidate,
    const nearby_character_attitude attitude )
{
    switch( attitude ) {
        case nearby_character_attitude::any:
            return true;
        case nearby_character_attitude::allies:
            return candidate.is_ally( observer );
        case nearby_character_attitude::not_allies:
            return !candidate.is_ally( observer );
        case nearby_character_attitude::hostile:
            if( candidate.attitude_to( observer ) == Creature::Attitude::HOSTILE ) {
                return true;
            }
            if( observer.script_actor_kind() == "avatar" ||
                observer.has_native_player_control() ||
                ( observer.world() != nullptr && observer.world()->controls() != nullptr &&
                  observer.world()->controls()->controlled( observer ) ) ) {
                return candidate.is_guaranteed_hostile_npc();
            }
            return false;
    }
    return false;
}

} // namespace

std::size_t detail::count_native_nearby_characters( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_ms &origin, const int radius,
        const std::string_view attitude, const Character *observer, const bool allow_hallucinations )
{
    const ccb::sim::WorldRuntime *const rt =
        ( observer != nullptr && observer->world() != nullptr ) ? observer->world() : world;
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return 0;
    }
    const nearby_character_attitude filter = attitude == "allies" ? nearby_character_attitude::allies :
            attitude == "not_allies" ? nearby_character_attitude::not_allies :
            attitude == "hostile" ? nearby_character_attitude::hostile : nearby_character_attitude::any;
    return rt->creatures()->get_characters_if( [&]( const Character & candidate ) {
        if( candidate.is_hallucination() && !allow_hallucinations ) {
            return false;
        }
        // Non-character speakers do not apply the observer-dependent range or attitude filters.
        return observer == nullptr || ( candidate.getID() != observer->getID() &&
                                        nearby_character_attitude_matches( *observer, candidate, filter ) &&
                                        rl_dist( candidate.pos_abs(), origin ) <= radius );
    } ).size();
}

namespace creatures_service_detail
{

struct nearby_character_count_options {
    int radius = maximum_creature_count_radius;
    nearby_character_attitude attitude = nearby_character_attitude::any;
    bool allow_hallucinations = false;
};

static nearby_character_count_options read_nearby_character_count_options(
    const sol::optional<sol::table> &requested )
{
    nearby_character_count_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters.count_nearby option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "radius" ) {
            if( !entry.second.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.characters.count_nearby radius must be an integer" );
            }
            const lua_Integer radius = entry.second.as<lua_Integer>();
            if( radius < 0 || radius > maximum_creature_count_radius ) {
                throw std::invalid_argument(
                    "services.characters.count_nearby radius must be within 0..1000" );
            }
            result.radius = static_cast<int>( radius );
        } else if( key == "attitude" ) {
            if( !entry.second.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.characters.count_nearby attitude must be a string" );
            }
            const std::string attitude = entry.second.as<std::string>();
            if( attitude == "any" ) {
                result.attitude = nearby_character_attitude::any;
            } else if( attitude == "allies" ) {
                result.attitude = nearby_character_attitude::allies;
            } else if( attitude == "not_allies" ) {
                result.attitude = nearby_character_attitude::not_allies;
            } else if( attitude == "hostile" ) {
                result.attitude = nearby_character_attitude::hostile;
            } else {
                throw std::invalid_argument(
                    "services.characters.count_nearby attitude must be any, allies, "
                    "not_allies, or hostile" );
            }
        } else if( key == "allow_hallucinations" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.characters.count_nearby allow_hallucinations must be a boolean" );
            }
            result.allow_hallucinations = entry.second.as<bool>();
        } else {
            throw std::invalid_argument(
                "services.characters.count_nearby received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

static tripoint_abs_ms nearby_count_origin(
    const script_tripoint_coord &origin,
    const std::string &api_name )
{
    if( origin.native_origin() != coords::origin::abs ||
        origin.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            api_name +
            " origin must be an absolute map-square coordinate" );
    }
    return tripoint_abs_ms( origin.to_native() );
}

sol::table count_nearby_characters(
    sol::this_state lua, const script_tripoint_coord &origin,
    const sol::optional<game_handle> &requested_observer,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.characters.count_nearby";
    const nearby_character_count_options options =
        read_nearby_character_count_options( requested_options );
    const tripoint_abs_ms native_origin = nearby_count_origin(
            origin, std::string( api_name ) );
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }

    const Character *observer = nullptr;
    if( requested_observer ) {
        std::optional<game_handle_error> error;
        observer = resolve_exact_character(
                       *requested_observer, runtime_generation,
                       world_generation, error );
        if( observer == nullptr ) {
            return make_game_error_result( state, *error );
        }
    } else if( options.attitude != nearby_character_attitude::any ) {
        throw std::invalid_argument(
            "services.characters.count_nearby requires an observer for attitude filtering" );
    }

    const std::vector<Character *> matches = rt->creatures()->get_characters_if(
    [&]( const Character & candidate ) {
        if( candidate.is_hallucination() &&
            !options.allow_hallucinations ) {
            return false;
        }
        if( observer != nullptr &&
            candidate.getID() == observer->getID() ) {
            return false;
        }
        if( rl_dist( candidate.pos_abs(), native_origin ) >
            options.radius ) {
            return false;
        }
        return observer == nullptr ||
               nearby_character_attitude_matches(
                   *observer, candidate, options.attitude );
    } );
    return make_game_value_result(
               state, sol::make_object(
                   state, static_cast<std::int64_t>( matches.size() ) ) );
}

struct nearby_monster_count_options {
    int radius = maximum_creature_count_radius;
    std::string attitude = "hostile";
};

static nearby_monster_count_options read_nearby_monster_count_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name )
{
    nearby_monster_count_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "radius" ) {
            if( !entry.second.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    api_name + " radius must be an integer" );
            }
            const lua_Integer radius = entry.second.as<lua_Integer>();
            if( radius < 0 || radius > maximum_creature_count_radius ) {
                throw std::invalid_argument(
                    api_name + " radius must be within 0..1000" );
            }
            result.radius = static_cast<int>( radius );
        } else if( key == "attitude" ) {
            if( !entry.second.is<std::string>() ) {
                throw std::invalid_argument(
                    api_name + " attitude must be a string" );
            }
            result.attitude = entry.second.as<std::string>();
            if( result.attitude != "hostile" &&
                result.attitude != "friendly" &&
                result.attitude != "both" ) {
                throw std::invalid_argument(
                    api_name +
                    " attitude must be hostile, friendly, or both" );
            }
        } else {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    return result;
}

static std::string nearby_monster_filter_name(
    const nearby_monster_filter_kind kind )
{
    switch( kind ) {
        case nearby_monster_filter_kind::type:
            return "monster";
        case nearby_monster_filter_kind::species:
            return "species";
        case nearby_monster_filter_kind::group:
            return "monster_group";
    }
    return std::string();
}

static std::vector<std::string> read_nearby_monster_ids(
    const sol::optional<sol::table> &requested,
    const nearby_monster_filter_kind kind,
    const std::string &api_name )
{
    std::vector<std::string> result;
    if( !requested ) {
        return result;
    }
    const std::size_t count = requested->size();
    if( count > maximum_creature_query_limit ) {
        throw std::invalid_argument(
            api_name + " accepts at most 256 ids" );
    }
    std::size_t entries = 0;
    for( const auto &entry : *requested ) {
        ++entries;
        if( !entry.first.is<lua_Integer>() ) {
            throw std::invalid_argument(
                api_name + " ids must be a dense GameId array" );
        }
        const lua_Integer index = entry.first.as<lua_Integer>();
        if( index < 1 ||
            static_cast<std::size_t>( index ) > count ) {
            throw std::invalid_argument(
                api_name + " ids must be a dense GameId array" );
        }
    }
    if( entries != count ) {
        throw std::invalid_argument(
            api_name + " ids must be a dense GameId array" );
    }
    const std::string expected_kind =
        nearby_monster_filter_name( kind );
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = requested->raw_get<sol::object>( index );
        if( !value.is<script_game_id>() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " ids must contain GameId<" ).append(
                    expected_kind ).append( "> values" ) );
        }
        const script_game_id &id = value.as<script_game_id>();
        if( id.kind() != expected_kind || !id.is_valid() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " ids must contain valid GameId<" ).append(
                    expected_kind ).append( "> values" ) );
        }
        result.push_back( id.value() );
    }
    return result;
}

static bool nearby_monster_id_matches(
    const monster &candidate,
    const std::vector<std::string> &ids,
    const nearby_monster_filter_kind kind )
{
    if( ids.empty() ) {
        return true;
    }
    return std::any_of(
               ids.begin(), ids.end(),
    [&]( const std::string & id ) {
        switch( kind ) {
            case nearby_monster_filter_kind::type:
                return candidate.type->id == mtype_id( id );
            case nearby_monster_filter_kind::species:
                return candidate.in_species( species_id( id ) );
            case nearby_monster_filter_kind::group:
                return MonsterGroupManager::IsMonsterInGroup(
                           mongroup_id( id ), candidate.type->id );
        }
        return false;
    } );
}

sol::table nearby_monsters(
    sol::this_state lua, const script_tripoint_coord &origin, const int radius,
    const sol::optional<sol::table> &requested_ids,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    const std::string api_name = "services.monsters.nearby";
    const tripoint_abs_ms native_origin = nearby_count_origin( origin, api_name );
    if( radius < 0 || radius > maximum_creature_query_radius ) {
        throw std::invalid_argument( api_name + " radius must be within 0..1000" );
    }
    const std::vector<std::string> ids = read_nearby_monster_ids(
            requested_ids, nearby_monster_filter_kind::type, api_name );
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return make_game_error_result( state, { "unavailable", "No active game is available" } );
    }
    sol::table result = state.create_table();
    for( monster &candidate : rt->creatures()->all_monsters() ) {
        const tripoint_abs_ms position = candidate.pos_abs();
        if( position.z() != native_origin.z() ||
            !nearby_monster_id_matches( candidate, ids, nearby_monster_filter_kind::type ) ) {
            continue;
        }
        const script_tripoint_coord coordinates = script_tripoint_coord::from_native(
                    coords::origin::abs, coords::scale::map_square, position.raw() );
        if( origin.game_distance( coordinates ) <= radius ) {
            result.add( make_creature_handle( candidate, runtime_generation, world_generation ) );
        }
    }
    return make_game_value_result( state, sol::make_object( state, std::move( result ) ) );
}

sol::table count_nearby_monsters(
    sol::this_state lua, const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_ids,
    const sol::optional<sol::table> &requested_options,
    const nearby_monster_filter_kind kind )
{
    const std::string api_name = kind == nearby_monster_filter_kind::type ?
                                 "services.monsters.count_nearby" :
                                 kind == nearby_monster_filter_kind::species ?
                                 "services.monsters.count_species_nearby" :
                                 "services.monsters.count_groups_nearby";
    const nearby_monster_count_options options =
        read_nearby_monster_count_options(
            requested_options, api_name );
    const std::vector<std::string> ids =
        read_nearby_monster_ids(
            requested_ids, kind, api_name );
    const tripoint_abs_ms native_origin =
        nearby_count_origin( origin, api_name );
    sol::state_view state( lua );
    if( world == nullptr || world->creatures() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    const std::size_t count = detail::count_native_nearby_monsters(
                                  world, native_origin, options.radius, options.attitude,
    [&]( const monster & candidate ) {
        return nearby_monster_id_matches( candidate, ids, kind );
    } );
    return make_game_value_result( state, sol::make_object( state,
                                   static_cast<std::int64_t>( count ) ) );
}

// Mirrors conditional_t::f_has_profession (src/condition.cpp): true when the
// character's current profession matches, or when the id names a held hobby.

sol::table character_can_see_location(
    sol::this_state lua, const game_handle &observer_handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name =
        "services.characters.can_see_location";
    if( requested_position.native_origin() != coords::origin::abs ||
        requested_position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *observer = resolve_exact_character(
                                    observer_handle, runtime_generation,
                                    world_generation, error );
    if( observer == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        observer->world() != nullptr ? observer->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    const tripoint_abs_ms absolute(
        requested_position.to_native() );
    if( !here.inbounds( absolute ) ) {
        return make_game_value_result(
                   state, sol::make_object( state, false ) );
    }
    const bool visible = observer->sees(
                             here, here.get_bub( absolute ) );
    return make_game_value_result(
               state, sol::make_object( state, visible ) );
}

sol::table nearby_characters(
    sol::this_state lua, const game_handle &observer_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const creature_query_options options = read_query_options( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *player = resolve_exact_character(
                            observer_handle, runtime_generation,
                            world_generation, error );
    if( player == nullptr ) {
        return make_game_error_result( state, *error );
    }
    ccb::sim::WorldRuntime *const rt =
        player->world() != nullptr ? player->world() : runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    map &here = rt->current_map();
    std::vector<Character *> characters;
    if( rt->creatures() != nullptr ) {
        characters = rt->creatures()->get_characters_if(
        [&]( const Character & candidate ) {
            if( candidate.is_dead_state() ||
                ( !options.include_avatar && candidate.script_actor_kind() == "avatar" ) ||
                ( !options.include_hallucinations &&
                  candidate.is_hallucination() ) ||
                rl_dist( player->pos_bub(), candidate.pos_bub( here ) ) >
                options.radius ) {
                return false;
            }
            return !options.visible_only || player->sees( here, candidate );
        } );
    } else if( options.include_avatar ) {
        characters.push_back( player );
    }
    std::sort(
        characters.begin(), characters.end(),
    [&]( const Character * lhs, const Character * rhs ) {
        return rl_dist( player->pos_bub(), lhs->pos_bub( here ) ) <
               rl_dist( player->pos_bub(), rhs->pos_bub( here ) );
    } );

    const std::size_t returned = std::min(
                                     characters.size(),
                                     static_cast<std::size_t>( options.limit ) );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        Character &character = *characters[index];
        sol::table entry = state.create_table();
        entry["handle"] = make_creature_handle(
                              character, runtime_generation,
                              world_generation );
        entry["id"] = character.getID().get_value();
        entry["name"] = character.get_name();
        entry["kind"] = creature_kind( character );
        entry["distance"] = rl_dist(
                                player->pos_bub(), character.pos_bub( here ) );
        items[index + 1] = std::move( entry );
    }
    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = characters.size();
    result["returned"] = returned;
    result["radius"] = options.radius;
    result["limit"] = options.limit;
    result["truncated"] = returned < characters.size();
    return result;
}

} // namespace creatures_service_detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
