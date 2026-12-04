#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_assert.h"
#include "character.h"
#include "character_action_guard.h"
#include "city.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "enum_conversions.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "lua_platform_content.h"
#include "lua_platform_runtime_internal.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapgen_functions.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mission.h"
#include "npc.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "talker.h"
#include "translations.h"
#include "type_id.h"

static tripoint_abs_omt reveal_destination( const std::string &type, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const tripoint_abs_omt your_pos = who.pos_abs_omt();
    const tripoint_abs_omt center_pos =
        omb.find_random( your_pos, type, ccb::sim::random::range( who.world(),  40, 80 ), false );

    if( !center_pos.is_invalid() ) {
        omb.reveal( center_pos, 2 );
        return center_pos;
    }

    return tripoint_abs_omt::invalid;
}

static void reveal_route( mission *miss, const tripoint_abs_omt &destination, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr =
        who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
    const npc *p = wr != nullptr && wr->creatures() != nullptr && miss != nullptr ?
                   wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
    if( p == nullptr ) {
        debugmsg( "couldn't find an NPC!" );
        return;
    }

    const tripoint_abs_omt source = who.pos_abs_omt();
    cata_assert( wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();

    const tripoint_abs_omt source_road = omb.find_closest( source, "road", 3, false );
    const tripoint_abs_omt dest_road = omb.find_closest( destination, "road", 3, false );

    if( omb.reveal_route( source_road, dest_road ) ) {
        who.add_msg_if_player( _( "%s also marks the road that leads to it…" ), p->get_name() );
    }
}

static void reveal_target( mission *miss, const std::string &omter_id, const Character &who )
{
    const ccb::sim::WorldRuntime *const wr =
        who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
    const npc *p = wr != nullptr && wr->creatures() != nullptr && miss != nullptr ?
                   wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
    if( p == nullptr ) {
        debugmsg( "couldn't find an NPC!" );
        return;
    }

    const tripoint_abs_omt destination = reveal_destination( omter_id, who );
    if( !destination.is_invalid() ) {
        cata_assert( wr->overmaps() != nullptr );
        overmapbuffer &omb = *wr->overmaps();
        const oter_id oter = omb.ter( destination );
        who.add_msg_if_player( _( "%s has marked the only %s known to them on your map." ), p->get_name(),
                               oter->get_name( om_vision_level::full ) );
        miss->set_target( destination );
        if( ccb::sim::random::chance( who.world(),  3 ) ) {
            reveal_route( miss, destination, who );
        }
    }
}

static void reveal_any_target( mission *miss, const std::vector<std::string> &omter_ids,
                               const Character &who )
{
    reveal_target( miss, random_entry( who.world(),  omter_ids ), who );
}

bool mission_util::reveal_road( const tripoint_abs_omt &source, const tripoint_abs_omt &dest,
                                overmapbuffer &omb )
{
    const tripoint_abs_omt source_road = omb.find_closest( source, "road", 3, false );
    const tripoint_abs_omt dest_road = omb.find_closest( dest, "road", 3, false );
    return omb.reveal_route( source_road, dest_road );
}

/**
 * Reveal the cloest overmap terrain of a type and return the its location
 */
tripoint_abs_omt mission_util::reveal_om_ter( tripoint_abs_omt origin, const std::string &omter,
        int reveal_rad,
        bool must_see, int target_z )
{
    // WAVE2-CROSS-SHARD
    overmapbuffer &omb = *g->runtime().overmaps();
    // Missions are normally on z-level 0, but allow an optional argument.
    origin.z() = target_z;
    const tripoint_abs_omt place = omb.find_closest( origin, omter, 0, must_see );
    if( !place.is_invalid() && reveal_rad >= 0 ) {
        omb.reveal( place, reveal_rad );
    }
    return place;
}

/**
 * Given a (valid!) city reference, select a random house within the city borders.
 * @return global overmap terrain coordinates of the house.
 */
static tripoint_abs_omt random_house_in_city( const city_reference &cref, overmapbuffer &omb )
{
    const tripoint_abs_omt city_center_omt =
        project_to<coords::omt>( cref.abs_sm_pos );
    std::vector<tripoint_abs_omt> valid;
    for( const tripoint_abs_omt &p : points_in_radius( city_center_omt, cref.city->size ) ) {
        if( omb.check_ot( "house", ot_match_type::prefix, p ) ) {
            valid.push_back( p );
        }
    }
    return random_entry( omb.world(),  valid,
                         city_center_omt ); // center of the city is a good fallback
}

tripoint_abs_omt mission_util::random_house_in_closest_city()
{
    // WAVE2-CROSS-SHARD
    return random_house_in_closest_city( g->runtime().player() );
}

tripoint_abs_omt mission_util::random_house_in_closest_city( const Character &player_character )
{
    const tripoint_abs_sm center = player_character.pos_abs_sm();
    const ccb::sim::WorldRuntime *const wr = player_character.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const city_reference cref = omb.closest_city( center );
    if( !cref ) {
        debugmsg( "could not find closest city" );
        return player_character.pos_abs_omt();
    }
    return random_house_in_city( cref, omb );
}

static std::optional<tripoint_abs_omt> find_or_create_om_terrain(
    const tripoint_abs_omt &origin_pos, const mission_target_params &params, dialogue &d )
{
    tripoint_abs_omt target_pos = tripoint_abs_omt::invalid;

    if( params.target_var.has_value() ) {
        return project_to<coords::omt>( read_var_value( *params.target_var, d ).tripoint() );
    }

    omt_find_params find_params;
    std::vector<std::pair<std::string, ot_match_type>> temp_types;
    std::pair<std::string, ot_match_type> temp_pair;
    temp_pair.first = params.overmap_terrain.evaluate( d );
    temp_pair.second = params.overmap_terrain_match_type;
    temp_types.push_back( temp_pair );
    find_params.types = temp_types;
    find_params.search_range = params.search_range.evaluate( d );
    find_params.min_distance = params.min_distance.evaluate( d );
    find_params.must_see = params.must_see;
    find_params.cant_see = params.cant_see;
    find_params.existing_only = true;

    const ccb::sim::WorldRuntime *const wr = d.world() != nullptr ? d.world() :
        ( params.mission_pointer != nullptr && params.mission_pointer->world() != nullptr ?
          params.mission_pointer->world() :
          ( params.guy != nullptr ? params.guy->world() : nullptr ) );
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    if( params.overmap_special.has_value() ) {
        const overmap_special_id special_id = static_cast<overmap_special_id>(
                ( *params.overmap_special ).evaluate( d ) );
        find_params.om_special = special_id;

        if( omb.contains_unique_special( special_id ) ) {
            target_pos = omb.find_existing_globally_unique( origin_pos, find_params );
            if( target_pos.is_invalid() ) {
                debugmsg( "Couldn't find placed overmap special %s???", special_id.str() );
                return std::nullopt;
            }
            return target_pos;
        }
    }
    auto get_target_position = [&]() {
        // Either find a random or closest match, based on the criteria.
        if( params.random ) {
            target_pos = omb.find_random( origin_pos, find_params );
        } else {
            target_pos = omb.find_closest( origin_pos, find_params );
        }

        // If we didn't find a match, and we're allowed to create new terrain, and the player didn't
        // have to see the location beforehand, then we can attempt to create the new terrain.
        if( target_pos.is_invalid() && params.create_if_necessary &&
            !params.must_see ) {
            // If this terrain is part of an overmap special...
            if( params.overmap_special ) {
                // ...then attempt to place the whole special.
                const bool placed = omb.place_special( static_cast<overmap_special_id >(
                        ( *params.overmap_special ).evaluate( d ) ), origin_pos,
                                                       params.search_range.evaluate( d ) );
                // If we succeeded in placing the special, then try and find the particular location
                // we're interested in.
                if( placed ) {
                    find_params.must_see = false;
                    target_pos = omb.find_closest( origin_pos, find_params );
                }
            } else if( params.replaceable_overmap_terrain ) {
                // This terrain wasn't part of an overmap special, but we do have a replacement
                // terrain specified. Find a random location of that replacement type.
                find_params.must_see = false;
                find_params.types.front().first = ( *params.replaceable_overmap_terrain ).evaluate( d );
                target_pos = omb.find_random( origin_pos, find_params );

                // We didn't find it, so allow this search to create new overmaps and try again.
                find_params.existing_only = true;
                if( target_pos.is_invalid() ) {
                    target_pos = omb.find_random( origin_pos, find_params );
                }

                // We found a match, so set this position (which was our replacement terrain)
                // to our desired mission terrain.
                if( !target_pos.is_invalid() ) {
                    omb.ter_set( target_pos, oter_id( params.overmap_terrain.evaluate( d ) ) );
                }
            }
        }
    };

    // First try to get the position where we only allow existing overmaps.
    get_target_position();

    if( target_pos.is_invalid() ) {
        // If it's invalid, then that means we couldn't find it or create it (if allowed) on
        // our current overmap. We'll now go ahead and try again but allow it to create new overmaps.
        find_params.existing_only = false;
        get_target_position();
    }

    // If we got here and this is still invalid, it means that we couldn't find it nor create it
    // on any overmap (new or existing) within the allowed search range.
    if( target_pos.is_invalid() ) {
        debugmsg( "Unable to find and assign mission target %s within %d tiles.",
                  params.overmap_terrain.evaluate( d ), find_params.search_range );
        return std::nullopt;
    }
    return target_pos;
}

static tripoint_abs_omt get_mission_om_origin( const mission_target_params &params, dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = d.has_actor( false ) ? d.const_actor( false )->pos_abs_omt() :
                                  tripoint_abs_omt::invalid;
    if( !params.origin_u ) {
        npc *guy = nullptr;

        if( params.guy ) {
            guy = params.guy;
        } else if( params.mission_pointer ) {
            const ccb::sim::WorldRuntime *const wr =
                params.mission_pointer->world() != nullptr ? params.mission_pointer->world() : d.world();
            guy = wr != nullptr && wr->creatures() != nullptr ?
                  wr->creatures()->find_npc( params.mission_pointer->get_npc_id() ) : nullptr;
        }
        if( guy ) {
            origin_pos = guy->pos_abs_omt();
        }
    }
    if( params.z ) {
        origin_pos.z() = ( *params.z ).evaluate( d );
    }
    return origin_pos;
}

std::optional<tripoint_abs_omt> mission_util::assign_mission_target(
    const mission_target_params &params, dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = get_mission_om_origin( params, d );
    if( origin_pos.is_invalid() && !params.target_var ) {
        return std::nullopt;
    }

    std::optional<tripoint_abs_omt> target_pos = find_or_create_om_terrain( origin_pos, params, d );
    if( target_pos ) {
        if( params.offset ) {
            *target_pos += *params.offset;
        }

        // If we specified a reveal radius, then go ahead and reveal around our found position.
        if( params.reveal_radius ) {
            const ccb::sim::WorldRuntime *const wr = d.world() != nullptr ? d.world() :
                ( params.mission_pointer != nullptr && params.mission_pointer->world() != nullptr ?
                  params.mission_pointer->world() :
                  ( params.guy != nullptr ? params.guy->world() : nullptr ) );
            if( wr != nullptr && wr->overmaps() != nullptr ) {
                wr->overmaps()->reveal( *target_pos, ( *params.reveal_radius ).evaluate( d ) );
            }
        }

        // Set the mission target to our found position.
        params.mission_pointer->set_target( *target_pos );
    }

    return target_pos;
}

tripoint_abs_omt mission_util::get_om_terrain_pos( const mission_target_params &params,
        dialogue &d )
{
    // use the player or NPC's current position, adjust for the z value if any
    tripoint_abs_omt origin_pos = get_mission_om_origin( params, d );
    if( origin_pos.is_invalid() && !params.target_var ) {
        return origin_pos;
    }
    tripoint_abs_omt target_pos = origin_pos;
    if( !params.overmap_terrain.evaluate( d ).empty() ) {
        std::optional<tripoint_abs_omt> temp_pos = find_or_create_om_terrain( origin_pos, params, d );
        if( temp_pos ) {
            target_pos = *temp_pos;
        }
    }

    if( params.offset ) {
        target_pos += *params.offset;
    }

    // If we specified a reveal radius, then go ahead and reveal around our found position.
    if( params.reveal_radius ) {
        const ccb::sim::WorldRuntime *const wr = d.world() != nullptr ? d.world() :
            ( params.mission_pointer != nullptr && params.mission_pointer->world() != nullptr ?
              params.mission_pointer->world() :
              ( params.guy != nullptr ? params.guy->world() : nullptr ) );
        if( wr != nullptr && wr->overmaps() != nullptr ) {
            wr->overmaps()->reveal( target_pos, ( *params.reveal_radius ).evaluate( d ) );
        }
    }

    return target_pos;
}

/**
 * Set target of mission to closest overmap terrain of that type,
 * reveal the area around it (uses reveal with reveal_rad),
 * and returns the mission target.
*/
tripoint_abs_omt mission_util::target_om_ter(
    tripoint_abs_omt origin, const std::string &omter, int reveal_rad, mission *miss, bool must_see,
    int target_z )
{
    const ccb::sim::WorldRuntime *const wr = miss != nullptr ? miss->world() : nullptr;
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    origin.z() = target_z;
    const tripoint_abs_omt place = omb.find_closest( origin, omter, 0, must_see );
    if( !place.is_invalid() && reveal_rad >= 0 ) {
        omb.reveal( place, reveal_rad );
    }
    miss->set_target( place );
    return place;
}

tripoint_abs_omt mission_util::target_om_ter_random( const std::string &omter, int reveal_rad,
        mission *miss, bool must_see, int range, tripoint_abs_omt loc )
{
    const ccb::sim::WorldRuntime *const wr = miss != nullptr ? miss->world() : nullptr;
    cata_assert( wr != nullptr && wr->primary_character() != nullptr && wr->overmaps() != nullptr );
    Character &player_character = wr->player();
    if( loc.is_invalid() ) {
        loc = player_character.pos_abs_omt();
    }

    overmapbuffer &omb = *wr->overmaps();
    auto places = omb.find_all( loc, omter, range, must_see );
    if( places.empty() ) {
        return player_character.pos_abs_omt();
    }
    const overmap *loc_om = omb.get_existing_om_global( loc ).om;
    cata_assert( loc_om );

    std::vector<tripoint_abs_omt> places_om;
    for( auto &i : places ) {
        if( loc_om == omb.get_existing_om_global( i ).om ) {
            places_om.push_back( i );
        }
    }

    const tripoint_abs_omt place = random_entry( player_character.world(),  places_om );
    if( reveal_rad >= 0 ) {
        omb.reveal( place, reveal_rad );
    }
    miss->set_target( place );
    return place;
}

mission_target_params mission_util::parse_mission_om_target( const JsonObject &jo )
{
    mission_target_params p;
    optional( jo, false, "om_terrain", p.overmap_terrain );
    if( jo.has_member( "om_terrain_match_type" ) ) {
        p.overmap_terrain_match_type = jo.get_enum_value<ot_match_type>( "om_terrain_match_type" );
    }
    if( jo.get_bool( "origin_npc", false ) ) {
        p.origin_u = false;
    }
    optional( jo, false, "om_terrain_replace", p.replaceable_overmap_terrain );
    optional( jo, false, "om_special", p.overmap_special );
    optional( jo, false, "reveal_radius", p.reveal_radius );
    if( jo.has_member( "must_see" ) ) {
        p.must_see = jo.get_bool( "must_see" );
    }
    if( jo.has_member( "cant_see" ) ) {
        p.cant_see = jo.get_bool( "cant_see" );
    }
    if( jo.has_member( "exclude_seen" ) ) {
        p.random = jo.get_bool( "exclude" );
    }
    if( jo.has_member( "random" ) ) {
        p.random = jo.get_bool( "random" );
    }
    if( !p.random && jo.has_member( "search_range" ) ) {
        jo.throw_error_at( "search_range",
                           "There's no reason to change max search range if your search isn't random." );
    }
    optional( jo, false, "search_range", p.search_range, OMAPX * 3 );
    optional( jo, false, "min_distance", p.min_distance );

    if( jo.has_member( "offset_x" ) || jo.has_member( "offset_y" ) || jo.has_member( "offset_z" ) ) {
        tripoint_rel_omt offset;
        if( jo.has_member( "offset_x" ) ) {
            offset.x() = jo.get_int( "offset_x" );
        }
        if( jo.has_member( "offset_y" ) ) {
            offset.y() = jo.get_int( "offset_y" );
        }
        if( jo.has_member( "offset_z" ) ) {
            offset.z() = jo.get_int( "offset_z" );
        }
        p.offset = offset;
    }
    optional( jo, false, "z", p.z );
    optional( jo, false, "var", p.target_var );
    return p;
}

void mission_util::set_reveal( const std::string &terrain,
                               std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    auto mission_func = [ terrain ]( mission * miss, Character & who ) {
        reveal_target( miss, terrain, who );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

void mission_util::set_reveal_any( const JsonArray &ja,
                                   std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    std::vector<std::string> terrains;
    for( const std::string terrain : ja ) {
        terrains.push_back( terrain );
    }
    auto mission_func = [ terrains = std::move( terrains ) ]( mission * miss, Character & who ) {
        reveal_any_target( miss, terrains, who );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

void mission_util::set_assign_om_target( const JsonObject &jo,
        std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    mission_target_params p = parse_mission_om_target( jo );
    auto mission_func = [p = std::move( p )]( mission * miss, Character & who ) mutable {
        p.mission_pointer = miss;
        dialogue d( talker::create( who ), nullptr );
        assign_mission_target( p, d );
    };
    funcs.emplace_back( std::move( mission_func ) );
}

bool mission_util::set_update_mapgen( const JsonObject &jo,
                                      std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    bool defer = false;
    mapgen_update_func update_map = add_mapgen_update_func( jo, defer );
    if( defer ) {
        jo.allow_omitted_members();
        return false;
    }

    if( jo.has_member( "om_terrain" ) ) {
        const std::string om_terrain = jo.get_string( "om_terrain" );
        auto mission_func = [update_map = std::move( update_map ), om_terrain]( mission * miss,
        Character & who ) {
            const ccb::sim::WorldRuntime *const wr =
                who.world() != nullptr ? who.world() : ( miss != nullptr ? miss->world() : nullptr );
            cata_assert( wr != nullptr && wr->overmaps() != nullptr );
            overmapbuffer &omb = *wr->overmaps();
            tripoint_abs_omt origin = miss->has_target() ? miss->get_target() : who.pos_abs_omt();
            origin.z() = 0;
            const tripoint_abs_omt update_pos3 = omb.find_closest( origin, om_terrain, 0, false );
            if( !update_pos3.is_invalid() ) {
                omb.reveal( update_pos3, 1 );
            }
            update_map( update_pos3, miss );
        };
        funcs.emplace_back( std::move( mission_func ) );
    } else {
        auto mission_func = [update_map = std::move( update_map )]( mission * miss, Character & ) {
            tripoint_abs_omt update_pos3 = miss->get_target();
            update_map( update_pos3, miss );
        };
        funcs.emplace_back( std::move( mission_func ) );
    }
    return true;
}

bool mission_util::load_funcs( const JsonObject &jo,
                               std::vector<std::function<void( mission *, Character & )>> &funcs )
{
    if( jo.has_string( "reveal_om_ter" ) ) {
        const std::string target_terrain = jo.get_string( "reveal_om_ter" );
        set_reveal( target_terrain, funcs );
    } else if( jo.has_member( "reveal_om_ter" ) ) {
        set_reveal_any( jo.get_array( "reveal_om_ter" ), funcs );
    } else if( jo.has_member( "assign_mission_target" ) ) {
        JsonObject mission_target = jo.get_object( "assign_mission_target" );
        set_assign_om_target( mission_target, funcs );
    }

    if( jo.has_object( "update_mapgen" ) ) {
        JsonObject update_mapgen = jo.get_object( "update_mapgen" );
        if( !set_update_mapgen( update_mapgen, funcs ) ) {
            return false;
        }
    } else {
        for( JsonObject update_mapgen : jo.get_array( "update_mapgen" ) ) {
            if( !set_update_mapgen( update_mapgen, funcs ) ) {
                return false;
            }
        }
    }

    return true;
}

// The factory can defer a Lua mission until a copy-from parent has loaded.
// Keep its native operations available until the factory finishes resolving them.
struct ordered_mission_phase {
    talk_effect_t actions;
    cata::lua_platform::detail::mission_phase_handlers handlers;
};
static std::vector<ordered_mission_phase> staged_mission_actions;

std::size_t cata::lua_platform::detail::stage_mission_actions( talk_effect_t actions,
        mission_phase_handlers handlers )
{
    staged_mission_actions.push_back( { std::move( actions ), std::move( handlers ) } );
    return staged_mission_actions.size() - 1;
}

void cata::lua_platform::detail::clear_staged_mission_actions()
{
    staged_mission_actions.clear();
}

bool mission_type::parse_funcs( const JsonObject &jo, std::string_view src,
                                [[maybe_unused]] std::string_view phase,
                                std::function<void( mission *, Character & )> &phase_func )
{
    std::vector<std::function<void( mission *, Character & )>> map_actions;
    if( !mission_util::load_funcs( jo, map_actions ) ) {
        return false;
    }
    std::vector<std::function<void( mission *, Character &, ::dialogue & )>> steps;
    const auto append_effect = [&]( talk_effect_fun_t effect ) {
        const auto &rewards = effect.get_likely_rewards();
        likely_rewards.insert( likely_rewards.end(), rewards.begin(), rewards.end() );
        steps.emplace_back( [effect = std::move( effect )]( mission *, Character &, ::dialogue & d ) {
            effect( d );
        } );
    };
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const auto append_handler = [&]( const std::string & handler ) {
        steps.emplace_back( [owner = std::string( src ), phase_name = std::string( phase ), handler](
        mission * miss, Character & who, ::dialogue & ) {
            cata::lua_platform::detail::invoke_mission_phase_handler(
                owner, miss->get_type().id.str(), phase_name, handler, miss, who );
        } );
    };
    const auto append_handlers = [&]( const char *field ) {
        if( const auto callback = jo.get_member_opt( field ) ) {
            if( callback->has_source_file() ) {
                callback->throw_error( "mission callback metadata is reserved for ordered Lua definitions" );
            }
            for( const std::string &handler : jo.get_as_string_array( field ) ) {
                append_handler( handler );
            }
        }
    };
    append_handlers( "//ccb_lua_mission_before_rewards" );
#endif
    talk_effect_t talk_effects;
    talk_effects.load_effect( jo, "effect", src );
    for( const talk_effect_fun_t &effect : talk_effects.effects ) {
        append_effect( effect );
    }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto actions = jo.get_member_opt( "//ccb_lua_mission_actions" ) ) {
        if( actions->has_source_file() ) {
            actions->throw_error( "mission action metadata is reserved for ordered Lua definitions" );
        }
        const ordered_mission_phase &staged = staged_mission_actions.at( actions->get_uint64() );
        auto effect = staged.actions.effects.begin();
        for( const auto &[index, handler] : staged.handlers ) {
            const auto before = staged.actions.effects.begin() + index;
            for( ; effect != before; ++effect ) {
                append_effect( *effect );
            }
            append_handler( handler );
        }
        for( ; effect != staged.actions.effects.end(); ++effect ) {
            append_effect( *effect );
        }
    }
    append_handlers( "//ccb_lua_mission_handler" );
#endif
    for( auto &map_action : map_actions ) {
        steps.emplace_back( [run = std::move( map_action )]( mission * miss, Character & who,
        ::dialogue & ) {
            run( miss, who );
        } );
    }
    phase_func = [steps = std::move( steps )]( mission * miss, Character & who ) {
        const int mission_id = miss->get_id();
        const std::size_t generation = miss->identity_generation();
        const character_id assigned_owner = miss->get_assigned_player_id();
        const bool was_active = miss->in_progress();
        const character_action_guard owner( who );
        const ccb::sim::WorldRuntime *const wr =
            ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
        npc *beta_npc = wr != nullptr && wr->creatures() != nullptr ?
                        wr->creatures()->find_npc( miss->get_npc_id() ) : nullptr;
        std::optional<character_action_guard> giver;
        if( beta_npc ) {
            // A giver's death is itself a native mission-failure trigger.
            // Retain that dead instance for the phase's beta dialogue without
            // suppressing the surviving owner's failure effects.
            giver.emplace( *beta_npc, beta_npc->is_dead() );
        }
        const auto live = [&]() {
            const ccb::sim::WorldRuntime *const rt =
                ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
            auto *const missions = rt != nullptr ? rt->missions() : nullptr;
            return owner && ( !giver || *giver ) && ( missions != nullptr &&
                    missions->find( mission_id, true ) == miss ) &&
                   miss->identity_generation() == generation && miss->get_assigned_player_id() == assigned_owner &&
                   miss->in_progress() == was_active;
        };
        ::dialogue d( talker::create( who ),
                      beta_npc == nullptr ? nullptr : talker::create( beta_npc ) );
        for( const auto &step : steps ) {
            if( !live() ) {
                return;
            }
            step( miss, who, d );
        }
    };
    return true;
}
