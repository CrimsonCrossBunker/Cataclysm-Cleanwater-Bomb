#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

static int bounded_nonnegative_option(
    const sol::table &options, const std::string &name,
    const int fallback, const int maximum )
{
    const int value = options.get_or( name, fallback );
    if( value < 0 ) {
        throw std::invalid_argument(
            "services.creatures query option '" + name + "' cannot be negative" );
    }
    return std::min( value, maximum );
}

creature_query_options read_query_options(
    const sol::optional<sol::table> &requested )
{
    creature_query_options result;
    if( !requested ) {
        return result;
    }
    result.radius = bounded_nonnegative_option(
                        *requested, "radius", result.radius,
                        maximum_creature_query_radius );
    result.limit = bounded_nonnegative_option(
                       *requested, "limit", result.limit,
                       maximum_creature_query_limit );
    result.offset = bounded_nonnegative_option(
                        *requested, "offset", result.offset,
                        maximum_creature_query_offset );
    result.visible_only = requested->get_or(
                              "visible_only", result.visible_only );
    result.include_avatar = requested->get_or(
                                "include_avatar", result.include_avatar );
    result.include_hallucinations = requested->get_or(
                                        "include_hallucinations",
                                        result.include_hallucinations );
    result.kind = requested->get_or(
                      "kind", result.kind );
    if( result.kind != "any" && result.kind != "character" &&
        result.kind != "avatar" && result.kind != "npc" &&
        result.kind != "monster" ) {
        throw std::invalid_argument(
            "services.creatures query option 'kind' must be any, character, "
            "avatar, npc, or monster" );
    }
    result.attitude = requested->get_or(
                          "attitude", result.attitude );
    if( result.attitude != "any" && result.attitude != "hostile" ) {
        throw std::invalid_argument(
            "services.creatures query option 'attitude' must be any or hostile" );
    }
    const sol::object requested_origin =
        requested->raw_get<sol::object>( "origin" );
    if( requested_origin.valid() &&
        requested_origin.get_type() != sol::type::nil ) {
        if( !requested_origin.is<script_tripoint_coord>() ) {
            throw std::invalid_argument(
                "services.creatures query option 'origin' must be a Tripoint" );
        }
        const script_tripoint_coord origin =
            requested_origin.as<script_tripoint_coord>();
        if( origin.native_origin() != coords::origin::abs ||
            origin.native_scale() != coords::scale::map_square ) {
            throw std::invalid_argument(
                "services.creatures query option 'origin' must be an absolute "
                "map-square coordinate" );
        }
        result.origin = tripoint_abs_ms( origin.to_native() );
    }
    return result;
}

static bool query_kind_matches(
    const Creature &candidate, const std::string &kind )
{
    if( kind == "any" ) {
        return true;
    }
    if( kind == "character" ) {
        const std::string kind_str = creature_kind( candidate );
        return kind_str == "avatar" || kind_str == "npc" || kind_str == "character";
    }
    if( kind == "avatar" ) {
        return candidate.script_actor_kind() == "avatar";
    }
    if( kind == "npc" ) {
        return creature_kind( candidate ) == "npc";
    }
    return creature_kind( candidate ) == "monster";
}

static std::string creature_size_name( const creature_size size )
{
    switch( size ) {
        case creature_size::tiny:
            return "tiny";
        case creature_size::small:
            return "small";
        case creature_size::medium:
            return "medium";
        case creature_size::large:
            return "large";
        case creature_size::huge:
            return "huge";
        case creature_size::num_sizes:
            return "unknown";
    }
    return "unknown";
}

static game_handle_locator creature_locator( Creature &creature )
{
    const tripoint_abs_ms position = creature.pos_abs();
    game_handle_locator locator;
    locator.scope = creature_kind( creature );
    locator.x = position.x();
    locator.y = position.y();
    locator.z = position.z();
    if( const std::optional<int> stable_id = creature.character_stable_id() ) {
        locator.stable_id = *stable_id;
    }
    return locator;
}

game_handle make_creature_handle(
    Creature &creature, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    return game_handle::from_creature(
               creature, creature_locator( creature ),
               runtime_generation, world_generation );
}

sol::table snapshot_creature(
    sol::state_view lua, const Creature &creature,
    const Creature *observer, const ccb::sim::WorldRuntime *world )
{
    const ccb::sim::WorldRuntime *const rt =
        creature.world() != nullptr ? creature.world() : world;
    const map &here = rt != nullptr && rt->active_map_context() != nullptr ?
                      rt->current_map() :
                      creature.active_map();
    const tripoint_abs_ms position = creature.pos_abs();
    const std::string kind = creature_kind( creature );
    sol::table result = lua.create_table();
    result["kind"] = kind;
    result["name"] = creature.get_name();
    result["display_name"] = creature.disp_name();
    result["color_grading_mask"] = color_grading_mask_to_lua(
                                       lua, creature.get_color_grading_mask() );
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs, coords::scale::map_square,
                             position.raw() );
    result["outside"] = is_creature_outside( creature );
    if( observer != nullptr ) {
        result["visible"] = observer->sees( here, creature );
        result["distance"] = rl_dist(
                                 observer->pos_bub(), creature.pos_bub( here ) );
        result["attitude"] = Creature::attitude_raw_string(
                                 creature.attitude_to( *observer ) );
    }
    result["dead"] = creature.is_dead_state();
    result["hallucination"] = creature.is_hallucination();
    result["hp"] = creature.get_hp();
    result["hp_max"] = creature.get_hp_max();
    result["hp_percent"] = creature.hp_percentage();
    result["moves"] = creature.get_moves();
    result["pain"] = creature.get_pain();
    result["perceived_pain"] = creature.get_perceived_pain();
    result["speed"] = creature.get_speed();
    result["size"] = creature_size_name( creature.get_size() );
    result["power_rating"] = creature.power_rating();
    result["speed_rating"] = creature.speed_rating();
    result["ranged_target_size"] = creature.ranged_target_size();
    result["underwater"] = creature.is_underwater();
    result["on_ground"] = creature.is_on_ground();
    result["digging"] = creature.digging();
    result["warm"] = creature.is_warm();
    result["has_weapon"] = creature.has_weapon();
    result["effect_count"] = creature.get_effects().size();

    if( const monster *mon = creature.as_monster() ) {
        result["type_id"] = mon->type->id.str();
        result["friendly"] = mon->friendly != 0;
        result["friendly_value"] = static_cast<int>( mon->friendly );
        result["anger"] = mon->anger;
        result["morale"] = mon->morale;
        result["difficulty"] =
            mon->type->get_total_difficulty();
        result["grab_strength"] =
            mon->get_grab_strength();
        result["size_index"] = static_cast<int>(
                                   mon->get_size() );
        result["vision_range"] = mon->sight_range(
                                     here.ambient_light_at(
                                         mon->pos_bub( here ) ) );
    } else {
        result["type_id"] = std::string();
        if( observer != nullptr ) {
            result["friendly"] = kind != "npc" ||
                                 creature.attitude_to( *observer ) ==
                                 Creature::Attitude::FRIENDLY;
        }
    }
    return result;
}

sol::table creature_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_creature(
                       state, *resolved.value, nullptr,
                       runtime_generation.world_runtime() ) ) );
}

sol::table creature_has_species(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested.kind() != "species" || !requested.is_valid() ) {
        throw std::invalid_argument(
            "services.creatures.has_species requires a valid GameId<species>" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, resolved.value->in_species(
                       species_id( requested.value() ) ) ) );
}

sol::table creature_has_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const bool monster_flag = requested.kind() == "monster_flag";
    if( ( requested.kind() != "json_flag" && !monster_flag ) || !requested.is_valid() ) {
        throw std::invalid_argument(
            "services.creatures.has_flag requires a valid GameId<json_flag|monster_flag>" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    if( monster_flag ) {
        const mon_flag_str_id flag_sid( requested.value() );
        const bool has_mon_flag = flag_sid.is_valid() &&
                                  resolved.value->has_flag( flag_sid.id() );
        return make_game_value_result( state, sol::make_object( state, has_mon_flag ) );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, resolved.value->has_flag(
                       flag_id( requested.value() ) ) ) );
}

sol::table creature_has_flag_text(
    sol::this_state lua, const game_handle &handle, const std::string &flag,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved = handle.resolve_creature(
                runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    if( const Character *const character = resolved.value->as_character() ) {
        return make_game_value_result( state, sol::make_object( state,
                                       character->has_flag( json_character_flag( flag ) ) ) );
    }
    return make_game_value_result( state, sol::make_object( state,
                                   resolved.value->has_flag( flag_id( flag ) ) ) );
}

sol::table creature_has_body_type(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested.empty() || requested.size() > 128 ||
        std::any_of( requested.begin(), requested.end(),
    []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.creatures.has_body_type requires 1 to 128 non-control bytes" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature(
            runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    bool matches = false;
    if( creature_kind( *resolved.value ) != "creature" ) {
        matches = resolved.value->creature_bodytype() == requested;
    }
    return make_game_value_result(
               state, sol::make_object( state, matches ) );
}

sol::table creature_line_of_sight(
    sol::this_state lua, const game_handle &observer_handle,
    const game_handle &target_handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    const native_handle_result<Creature> observer =
        observer_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !observer ) {
        return make_game_error_result( state, *observer.error );
    }
    const native_handle_result<Creature> target =
        target_handle.resolve_creature(
            runtime_generation, world_generation );
    if( !target ) {
        return make_game_error_result( state, *target.error );
    }
    ccb::sim::WorldRuntime *const rt =
        observer.value->world() != nullptr ? observer.value->world() :
        runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active game map is available"
        } );
    }
    const map &here = rt->current_map();
    const bool visible = here.sees(
                             observer.value->pos_bub(),
                             target.value->pos_bub(),
                             MAX_VIEW_DISTANCE );
    return make_game_value_result(
               state, sol::make_object( state, visible ) );
}

static std::optional<cardinal_direction> parse_cardinal_direction(
    const std::string_view requested )
{
    static const std::vector<std::pair<std::string_view, cardinal_direction>>
    directions = {
        { "N", cardinal_direction::NORTH },
        { "NE", cardinal_direction::NORTHEAST },
        { "E", cardinal_direction::EAST },
        { "SE", cardinal_direction::SOUTHEAST },
        { "S", cardinal_direction::SOUTH },
        { "SW", cardinal_direction::SOUTHWEST },
        { "W", cardinal_direction::WEST },
        { "NW", cardinal_direction::NORTHWEST },
        { "L", cardinal_direction::LOCAL }
    };
    for( const auto &entry : directions ) {
        if( entry.first == requested ) {
            return entry.second;
        }
    }
    return std::nullopt;
}

sol::table visible_monsters_by_direction(
    sol::this_state lua, const game_handle &observer_handle,
    const std::string &requested_direction,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     observer_handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const ccb::sim::WorldRuntime *const world =
        character->world() != nullptr ? character->world() : runtime_generation.world_runtime();
    if( world == nullptr || world->sim_ops() == nullptr ||
        !world->sim_ops()->has_player_session( *character ) ) {
        return make_game_error_result( state, {
            "wrong_subtype", "visible_monsters requires an avatar handle"
        } );
    }
    const std::optional<cardinal_direction> parsed =
        parse_cardinal_direction( requested_direction );
    if( !parsed ) {
        throw std::invalid_argument(
            "services.creatures.visible_monsters direction must be one of "
            "N, NE, E, SE, S, SW, W, NW, or L" );
    }
    const std::size_t index = static_cast<std::size_t>( *parsed );
    const ccb::sim::MonsterVisibleSummary summary =
        world->sim_ops()->monster_visible_summary();
    const ccb::sim::MonsterVisibleDirectionSummary &dir = summary.directions[index];
    sol::table result = state.create_table();
    result["direction"] = requested_direction;
    result["count"] = static_cast<int>( dir.monsters );
    result["type_count"] = dir.monster_groups;
    result["present"] = dir.monster_groups > 0;
    result["dangerous"] = dir.dangerous;
    return result;
}

sol::table nearby_creatures(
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
    const tripoint_abs_ms origin =
        options.origin.value_or( player->pos_abs() );
    std::vector<Creature *> creatures;
    if( rt->creatures() != nullptr ) {
        creatures = rt->creatures()->get_creatures_if(
        [&]( const Creature & candidate ) {
            if( candidate.is_dead_state() ||
                ( !options.include_avatar && candidate.script_actor_kind() == "avatar" ) ||
                ( !options.include_hallucinations &&
                  candidate.is_hallucination() ) ||
                !query_kind_matches( candidate, options.kind ) ) {
                return false;
            }
            if( options.attitude == "hostile" &&
                player->attitude_to( candidate ) !=
                Creature::Attitude::HOSTILE ) {
                return false;
            }
            if( rl_dist( origin, candidate.pos_abs() ) >
                options.radius ) {
                return false;
            }
            return !options.visible_only || player->sees( here, candidate );
        } );
    } else if( options.include_avatar ) {
        if( query_kind_matches( *player, options.kind ) &&
            rl_dist( origin, player->pos_abs() ) <= options.radius ) {
            creatures.push_back( player );
        }
    }
    std::sort(
        creatures.begin(), creatures.end(),
    [&]( const Creature * lhs, const Creature * rhs ) {
        const int lhs_distance =
            rl_dist( origin, lhs->pos_abs() );
        const int rhs_distance =
            rl_dist( origin, rhs->pos_abs() );
        if( lhs_distance != rhs_distance ) {
            return lhs_distance < rhs_distance;
        }
        // Stable internal kind ordering, independent of display language.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return creature_kind( *lhs ) < creature_kind( *rhs );
    } );

    const std::size_t offset = std::min(
                                   creatures.size(),
                                   static_cast<std::size_t>( options.offset ) );
    const std::size_t returned = std::min(
                                     creatures.size() - offset,
                                     static_cast<std::size_t>( options.limit ) );
    sol::table items = state.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        Creature &creature = *creatures[offset + index];
        sol::table entry = state.create_table();
        entry["handle"] = make_creature_handle(
                              creature, runtime_generation, world_generation );
        entry["snapshot"] = snapshot_creature( state, creature, player, rt );
        items[index + 1] = std::move( entry );
    }

    sol::table result = state.create_table();
    result["items"] = std::move( items );
    result["total"] = creatures.size();
    result["returned"] = returned;
    result["offset"] = offset;
    result["radius"] = options.radius;
    result["limit"] = options.limit;
    result["kind"] = options.kind;
    result["attitude"] = options.attitude;
    result["origin"] = script_tripoint_coord::from_native(
                           coords::origin::abs,
                           coords::scale::map_square,
                           origin.raw() );
    result["visible_only"] = options.visible_only;
    result["include_avatar"] = options.include_avatar;
    result["include_hallucinations"] = options.include_hallucinations;
    result["has_more"] = offset + returned < creatures.size();
    result["truncated"] = offset != 0 ||
                          returned < creatures.size();
    return result;
}

sol::table creature_at(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool allow_hallucination )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            "services.creatures.at requires an absolute map-square coordinate" );
    }
    sol::state_view state( lua );
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return make_game_error_result(
                   state, { "unavailable", "No active game is available" } );
    }
    Creature *creature = rt->creatures()->creature_at<Creature>(
                             tripoint_abs_ms( position.to_native() ), allow_hallucination );
    if( creature == nullptr || creature->is_dead_state() ) {
        return make_game_error_result(
                   state, { "not_found", "No active creature exists at that position" } );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, make_creature_handle(
                       *creature, runtime_generation, world_generation ) ) );
}

sol::table monsters_seeing_position(
    sol::this_state lua, const script_tripoint_coord &position, const int radius,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ||
        radius < 0 || radius > maximum_creature_query_radius ) {
        throw std::invalid_argument(
            "services.monsters.seeing_position requires an absolute map-square coordinate "
            "and a radius between 0 and 1000" );
    }
    sol::state_view state( lua );
    sol::table result = state.create_table();
    ccb::sim::WorldRuntime *const rt = runtime_generation.world_runtime();
    if( rt == nullptr || rt->active_map_context() == nullptr || rt->creatures() == nullptr ) {
        return result;
    }
    map &here = rt->current_map();
    const tripoint_bub_ms origin = here.get_bub( tripoint_abs_ms( position.to_native() ) );
    const std::vector<Creature *> monsters =
    rt->creatures()->get_creatures_if( [&]( const Creature & candidate ) {
        return creature_kind( candidate ) == "monster" && candidate.posz() == origin.z() &&
               candidate.sees( here, origin ) && rl_dist( origin, candidate.pos_bub( here ) ) <= radius;
    } );
    for( Creature *monster : monsters ) {
        result.add( make_creature_handle( *monster, runtime_generation, world_generation ) );
    }
    return result;
}

} // namespace cata::lua_platform::creatures_service_detail

namespace cata::lua_platform::detail
{

std::string creature_kind( const Creature &creature )
{
    const std::string_view kind = creature.script_actor_kind();
    return kind == "character" ? "creature" : std::string( kind );
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM
