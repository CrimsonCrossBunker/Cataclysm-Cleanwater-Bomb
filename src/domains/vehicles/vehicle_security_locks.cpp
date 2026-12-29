#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <climits>
#include <string>
#include <vector>

#include "domains/character/character.h"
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
    const bool any_locked = is_locked || std::any_of( parts.begin(), parts.end(),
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
                                   veh.has_part( "SECURITY" ) ||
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

} // namespace ccb::internal::vehicle_split
