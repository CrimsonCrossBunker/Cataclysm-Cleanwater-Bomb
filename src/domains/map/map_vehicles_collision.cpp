#include "map_internal.h"
#include "domains/map/clzones.h"
#include "domains/map/power_network.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
static const damage_type_id damage_bash( "bash" );


namespace
{

float resolve_horizontal_vehicle_collision( map &map_self, vehicle &veh, vehicle &veh2 )
{
    // For reference, a cargo truck weighs ~25300, a bicycle 690,
    //  and 38mph is 3800 'velocity'
    rl_vec2d velo_veh1 = ccb::domains::vehicles::kinematics::velo_vec( veh );
    rl_vec2d velo_veh2 = ccb::domains::vehicles::kinematics::velo_vec( veh2 );
    const float m1 = to_kilogram( veh.total_mass( map_self ) );
    const float m2 = to_kilogram( veh2.total_mass( map_self ) );
    //Energy of vehicle1 and vehicle2 before collision
    float E = 0.5 * m1 * velo_veh1.magnitude() * velo_veh1.magnitude() +
              0.5 * m2 * velo_veh2.magnitude() * velo_veh2.magnitude();

    // Collision_axis
    point_rel_ms cof1 = ccb::domains::vehicles::kinematics::rotated_center_of_mass( veh, map_self );
    point_rel_ms cof2 = ccb::domains::vehicles::kinematics::rotated_center_of_mass( veh2, map_self );
    int &x_cof1 = cof1.x();
    int &y_cof1 = cof1.y();
    int &x_cof2 = cof2.x();
    int &y_cof2 = cof2.y();
    rl_vec2d collision_axis_y;

    const tripoint_bub_ms veh_pos = veh.pos_bub( map_self );
    const tripoint_bub_ms veh2_pos = veh2.pos_bub( map_self );
    collision_axis_y.x = ( veh_pos.x() + x_cof1 ) - ( veh2_pos.x() + x_cof2 );
    collision_axis_y.y = ( veh_pos.y() + y_cof1 ) - ( veh2_pos.y() + y_cof2 );
    collision_axis_y = collision_axis_y.normalized();
    rl_vec2d collision_axis_x = collision_axis_y.rotated( M_PI / 2 );
    // imp? & delta? & final? reworked:
    // newvel1 =( vel1 * ( mass1 - mass2 ) + ( 2 * mass2 * vel2 ) ) / ( mass1 + mass2 )
    // as per http://en.wikipedia.org/wiki/Elastic_collision
    //velocity of veh1 before collision in the direction of collision_axis_y
    float vel1_y = collision_axis_y.dot_product( velo_veh1 );
    float vel1_x = collision_axis_x.dot_product( velo_veh1 );
    //velocity of veh2 before collision in the direction of collision_axis_y
    float vel2_y = collision_axis_y.dot_product( velo_veh2 );
    float vel2_x = collision_axis_x.dot_product( velo_veh2 );
    // e = 0 -> inelastic collision
    // e = 1 -> elastic collision
    float e = get_collision_factor( vel1_y / 100 - vel2_y / 100 );

    // Velocity after collision
    // vel1_x_a = vel1_x, because in x-direction we have no transmission of force
    float vel1_x_a = vel1_x;
    float vel2_x_a = vel2_x;
    // Transmission of force only in direction of collision_axix_y
    // Equation: partially elastic collision
    float vel1_y_a = ( m2 * vel2_y * ( 1 + e ) + vel1_y * ( m1 - m2 * e ) ) / ( m1 + m2 );
    float vel2_y_a = ( m1 * vel1_y * ( 1 + e ) + vel2_y * ( m2 - m1 * e ) ) / ( m1 + m2 );
    // Add both components; Note: collision_axis is normalized
    rl_vec2d final1 = collision_axis_y * vel1_y_a + collision_axis_x * vel1_x_a;
    rl_vec2d final2 = collision_axis_y * vel2_y_a + collision_axis_x * vel2_x_a;

    veh.move.init( point_rel_ms( final1.as_point() ) );
    if( final1.dot_product( ccb::domains::vehicles::kinematics::face_vec( veh ) ) < 0 ) {
        // Car is being pushed backwards. Make it move backwards
        veh.velocity = -final1.magnitude();
    } else {
        veh.velocity = final1.magnitude();
    }

    veh2.move.init( point_rel_ms( final2.as_point() ) );
    if( final2.dot_product( ccb::domains::vehicles::kinematics::face_vec( veh2 ) ) < 0 ) {
        // Car is being pushed backwards. Make it move backwards
        veh2.velocity = -final2.magnitude();
    } else {
        veh2.velocity = final2.magnitude();
    }

    //give veh2 the initiative to proceed next before veh1
    float avg_of_turn = ( veh2.of_turn + veh.of_turn ) / 2.0f;
    if( avg_of_turn < 0.1f ) {
        avg_of_turn = 0.1f;
    }

    veh.of_turn = avg_of_turn * 0.9f;
    veh2.of_turn = avg_of_turn * 1.1f;

    //Energy after collision
    float E_a = 0.5 * m1 * final1.magnitude() * final1.magnitude() +
                0.5 * m2 * final2.magnitude() * final2.magnitude();
    float d_E = E - E_a;  //Lost energy at collision -> deformation energy
    return std::abs( d_E / 1000 / 2000 );  //adjust to balance damage
}

float apply_vehicle_collision_damage( map &map_self, vehicle &veh, vehicle &veh2,
                                      const std::vector<veh_collision> &collisions,
                                      float dmg_veh1, float dmg_veh2 )
{
    int coll_parts_cnt = 0; //quantity of colliding parts between veh1 and veh2
    for( const veh_collision &veh_veh_coll : collisions ) {
        if( &veh2 == static_cast<vehicle *>( veh_veh_coll.target ) ) {
            coll_parts_cnt++;
        }
    }

    // Prevent potential division by zero
    if( coll_parts_cnt == 0 ) {
        debugmsg( "Vehicle %s collided with bugs in the code", veh.name );
        return 0.0f;
    }

    const float dmg1_part = dmg_veh1 / coll_parts_cnt;
    const float dmg2_part = dmg_veh2 / coll_parts_cnt;

    // Used to calculate the epicenter of the collision.
    point_rel_ms epicenter1;
    point_rel_ms epicenter2;

    //damage colliding parts (only veh1 and veh2 parts)
    for( const veh_collision &veh_veh_coll : collisions ) {
        if( &veh2 != static_cast<vehicle *>( veh_veh_coll.target ) ) {
            continue;
        }
        int coll_part = veh.get_non_fake_part( veh_veh_coll.part );
        int target_part = veh2.get_non_fake_part( veh_veh_coll.target_part );

        int coll_parm = veh.part_with_feature( coll_part, VPFLAG_ARMOR, true );
        if( coll_parm < 0 ) {
            coll_parm = veh.shell_covering_part( coll_part );
        }
        if( coll_parm < 0 ) {
            coll_parm = coll_part;
        }
        int target_parm = veh2.part_with_feature( target_part, VPFLAG_ARMOR, true );
        if( target_parm < 0 ) {
            target_parm = veh2.shell_covering_part( target_part );
        }
        if( target_parm < 0 ) {
            target_parm = target_part;
        }

        const int h1 = std::max( 1, veh.effective_part_hardness( coll_parm ) );
        const int h2 = std::max( 1, veh2.effective_part_hardness( target_parm ) );
        const float h_ratio_1 = std::clamp(
                                    static_cast<float>( h2 ) / static_cast<float>( h1 + h2 ) * 2.0f,
                                    0.35f, 1.65f );
        const float h_ratio_2 = 2.0f - h_ratio_1;

        epicenter1 += veh.part( coll_parm ).mount;
        ccb::domains::vehicles::collision::damage( veh, map_self, coll_parm, dmg1_part * h_ratio_1,
                damage_bash );

        epicenter2 += veh2.part( target_parm ).mount;
        ccb::domains::vehicles::collision::damage( veh2, map_self, target_parm, dmg2_part * h_ratio_2,
                damage_bash );
    }

    epicenter2.x() /= coll_parts_cnt;
    epicenter2.y() /= coll_parts_cnt;

    if( dmg2_part > 100 ) {
        // Shake vehicle because of collision
        ccb::domains::vehicles::collision::damage_all( veh2, map_self, dmg2_part / 2, dmg2_part,
                damage_bash, epicenter2 );
    }

    if( dmg_veh1 > 800 ) {
        veh.skidding = true;
    }

    if( dmg_veh2 > 800 ) {
        veh2.skidding = true;
    }

    // Return the impulse of the collision
    return dmg_veh1;
}

} // namespace

float ccb::domains::maps::vehicle_vehicle_collision( map &map_self, vehicle &veh, vehicle &veh2,
        const std::vector<veh_collision> &collisions )
{
    if( &veh == &veh2 ) {
        debugmsg( "Vehicle %s collided with itself", veh.name );
        return 0.0f;
    }

    // Effects of colliding with another vehicle:
    //  transfers of momentum, skidding,
    //  parts are damaged/broken on both sides,
    //  remaining times are normalized
    const veh_collision &c = collisions[0];
    const bool vertical = veh.sm_pos.z() != veh2.sm_pos.z();

    if( c.part < 0 || c.part >= static_cast<int>( veh.part_count() ) ) {
        debugmsg( "invalid c.part %d", c.part );
        return 0.0f;
    }

    if( c.target_part < 0 || c.target_part >= static_cast<int>( veh2.part_count() ) ) {
        debugmsg( "invalid c.target_part %d", c.target_part );
        return 0.0f;
    }
    vehicle_part &vp1 = veh.part( c.part );
    vehicle_part &vp2 = veh2.part( c.target_part );

    // Cancel automated driving before collision damage does so without braking.
    // Manual drivers must retain their requested cruise velocity after a crash.
    ccb::domains::vehicles::autopilot::stop_autodriving( veh );
    ccb::domains::vehicles::autopilot::stop_autodriving( veh2 );

    // Check whether local player sees the collision, and log a message if so
    const Character *const you = map_self.world() != nullptr ? map_self.world()->primary_avatar() :
                                 nullptr;
    const tripoint_bub_ms part1_pos = veh.bub_part_pos( map_self, vp1 );
    const tripoint_bub_ms part2_pos = veh2.bub_part_pos( map_self, vp2 );
    if( you != nullptr && ( you->sees( map_self, part1_pos ) || you->sees( map_self, part2_pos ) ) ) {
        //~ %1$s: first vehicle name (without "the")
        //~ %2$s: first part name
        //~ %3$s: second vehicle display name (with "the")
        //~ %4$s: second part name
        ccb::sim::messages::push( you->world(),  m_bad, _( "The %1$s's %2$s collides with %3$s's %4$s." ),
                                  veh.name, vp1.info().name(),
                                  veh2.disp_name(), vp2.info().name() );
    }

    float dmg;
    // Vertical collisions will be simpler for a while (1D)
    if( !vertical ) {
        dmg = resolve_horizontal_vehicle_collision( map_self, veh, veh2 );
    } else {
        const float m1 = to_kilogram( veh.total_mass( map_self ) );
        // Collision is perfectly inelastic for simplicity
        // Assume veh2 is standing still
        dmg = std::abs( veh.vertical_velocity / 100.0f ) * m1 / 10;
        veh.vertical_velocity = 0;
    }

    ccb::domains::vehicles::sleep::wake_vehicle( map_self, veh, true );
    ccb::domains::vehicles::sleep::wake_vehicle( map_self, veh2, true );
    return apply_vehicle_collision_damage( map_self, veh, veh2, collisions, dmg * 0.5f, dmg * 0.5f );
}


bool ccb::domains::maps::check_vehicle_zones( map &map_self,  const int )
{
    // A moved or removed zone can leave the queried level.
    for( const auto &cache : map_self.cache_state().caches ) {
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->zone_vehicles ) {
            if( veh->zones_dirty ) {
                return true;
            }
        }
    }
    return false;
}


std::vector<zone_data *> ccb::domains::maps::get_vehicle_zones( map &map_self,  const int zlev )
{
    std::vector<zone_data *> veh_zones;
    bool rebuild = false;
    std::set<vehicle *> vehicles;
    for( const auto &cache : map_self.cache_state().caches ) {
        if( cache ) {
            vehicles.insert( cache->zone_vehicles.begin(), cache->zone_vehicles.end() );
        }
    }
    for( vehicle *veh : vehicles ) {
        if( veh->refresh_zones() ) {
            rebuild = true;
        }
        for( auto &zone : veh->loot_zones ) {
            if( zone.second.get_start_point().z() == zlev ) {
                zone.second.set_vehicle_owner( *veh );
                veh_zones.emplace_back( &zone.second );
            }
        }
    }
    if( rebuild && map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
        map_self.world()->zones()->cache_vzones( &map_self );
    }
    return veh_zones;
}


void ccb::domains::maps::register_vehicle_zone( map &map_self,  vehicle *veh )
{
    level_cache &ch = map_self.get_cache( veh->sm_pos.z() );
    ch.zone_vehicles.insert( veh );
    if( map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
        map_self.world()->zones()->mark_vzones_dirty();
    }
}


bool ccb::domains::maps::deregister_vehicle_zone( const map &map_self,  zone_data &zone )
{
    vehicle *owner = zone.get_vehicle_owner().get();
    for( const wrapped_vehicle &wrapped : const_cast<map *>( ( &map_self ) )->get_vehicles() ) {
        if( wrapped.v == nullptr || ( owner != nullptr && wrapped.v != owner ) ) {
            continue;
        }
        for( auto it = wrapped.v->loot_zones.begin(); it != wrapped.v->loot_zones.end(); ++it ) {
            if( &zone == &it->second ) {
                wrapped.v->loot_zones.erase( it );
                if( map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
                    map_self.world()->zones()->mark_vzones_dirty();
                }
                return true;
            }
        }
        if( owner != nullptr ) {
            return false;
        }
    }

    const tripoint_bub_ms pos = map_self.get_bub( zone.get_start_point() );
    if( const std::optional<vpart_reference> vp = map_self.veh_at( pos ).cargo() ) {
        vehicle &veh = vp->vehicle();
        auto bounds = veh.loot_zones.equal_range( vp->mount_pos3() );
        for( auto it = bounds.first; it != bounds.second; it++ ) {
            if( &zone == &( it->second ) ) {
                veh.loot_zones.erase( it );
                if( map_self.world() != nullptr && map_self.world()->zones() != nullptr ) {
                    map_self.world()->zones()->mark_vzones_dirty();
                }
                return true;
            }
        }
    }
    return false;
}


std::set<tripoint_bub_ms> ccb::domains::maps::get_moving_vehicle_targets( map &map_self,
        const Creature &z, int max_range )
{
    const tripoint_bub_ms zpos( z.pos_bub() );
    std::set<tripoint_bub_ms> priority;
    std::set<tripoint_bub_ms> visible;
    // Iterate the per-z-level cached vehicle sets directly instead of calling
    // get_vehicles(), which rebuilds a full VehicleList by scanning every
    // submap and constructing a wrapped_vehicle (with pos_bub()) for every
    // vehicle. This function is called by monster AI for (potentially) every
    // monster every turn, and almost always finds no moving vehicles, so the
    // list construction was a major hotspot (map::get_vehicles topped a CPU
    // profile at ~15%). The cached vehicle_list gives the same set of vehicles
    // without the rebuild cost.
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = map_self.get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( !veh->is_moving() ) {
                continue;
            }
            if( veh->get_driver( map_self ) != nullptr &&
                z.attitude_to( *veh->get_driver( map_self ) ) != Creature::Attitude::HOSTILE ) {
                continue;
            }
            const tripoint_bub_ms veh_pos = veh->pos_bub( map_self );
            if( std::abs( veh_pos.z() - zpos.z() ) > map_self.z_range() ) {
                continue;
            }
            if( rl_dist( zpos, veh_pos ) > max_range + 40 ) {
                continue; // coarse distance filter, 40 = ~24 * sqrt(2) - rough max diameter of a vehicle
            }
            for( const vpart_reference &vpr : veh->get_all_parts() ) {
                const tripoint_bub_ms vppos = vpr.pos_bub( map_self );
                if( rl_dist( zpos, vppos ) > max_range ) {
                    continue;
                }
                if( !z.sees( map_self, vppos ) ) {
                    continue;
                }
                if( vpr.has_feature( VPFLAG_CONTROLS ) ||
                    vpr.has_feature( VPFLAG_ENGINE ) ||
                    vpr.has_feature( VPFLAG_WHEEL ) ) {
                    priority.emplace( vppos );
                } else {
                    visible.emplace( vppos );
                }
            }
        }
    }
    return !priority.empty() ? priority : visible;
}


namespace
{

bool find_vehicle_submap_slot( map &map_self, const vehicle &veh, submap *&src_submap,
                               size_t &our_i )
{
    for( submap *&smap : map_self.grid_view().raw_grid() ) {
        if( !smap ) {
            continue;
        }
        for( size_t i = 0; i < smap->vehicles.size(); i++ ) {
            if( smap->vehicles[i].get() == &veh ) {
                our_i = i;
                src_submap = smap;
                return true;
            }
        }
    }
    return false;
}

void sync_displaced_npc_guard_anchor( Creature &psg, const tripoint_abs_ms &old_abs )
{
    npc *const rider_npc = psg.as_npc();
    if( rider_npc == nullptr ) {
        return;
    }
    const tripoint_abs_ms new_abs = rider_npc->pos_abs();
    if( rider_npc->is_guarding() ||
        ( rider_npc->guard_pos && *rider_npc->guard_pos == old_abs ) ) {
        rider_npc->set_guard_pos( new_abs );
        rider_npc->goal = rider_npc->pos_abs_omt();
    } else if( const std::optional<tripoint_abs_ms> ai_gp = rider_npc->get_ai_guard_pos();
               ai_gp && *ai_gp == old_abs ) {
        rider_npc->set_ai_guard_pos( new_abs );
    }
}

void displace_vehicle_riders( map &map_self, vehicle &veh, const Character *player_character,
                              const tripoint_bub_ms &src, const tripoint_bub_ms &dst,
                              const tripoint_rel_ms &dp, int ramp_offset,
                              const std::set<int> &parts_to_move,
                              bool &need_update, int &z_change )
{
    // record every passenger and pet inside
    std::vector<rider_data> riders = veh.get_riders();

    // Move passengers and pets
    bool complete = false;
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    // loop until everyone has moved or for each passenger
    for( size_t i = 0; !complete && i < riders.size(); i++ ) {
        complete = true;
        for( rider_data &r : riders ) {
            if( r.moved ) {
                continue;
            }
            const int prt = r.prt;
            if( !parts_to_move.empty() && parts_to_move.find( prt ) == parts_to_move.end() ) {
                r.moved = true;
                continue;
            }
            Creature *psg = r.psg;
            const tripoint_bub_ms part_pos = veh.bub_part_pos( map_self, prt );
            if( psg == nullptr ) {
                debugmsg( "Empty passenger for part #%d at %s player at %s?",
                          prt, part_pos.to_string_writable(),
                          player_character != nullptr ?
                          player_character->pos_bub( map_self ).to_string_writable() : "<none>" );
                veh.part( prt ).remove_flag( vp_flag::passenger_flag );
                r.moved = true;
                continue;
            }

            if( psg->pos_bub() != part_pos ) {
                add_msg_debug( debugmode::DF_MAP, "Part/passenger position mismatch: part #%d at %s "
                               "passenger at %s", prt, part_pos.to_string_writable(),
                               psg->pos_bub( map_self ).to_string_writable() );
            }
            const vehicle_part &veh_part = veh.part( prt );

            // ramps make everything super tricky
            int psg_offset_z = -ramp_offset;
            tripoint_rel_ms next_pos; // defaults to 0,0,0
            if( parts_to_move.empty() ) {
                next_pos = veh_part.precalc[1];
            }
            const tripoint_bub_ms chassis_point = src + dp + next_pos -
                                                  tripoint( 0, 0, veh_part.mount_level );
            if( map_self.has_flag( ter_furn_flag::TFLAG_RAMP_UP, chassis_point ) ) {
                psg_offset_z += 1;
            } else if( map_self.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, chassis_point ) ) {
                psg_offset_z -= 1;
            }

            // Place passenger on the new part location
            tripoint_bub_ms psgp( dst + next_pos + tripoint( 0, 0, psg_offset_z ) );
            // Someone is in the way so try again (unless this is our own unchanged world tile
            // or a final co-rider overlap on a 0.125-tile compact cabin)
            Creature *blocking = creatures != nullptr ? creatures->creature_at( psgp ) : nullptr;
            if( blocking != nullptr && blocking != psg ) {
                const bool blocking_is_rider = std::any_of( riders.begin(), riders.end(),
                [blocking]( const rider_data & rd ) {
                    return rd.psg == blocking && !rd.moved;
                } );
                const bool allow_colocated_char = veh.is_subtile() &&
                                                  psg->as_character() != nullptr &&
                                                  blocking->as_character() != nullptr &&
                                                  ( !blocking_is_rider || i + 1 == riders.size() );
                if( !allow_colocated_char ) {
                    complete = false;
                    continue;
                }
            }
            ccb::sim::WorldRuntime *const rt = psg->world() != nullptr ? psg->world() : map_self.world();
            if( rt != nullptr && rt->primary_avatar() == psg ) {
                // If passenger is you, we need to update the map
                need_update = true;
                z_change = psgp.z() - part_pos.z();
            }

            // Riders and their supporting vehicle move together.  The vehicle
            // cache still describes the old position here, so checking gravity
            // now would drop monsters through the not-yet-moved deck.
            const tripoint_abs_ms old_abs = psg->pos_abs();
            psg->setpos( map_self, psgp, false );
            sync_displaced_npc_guard_anchor( *psg, old_abs );
            r.moved = true;
        }
    }
}

void finish_vehicle_zlevel_displacement( map &map_self, vehicle &veh, Character *player_character,
        submap *dst_submap, const tripoint_bub_ms &src, const tripoint_bub_ms &dst, int z_change )
{
    if( z_change && player_character != nullptr ) {
        ccb::sim::WorldRuntime *const rt = player_character->world() != nullptr ?
                                           player_character->world() : map_self.world();
        if( rt != nullptr ) {
            ccb::domains::game::vertical_move( *rt, *player_character, z_change, true );
        }
        // vertical moves can flush the caches, so make sure we're still in the cache
        ccb::domains::maps::cache_vehicle_parts( map_self, veh );
    }
    ccb::domains::maps::update_vehicle_list( map_self, dst_submap, dst.z() );
    // delete the vehicle from the source z-level vehicle cache set if it is no longer on
    // that z-level
    if( src.z() != dst.z() ) {
        level_cache &ch2 = map_self.get_cache( src.z() );
        for( const vehicle *elem : ch2.vehicle_list ) {
            if( elem == &veh ) {
                ch2.vehicle_list.erase( &veh );
                ch2.active_vehicle_list.erase( &veh );
                ch2.weather_gen_vehicles.erase( &veh );
                ch2.zone_vehicles.erase( &veh );
                break;
            }
        }
    }
    ccb::domains::vehicles::kinematics::check_is_heli_landed( veh, map_self );
}

} // namespace

bool ccb::domains::maps::displace_vehicle( map &map_self, vehicle &veh, const tripoint_rel_ms &dp,
        const bool adjust_pos, const std::set<int> &parts_to_move )
{
    const tripoint_abs_sm old_submap = veh.sm_pos;
    const tripoint_bub_ms src = veh.pos_bub( map_self );
    // handle vehicle ramps
    int ramp_offset = 0;
    if( adjust_pos ) {
        if( map_self.has_flag( ter_furn_flag::TFLAG_RAMP_UP, src + dp ) ) {
            ramp_offset += 1;
            veh.is_on_ramp = true;
        } else if( map_self.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, src + dp ) ) {
            ramp_offset -= 1;
            veh.is_on_ramp = true;
        }
    }

    const tripoint_bub_ms dst =
        src + ( adjust_pos ? ( dp + tripoint( 0, 0, ramp_offset ) ) : tripoint_rel_ms::zero );

    if( !map_self.inbounds( src ) ) {
        add_msg_debug( debugmode::DF_MAP,
                       "map::displace_vehicle: coordinates out of bounds %d,%d,%d->%d,%d,%d",
                       src.x(), src.y(), src.z(), dst.x(), dst.y(), dst.z() );
        return false;
    }

    point_sm_ms src_offset;
    point_sm_ms dst_offset;
    submap *src_submap = map_self.get_submap_at( src, src_offset );
    submap *const dst_submap = map_self.get_submap_at( dst, dst_offset );
    if( src_submap == nullptr || dst_submap == nullptr ) {
        debugmsg( "Tried to displace vehicle at (%d,%d) but the submap is not loaded", src_offset.x(),
                  src_offset.y() );
        return true;
    }

    // first, let's find our position in current vehicles vector
    size_t our_i = 0;
    if( !find_vehicle_submap_slot( map_self, veh, src_submap, our_i ) ) {
        add_msg_debug( debugmode::DF_MAP, "displace_vehicle [%s] failed", veh.name );
        return false;
    }

    // move the vehicle
    // don't let it go off grid
    if( !map_self.inbounds( dst ) ) {
        veh.stop( map_self );
        // Silent debug
        dbg( D_ERROR ) << "map:displace_vehicle: Stopping vehicle, displaced dp=("
                       << dp.x() << ", " << dp.y() << ", " << dp.z() << ")";
        return true;
    }

    ccb::domains::maps::memory_clear_vehicle_points( map_self, veh );

    Character *const player_character = map_self.world() != nullptr ?
                                        map_self.world()->primary_character() : nullptr;
    // Need old coordinates to check for remote control
    const bool remote = player_character != nullptr && veh.remote_controlled( *player_character );

    bool need_update = false;
    int z_change = 0;
    displace_vehicle_riders( map_self, veh, player_character, src, dst, dp, ramp_offset,
                             parts_to_move, need_update, z_change );

    ccb::domains::vehicles::topology::shed_loose_parts( veh, trinary::SOME, &map_self, &dst );
    const std::set<int> smzs = ccb::domains::vehicles::topology::advance_precalc_mounts(
                                   veh, dst_offset, &map_self, src, dp, ramp_offset, adjust_pos, parts_to_move );
    ccb::domains::vehicles::topology::update_active_fakes( veh );

    if( src_submap != dst_submap ) {
        dst_submap->ensure_nonuniform();
        veh.set_submap_moved( &map_self, { dst.x() / SEEX, dst.y() / SEEY, dst.z() } );
        auto src_submap_veh_it = src_submap->vehicles.begin() + our_i;
        dst_submap->vehicles.push_back( std::move( *src_submap_veh_it ) );
        src_submap->vehicles.erase( src_submap_veh_it );
        ccb::domains::maps::invalidate_max_populated_zlev( map_self, dst.z() );
    }
    ccb::domains::maps::cache_vehicle_parts( map_self, veh );
    if( need_update && player_character != nullptr && map_self.world() != nullptr ) {
        ccb::domains::game::update_map( *map_self.world(), *player_character, z_change != 0 );
    }

    if( z_change || src.z() != dst.z() ) {
        finish_vehicle_zlevel_displacement( map_self, veh, player_character, dst_submap, src, dst,
                                            z_change );
    }

    if( remote && map_self.world() != nullptr ) {
        // Has to be after update_map or coordinates won't be valid
        ccb::domains::game::setremoteveh( *map_self.world(), &veh );
    }

    veh.zones_dirty = true; // invalidate zone positions
    map_self.cache_state().appliance_power_dirty = true;
    if( ccb::sim::WorldRuntime *const rt = map_self.world() ) {
        if( rt->power_networks() != nullptr ) {
            rt->power_networks()->mark_topology_dirty();
        }
        if( !veh.loot_zones.empty() && rt->zones() != nullptr ) {
            rt->zones()->mark_vzones_dirty();
        }
    }
    ccb::domains::vehicles::sleep::wake_vehicle( map_self, veh, true );

    for( int vsmz : smzs ) {
        ccb::domains::maps::on_vehicle_moved( map_self, dst.z() + vsmz );
    }
    ccb::domains::maps::refresh_vehicle_in_shared_views( map_self, veh, old_submap, src_submap );
    return true;
}
