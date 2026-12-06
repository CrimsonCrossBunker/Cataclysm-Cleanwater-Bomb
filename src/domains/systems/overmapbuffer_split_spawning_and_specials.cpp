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
#include "domains/map/map.h"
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
using ccb::internal::overmapbuffer_split::omt_to_sm_copy;

void overmapbuffer::spawn_monster( const tripoint_abs_sm &p, bool spawn_nonlocal )
{
    point_abs_om omp;
    tripoint_om_sm current_submap_loc;
    std::tie( omp, current_submap_loc ) = project_remain<coords::om>( p );
    overmap &om = get( omp );
    std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> monster_bucket =
        om.hordes.entity_group_at( current_submap_loc );
    if( monster_bucket.empty() ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    struct queued_node {
        tripoint_abs_ms pos;
        horde_map::node_type node;
    };
    std::vector<queued_node> to_spawn;
    for( std::unordered_map<tripoint_abs_ms, horde_entity> *monster_tree : monster_bucket ) {
        for( auto it = monster_tree->begin(); it != monster_tree->end(); ) {
            auto cur = it++;
            tripoint_abs_ms pos = cur->first;
            to_spawn.push_back( queued_node{ pos, monster_tree->extract( cur ) } );
        }
    }
    om.hordes.clear_chunk( current_submap_loc );

    // Deterministic order, preserving bucket sequence as tie-break.
    std::stable_sort( to_spawn.begin(), to_spawn.end(),
    []( const queued_node & a, const queued_node & b ) {
        return a.pos < b.pos;
    } );

    for( queued_node &entry : to_spawn ) {
        const tripoint_bub_ms local = here.get_bub( entry.pos );
        if( !spawn_nonlocal ) {
            cata_assert( here.inbounds( local ) );
        }
        monster *placed = nullptr;
        if( entry.node.mapped().monster_data ) {
            const monster &stored = *entry.node.mapped().monster_data;
            // A dimension departure saves these monsters to the overmap even
            // when the player later reloads an older character save. If that
            // save already restored this entity, consume the stale map copy.
            if( wr->creatures() != nullptr &&
                wr->creatures()->find_by_uid( stored.uid().get_value() ) ) {
                continue;
            }
            const shared_ptr_fast<monster> restored(
                std::make_unique<monster>( stored.copy_for_persistence() ) );
            placed = ccb::domains::game::place_critter_around( *wr, restored, local, 1 );
            // TODO: make sure entity data such as destination is synched
        } else {
            placed = ccb::domains::game::place_critter_around(
                         *wr, entry.node.mapped().type_id->id, local, 1 );
        }
        if( placed ) {
            placed->on_load();
        } else {
            om.hordes.insert( std::move( entry.node ) );
        }
    }
}

void overmapbuffer::spawn_mongroup( const tripoint_abs_sm &p, const mongroup_id &type, int count )
{
    point_abs_om omp;
    tripoint_om_sm submap_loc;
    std::tie( omp, submap_loc ) = project_remain<coords::om>( p );
    overmap &om = get( omp );
    om.spawn_mongroup( submap_loc, type, count );
}

void overmapbuffer::despawn_monster( const monster &critter )
{
    tripoint_abs_om omp = project_to<coords::om>( critter.pos_abs() );
    overmap &om = get( omp.xy() );
    // Store the monster using coordinates local to the overmap

    if( critter.is_nemesis() ) {
        // Keep the quest association through unload/reload. A released quest
        // must not turn back into an unbound pursuer for the local avatar.
        int quest_id = -1;
        ccb::sim::WorldRuntime *const wr = world();
        for( const int id : critter.mission_ids ) {
            const mission *task = ( wr != nullptr && wr->missions() != nullptr ) ?
                                  wr->missions()->find( id, true ) : nullptr;
            if( task && task->get_type().goal == MGOAL_KILL_NEMESIS ) {
                if( !task->is_assigned() ) {
                    return;
                }
                quest_id = id;
                break;
            }
        }
        if( quest_id < 0 && !critter.mission_ids.empty() ) {
            return;
        }
        om.place_nemesis( critter.pos_abs_omt(), quest_id );
    } else {
        om.hordes.spawn_entity( critter.pos_abs(), critter );
    }
}

horde_entity *overmapbuffer::entity_at( const tripoint_abs_ms &p )
{
    point_abs_om omp;
    tripoint_om_ms oms;
    std::tie( omp, oms ) = project_remain<coords::om>( p );
    overmap &om = get( omp );
    return om.entity_at( oms );
}

std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> overmapbuffer::hordes_at(
    const tripoint_abs_omt &p, int filter )
{
    point_abs_om omp;
    tripoint_om_omt omt;
    std::tie( omp, omt ) = project_remain<coords::om>( p );
    overmap &om = get( omp );
    return om.hordes_at( omt, filter );
}

horde_entity &overmapbuffer::spawn_monster( const tripoint_abs_ms &p, mtype_id id )
{
    // Get the overmap coordinates and get the overmap, sm is now local to that overmap
    point_abs_om omp;
    tripoint_om_sm sm;
    std::tie( omp, sm ) = project_remain<coords::om>( project_to<coords::sm>( p ) );
    overmap &om = get( omp );
    return om.spawn_monster( p, id );
}

overmapbuffer::t_notes_vector overmapbuffer::get_notes( int z, std::string_view pattern )
{
    t_notes_vector result;
    for( auto &it : overmaps ) {
        const overmap &om = *it.second;
        for( int i = 0; i < OMAPX; i++ ) {
            for( int j = 0; j < OMAPY; j++ ) {
                tripoint_om_omt p( i, j, z );
                const std::string &note = om.note( p );
                if( note.empty() ) {
                    continue;
                }
                if( !lcmatch( note, pattern ) ) {
                    // pattern not found in note text
                    continue;
                }
                result.emplace_back(
                    project_combine( om.pos(), p.xy() ),
                    om.note( p )
                );
            }
        }
    }
    return result;
}

overmapbuffer::t_extras_vector overmapbuffer::get_extras( int z, std::string_view pattern )
{
    overmapbuffer::t_extras_vector result;
    for( auto &it : overmaps ) {
        const overmap &om = *it.second;
        for( int i = 0; i < OMAPX; i++ ) {
            for( int j = 0; j < OMAPY; j++ ) {
                tripoint_om_omt p( i, j, z );
                const map_extra_id &extra = om.extra( p );
                if( extra.is_null() ) {
                    continue;
                }
                const std::string &extra_text = extra.c_str();
                if( !lcmatch( extra_text, pattern ) ) {
                    // pattern not found in note text
                    continue;
                }
                result.emplace_back(
                    project_combine( om.pos(), p.xy() ),
                    om.extra( p )
                );
            }
        }
    }
    return result;
}

bool overmapbuffer::is_safe( const tripoint_abs_omt &p )
{
    for( mongroup *&mongrp : monsters_at( p ) ) {
        if( !mongrp->is_safe() ) {
            return false;
        }
    }
    return true;
}

bool overmapbuffer::is_in_city( const tripoint_abs_omt &p )
{
    point_abs_om overmap_pos;
    tripoint_om_omt potential_city_tile;
    std::tie( overmap_pos, potential_city_tile ) = project_remain<coords::om>( p );
    overmap &target_overmap = get( overmap_pos );
    return target_overmap.is_in_city( potential_city_tile );
}

std::optional<std::vector<tripoint_abs_omt>> overmapbuffer::place_special(
    const overmap_special &special, const tripoint_abs_omt &origin, om_direction::type dir,
    const bool must_be_unexplored, const bool force )
{
    const overmap_with_local_coords om_loc = get_om_global( origin );

    // Only place this special if we can actually place it per its criteria, or we're forcing
    // the placement, which is mostly a debug behavior, since a forced placement may not function
    // correctly (e.g. won't check correct underlying terrain).

    if( om_loc.om->can_place_special(
            special, om_loc.local, dir, must_be_unexplored ) || force ) {
        // Get the closest city that is within the overmap because
        // all of the overmap generation functions only function within
        // the single overmap. If future generation is hoisted up to the
        // buffer to spawn overmaps, then this can also be changed accordingly.
        const city c = om_loc.om->get_nearest_city( om_loc.local );
        std::vector<tripoint_abs_omt> result;
        for( const tripoint_om_omt &p : om_loc.om->place_special(
                 special, om_loc.local, dir, c, must_be_unexplored, force ) ) {
            result.push_back( project_combine( om_loc.om->pos(), p ) );
        }
        return result;
    }
    return std::nullopt;
}

bool overmapbuffer::place_special( const overmap_special_id &special_id,
                                   const tripoint_abs_omt &center, int radius )
{
    const int rad = radius ? radius : default_search_range;

    // First find the requested special. If it doesn't exist, we're done here.
    bool found = false;
    overmap_special special;
    for( const overmap_special &elem : overmap_specials::get_all() ) {
        if( elem.id == special_id ) {
            special = elem;
            found = true;
            break;
        }
    }
    if( !found ) {
        return false;
    }

    // Force our special to occur just once when we're spawning it here.
    special.force_one_occurrence();

    // If our longest side is greater than the OMSPEC_FREQ, just use that instead.
    const int longest_side = std::min( special.longest_side(), OMSPEC_FREQ );

    // Predefine our sectors to search in.
    om_special_sectors sectors = get_sectors( longest_side, world() );

    // Get all of the overmaps within the defined radius of the center.
    for( overmap * const &om : get_overmaps_near(
             project_to<coords::sm>( center ), omt_to_sm_copy( rad ) ) ) {

        // Build an overmap_special_batch for the special on this overmap.
        std::vector<const overmap_special *> specials;
        specials.push_back( &special );
        overmap_special_batch batch( om->pos(), specials );

        // Filter the sectors to those which are in range of our center point, so
        // that we don't end up creating specials in areas that are outside of our radius,
        // since the whole point is to create a special that is within the parameters.
        std::vector<point_om_omt> sector_points_in_range;
        std::copy_if( sectors.sectors.begin(), sectors.sectors.end(),
        std::back_inserter( sector_points_in_range ), [&]( point_om_omt & p ) {
            const point_abs_omt global_sector_point = project_combine( om->pos(), p );
            // We'll include this sector if it's within our radius. We reduce the radius by
            // the length of the longest side of our special so that we don't end up in a
            // scenario where one overmap terrain of the special is within the radius but the
            // rest of it is outside the radius (due to size, rotation, etc), which would
            // then result in us placing the special but then not finding it later if we
            // search using the same radius value we used in placing it.
            return square_dist( global_sector_point, center.xy() ) <= rad - longest_side;
        } );
        om_special_sectors sectors_in_range {sector_points_in_range, sectors.sector_width};

        // Attempt to place the specials using our batch and sectors. We
        // require they be placed in unexplored terrain right now.
        om->place_specials_pass( batch, sectors_in_range, true, true );

        // The place special pass will erase specials that have reached their
        // maximum number of instances so first check if its been erased.
        if( batch.empty() ) {
            return true;
        }

        // Hasn't been erased, so lets check placement counts.
        for( const overmap_special_placement &special_placement : batch ) {
            if( special_placement.instances_placed > 0 ) {
                // It was placed, lets get outta here.
                return true;
            }
        }
    }

    // If we got this far, we've failed to make the placement.
    return false;
}
