#include "domains/systems/overmapbuffer.h"

#include "domains/systems/cata_path.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster_uid.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>

#include "domains/camp/basecamp.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_connection.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class ot_match_type : int;
#include "domains/systems/overmapbuffer_split_internal.h"

using ccb::internal::overmapbuffer_split::default_search_range;

bool overmapbuffer::check_ot_existing( const std::string &type, ot_match_type match_type,
                                       const tripoint_abs_omt &loc )
{
    const overmap_with_local_coords om_loc = get_existing_om_global( loc );
    if( !om_loc ) {
        return false;
    }
    return om_loc.om->check_ot( type, match_type, om_loc.local );
}

bool overmapbuffer::check_overmap_special_type_existing(
    const overmap_special_id &id, const tripoint_abs_omt &loc )
{
    const overmap_with_local_coords om_loc = get_existing_om_global( loc );
    if( !om_loc ) {
        return false;
    }
    return om_loc.om->check_overmap_special_type( id, om_loc.local );
}

std::optional<overmap_special_id> overmapbuffer::overmap_special_at(
    const tripoint_abs_omt &loc )
{
    const overmap_with_local_coords om_loc = get_om_global( loc );
    return om_loc.om->overmap_special_at( om_loc.local );
}

std::optional<mapgen_arguments> overmapbuffer::get_existing_omt_stack_arguments(
    const point_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->get_existing_omt_stack_arguments( p );
}

bool overmapbuffer::check_ot( const std::string &type, ot_match_type match_type,
                              const tripoint_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_om_global( p );
    return om_loc.om->check_ot( type, match_type, om_loc.local );
}

bool overmapbuffer::check_overmap_special_type( const overmap_special_id &id,
        const tripoint_abs_omt &loc )
{
    const overmap_with_local_coords om_loc = get_om_global( loc );
    return om_loc.om->check_overmap_special_type( id, om_loc.local );
}

void overmapbuffer::add_unique_special( const overmap_special_id &id )
{
    if( contains_unique_special( id ) ) {
        debugmsg( "Globally unique overmap special placed more than once: %s", id.str() );
    }
    global_state.placed_unique_specials.emplace( id );
}

void overmapbuffer::log_unique_special( const overmap_special_id &id )
{
    global_state.unique_special_count[id]++;
}

bool overmapbuffer::contains_unique_special( const overmap_special_id &id ) const
{
    return global_state.placed_unique_specials.find( id ) != global_state.placed_unique_specials.end();
}

static omt_find_params assign_params(
    const std::string &type, int const radius, bool must_be_seen,
    ot_match_type match_type, bool existing_overmaps_only,
    const std::optional<overmap_special_id> &om_special )
{
    omt_find_params params;
    std::vector<std::pair<std::string, ot_match_type>> temp_types;
    std::pair<std::string, ot_match_type> temp_pair;
    temp_pair.first = type;
    temp_pair.second = match_type;
    temp_types.push_back( temp_pair );
    params.types = temp_types;
    params.search_range = radius;
    params.must_see = must_be_seen;
    params.existing_only = existing_overmaps_only;
    params.om_special = om_special;
    return params;
}

bool overmapbuffer::is_findable_location( const tripoint_abs_omt &location,
        const omt_find_params &params )
{
    bool type_matches = false;
    if( params.existing_only ) {
        for( const std::pair<std::string, ot_match_type> &elem : params.types ) {
            type_matches = check_ot_existing( elem.first, elem.second, location );
            if( type_matches ) {
                break;
            }
        }
    } else {
        for( const std::pair<std::string, ot_match_type> &elem : params.types ) {
            type_matches = check_ot( elem.first, elem.second, location );
            if( type_matches ) {
                break;
            }
        }
    }
    if( !type_matches ) {
        return false;
    }

    if( params.must_see && seen( location ) == om_vision_level::unseen ) {
        return false;
    }
    if( params.cant_see && seen( location ) != om_vision_level::unseen ) {
        return false;
    }

    if( params.om_special ) {
        bool meets_om_special = false;
        if( params.existing_only ) {
            meets_om_special = check_overmap_special_type_existing( *params.om_special, location );
        } else {
            meets_om_special = check_overmap_special_type( *params.om_special, location );
        }
        if( !meets_om_special ) {
            return false;
        }
    }

    return true;
}

tripoint_abs_omt overmapbuffer::find_closest(
    const tripoint_abs_omt &origin, const std::string &type, int const radius, bool must_be_seen,
    ot_match_type match_type, bool existing_overmaps_only,
    const std::optional<overmap_special_id> &om_special )
{
    const omt_find_params params = assign_params( type, radius, must_be_seen, match_type,
        existing_overmaps_only, om_special );
    return find_closest( origin, params );
}

tripoint_abs_omt overmapbuffer::find_closest( const tripoint_abs_omt &origin,
        const omt_find_params &params )
{
    // Check the origin before searching adjacent tiles!
    if( params.min_distance == 0 && is_findable_location( origin, params ) ) {
        return origin;
    }

    // By default search overmaps within a radius of 4,
    // i.e. C = current overmap, X = overmaps searched:
    // XXXXXXXXX
    // XXXXXXXXX
    // XXXXXXXXX
    // XXXXXXXXX
    // XXXXCXXXX
    // XXXXXXXXX
    // XXXXXXXXX
    // XXXXXXXXX
    // XXXXXXXXX
    //
    // See overmap::place_specials for how we attempt to insure specials are placed within this
    // range.  The actual number is 5 because 1 covers the current overmap,
    // and each additional one expends the search to the next concentric circle of overmaps.
    const int min_dist = params.min_distance;
    const int max_dist = params.search_range ? params.search_range : default_search_range;

    std::vector<tripoint_abs_omt> result;
    int found_dist = std::numeric_limits<int>::max();

    // If we're looking for an existing special we can make use of the OM's map of points with specials rather
    // than searching the whole OM.
    if( params.om_special.has_value() ) {
        const int om_range = max_dist / OMAPX + 1; // +1 because we may be close to OM borders.
        const tripoint_abs_om center = coords::project_to<coords::om>( origin );
        const overmap_special_id special_id = params.om_special.value();

        for( int i = 0; i <= om_range; i++ ) {
            for( const point_abs_om &om : closest_points_first( center.xy(), i, i ) ) {
                if( has( om ) ) {
                    overmap &om_data = get( om );
                    point_abs_omt om_base = coords::project_to<coords::omt>( om );

                    for( auto &element : om_data.overmap_special_placements ) {
                        if( element.second == special_id ) {
                            const tripoint_abs_omt loc = om_base + element.first.raw();
                            if( is_findable_location( loc, params ) ) {
                                const int dist_xy = square_dist( origin.xy(), loc.xy() );

                                if( dist_xy >= min_dist && dist_xy < max_dist ) {
                                    result.push_back( loc );
                                }
                            }
                        }
                    }
                }
            }

            if( !result.empty() ) {
                tripoint_abs_omt result_pos = result.front();
                int found_dist = square_dist( origin.xy(), result_pos.xy() );

                for( const tripoint_abs_omt &loc : result ) {
                    const int dist_xy = square_dist( origin.xy(), loc.xy() );

                    if( dist_xy < found_dist ) {
                        result_pos = loc;
                        found_dist = dist_xy;
                    }
                }

                // Note that this logic is less fancy than the non special one below. Here we just
                // return the first position with the shortest distance found in the unsorted map,
                // rather than collecting all positions with an equal distance and randomly select
                // one. The assumption is that an unsorted map provides the random element, while
                // the logic below removes the search order bias that would occur otherwise.
                return result_pos;
            }
        }

        return tripoint_abs_omt::invalid;
    } else {

        for( const point_abs_omt &loc_xy : closest_points_first( origin.xy(), min_dist, max_dist ) ) {
            const int dist_xy = square_dist( origin.xy(), loc_xy );

            if( found_dist < dist_xy ) {
                break;
            }

            for( int z = params.min_z; z <= params.max_z; z++ ) {
                const tripoint_abs_omt loc( loc_xy, z );
                const int dist = square_dist( origin, loc );

                if( found_dist < dist ) {
                    continue;
                }

                if( is_findable_location( loc, params ) ) {
                    found_dist = dist;
                    result.push_back( loc );
                }
            }
        }

        return random_entry( world(),  result, tripoint_abs_omt::invalid );
    }
}

tripoint_abs_omt overmapbuffer::find_existing_globally_unique( const tripoint_abs_omt &origin,
        const omt_find_params &params )
{
    // Should only be called if the target is present in the set of placed globally unique specials.

    //TODO: Update the globally unique set to contain positions and add code here
    // to return that position and only fall through to the search code below if the position is
    // invalid (because the entry is converted from an earlier version where the position wasn't
    // recorded).
    const tripoint_abs_om center = coords::project_to<coords::om>( origin );

    // Very long range which will take forever if filled. Max is an arbitrary number.
    const overmap_special_id special_id = params.om_special.value();
    for( point_abs_om om : closest_points_first( center.xy(), 0, 100 ) ) {
        if( has( om ) ) {
            overmap &om_data = get( om );
            point_abs_omt om_base = coords::project_to<coords::omt>( om );

            for( auto &element : om_data.overmap_special_placements ) {
                if( element.second == special_id ) {
                    const tripoint_abs_omt loc = om_base + element.first.raw();
                    if( is_findable_location( loc, params ) ) {
                        return loc;
                    }
                }
            }
        }
    }

    return tripoint_abs_omt::invalid;
}

std::vector<tripoint_abs_omt> overmapbuffer::find_all( const tripoint_abs_omt &origin,
        const omt_find_params &params )
{
    std::vector<tripoint_abs_omt> result;
    // dist == 0 means search a whole overmap diameter.
    const int min_dist = params.min_distance;
    const int max_dist = params.search_range ? params.search_range : OMAPX;

    // If we're looking for an existing special we can make use of the OM's map of points with specials rather
    // than searching the whole OM.
    if( params.om_special.has_value() ) {
        const int om_min_range = min_dist / OMAPX;
        const int om_max_range = max_dist / OMAPX + 1; // +1 because we may be close to OM borders.
        const tripoint_abs_om center = coords::project_to<coords::om>( origin );
        const overmap_special_id special_id = params.om_special.value();

        for( const point_abs_om &om : closest_points_first( center.xy(), om_min_range, om_max_range ) ) {
            if( has( om ) ) {
                overmap &om_data = get( om );
                point_abs_omt om_base = coords::project_to<coords::omt>( om );

                for( auto &element : om_data.overmap_special_placements ) {
                    if( element.second == special_id ) {
                        const tripoint_abs_omt loc = om_base + element.first.raw();
                        if( is_findable_location( loc, params ) ) {
                            const int dist_xy = square_dist( origin.xy(), loc.xy() );

                            if( dist_xy >= min_dist && dist_xy < max_dist ) {
                                result.push_back( loc );
                            }
                        }
                    }
                }
            }
        }
    } else {
        for( const tripoint_abs_omt &loc : closest_points_first( origin, min_dist, max_dist ) ) {
            if( is_findable_location( loc, params ) ) {
                result.push_back( loc );
            }
        }
    }

    return result;
}

std::vector<tripoint_abs_omt> overmapbuffer::find_all(
    const tripoint_abs_omt &origin, const std::string &type, int dist, bool must_be_seen,
    ot_match_type match_type, bool existing_overmaps_only,
    const std::optional<overmap_special_id> &om_special )
{
    const omt_find_params params = assign_params( type, dist, must_be_seen, match_type,
        existing_overmaps_only, om_special );
    return find_all( origin, params );
}

tripoint_abs_omt overmapbuffer::find_random( const tripoint_abs_omt &origin,
        const omt_find_params &params )
{
    return random_entry( world(),  find_all( origin, params ), tripoint_abs_omt::invalid );
}

tripoint_abs_omt overmapbuffer::find_random(
    const tripoint_abs_omt &origin, const std::string &type, int dist, bool must_be_seen,
    ot_match_type match_type, bool existing_overmaps_only,
    const std::optional<overmap_special_id> &om_special )
{
    const omt_find_params params = assign_params( type, dist, must_be_seen, match_type,
        existing_overmaps_only, om_special );
    return find_random( origin, params );
}

shared_ptr_fast<npc> overmapbuffer::find_npc( character_id id )
{
    for( auto &it : overmaps ) {
        if( auto p = it.second->find_npc( id ) ) {
            return p;
        }
    }
    return nullptr;
}

platform_npc_lookup_result overmapbuffer::lookup_platform_npc(
    const character_id id ) const
{
    if( !id.is_valid() ) {
        return { platform_npc_lookup_status::authoritative_not_found, nullptr };
    }
    const auto found = platform_npc_index_.find( id.get_value() );
    if( found != platform_npc_index_.end() ) {
        if( found->second.size() == 1 && found->second.front() ) {
            return { platform_npc_lookup_status::found, found->second.front() };
        }
        if( found->second.size() > 1 ) {
            return { platform_npc_lookup_status::ambiguous, nullptr };
        }
    }
    if( platform_authoritative_missing_npcs_.count( id.get_value() ) != 0 ) {
        return { platform_npc_lookup_status::authoritative_not_found, nullptr };
    }
    return { platform_npc_lookup_status::unknown, nullptr };
}

bool overmapbuffer::confirm_platform_npc_absence( const character_id id )
{
    if( !id.is_valid() || platform_npc_index_.count( id.get_value() ) != 0 ) {
        return false;
    }
    platform_authoritative_missing_npcs_.insert( id.get_value() );
    return true;
}

void overmapbuffer::platform_register_npc( const shared_ptr_fast<npc> &who )
{
    if( !who || !who->getID().is_valid() || who->is_dead() ) {
        return;
    }
    const int id = who->getID().get_value();
    std::vector<shared_ptr_fast<npc>> &instances = platform_npc_index_[id];
    if( std::find_if( instances.begin(), instances.end(),
    [&who]( const shared_ptr_fast<npc> &candidate ) {
    return candidate && candidate.get() == who.get();
    } ) == instances.end() ) {
        instances.push_back( who );
    }
    platform_authoritative_missing_npcs_.erase( id );
}

void overmapbuffer::platform_register_npc( const npc &who )
{
    if( !who.getID().is_valid() || who.is_dead() ) {
        return;
    }
    const shared_ptr_fast<npc> loaded = find_npc( who.getID() );
    if( loaded && loaded.get() == &who ) {
        platform_register_npc( loaded );
    }
}

void overmapbuffer::platform_unregister_npc( const shared_ptr_fast<npc> &who )
{
    if( !who ) {
        return;
    }
    platform_unregister_npc( *who );
}

void overmapbuffer::platform_unregister_npc( const npc &who )
{
    if( !who.getID().is_valid() ) {
        return;
    }
    const int id = who.getID().get_value();
    const auto found = platform_npc_index_.find( id );
    if( found == platform_npc_index_.end() ) {
        return;
    }
    std::vector<shared_ptr_fast<npc>> &instances = found->second;
    instances.erase( std::remove_if( instances.begin(), instances.end(),
    [&who]( const shared_ptr_fast<npc> &candidate ) {
        return !candidate || candidate.get() == &who;
    } ), instances.end() );
    if( instances.empty() ) {
        platform_npc_index_.erase( found );
    }
}

void overmapbuffer::populate_followers_vec( std::vector<npc *> &followers,
        bool only_following, bool ignore_hallu ) const
{
    followers.clear();
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr ) {
        return;
    }
    for( const character_id &elem : ccb::domains::game::get_follower_list( *wr ) ) {
        shared_ptr_fast<npc> npc_to_get;
        for( const auto &it : overmaps ) {
            if( shared_ptr_fast<npc> found = it.second->find_npc( elem ) ) {
                npc_to_get = std::move( found );
                break;
            }
        }
        if( !npc_to_get ||
            ( only_following && !npc_to_get->is_following() ) ||
            ( ignore_hallu && npc_to_get->is_hallucination() ) ) {
            continue;
        }
        npc *npc_to_add = npc_to_get.get();
        followers.push_back( npc_to_add );
    }
}

void overmapbuffer::foreach_npc( const std::function<void( npc & )> &callback )
{
    for( auto &it : overmaps ) {
        for( auto &guy : it.second->npcs ) {
            callback( *guy );
        }
    }
}

shared_ptr_fast<npc> overmapbuffer::find_npc_by_unique_id( const std::string &unique_id )
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr );
    point_abs_om loc = ccb::domains::game::get_unique_npc_location( *wr, unique_id );
    return get( loc ).find_npc_by_unique_id( unique_id );
}

std::optional<basecamp *> overmapbuffer::find_camp( const point_abs_omt &p )
{
    for( auto &it : overmaps ) {
        const point_abs_omt p2( p );
        for( int x2 = p2.x() - 3; x2 < p2.x() + 3; x2++ ) {
            for( int y2 = p2.y() - 3; y2 < p2.y() + 3; y2++ ) {
                if( std::optional<basecamp *> camp = it.second->find_camp( point_abs_omt( x2, y2 ) ) ) {
                    return camp;
                }
            }
        }
    }
    return std::nullopt;
}

void overmapbuffer::foreach_loaded_camp( const std::function<void( basecamp & )> &callback )
{
    for( auto &entry : overmaps ) {
        overmap &current = *entry.second;
        for( const auto &camp_entry : current.get_camps() ) {
            if( std::optional<basecamp *> camp = current.find_camp( camp_entry.first ) ) {
                callback( **camp );
            }
        }
    }
}

void overmapbuffer::reconcile_platform_camp_tasks()
{
    const basecamp_platform_actor_lookup lookup = [this]( const character_id id ) {
        const platform_npc_lookup_result result = lookup_platform_npc( id );
        basecamp_platform_actor_lookup_result translated;
        translated.actor = result.value;
        switch( result.status ) {
            case platform_npc_lookup_status::found:
                translated.status = basecamp_platform_actor_lookup_status::found;
                break;
            case platform_npc_lookup_status::authoritative_not_found:
                translated.status = basecamp_platform_actor_lookup_status::authoritative_not_found;
                break;
            case platform_npc_lookup_status::unknown:
                translated.status = basecamp_platform_actor_lookup_status::unknown;
                break;
            case platform_npc_lookup_status::ambiguous:
                translated.status = basecamp_platform_actor_lookup_status::ambiguous;
                break;
        }
        return translated;
    };
    std::string first_error;
    foreach_loaded_camp( [&]( basecamp & camp ) {
        std::string error;
        if( !camp.platform_reconcile_task_reservations(
                lookup, error ) && first_error.empty() ) {
            first_error = std::move( error );
        }
    } );
    if( !first_error.empty() ) {
        debugmsg( "%s", first_error );
    }
}

void overmapbuffer::clear_camps( const point_abs_omt &p )
{
    const overmap_with_local_coords om_loc = get_existing_om_global( p );
    if( !!om_loc.om ) {
        om_loc.om->clear_camps();
    }
}

void overmapbuffer::insert_npc( const shared_ptr_fast<npc> &who )
{
    cata_assert( who );
    who->bind_world( world() );
    const character_id id = who->getID();
    if( id.is_valid() ) {
        // Remove every other loaded instance before inserting a replacement.
        // A plain erase is an unload/relocation boundary and must not retire
        // tasks; this explicit same-id conflict is the terminal replacement
        // producer that is allowed to do so.
        for( auto &entry : overmaps ) {
            overmap &current = *entry.second;
            while( true ) {
                const shared_ptr_fast<npc> existing = current.find_npc( id );
                if( !existing || existing.get() == who.get() ) {
                    break;
                }
                current.erase_npc( id );
                foreach_loaded_camp( [&existing]( basecamp & camp ) {
                    camp.platform_retire_tasks_for_worker( *existing );
                } );
                retire_npc_lifetime( *existing );
            }
        }
    }
    const tripoint_abs_omt npc_omt_pos = who->pos_abs_omt();
    const point_abs_om npc_om_pos = project_to<coords::om>( npc_omt_pos.xy() );
    get( npc_om_pos ).insert_npc( who );
}

shared_ptr_fast<npc> overmapbuffer::remove_npc( const character_id &id )
{
    for( auto &it : overmaps ) {
        if( auto p = it.second->erase_npc( id ) ) {
            return p;
        }
    }
    debugmsg( "overmapbuffer::remove_npc: NPC (%d) not found.", id.get_value() );
    return nullptr;
}
