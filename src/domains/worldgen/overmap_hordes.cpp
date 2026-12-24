#include "domains/worldgen/overmap_internal.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

/**
 * Let the group wander aimlessly, unless behaviour is set to city, in which case it will move to the city center.
 */
void mongroup::wander( const overmap &om )
{
    const city *target_city = nullptr;
    int target_distance = 0;

    point_om_sm rel_p = rel_pos().xy();

    if( behaviour == horde_behaviour::city ) {
        // Find a nearby city to return to..
        for( const city &check_city : om.cities ) {
            // Check if this is the nearest city so far.
            int distance = rl_dist( project_to<coords::sm>( check_city.pos ), rel_p );
            if( !target_city || distance < target_distance ) {
                target_distance = distance;
                target_city = &check_city;
            }
        }
    }

    if( target_city ) {
        // TODO: somehow use the same algorithm that distributes zombie
        // density at world gen to spread the hordes over the actual
        // city, rather than the center city tile
        point_abs_sm target_abs =
            project_to<coords::sm>( project_combine( om.pos(), target_city->pos ) );
        int range = target_city->size * 2;
        point_rel_sm delta( ccb::sim::random::range( om.world(),  -range, range ),
                            ccb::sim::random::range( om.world(),  -range, range ) );
        target = target_abs + delta;
        interest = 100;
    } else {

        // No city to target, wander aimlessly.
        target = abs_pos.xy() + point_rel_sm( ccb::sim::random::range( om.world(),  -10, 10 ),
                                              ccb::sim::random::range( om.world(),  -10, 10 ) );
        interest = 30;
    }
}

horde_entity &overmap::spawn_monster( const tripoint_abs_ms &p, mtype_id id )
{
    const horde_map::spawn_result spawned =
        hordes.spawn_entity( p, id );
    return ( *spawned.position )->second;
}

// Seeks through the submap looking for open areas.
// Cursor is passed in to track progress across multiple calls.
// An alternative is just returning a shuffled vector of open spaces to consume.
std::optional<tripoint_om_ms> overmap::find_open_space_in_submap( const tripoint_om_ms
        &submap_origin, point_rel_ms &cursor )
{
    for( ; cursor.y() < SEEX; cursor.y()++ ) {
        do {
            if( passable( submap_origin + cursor ) ) {
                return { submap_origin + cursor };
            }
            // We want to preserve the initial value of cursor but still loop,
            // this structure accomplishes that.
            if( ++cursor.x() >= SEEX ) {
                cursor.x() = 0;
                break;
            }
        } while( true );
    }
    // Ran out of space on the submap!
    return std::optional<tripoint_om_ms>();
}

void overmap::spawn_monsters( const tripoint_om_sm &p, std::vector<monster> &monsters )
{
    tripoint_om_ms submap_origin = project_to<coords::ms>( p );
    point_rel_ms cursor{ 0, 0 };
    for( monster &mon_to_spawn : monsters ) {
        std::optional<tripoint_om_ms> open_space =
            find_open_space_in_submap( submap_origin, cursor );
        if( !open_space ) {
            // Ran out of space on the submap!
            return;
        }
        hordes.spawn_entity( project_combine( pos(), *open_space ), mon_to_spawn );
    }
}

void overmap::spawn_mongroup( const tripoint_om_sm &p, const mongroup_id &type, int count )
{
    tripoint_om_ms submap_origin = project_to<coords::ms>( p );
    point_rel_ms cursor{ 0, 0 };
    while( count > 0 ) {
        for( MonsterGroupResult &result : MonsterGroupManager::GetResultFromGroup( type, &count, nullptr,
                false, nullptr, false, world() ) ) {
            for( int i = 0; i < result.pack_size; ++i ) {

                std::optional<tripoint_om_ms> open_space =
                    find_open_space_in_submap( submap_origin, cursor );
                if( !open_space ) {
                    // Ran out of space on the submap!
                    return;
                }
                hordes.spawn_entity( project_combine( pos(), *open_space ), result.id );
            }
        }
    }
}

horde_entity *overmap::entity_at( const tripoint_om_ms &p )
{
    return hordes.entity_at( p );
}

// This should really be const but I don't want to mess with it right now.
std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> overmap::hordes_at(
    const tripoint_om_omt &p, int filter )
{
    return hordes.entity_group_at( p, filter );
}

/**
 * Moves hordes around the map according to their behaviour and target.
 * If they enter the coordinate space of the loaded map, spawn them there.
 */
void overmap::move_hordes()
{
    // TODO: throttle processing of monsters.
    // Specifically for throttling, only a process a subset of the eligible monster buckets per invocation.
    std::unordered_map<tripoint_abs_ms, horde_entity> migrating_hordes;
    for( horde_map::iterator mon = hordes.get_view( horde_map_flavors::active ).begin(),
         mon_end = hordes.end(); mon != mon_end; ) {
        // This might have an issue where a monster prevented from acting possibly should
        // get another chance to act?
        // This is here so that when a entity moves from one bucket to another it doesn't
        // get a second set of moves.
        if( mon->second.last_processed == calendar::now( world() ) ) {
            mon++;
            continue;
        }
        mon->second.last_processed = calendar::now( world() );
        // If we have a goal, proceed toward it.
        if( mon->second.tracking_intensity > 0 && mon->first != mon->second.destination ) {
            mon->second.tracking_intensity--;
            mon->second.moves += mon->second.type_id->speed;
            if( mon->second.moves <= 0 ) {
                mon++;
                continue;
            }
            std::vector<tripoint_abs_ms> viable_candidates;
            // Call up to overmapbuffer in case it needs to dispatch to an adjacent overmap.
            for( const tripoint_abs_ms &candidate :
                 squares_closer_to( mon->first, mon->second.destination ) ) {
                // Just filter out cross-level candidates for now.
                if( candidate.z() == mon->first.z() &&
                    world() != nullptr && world()->overmaps() != nullptr &&
                    world()->overmaps()->passable( candidate ) ) {
                    viable_candidates.push_back( candidate );
                }
            }
            if( viable_candidates.empty() ) {
                // We're stuck.
                // TODO: try to wander to get around obstacles, or smash.
                mon++;
                continue;
            }
            // TODO: nuanced move costs.
            mon->second.moves -= 100;
            if( viable_candidates.front() == mon->second.destination ) {
                mon->second.tracking_intensity = 0;
            }
            // squares_closer_to already orders candidates by how close to the main line they are.
            // For now just pick the first non-blocked square, later we could fuzz/stumble.
            const map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                                    &world()->current_map() : nullptr;
            if( here != nullptr && here->inbounds( viable_candidates.front() ) ) {
                monster *placed_monster = nullptr;
                if( mon->second.monster_data ) {
                    placed_monster = ccb::domains::game::place_critter_around( *world(),
                                     make_shared_fast<monster>( *mon->second.monster_data ),
                                     here->get_bub( viable_candidates.front() ), 1 );
                } else {
                    placed_monster = ccb::domains::game::place_critter_around( *world(),
                                     mon->second.type_id->id,
                                     here->get_bub( viable_candidates.front() ), 1 );
                }
                if( placed_monster == nullptr ) {
                    // If the tile is occupied it can't enter, just don't move for now.
                    mon++;
                    continue;
                }
                // TODO: this should be bundled into a constructor.
                if( mon->second.tracking_intensity > 0 ) {
                    placed_monster->wander_to( mon->second.destination, mon->second.tracking_intensity );
                }
                mon = hordes.erase( mon );
                continue;
            }

            horde_map::iterator moving_mon = mon;
            // Advance the loop iterator past the current node, which we will be removing.
            mon++;
            auto monster_node = hordes.extract( moving_mon );
            monster_node.key() = viable_candidates.front();
            migrating_hordes.insert( std::move( monster_node ) );
        }
    }
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    while( omb != nullptr && !migrating_hordes.empty() ) {
        auto monster_node = migrating_hordes.extract( migrating_hordes.begin() );
        point_abs_om dest_omp;
        tripoint_om_sm dest_sm;
        std::tie( dest_omp, dest_sm ) = project_remain<coords::om>( project_to<coords::sm>
                                        ( monster_node.key() ) );
        overmap *dest_om = omb->get_existing( dest_omp );
        if( dest_om == nullptr ) {
            debugmsg( "A horde entity tried to wander into a non-existent overmap." );
            continue;
        }
        dest_om->hordes.insert( std::move( monster_node ) );
    }
}

/**
 * Move each nemesis horde towards its own last signaled player position.
 *
 */
void overmap::move_nemesis()
{
    // Prevent hordes to be moved twice by putting them in here after moving.
    decltype( zg ) tmpzg;
    //cycle through zombie groups, skip non-nemesis hordes
    for( std::multimap<tripoint_om_sm, mongroup>::iterator it = zg.begin(); it != zg.end(); ) {
        mongroup &mg = it->second;
        if( !mg.horde || mg.behaviour != mongroup::horde_behaviour::nemesis ) {
            ++it;
            continue;
        }

        if( mg.nemesis_orphaned( world() ) ) {
            it = zg.erase( it );
            mark_mongroups_dirty();
            continue;
        }
        const Character *const u = world() != nullptr ? world()->primary_avatar() : nullptr;
        if( mg.nemesis_mission_id < 0 &&
            ( u == nullptr || !u->has_trait( trait_id( "HAS_NEMESIS" ) ) ) ) {
            ++it;
            continue;
        }
        const tripoint_om_sm local_sm = project_remain<coords::om>( mg.abs_pos ).remainder_tripoint;

        // Decrease movement chance according to the terrain we're currently on.
        // Hordes will tend toward roads / open fields and path around specials.
        const oter_id &walked_into = ter( project_to<coords::omt>( local_sm ) );
        int movement_chance = 25;
        if( is_ot_match( "road", walked_into, ot_match_type::contains ) ) {
            movement_chance = 1;
        } else if( is_ot_match( "field", walked_into, ot_match_type::contains ) ) {
            movement_chance = 3;
        } else if( is_ot_match( "forest", walked_into, ot_match_type::prefix ) ||
                   is_ot_match( "swamp", walked_into, ot_match_type::prefix ) ||
                   is_ot_match( "bridge", walked_into, ot_match_type::prefix ) ) {
            movement_chance = 6;
        } else if( is_ot_match( "river", walked_into, ot_match_type::prefix ) ) {
            movement_chance = 10;
        }

        //update the nemesis coordinates in abs_sm for movement across overmaps
        if( ccb::sim::random::chance( u != nullptr ? u->world() : world(),  movement_chance ) &&
            ccb::sim::random::range( u != nullptr ? u->world() : world(),  0,
                                     200 ) < mg.avg_speed() ) {
            if( mg.abs_pos.x() > mg.nemesis_target.x() ) {
                mg.abs_pos.x()--;
            }
            if( mg.abs_pos.x() < mg.nemesis_target.x() ) {
                mg.abs_pos.x()++;
            }
            if( mg.abs_pos.y() > mg.nemesis_target.y() ) {
                mg.abs_pos.y()--;
            }
            if( mg.abs_pos.y() < mg.nemesis_target.y() ) {
                mg.abs_pos.y()++;
            }

            // Reindex each moved group once. Boundary transfer is performed
            // after every loaded overmap has had its movement pass.
            tmpzg.emplace( mg.rel_pos(), mg );
            it = zg.erase( it );
        } else {
            ++it;
        }
    }
    // and now back into the monster group map.
    if( !tmpzg.empty() ) {
        zg.insert( tmpzg.begin(), tmpzg.end() );
        mark_mongroups_dirty();
    }

}

bool overmap::remove_nemesis( const character_id who )
{
    bool removed = false;
    for( auto it = zg.begin(); it != zg.end(); ) {
        if( it->second.nemesis_targets( who, world() ) || it->second.nemesis_orphaned( world() ) ) {
            it = zg.erase( it );
            removed = true;
        } else {
            ++it;
        }
    }
    if( removed ) {
        mark_mongroups_dirty();
    }
    return removed;
}

/**
 * Alert hordes to the signal source such as a loud explosion.
 *
* @param p location of signal relative to this overmap origin
* @param sig_power - power of signal or max distance for reaction of zombies
*/
void overmap::signal_hordes( const tripoint_abs_ms &p, const int sig_power )
{
    tripoint_abs_sm absp = project_to<coords::sm>( p );
    for( auto &elem : zg ) {
        mongroup &mg = elem.second;
        if( !mg.horde ) {
            continue;
        }
        const int dist = rl_dist( absp, mg.abs_pos );
        if( sig_power < dist ) {
            continue;
        }
        if( mg.behaviour == mongroup::horde_behaviour::nemesis ) {
            // nemesis hordes are signaled to the player by their own function and dont react to noise
            continue;
        }
        // TODO: base this in monster attributes, foremost GOODHEARING.
        const int inter_per_sig_power = 15; //Interest per signal value
        const int min_initial_inter = 30; //Min initial interest for horde
        const int calculated_inter = ( sig_power + 1 - dist ) * inter_per_sig_power; // Calculated interest
        const int roll = ccb::sim::random::range( world(),  0, mg.interest );
        // Minimum capped calculated interest. Used to give horde enough interest to really investigate the target at start.
        const int min_capped_inter = std::max( min_initial_inter, calculated_inter );
        if( roll < min_capped_inter ) { //Rolling if horde interested in new signal
            // TODO: Z-coordinate for mongroup targets
            const int targ_dist = rl_dist( absp.xy(), mg.target );
            // TODO: Base this on targ_dist:dist ratio.
            if( targ_dist < 5 ) {  // If signal source already pursued by horde
                mg.set_target( midpoint( mg.target, absp.xy() ) );
                const int min_inc_inter = 3; // Min interest increase to already targeted source
                const int inc_roll = ccb::sim::random::range( world(),  min_inc_inter, calculated_inter );
                mg.inc_interest( inc_roll );
                mark_mongroups_dirty();
                add_msg_debug( debugmode::DF_OVERMAP, "horde inc interest %d dist %d", inc_roll, dist );
            } else { // New signal source
                mg.set_target( absp.xy() );
                mg.set_interest( min_capped_inter );
                mark_mongroups_dirty();
                add_msg_debug( debugmode::DF_OVERMAP, "horde set interest %d dist %d", min_capped_inter, dist );
            }
        }
    }
    hordes.signal_entities( p, sig_power );
}

void overmap::alert_entity( const tripoint_om_ms &location, const tripoint_abs_ms &destination,
                            int intensity )
{
    horde_map::iterator target = hordes.find( location );
    if( target != hordes.end() && intensity > target->second.tracking_intensity ) {
        auto monster_node = hordes.extract( target );
        monster_node.mapped().tracking_intensity = intensity;
        monster_node.mapped().destination = destination;
        hordes.insert( std::move( monster_node ) );
    }
}

void overmap::signal_nemesis( const tripoint_abs_sm &p_abs_sm, const character_id who )
{
    for( std::pair<const tripoint_om_sm, mongroup> &elem : zg ) {
        mongroup &mg = elem.second;

        if( mg.nemesis_targets( who, world() ) ) {
            // A player's signal must not redirect another player's pursuer.
            mg.set_target( p_abs_sm.xy() );
            mg.set_nemesis_target( p_abs_sm.xy() );
            mark_mongroups_dirty();

        }
    }
}
