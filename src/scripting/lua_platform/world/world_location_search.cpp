#include "scripting/lua_platform/world/world_internal.h"
#include "domains/map/clzones.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/map/map_lazy_z.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_detail
{

static int read_location_integer(
    const sol::object &value, const std::string &key,
    const int minimum, const int maximum )
{
    constexpr std::string_view api_name =
        "services.world.find_location";
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + key +
            "' must be an integer" );
    }
    const lua_Integer number = value.as<lua_Integer>();
    if( number < minimum || number > maximum ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" + key +
            "' must be within " + std::to_string( minimum ) + ".." +
            std::to_string( maximum ) );
    }
    return static_cast<int>( number );
}

static bool read_location_bool(
    const sol::object &value, const std::string &key )
{
    if( !value.is<bool>() ) {
        throw std::invalid_argument(
            "services.world.find_location option '" + key +
            "' must be a boolean" );
    }
    return value.as<bool>();
}

static location_selector read_location_selector(
    const sol::optional<sol::table> &requested )
{
    location_selector result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.world.find_location selector keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "kind" && key != "id" ) {
            throw std::invalid_argument(
                "services.world.find_location received unknown selector '" +
                key + "'" );
        }
    }
    const sol::object kind_value = ( *requested )["kind"];
    if( !kind_value.is<std::string>() ) {
        throw std::invalid_argument(
            "services.world.find_location selector 'kind' must be a string" );
    }
    const std::string kind = kind_value.as<std::string>();
    std::string id_kind;
    if( kind == "terrain" ) {
        result.kind = location_selector_kind::terrain;
        id_kind = "terrain";
    } else if( kind == "furniture" ) {
        result.kind = location_selector_kind::furniture;
        id_kind = "furniture";
    } else if( kind == "field" ) {
        result.kind = location_selector_kind::field;
        id_kind = "field";
    } else if( kind == "trap" ) {
        result.kind = location_selector_kind::trap;
        id_kind = "trap";
    } else if( kind == "monster" ) {
        result.kind = location_selector_kind::monster;
        id_kind = "monster";
    } else if( kind == "species" ) {
        result.kind = location_selector_kind::species;
        id_kind = "species";
    } else if( kind == "npc" ) {
        result.kind = location_selector_kind::npc;
        id_kind = "npc_class";
    } else if( kind == "zone" ) {
        result.kind = location_selector_kind::zone;
        id_kind = "zone";
    } else {
        throw std::invalid_argument(
            "services.world.find_location selector 'kind' must be terrain, furniture, field, trap, monster, species, npc, or zone" );
    }
    const sol::object id_value = ( *requested )["id"];
    if( id_value.valid() && id_value.get_type() != sol::type::nil ) {
        if( !id_value.is<script_game_id>() ) {
            throw std::invalid_argument(
                "services.world.find_location selector 'id' must be a GameId" );
        }
        const script_game_id &id = id_value.as<script_game_id>();
        require_id_kind(
            id, id_kind,
            "services.world.find_location selector 'id'" );
        result.id = id;
    }
    return result;
}

static location_search_options read_location_search_options(
    const sol::optional<sol::table> &requested )
{
    location_search_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.world.find_location option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        const sol::object value = entry.second;
        if( key == "min_radius" ) {
            result.min_radius = read_location_integer(
                                    value, key, 0,
                                    maximum_location_search_radius );
        } else if( key == "max_radius" ) {
            result.max_radius = read_location_integer(
                                    value, key, 0,
                                    maximum_location_search_radius );
        } else if( key == "target_min_radius" ) {
            result.target_min_radius = read_location_integer(
                                           value, key, 0,
                                           maximum_location_search_radius );
        } else if( key == "target_max_radius" ) {
            result.target_max_radius = read_location_integer(
                                           value, key, 0,
                                           maximum_location_search_radius );
        } else if( key == "distance_origin" ) {
            if( !value.is<script_tripoint_coord>() ) {
                throw std::invalid_argument(
                    "services.world.find_location distance_origin must be an absolute map-square Tripoint" );
            }
            result.distance_origin = require_absolute_ms(
                                         value.as<script_tripoint_coord>(),
                                         "services.world.find_location distance_origin" );
        } else if( key == "random_attempts" ) {
            result.random_attempts = read_location_integer(
                                         value, key, 1,
                                         maximum_location_random_attempts );
        } else if( key == "x_adjust" ) {
            result.adjustment.x = read_location_integer(
                                      value, key,
                                      -maximum_location_adjustment,
                                      maximum_location_adjustment );
        } else if( key == "y_adjust" ) {
            result.adjustment.y = read_location_integer(
                                      value, key,
                                      -maximum_location_adjustment,
                                      maximum_location_adjustment );
        } else if( key == "z_adjust" ) {
            result.adjustment.z = read_location_integer(
                                      value, key, -OVERMAP_DEPTH,
                                      OVERMAP_HEIGHT );
        } else if( key == "z_override" ) {
            result.z_override = read_location_bool( value, key );
        } else if( key == "outdoor_only" ) {
            result.outdoor_only = read_location_bool( value, key );
        } else if( key == "passable_only" ) {
            result.passable_only = read_location_bool( value, key );
        } else if( key == "allow_unloaded_candidates" ) {
            result.allow_unloaded_candidates = read_location_bool( value, key );
        } else {
            throw std::invalid_argument(
                "services.world.find_location received unknown option '" +
                key + "'" );
        }
    }
    if( result.min_radius > result.max_radius ) {
        throw std::invalid_argument(
            "services.world.find_location min_radius cannot exceed max_radius" );
    }
    if( result.target_min_radius > result.target_max_radius ) {
        throw std::invalid_argument(
            "services.world.find_location target_min_radius cannot exceed target_max_radius" );
    }
    return result;
}

static std::string location_selector_name(
    const location_selector_kind kind )
{
    switch( kind ) {
        case location_selector_kind::terrain:
            return "terrain";
        case location_selector_kind::furniture:
            return "furniture";
        case location_selector_kind::field:
            return "field";
        case location_selector_kind::trap:
            return "trap";
        case location_selector_kind::monster:
            return "monster";
        case location_selector_kind::species:
            return "species";
        case location_selector_kind::npc:
            return "npc";
        case location_selector_kind::zone:
            return "zone";
        case location_selector_kind::none:
            break;
    }
    return "none";
}

static bool location_matches_selector(
    ccb::sim::WorldRuntime *world,
    map &here, const tripoint_bub_ms &position,
    const location_selector &selector,
    const std::vector<shared_ptr_fast<npc>> &nearby_npcs )
{
    const tripoint_abs_ms absolute = here.get_abs( position );
    const std::optional<std::string> requested =
        selector.id ?
        std::optional<std::string>( selector.id->value() ) :
        std::nullopt;
    switch( selector.kind ) {
        case location_selector_kind::terrain:
            return !requested ||
                   here.ter( position ).id().str() == *requested;
        case location_selector_kind::furniture: {
            const furn_str_id id = here.furn( position ).id();
            return requested ? id.str() == *requested : !id.is_null();
        }
        case location_selector_kind::field: {
            field &fields = here.field_at( position );
            return requested ?
                   fields.find_field( field_type_id( *requested ) ) != nullptr :
                   fields.field_count() > 0;
        }
        case location_selector_kind::trap: {
            const trap &entry = here.tr_at( position );
            return requested ? entry.id.str() == *requested : !entry.is_null();
        }
        case location_selector_kind::monster: {
            const monster *entry =
                ( *world->creatures() ).creature_at<monster>( absolute, true );
            return entry != nullptr &&
                   ( !requested || entry->type->id.str() == *requested );
        }
        case location_selector_kind::species: {
            const monster *entry =
                ( *world->creatures() ).creature_at<monster>( absolute, true );
            return entry != nullptr &&
                   ( !requested || entry->in_species( species_id( *requested ) ) );
        }
        case location_selector_kind::npc:
            return std::any_of(
                       nearby_npcs.begin(), nearby_npcs.end(),
            [&]( const shared_ptr_fast<npc> &entry ) {
                return entry && entry->pos_abs() == absolute &&
                       ( !requested || entry->myclass.str() == *requested );
            } );
        case location_selector_kind::zone: {
            const zone_manager &zones = ( *world->zones() );
            return requested ?
                   zones.get_zone_at(
                       absolute, zone_type_id( *requested ) ) != nullptr :
                   zones.get_zone_at( absolute, false ) != nullptr;
        }
        case location_selector_kind::none:
            return true;
    }
    return false;
}

static std::optional<tripoint_abs_ms> find_selector_anchor(
    ccb::sim::WorldRuntime *world,
    map &here,
    const tripoint_abs_ms &origin,
    const tripoint_bub_ms &local_origin,
    const location_selector &selector,
    const location_search_options &options )
{
    if( selector.kind == location_selector_kind::none ) {
        return origin;
    }
    std::vector<shared_ptr_fast<npc>> nearby_npcs;
    if( selector.kind == location_selector_kind::npc ) {
        overmapbuffer *const omb = ( here.world() && here.world()->overmaps() )
                                   ? here.world()->overmaps()
                                   : ( world ? world->overmaps() : nullptr );
        if( omb != nullptr ) {
            const int submap_radius = std::max(
                                          1,
                                          options.target_max_radius / SEEX + 1 );
            nearby_npcs = omb->get_npcs_near(
                              project_to<coords::sm>( origin ),
                              submap_radius );
        }
    }
    for( const tripoint_bub_ms &position :
         here.points_in_radius(
             local_origin,
             static_cast<std::size_t>( options.target_max_radius ), 0 ) ) {
        const int distance = rl_dist( options.distance_origin.value_or( origin ),
                                      here.get_abs( position ) );
        if( distance <= options.target_min_radius ) {
            continue;
        }
        if( location_matches_selector( world, here, position, selector, nearby_npcs ) ) {
            return here.get_abs( position );
        }
    }
    return std::nullopt;
}

static std::optional<tripoint_abs_ms> select_random_location_around(
    map &here,
    const tripoint_abs_ms &anchor,
    const location_search_options &options )
{
    if( options.max_radius <= 0 ) {
        return anchor;
    }
    for( int attempt = 0; attempt < options.random_attempts; ++attempt ) {
        const tripoint_abs_ms candidate =
            anchor + tripoint_rel_ms(
                ccb::sim::random::range( here.world(),  -options.max_radius, options.max_radius ),
                ccb::sim::random::range( here.world(),  -options.max_radius, options.max_radius ), 0 );
        if( rl_dist( anchor, candidate ) < options.min_radius ||
            ( !options.allow_unloaded_candidates && !here.inbounds( candidate ) ) ) {
            continue;
        }
        const tripoint_bub_ms local = here.get_bub( candidate );
        if( options.outdoor_only && !here.is_outside( local ) ) {
            continue;
        }
        if( options.passable_only && !here.passable_through( local ) ) {
            continue;
        }
        return candidate;
    }
    return std::nullopt;
}

static void materialize_search_area(
    map &here, const tripoint_abs_ms &origin,
    const location_search_options &options )
{
    if( !here.inbounds_z( origin.z() ) ) {
        return;
    }
    const int search_ms = std::max( options.max_radius, options.target_max_radius );
    const int omt_radius = std::max( 0, ( search_ms + SEEX * 2 - 1 ) / ( SEEX * 2 ) );
    const tripoint_abs_omt origin_omt = project_to<coords::omt>( origin );
    const tripoint_abs_sm abs_sub = here.get_abs_sub();
    const int max_grid = here.getmapsize() - 1;
    const point_abs_omt min_omt =
        project_to<coords::omt>( tripoint_abs_sm( abs_sub.xy(), origin.z() ) ).xy();
    const point_abs_omt max_omt =
        project_to<coords::omt>(
            tripoint_abs_sm( abs_sub.xy() + point( max_grid, max_grid ), origin.z() ) ).xy();
    const int x0 = std::max( min_omt.x(), origin_omt.x() - omt_radius );
    const int x1 = std::min( max_omt.x(), origin_omt.x() + omt_radius );
    const int y0 = std::max( min_omt.y(), origin_omt.y() - omt_radius );
    const int y1 = std::min( max_omt.y(), origin_omt.y() + omt_radius );
    for( int ox = x0; ox <= x1; ++ox ) {
        for( int oy = y0; oy <= y1; ++oy ) {
            ccb::domains::maps::materialize_deferred_omt_z(
                here, tripoint_abs_omt( ox, oy, origin.z() ) );
        }
    }
}

sol::table find_world_location(
    sol::this_state lua,
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &requested_origin,
    const sol::optional<sol::table> &requested_selector,
    const sol::optional<sol::table> &requested_options )
{
    constexpr std::string_view api_name =
        "services.world.find_location";
    if( world == nullptr ) {
        throw std::runtime_error( std::string( api_name ) + " requires an active game" );
    }
    const tripoint_abs_ms origin = require_absolute_ms(
                                       requested_origin,
                                       std::string( api_name ) );
    const location_selector selector =
        read_location_selector( requested_selector );
    const location_search_options options =
        read_location_search_options( requested_options );

    map &active_map = world->current_map();
    map *selected_map = &active_map;
    std::unique_ptr<map> distant_map;
    const std::optional<tripoint_bub_ms> active_local_origin =
        map_bubble_position_if_representable( active_map, origin );
    const bool distant = !active_local_origin ||
                         !active_map.inbounds( *active_local_origin );
    if( distant ) {
        const tripoint_abs_sm detached_origin =
            project_to<coords::sm>( origin );
        const int factor = coords::map_squares_per( coords::scale::submap ) /
                           coords::map_squares_per( coords::scale::map_square );
        distant_map = std::make_unique<map>();
        distant_map->bind_world( active_map.world() ? active_map.world() : world );
        const int detached_map_max_offset =
            distant_map->getmapsize() * coords::map_squares_per( coords::scale::submap ) - 1;
        checked_scale_up_axis(
            detached_origin.x(), factor, detached_map_max_offset, api_name );
        checked_scale_up_axis(
            detached_origin.y(), factor, detached_map_max_offset, api_name );
        distant_map->load( detached_origin, false );
        selected_map = distant_map.get();
    }
    map &here = *selected_map;
    materialize_search_area( here, origin, options );
    const bool spawned_nonlocal_monsters =
        distant &&
        ( selector.kind == location_selector_kind::monster ||
          selector.kind == location_selector_kind::species );
    if( spawned_nonlocal_monsters ) {
        here.spawn_monsters( true, true );
    }
    on_out_of_scope cleanup_nonlocal_monsters( [world, spawned_nonlocal_monsters]() {
        if( spawned_nonlocal_monsters && world->sim_ops() != nullptr ) {
            world->sim_ops()->despawn_nonlocal_monsters();
        }
    } );
    sol::state_view state( lua );
    sol::table result = state.create_table();
    result["found"] = false;
    result["selector"] = location_selector_name( selector.kind );
    result["distant_map"] = distant;
    result["origin"] = script_tripoint_coord::from_native(
                           coords::origin::abs,
                           coords::scale::map_square,
                           origin.raw() );
    const std::optional<tripoint_bub_ms> local_origin =
        map_bubble_position_if_representable( here, origin );
    if( !local_origin || !here.inbounds( *local_origin ) ) {
        result["reason"] = "origin_not_loaded";
        result["position"] = sol::nil;
        return result;
    }

    const std::optional<tripoint_abs_ms> anchor =
        find_selector_anchor( world, here, origin, *local_origin, selector, options );
    if( !anchor ) {
        result["reason"] = "selector_not_found";
        result["position"] = sol::nil;
        return result;
    }

    const std::optional<tripoint_abs_ms> chosen =
        select_random_location_around( here, *anchor, options );
    if( !chosen ) {
        result["reason"] = "no_valid_random_position";
        result["position"] = sol::nil;
        return result;
    }

    tripoint_abs_ms selected = *chosen + tripoint_rel_ms(
                                   options.adjustment.x,
                                   options.adjustment.y, 0 );
    if( options.z_override ) {
        selected = tripoint_abs_ms(
                       selected.xy(), options.adjustment.z );
    } else {
        selected = selected + tripoint_rel_ms(
                       0, 0, options.adjustment.z );
    }
    if( selected.z() < -OVERMAP_DEPTH ||
        selected.z() > OVERMAP_HEIGHT ) {
        result["reason"] = "z_out_of_bounds";
        result["position"] = sol::nil;
        return result;
    }
    result["found"] = true;
    result["reason"] = sol::nil;
    result["anchor"] = script_tripoint_coord::from_native(
                           coords::origin::abs,
                           coords::scale::map_square,
                           anchor->raw() );
    result["position"] = script_tripoint_coord::from_native(
                             coords::origin::abs,
                             coords::scale::map_square,
                             selected.raw() );
    result["distance_from_origin"] =
        rl_dist( origin, selected );
    return result;
}

} // namespace cata::lua_platform::world_detail

#endif // CATA_ENABLE_LUA_PLATFORM
