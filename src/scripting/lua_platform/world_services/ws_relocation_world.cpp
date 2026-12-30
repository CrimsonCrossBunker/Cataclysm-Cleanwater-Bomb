#include "scripting/lua_platform/world_services/world_services_internal.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_services_detail
{

namespace
{

struct dimension_travel_options {
    int npc_travel_radius = 0;
    std::string npc_travel_filter = "all";
    int item_travel_radius = -1;
    bool take_vehicle = false;
};

} // namespace

static dimension_travel_options read_dimension_travel_options(
    const sol::optional<sol::table> &requested )
{
    dimension_travel_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &field : *requested ) {
        if( field.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.relocation.travel_to_dimension option names must be strings" );
        }
        const std::string key = field.first.as<std::string>();
        if( key == "npc_travel_radius" || key == "item_travel_radius" ) {
            if( !field.second.is<int>() ) {
                throw std::invalid_argument(
                    "services.relocation.travel_to_dimension radius options must be integers" );
            }
            const int radius = field.second.as<int>();
            if( key == "npc_travel_radius" ) {
                if( radius < 0 || radius > maximum_monster_spawn_radius ) {
                    throw std::invalid_argument(
                        "services.relocation.travel_to_dimension npc_travel_radius must be within 0..60" );
                }
                result.npc_travel_radius = radius;
            } else {
                if( radius < -1 || radius > maximum_monster_spawn_radius ) {
                    throw std::invalid_argument(
                        "services.relocation.travel_to_dimension item_travel_radius must be within -1..60" );
                }
                result.item_travel_radius = radius;
            }
        } else if( key == "npc_travel_filter" ) {
            if( !field.second.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.relocation.travel_to_dimension npc_travel_filter must be a string" );
            }
            result.npc_travel_filter = field.second.as<std::string>();
            if( result.npc_travel_filter != "all" &&
                result.npc_travel_filter != "follower" &&
                result.npc_travel_filter != "enemy" &&
                result.npc_travel_filter != "none" ) {
                throw std::invalid_argument(
                    "services.relocation.travel_to_dimension npc_travel_filter must be all, follower, enemy, or none" );
            }
        } else if( key == "take_vehicle" ) {
            if( !field.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.relocation.travel_to_dimension take_vehicle must be boolean" );
            }
            result.take_vehicle = field.second.as<bool>();
        } else {
            throw std::invalid_argument(
                "services.relocation.travel_to_dimension received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

static sol::table travel_to_dimension(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &requested_dimension,
    const sol::optional<sol::table> &requested_options )
{
    constexpr std::string_view api_name =
        "services.relocation.travel_to_dimension";
    map &here = require_active_map( world, api_name );
    const dimension_travel_options options =
        read_dimension_travel_options( requested_options );
    const dimension_id destination( requested_dimension );
    sol::state_view state( lua );
    if( !destination.is_valid() ) {
        return make_game_error_result( state, {
            "invalid_dimension",
            "services.relocation.travel_to_dimension requires a valid dimension id"
        } );
    }
    if( world->sim_ops() == nullptr ) {
        return make_game_error_result( state, {
            "unavailable", "No active world simulation ops are available"
        } );
    }
    const dimension_id before( world->sim_ops()->dimension_prefix_str() );
    if( destination == before ) {
        sol::table value = state.create_table();
        value["accepted"] = false;
        value["changed"] = false;
        value["before"] = before.str();
        value["after"] = before.str();
        value["reason"] = "already_there";
        return make_game_value_result(
                   state, sol::make_object( state, std::move( value ) ) );
    }

    std::vector<npc *> travellers;
    if( options.npc_travel_radius > 0 &&
        options.npc_travel_filter != "none" ) {
        Character &player = ( here.world() != nullptr ? here.world()->u() : world->u() );
        const int radius = options.npc_travel_radius;
        const std::string filter = options.npc_travel_filter;
        travellers = ( *world->creatures() ).get_npcs_if( [&player, radius,
                 filter]( const npc & candidate ) {
            if( rl_dist( candidate.pos_abs(), player.pos_abs() ) > radius ) {
                return false;
            }
            if( filter == "all" ) {
                return true;
            }
            if( filter == "follower" ) {
                return candidate.is_following();
            }
            return candidate.is_enemy();
        } );
    }

    std::vector<item_location> items;
    std::optional<tripoint_bub_ms> item_center;
    if( options.item_travel_radius >= 0 ) {
        item_center = ( here.world() != nullptr ? here.world()->u() : world->u() ).pos_bub( here );
        for( const tripoint_bub_ms &position : here.points_in_radius(
                 *item_center, options.item_travel_radius ) ) {
            for( item &entry : here.i_at( position ) ) {
                items.emplace_back( map_cursor( here, position ), &entry );
            }
        }
    }

    vehicle *vehicle_to_take = nullptr;
    if( options.take_vehicle ) {
        const optional_vpart_position vehicle_position = here.veh_at(
                    ( here.world() != nullptr ? here.world()->u() : world->u() ).pos_bub( here ) );
        if( !vehicle_position ) {
            return make_game_error_result( state, {
                "no_vehicle",
                "services.relocation.travel_to_dimension take_vehicle requires a vehicle"
            } );
        }
        vehicle_to_take = &vehicle_position->vehicle();
    }

    const std::optional<ccb::protocol::world_coord> item_center_wc =
        item_center ? std::optional<ccb::protocol::world_coord>(
            ccb::protocol::world_coord{ item_center->x(), item_center->y(), item_center->z() } )
        : std::nullopt;
    const bool accepted = world->sim_ops()->travel_to_dimension(
                              destination.str(), travellers, items.data(), items.size(),
                              item_center_wc, vehicle_to_take );
    const dimension_id after( world->sim_ops()->dimension_prefix_str() );
    sol::table value = state.create_table();
    value["accepted"] = accepted;
    value["changed"] = before != after;
    value["before"] = before.str();
    value["after"] = after.str();
    value["npc_travellers"] = travellers.size();
    value["items"] = items.size();
    value["vehicle"] = vehicle_to_take != nullptr;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static sol::table clear_saved_dimension(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const std::string &requested_dimension )
{
    constexpr std::string_view api_name =
        "services.relocation.clear_dimension";
    if( requested_dimension.empty() || requested_dimension.size() > 256 ||
        requested_dimension == "." || requested_dimension == ".." ||
        requested_dimension.find( '/' ) != std::string::npos ||
        requested_dimension.find( '\\' ) != std::string::npos ||
        requested_dimension.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a safe dimension id path component" );
    }
    const dimension_id dimension( requested_dimension );
    sol::state_view state( lua );
    if( !dimension.is_valid() ) {
        return make_game_error_result( state, {
            "invalid_dimension",
            "services.relocation.clear_dimension requires a valid dimension id"
        } );
    }
    if( world == nullptr || world->sim_ops() == nullptr ) {
        return make_game_error_result( state, {
            "world_unavailable",
            "services.relocation.clear_dimension requires an active world"
        } );
    }
    if( dimension.str() == world->sim_ops()->dimension_prefix_str() ) {
        return make_game_error_result( state, {
            "active_dimension",
            "The active dimension cannot be cleared"
        } );
    }

    const cata_path path =
        PATH_INFO::dimensions_save_path( world ) / requested_dimension;
    const std::filesystem::path native = path.get_unrelative_path();
    std::error_code error;
    const bool existed = std::filesystem::is_directory( native, error );
    if( error ) {
        return make_game_error_result( state, {
            "filesystem_error", error.message()
        } );
    }
    std::uintmax_t removed = 0;
    if( existed ) {
        world->sim_ops()->ensure_dimension_rollback_snapshot();
        removed = std::filesystem::remove_all( native, error );
        if( error ) {
            return make_game_error_result( state, {
                "filesystem_error", error.message()
            } );
        }
    }
    sol::table value = state.create_table();
    value["dimension"] = requested_dimension;
    value["existed"] = existed;
    value["cleared"] = existed && removed > 0;
    value["removed_entries"] = removed;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static sol::table relocate_local(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &requested_position )
{
    constexpr std::string_view api_name =
        "services.relocation.local_at";
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms destination = require_loaded_position(
                                            here, requested_position, api_name );
    Character &player = ( here.world() != nullptr ? here.world()->u() : world->u() );
    sol::state_view state( lua );
    if( destination == player.pos_bub( here ) ) {
        return relocation_snapshot( state, world, false );
    }
    if( world != nullptr && world->multiplayer_session() != nullptr &&
        cata_mp::is_mp_mode( *world->multiplayer_session() ) ) {
        return make_game_error_result(
        state, {
            "multiplayer",
            "Lua player relocation is unavailable in multiplayer"
        } );
    }
    if( player.body_state().in_vehicle || player.is_mounted() ||
        player.is_hauling() ) {
        return make_game_error_result(
        state, {
            "unsafe_state",
            "The avatar cannot be relocated while mounted, "
            "in a vehicle, or hauling"
        } );
    }
    if( !here.passable( destination ) ) {
        return make_game_error_result(
        state, {
            "blocked", "The relocation destination is impassable"
        } );
    }
    const ccb::protocol::world_coord dest_wc{
        destination.x(), destination.y(), destination.z() };
    if( world->sim_ops() != nullptr && world->sim_ops()->is_dangerous_tile( dest_wc ) ) {
        return make_game_error_result(
        state, {
            "dangerous",
            "The relocation destination is currently dangerous"
        } );
    }
    Creature *occupant =
        ( *world->creatures() ).creature_at<Creature>(
            destination, true );
    if( occupant != nullptr ) {
        return make_game_error_result(
        state, {
            "occupied",
            "The relocation destination contains another creature"
        } );
    }
    if( world->sim_ops() == nullptr ) {
        return make_game_error_result(
        state, {
            "unavailable",
            "No active world simulation ops are available"
        } );
    }
    world->sim_ops()->place_player( dest_wc, true );
    return relocation_snapshot( state, world, true );
}

void register_relocation_world_services(
    sol::table &relocation,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_write,
    const std::function<void()> &require_dangerous_relocation,
    const std::function<bool()> &has_active_callback,
    const std::function<bool()> &has_avatar_death_callback )
{
    const auto authorize_relocation = [
                                          require_dangerous_relocation,
                                          has_active_callback
    ]( const std::string_view api_name ) {
        require_dangerous_relocation();
        require_active_callback(
            has_active_callback, api_name );
    };
    relocation.set_function(
        "local_at",
        [authorize_relocation, current_runtime_generation](
            sol::this_state lua,
    const script_tripoint_coord & position ) {
        authorize_relocation(
            "services.relocation.local_at" );
        return relocate_local(
                   lua, current_runtime_generation().world_runtime(), position );
    } );
    relocation.set_function(
        "travel_to_omt",
        [authorize_relocation, current_runtime_generation,
                               current_world_generation, require_write](
            sol::this_state lua, const game_handle & handle,
            const overmap_tile_token & target,
    const sol::optional<sol::table> &options ) {
        require_write();
        authorize_relocation(
            "services.relocation.travel_to_omt" );
        return travel_avatar_to_omt(
                   lua, handle, target, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    relocation.set_function(
        "item_at",
        [authorize_relocation, current_runtime_generation,
                               current_world_generation, require_write](
            sol::this_state lua, const game_handle & handle,
    const script_tripoint_coord & position ) {
        require_write();
        authorize_relocation(
            "services.relocation.item_at" );
        return relocate_item(
                   lua, handle, position,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    relocation.set_function(
        "teleport_item",
        [authorize_relocation, current_runtime_generation,
                               current_world_generation, require_write](
            sol::this_state lua, const game_handle & handle,
    const script_tripoint_coord & position ) {
        require_write();
        authorize_relocation(
            "services.relocation.teleport_item" );
        return relocate_item(
                   lua, handle, position,
                   current_runtime_generation(),
                   current_world_generation(), true );
    } );
    relocation.set_function(
        "travel_to_dimension",
        [authorize_relocation, current_runtime_generation, require_write](
            sol::this_state lua, const std::string & dimension,
    const sol::optional<sol::table> &options ) {
        require_write();
        authorize_relocation(
            "services.relocation.travel_to_dimension" );
        return travel_to_dimension(
                   lua, current_runtime_generation().world_runtime(), dimension, options );
    } );
    relocation.set_function(
        "clear_dimension",
        [authorize_relocation, current_runtime_generation, require_write](
    sol::this_state lua, const std::string & dimension ) {
        require_write();
        authorize_relocation(
            "services.relocation.clear_dimension" );
        return clear_saved_dimension(
                   lua, current_runtime_generation().world_runtime(), dimension );
    } );
    relocation.set_function(
        "teleport_deceased_avatar",
        [authorize_relocation, current_runtime_generation, require_write, has_avatar_death_callback](
    const script_tripoint_coord & position, const sol::optional<sol::table> &requested ) {
        constexpr std::string_view api_name = "services.relocation.teleport_deceased_avatar";
        require_write();
        authorize_relocation( api_name );
        ccb::sim::WorldRuntime *const world = current_runtime_generation().world_runtime();
        if( world == nullptr ) {
            throw std::runtime_error( std::string( api_name ) + " requires an active game" );
        }
        Character &player = world->u();
        if( !has_avatar_death_callback() || !player.is_dead_state() ) {
            throw std::runtime_error( "services.relocation.teleport_deceased_avatar requires avatar_death" );
        }
        const character_teleport_options options = read_character_teleport_options( requested, api_name );
        return perform_creature_teleport( world, player, require_absolute_ms( position, api_name ),
                                          options, api_name ).accepted;
    } );
}

} // namespace cata::lua_platform::world_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
