#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/items/item_crafting_ops.h"
#include "item.h"
#include "domains/map/line.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_subtile_ray_internal.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map.h"

namespace
{

const fault_id fault_broken_window( "fault_broken_window" );
const itype_id itype_car_key_fob( "car_key_fob" );
const vpart_id vpart_door_elock( "door_elock" );
const vpart_id vpart_door_lock( "door_lock" );

bool cover_protects_part( const vehicle &veh, const vehicle_part &cover,
                          const vehicle_part &vp, const Character *who,
                          const bool check_cargo_lids )
{
    if( cover.removed || cover.is_fake || !cover.is_available() || cover.open ||
        cover.mount_level != vp.mount_level ) {
        return false;
    }
    const vpart_info &cvpi = cover.info();
    if( !cvpi.has_flag( "LOCKABLE_DOOR" ) ) {
        return false;
    }
    if( cvpi.has_flag( "ENGINE_HOOD" ) ) {
        return veh.hood_covers_part( cover, vp );
    }
    if( !cover.locked ) {
        return false;
    }
    const bool protect_door_lock = vp.info().has_flag( "DOOR_LOCKING" ) ||
                                   vp.info().has_flag( "DOOR_ELOCKING" );
    if( protect_door_lock && cover.mount == vp.mount ) {
        return true;
    }
    if( check_cargo_lids && vp.info().has_flag( VPFLAG_CARGO ) &&
        ( cover.mount == vp.mount || cover.precalc[0] == vp.precalc[0] ) &&
        ( cvpi.id.str().find( "trunk" ) != std::string::npos ||
          cvpi.has_flag( "OPAQUE" ) || who == nullptr ) ) {
        return true;
    }
    return false;
}

bool has_locked_adjacent_trunk_lid( const vehicle &veh, const int trunk_level,
                                    const point_rel_ms &trunk_mount )
{
    const int max_gap = std::max( 1, veh.grid_scale );
    for( int idx = 0; idx < veh.part_count(); ++idx ) {
        const vehicle_part &lid = veh.parts[idx];
        if( lid.removed || lid.is_fake || !lid.is_available() || lid.open || !lid.locked ||
            lid.mount_level != trunk_level ) {
            continue;
        }
        const std::string &lid_id = lid.info().id.str();
        if( !string_starts_with( lid_id, "door_trunk" ) &&
            !string_starts_with( lid_id, "hddoor_trunk" ) &&
            !string_starts_with( lid_id, "hatchback_trunk" ) &&
            !string_starts_with( lid_id, "door_shutter" ) ) {
            continue;
        }
        if( std::abs( lid.mount.x() - trunk_mount.x() ) <= max_gap &&
            std::abs( lid.mount.y() - trunk_mount.y() ) <= max_gap &&
            !veh.has_broken_window_for_part( idx ) ) {
            return true;
        }
    }
    return false;
}

} // namespace

void vehicle::set_old_owner( const faction_id &temp_owner )
{
    theft_time = calendar::now( world() );
    old_owner = temp_owner;
}

void vehicle::remove_old_owner()
{
    theft_time = std::nullopt;
    old_owner = faction_id::NULL_ID();
}

void vehicle::set_owner( const faction_id &new_owner )
{
    owner = new_owner;
}

faction_id vehicle::get_owner() const
{
    return owner;
}

faction_id vehicle::get_old_owner() const
{
    return old_owner;
}

bool vehicle::has_owner() const
{
    return !owner.is_null();
}

bool vehicle::has_old_owner() const
{
    return !old_owner.is_null();
}

void vehicle::assign_electronic_key_id()
{
    if( lock_key_id != 0 ) {
        return;
    }
    lock_key_id = ( static_cast<std::uint64_t>( ccb::sim::random::range( world(), 1,
                    INT_MAX ) ) << 31 ) |
                  static_cast<std::uint64_t>( ccb::sim::random::range( world(), 1, INT_MAX ) );
    if( lock_key_id == 0 ) {
        lock_key_id = 1;
    }
}

void vehicle::lock_all_closed()
{
    for( int i = 0; i < part_count(); ++i ) {
        const vehicle_part &vp = parts[i];
        if( !vp.removed && !vp.is_fake && vp.is_available() && !vp.open &&
            vp.info().has_flag( "LOCKABLE_DOOR" ) &&
            ccb::domains::vehicles::interaction::part_has_lock( *this, i ) ) {
            ccb::domains::vehicles::interaction::lock( *this, i );
        }
    }
    if( has_electronic_lock ) {
        is_locked = true;
    }
    bool armed_security = false;
    for( const int s : speciality ) {
        vehicle_part &vp = parts[s];
        if( !vp.removed && !vp.is_fake && vp.is_available() && vp.info().has_flag( "SECURITY" ) ) {
            vp.enabled = true;
            armed_security = true;
        }
    }
    if( armed_security ) {
        is_alarm_on = false;
        for( const int e : engines ) {
            vehicle_part &ep = parts[e];
            if( !ep.removed && !ep.is_fake && ep.is_available() ) {
                ep.fault_set( ccb::internal::vehicle_split::fault_engine_immobiliser );
            }
        }
    }
}

bool vehicle::has_broken_window_for_part( int part_index ) const
{
    if( part_index < 0 || part_index >= part_count() ) {
        return false;
    }
    const vehicle_part &target = parts[part_index];
    if( target.info().has_flag( "ENGINE_HOOD" ) ) {
        return false;
    }
    for( const int elem : parts_at_relative( target.mount_pos3(), true, true ) ) {
        const vehicle_part &vp = parts[elem];
        if( vp.info().has_flag( VPFLAG_WINDOW ) &&
            ( vp.has_fault( fault_broken_window ) || vp.is_broken() ) ) {
            return true;
        }
    }
    if( is_subtile() && target.info().has_flag( "DOOR" ) &&
        !target.info().has_flag( "CABIN_WINDOW" ) ) {
        for( const int elem : parts_at_world_tile( target.precalc[0] ) ) {
            const vehicle_part &vp = parts[elem];
            if( !vp.removed && vp.mount_level == target.mount_level &&
                rl_dist( tripoint( vp.mount.raw(), 0 ), tripoint( target.mount.raw(), 0 ) ) <= 2 &&
                vp.info().has_flag( VPFLAG_WINDOW ) &&
                ( vp.has_fault( fault_broken_window ) || vp.is_broken() ) ) {
                return true;
            }
        }
    }
    return false;
}

namespace
{

std::vector<int> candidate_parts_for_window_query( const vehicle &veh, const int part_index )
{
    const vehicle_part &target = veh.parts[part_index];
    std::vector<int> result = veh.parts_at_relative( target.mount_pos3(), true, true );
    if( veh.is_subtile() && target.info().has_flag( "DOOR" ) &&
        !target.info().has_flag( "CABIN_WINDOW" ) ) {
        for( const int elem : veh.parts_at_world_tile( target.precalc[0] ) ) {
            const vehicle_part &vp = veh.parts[elem];
            if( !vp.removed && vp.mount_level == target.mount_level &&
                rl_dist( tripoint( vp.mount.raw(), 0 ), tripoint( target.mount.raw(), 0 ) ) <= 2 ) {
                result.push_back( elem );
            }
        }
    }
    return result;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

bool has_unbroken_window_guard_for_part( const vehicle &veh, const int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ) {
        return false;
    }
    for( const int elem : candidate_parts_for_window_query( veh, part_index ) ) {
        const vehicle_part &vp = veh.parts[elem];
        if( !vp.removed && !vp.is_broken() && vp.info().has_flag( "NEEDS_WINDOW" ) &&
            vp.info().has_flag( VPFLAG_ARMOR ) ) {
            return true;
        }
    }
    return false;
}

bool has_open_cabin_window_for_part( const vehicle &veh, const int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ) {
        return false;
    }
    for( const int elem : candidate_parts_for_window_query( veh, part_index ) ) {
        const vehicle_part &vp = veh.parts[elem];
        if( !vp.removed && !vp.is_broken() && vp.info().has_flag( "CABIN_WINDOW" ) && vp.open ) {
            return true;
        }
    }
    return false;
}

bool door_allows_melee_reach_through( const vehicle &veh, const int door_part_index )
{
    if( has_unbroken_window_guard_for_part( veh, door_part_index ) ) {
        return false;
    }
    return veh.has_broken_window_for_part( door_part_index ) ||
           has_open_cabin_window_for_part( veh, door_part_index );
}

namespace
{

constexpr double subtile_melee_clearance = 0.0625;

bool is_openable_door_for_melee( const vpart_info &vpi )
{
    return vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
           !vpi.has_flag( "ENGINE_HOOD" );
}

std::pair<double, double> world_dir_to_veh_local( const units::angle &dir,
        const point_rel_ms &world_dir )
{
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    const double wx = static_cast<double>( world_dir.x() );
    const double wy = static_cast<double>( world_dir.y() );
    return { wx *c + wy * s, -wx *s + wy * c };
}

bool segment_hits_melee_box( const double ax, const double ay, const double bx, const double by,
                             const double cx, const double cy, const double hx, const double hy,
                             double &t_hit )
{
    const double dx = bx - ax;
    const double dy = by - ay;
    double tmin = 0.0;
    double tmax = 1.0;
    const auto clip_axis = [&]( double origin, double delta, double center, double half ) {
        if( std::abs( delta ) < 1e-6 ) {
            return origin >= center - half && origin <= center + half;
        }
        double t1 = ( center - half - origin ) / delta;
        double t2 = ( center + half - origin ) / delta;
        if( t1 > t2 ) {
            std::swap( t1, t2 );
        }
        tmin = std::max( tmin, t1 );
        tmax = std::min( tmax, t2 );
        return tmin <= tmax;
    };
    if( !clip_axis( ax, dx, cx, hx ) || !clip_axis( ay, dy, cy, hy ) ) {
        return false;
    }
    t_hit = tmin;
    return true;
}

std::pair<double, double> resolve_melee_endpoint_local( const vehicle &veh,
        const tripoint_rel_ms &rel, const Creature *who, const double scale )
{
    const Character *const ch = who != nullptr ? who->as_character() : nullptr;
    const int seat = ch != nullptr ? veh.find_passenger_part( *ch ) : -1;
    if( seat >= 0 && veh.parts[seat].precalc[0] == rel ) {
        return { veh.parts[seat].mount.x() / scale, veh.parts[seat].mount.y() / scale };
    }
    for( const int idx : veh.parts_at_world_tile( rel ) ) {
        const vehicle_part &vp = veh.parts[idx];
        if( !vp.removed && !vp.is_fake && vp.is_available() && vp.mount_level == rel.z() &&
            vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
            return { vp.mount.x() / scale, vp.mount.y() / scale };
        }
    }
    const auto [lx, ly] = world_dir_to_veh_local( veh.pivot_rotation[0], rel.xy() );
    return { lx + veh.pivot_anchor[0].x() / scale, ly + veh.pivot_anchor[0].y() / scale };
}

int find_melee_blocker_one_way( const vehicle &veh, const map &here,
                                const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                                const Creature *attacker, const Creature *target,
                                tripoint_bub_ms &out_blocker_pos )
{
    const tripoint_bub_ms origin_bub = veh.pos_bub( here );
    const tripoint_rel_ms from_rel = from - origin_bub;
    const tripoint_rel_ms to_rel = to - origin_bub;
    if( !veh.is_subtile() ) {
        for( const int idx : veh.parts_at_relative( to_rel, true, false ) ) {
            const vehicle_part &vp = veh.parts[idx];
            if( vp.removed || vp.is_fake || vp.is_broken() ||
                !vp.info().has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            const bool is_door = is_openable_door_for_melee( vp.info() );
            if( ( is_door && !vp.open && !door_allows_melee_reach_through( veh, idx ) ) ||
                ( !is_door && !vp.info().has_flag( VPFLAG_BOARDABLE ) ) ) {
                out_blocker_pos = to;
                return idx;
            }
        }
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, veh.grid_scale ) );
    const auto [fx, fy] = resolve_melee_endpoint_local( veh, from_rel, attacker, scale );
    const auto [tx, ty] = resolve_melee_endpoint_local( veh, to_rel, target, scale );
    int best_idx = -1;
    double best_t = 1e9;
    for( int obs_idx = 0; obs_idx < static_cast<int>( veh.parts.size() ); ++obs_idx ) {
        const vehicle_part &ovp = veh.parts[obs_idx];
        if( ovp.removed || ovp.is_fake || ovp.is_broken() || ovp.mount_level != to_rel.z() ) {
            continue;
        }
        const vpart_info &ovpi = ovp.info();
        const bool is_door = is_openable_door_for_melee( ovpi );
        const bool is_guard = ovpi.has_flag( "NEEDS_WINDOW" ) && ovpi.has_flag( VPFLAG_ARMOR ) &&
                              !ccb::internal::vehicle_subtile::mount_has_open_door_local(
                                  veh, ovp.mount, ovp.mount_level );
        const bool is_wall = ( ovpi.has_flag( VPFLAG_OBSTACLE ) &&
                               !ovpi.has_flag( VPFLAG_BOARDABLE ) ) || is_guard;
        if( !is_door && !is_wall ) {
            continue;
        }
        if( is_door && ( ovp.open || door_allows_melee_reach_through( veh, obs_idx ) ) ) {
            continue;
        }
        if( !is_door && ovpi.has_flag( VPFLAG_WINDOW ) && !is_guard &&
            !has_unbroken_window_guard_for_part( veh, obs_idx ) &&
            ( ovp.open != 0 || ovp.has_fault( fault_broken_window ) ) ) {
            continue;
        }
        const double ox = static_cast<double>( ovp.mount.x() ) / scale;
        const double oy = static_cast<double>( ovp.mount.y() ) / scale;
        const point osz = veh.effective_sub_size( ovp );
        const double hx = osz.x / ( 2.0 * scale );
        const double hy = osz.y / ( 2.0 * scale );
        const auto gap = [&]( double x, double y ) {
            return std::max( { std::abs( x - ox ) - hx, std::abs( y - oy ) - hy, 0.0 } );
        };
        const double clr = std::max( 0.0,
                                     std::min( { subtile_melee_clearance, gap( fx, fy ), gap( tx, ty ) } ) - 1e-6 );
        double t_hit = 0.0;
        if( segment_hits_melee_box( fx, fy, tx, ty, ox, oy, hx + clr, hy + clr, t_hit ) &&
            t_hit < best_t ) {
            best_t = t_hit;
            best_idx = obs_idx;
        }
    }
    if( best_idx >= 0 ) {
        out_blocker_pos = veh.bub_part_pos( here, best_idx );
    }
    return best_idx;
}

bool is_corner_solid_for_melee( const map &here, const tripoint_bub_ms &p )
{
    if( const optional_vpart_position vp = here.veh_at( p ) ) {
        if( const std::optional<vpart_reference> obs = vp.obstacle_at_part() ) {
            if( !is_openable_door_for_melee( obs->info() ) ) {
                return true;
            }
            return !door_allows_melee_reach_through( vp->vehicle(), obs->part_index() );
        }
    }
    return !here.passable_ter_furn( p ) && !here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, p );
}

} // namespace

int find_vehicle_melee_blocker( const map &here, const tripoint_bub_ms &from,
                                const tripoint_bub_ms &to, const Creature *target,
                                tripoint_bub_ms &out_blocker_pos, const Creature *attacker )
{
    out_blocker_pos = to;
    if( from == to || from.z() != to.z() ) {
        return -1;
    }
    const optional_vpart_position vp_to = here.veh_at( to );
    const optional_vpart_position vp_from = here.veh_at( from );
    if( vp_to ) {
        const int hit = find_melee_blocker_one_way( vp_to->vehicle(), here, from, to,
                        attacker, target, out_blocker_pos );
        if( hit >= 0 ) {
            return hit;
        }
    }
    if( vp_from && ( !vp_to || &vp_from->vehicle() != &vp_to->vehicle() ) ) {
        const int hit = find_melee_blocker_one_way( vp_from->vehicle(), here, to, from,
                        target, attacker, out_blocker_pos );
        if( hit >= 0 ) {
            return hit;
        }
    }
    if( std::abs( from.x() - to.x() ) == 1 && std::abs( from.y() - to.y() ) == 1 ) {
        const tripoint_bub_ms c1( to.x(), from.y(), from.z() );
        const tripoint_bub_ms c2( from.x(), to.y(), from.z() );
        if( ( here.veh_at( c1 ) || here.veh_at( c2 ) ) &&
            is_corner_solid_for_melee( here, c1 ) && is_corner_solid_for_melee( here, c2 ) ) {
            out_blocker_pos = here.veh_at( c1 ) ? c1 : c2;
            return 0;
        }
    }
    if( !vp_to && !vp_from && has_nearby_subtile_boundary( here, from, to ) ) {
        for( const vehicle *const v :
             ccb::internal::vehicle_subtile::collect_nearby_subtile_vehicles( here, from, to ) ) {
            const int hit = find_melee_blocker_one_way( *v, here, from, to,
                            attacker, target, out_blocker_pos );
            if( hit >= 0 ) {
                return hit;
            }
        }
    }
    return -1;
}

bool is_melee_blocked_by_vehicle( const map &here, const tripoint_bub_ms &from,
                                  const tripoint_bub_ms &to, const Creature *target,
                                  const Creature *attacker )
{
    tripoint_bub_ms blocker_pos;
    if( find_vehicle_melee_blocker( here, from, to, target, blocker_pos, attacker ) >= 0 ) {
        return true;
    }
    return has_subtile_melee_barrier(
               here, from, to,
               attacker != nullptr ? attacker->as_character() : nullptr,
               target != nullptr ? target->as_character() : nullptr );
}

} // namespace ccb::domains::vehicles::subtile

bool vehicle::part_has_electronic_lock( int part_index ) const
{
    if( part_index < 0 || part_index >= part_count() ) {
        return false;
    }
    const vehicle_part &target = parts[part_index];
    if( !target.info().has_flag( "LOCKABLE_DOOR" ) ) {
        return false;
    }
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( target.precalc[0] )
                                        : parts_at_relative( target.mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = parts[elem];
        if( vp.info().has_flag( "DOOR_ELOCKING" ) && vp.is_available() ) {
            return true;
        }
    }
    return has_electronic_lock;
}

bool vehicle::has_locked_electronic_part_at( const map &here, const tripoint_bub_ms &pos ) const
{
    const tripoint_rel_ms rel = pos - pos_bub( here );
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( rel )
                                        : parts_at_relative( rel, true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = parts[elem];
        if( !vp.removed && !vp.is_fake && vp.is_available() && vp.locked &&
            part_has_electronic_lock( elem ) ) {
            return true;
        }
    }
    if( has_electronic_lock && is_locked ) {
        for( const int elem : parts_here ) {
            const vehicle_part &vp = parts[elem];
            if( !vp.removed && !vp.is_fake && vp.is_available() &&
                vp.info().has_flag( "CONTROLS" ) ) {
                return true;
            }
        }
    }
    return false;
}

bool vehicle::character_has_matching_key( const Character &who ) const
{
    if( lock_key_id == 0 ) {
        return false;
    }
    const std::string target_id = std::to_string( lock_key_id );
    return !who.items_with( [&target_id]( const item & it ) {
        return it.typeId() == itype_car_key_fob &&
               it.get_var( "vehicle_lock_id" ) == target_id;
    } ).empty();
}

bool vehicle::try_unlock_with_key( Character &who, const tripoint_bub_ms *pos )
{
    if( !character_has_matching_key( who ) ) {
        return false;
    }
    const bool any_locked = is_locked ||
                            ccb::domains::vehicles::interaction::has_active_immobilizer( *this ) ||
                            std::any_of( parts.begin(), parts.end(),
    []( const vehicle_part & vp ) {
        return !vp.removed && vp.locked;
    } );
    if( !any_locked || !handle_potential_theft( who ) ) {
        return false;
    }
    ccb::domains::vehicles::interaction::unlock( *this );
    if( pos != nullptr ) {
        sounds::sound( who.world() != nullptr ? who.world() : world(), *pos, 4,
                       sounds::sound_t::activity, _( "chirp!" ) );
    }
    who.add_msg_if_player( m_good, _( "You unlock the %s with your paired car key fob." ), name );
    return true;
}

namespace ccb::domains::vehicles::interaction
{

bool has_active_immobilizer( const vehicle &veh_self )
{
    for( const int e : veh_self.engines ) {
        const vehicle_part &ep = veh_self.parts[e];
        if( !ep.removed && !ep.is_fake && ep.is_available() && ep.has_fault_flag( "IMMOBILIZER" ) ) {
            return true;
        }
    }
    for( const int s : veh_self.speciality ) {
        const vehicle_part &sp = veh_self.parts[s];
        if( !sp.removed && !sp.is_fake && sp.is_available() && sp.info().has_flag( "SECURITY" ) &&
            sp.has_fault_flag( "IMMOBILIZER" ) ) {
            return true;
        }
    }
    return false;
}

void clear_immobilizer( vehicle &veh_self )
{
    for( const int e : veh_self.engines ) {
        vehicle_part &ep = veh_self.parts[e];
        if( !ep.removed && !ep.is_fake ) {
            ccb::domains::items::remove_fault( ep.base,
                                               ccb::internal::vehicle_split::fault_engine_immobiliser );
        }
    }
    for( const int s : veh_self.speciality ) {
        vehicle_part &sp = veh_self.parts[s];
        if( !sp.removed && !sp.is_fake && sp.info().has_flag( "SECURITY" ) ) {
            ccb::domains::items::remove_fault( sp.base,
                                               ccb::internal::vehicle_split::fault_engine_immobiliser );
        }
    }
}

bool try_lock_with_key( vehicle &veh_self, Character &who, const tripoint_bub_ms *pos )
{
    if( !veh_self.character_has_matching_key( who ) || !veh_self.handle_potential_theft( who ) ) {
        return false;
    }
    veh_self.lock_all_closed();
    if( pos != nullptr ) {
        sounds::sound( who.world() != nullptr ? who.world() : veh_self.world(), *pos, 4,
                       sounds::sound_t::activity, _( "chirp-chirp!" ) );
    }
    who.add_msg_if_player( m_good, _( "You lock the %s with your paired car key fob." ),
                           veh_self.name );
    return true;
}

} // namespace ccb::domains::vehicles::interaction

bool vehicle::is_part_locked_or_covered( int part_index, const Character *who,
        bool check_cargo_lids ) const
{
    if( part_index < 0 || part_index >= part_count() ) {
        return false;
    }
    const vehicle_part &vp = parts[part_index];
    if( vp.removed || vp.is_fake ) {
        return false;
    }
    if( !vp.is_broken() && vp.locked && !vp.open ) {
        return true;
    }
    for( int i = 0; i < part_count(); ++i ) {
        if( i != part_index && cover_protects_part( *this, parts[i], vp, who, check_cargo_lids ) ) {
            return true;
        }
    }
    return false;
}

bool vehicle::is_tile_cargo_locked_from( const map &here, const tripoint_bub_ms &pos,
        const Character *who ) const
{
    const tripoint_rel_ms rel = pos - pos_bub( here );
    const optional_vpart_position who_vp = who != nullptr
                                           ? here.veh_at( who->pos_bub( here ) )
                                           : optional_vpart_position( std::nullopt );
    const bool inside_this = who_vp && &who_vp->vehicle() == this;
    const std::vector<int> &tile_parts = is_subtile()
                                         ? parts_at_world_tile( rel )
                                         : parts_at_relative( rel, true, true );
    bool has_trunk_cargo = false;
    int trunk_level = 0;
    point_rel_ms trunk_mount = point_rel_ms::zero;
    for( const int idx : tile_parts ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || !vp.is_available() ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const std::string &id_str = vpi.id.str();
        if( vp.locked && !vp.open && vpi.has_flag( "LOCKABLE_DOOR" ) ) {
            const bool is_lid = id_str.find( "trunk" ) != std::string::npos ||
                                id_str.find( "hatch" ) != std::string::npos ||
                                string_starts_with( id_str, "door_shutter" ) ||
                                vpi.has_flag( "ENGINE_HOOD" );
            if( ( is_lid || !inside_this ) && !has_broken_window_for_part( idx ) ) {
                return true;
            }
        }
        if( vpi.has_flag( VPFLAG_CARGO ) ) {
            if( vpi.has_flag( "LOCKABLE_DOOR" ) && vp.locked && !vp.open ) {
                return true;
            }
            if( vpi.has_flag( "LOCKABLE_CARGO" ) || id_str == "trunk" ||
                id_str == "trunk_floor" || id_str == "stow_board" || id_str == "box" ) {
                has_trunk_cargo = true;
                trunk_level = vp.mount_level;
                trunk_mount = vp.mount;
            }
        }
    }
    return has_trunk_cargo && !inside_this &&
           has_locked_adjacent_trunk_lid( *this, trunk_level, trunk_mount );
}

namespace ccb::internal::vehicle_split
{

void apply_init_window_wear( vehicle &veh, const ccb::sim::WorldRuntime *wr )
{
    double total_damage = 0.0;
    int part_count = 0;
    for( const vpart_reference &vp : veh.get_all_parts() ) {
        if( !vp.part().is_fake && !vp.has_feature( VPFLAG_WINDOW ) && vp.info().durability > 0 ) {
            total_damage += vp.part().damage_percent();
            ++part_count;
        }
    }
    const double wear = part_count > 0 ? total_damage / part_count : 0.0;
    if( wear <= 0.0 ) {
        return;
    }
    const double glass_damage_chance = std::min( 1.0, wear * 2.0 );
    for( const vpart_reference &vp : veh.get_avail_parts( VPFLAG_WINDOW ) ) {
        vehicle_part &glass = vp.part();
        if( glass.is_fake || !ccb::sim::random::ratio( wr, glass_damage_chance, 1.0 ) ) {
            continue;
        }
        const double dmg = std::min( 1.0, wear * rng_float( wr, 1.0, 3.0 ) );
        const int hp = static_cast<int>( vp.info().durability * ( 1.0 - dmg ) );
        veh.set_hp( glass, std::min( glass.hp(), hp ), false );
    }
}

void apply_init_door_locks( vehicle &veh, map &placed_on, bool had_no_key )
{
    const ccb::sim::WorldRuntime *const wr = veh.world() != nullptr ? veh.world() : placed_on.world();
    const bool should_lock_doors = veh.is_locked || had_no_key || !ccb::sim::random::chance( wr, 4 );
    if( !should_lock_doors ) {
        return;
    }
    const bool prefer_electronic = veh.has_part( "DOOR_ELOCKING" ) ||
                                   veh.has_part( "CTRL_ELECTRONIC" ) ||
                                   ccb::domains::vehicles::fuel::has_engine_type( veh, fuel_type_battery, false ) ||
                                   ccb::sim::random::chance( wr, 3 );
    if( prefer_electronic ) {
        veh.has_electronic_lock = true;
        veh.assign_electronic_key_id();
        veh.key_spawn_pending = !ccb::sim::random::ratio( wr, 35, 100 );
        veh.is_locked = true;
    }
    const vpart_id &lock_vpart = veh.has_electronic_lock ? vpart_door_elock : vpart_door_lock;
    const std::string lock_flag = veh.has_electronic_lock ? "DOOR_ELOCKING" : "DOOR_LOCKING";
    const int orig_parts = static_cast<int>( veh.parts.size() );
    for( int i = 0; i < orig_parts; ++i ) {
        vehicle_part &pt = veh.parts[i];
        if( pt.removed || pt.is_fake || !pt.is_available() || pt.open ||
            !pt.info().has_flag( "LOCKABLE_DOOR" ) || veh.has_broken_window_for_part( i ) ) {
            continue;
        }
        const tripoint_rel_ms mpos = pt.mount_pos3();
        if( veh.part_with_feature( mpos, lock_flag, true ) < 0 &&
            ccb::domains::vehicles::topology::can_mount( veh, mpos, lock_vpart.obj() ).success() ) {
            const int installed = ccb::domains::vehicles::topology::install_part( veh, placed_on, mpos,
                                  lock_vpart );
            if( installed >= 0 ) {
                veh.set_hp( veh.parts[installed], lock_vpart->durability, false );
            }
        }
        veh.parts[i].locked = true;
    }
}

void apply_init_security_state( vehicle &veh, bool had_no_key )
{
    if( !veh.is_locked && !had_no_key ) {
        return;
    }
    bool has_security = false;
    for( const int s : veh.speciality ) {
        vehicle_part &vp = veh.parts[s];
        if( !vp.removed && !vp.is_fake && vp.is_available() && vp.info().has_flag( "SECURITY" ) ) {
            vp.enabled = true;
            has_security = true;
        }
    }
    if( !has_security || !had_no_key ) {
        return;
    }
    if( ccb::sim::random::chance( veh.world(), 2 ) ) {
        for( const int e : veh.engines ) {
            vehicle_part &ep = veh.parts[e];
            if( !ep.removed && !ep.is_fake && ep.is_available() ) {
                ep.fault_set( fault_engine_immobiliser );
            }
        }
    }
}

} // namespace ccb::internal::vehicle_split
