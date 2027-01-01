#include "domains/map/gates_internal.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"

namespace ccb::internal::gates_subtile
{

int try_unlock_door_part_with_key( map &here, Character &who, const tripoint_bub_ms &target,
                                   vehicle &veh, const int part_index )
{
    Character *const ch = who.as_character();
    if( ch == nullptr ) {
        return -1;
    }
    const std::vector<vehicle_part *> doors_here = veh.get_parts_at( &here, target, "LOCKABLE_DOOR",
            part_status_flag::available );
    const bool has_locked_closed = std::any_of( doors_here.begin(), doors_here.end(),
    []( const vehicle_part * d ) {
        return !d->open && d->locked;
    } );
    if( has_locked_closed && veh.try_unlock_with_key( *ch, &target ) ) {
        return ccb::domains::vehicles::interaction::next_part_to_open( veh, part_index );
    }
    return -1;
}

void report_locked_or_open_vehicle_part( map &here, Character &who, const tripoint_bub_ms &target,
        vehicle &veh, const vpart_position &vp )
{
    const std::vector<vehicle_part *> openables = veh.get_parts_at( &here, target, "OPENABLE",
            part_status_flag::available );
    const vehicle_part *locked_vp = nullptr;
    for( const vehicle_part *ovp : openables ) {
        if( !ovp->open && ovp->locked ) {
            locked_vp = ovp;
            break;
        }
    }
    if( locked_vp != nullptr ) {
        const int locked_idx = veh.index_of_part( locked_vp );
        if( veh.part_has_electronic_lock( locked_idx ) ) {
            who.add_msg_if_player( m_info,
                                   _( "That %s is electronically locked.  Use a paired car key fob or an electrohack." ),
                                   locked_vp->name() );
        } else {
            who.add_msg_if_player( m_info, _( "That %s is locked." ), locked_vp->name() );
        }
        return;
    }
    if( const std::optional<vpart_reference> openable = vp.part_with_feature( "OPENABLE", true ) ) {
        const std::string name = openable->info().name();
        if( veh.part( openable->part_index() ).locked ) {
            who.add_msg_if_player( m_info, _( "That %s is locked." ), name );
        } else {
            who.add_msg_if_player( m_info, _( "That %s is already open." ), name );
        }
    }
}

namespace
{

bool is_near_subtile_vehicle( const map &here, const vehicle &v,
                              const tripoint_bub_ms &a, const tripoint_bub_ms &b )
{
    if( !v.is_subtile() ) {
        return false;
    }
    const tripoint_bub_ms orig = v.pos_bub( here );
    const int scale = std::max( 1, v.grid_scale );
    const int rad_x = std::max( std::abs( v.mount_min.x() ), std::abs( v.mount_max.x() ) );
    const int rad_y = std::max( std::abs( v.mount_min.y() ), std::abs( v.mount_max.y() ) );
    const int max_rad = ( rad_x + rad_y ) / scale + 2;
    return std::max( std::abs( a.x() - orig.x() ), std::abs( a.y() - orig.y() ) ) <= max_rad ||
           std::max( std::abs( b.x() - orig.x() ), std::abs( b.y() - orig.y() ) ) <= max_rad;
}

bool is_subtile_door_or_curtain_target( const vehicle &veh, const doors::opening &started )
{
    if( started.vehicle_part < 0 || started.vehicle_part >= veh.part_count() ) {
        return false;
    }
    const vpart_info &vpi = veh.part( started.vehicle_part ).info();
    if( ccb::domains::vehicles::subtile::is_openable_door_part( vpi ) ) {
        return true;
    }
    return started.result == open_tile_result::OPEN_VEHICLE_SINGLE &&
           vpi.has_flag( VPFLAG_CURTAIN );
}

vehicle *pick_primary_subtile_vehicle( map &here, const Character &who,
                                       const tripoint_bub_ms &who_pos,
                                       const tripoint_bub_ms &target )
{
    const optional_vpart_position vp_who = here.veh_at( who_pos );
    const optional_vpart_position vp_target = here.veh_at( target );
    if( vp_who && vp_who->vehicle().is_subtile() &&
        vp_who->vehicle().find_passenger_part( who ) >= 0 ) {
        return &vp_who->vehicle();
    }
    if( vp_target && vp_target->vehicle().is_subtile() ) {
        return &vp_target->vehicle();
    }
    if( vp_who && vp_who->vehicle().is_subtile() ) {
        return &vp_who->vehicle();
    }
    return nullptr;
}

std::pair<vehicle *, int> resolve_subtile_door_for_open( map &here, const Character &who,
        const tripoint_bub_ms &who_pos, const tripoint_bub_ms &target )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;
    using ccb::domains::vehicles::subtile::subtile_world_tile_cell;

    vehicle *veh = pick_primary_subtile_vehicle( here, who, who_pos, target );
    int dir_door = -1;
    if( who_pos != target && who_pos.z() == target.z() ) {
        step_actor_ctx ctx;
        ctx.ch = &who;
        ctx.allow_interior_slide = false;
        ctx.allow_threshold_step = false;
        ctx.assume_inside_if_on_boardable = false;
        const subtile_step_plan plan = evaluate_vehicle_step( here, who_pos, target, ctx );
        if( plan.verdict == step_verdict::blocked_door && plan.target_vehicle != nullptr &&
            plan.blocker_part_idx >= 0 &&
            plan.blocker_part_idx < plan.target_vehicle->part_count() &&
            ( veh == nullptr || plan.target_vehicle == veh ) ) {
            if( vehicle *const live = vehicle::find_vehicle_by_uid(
                                          here, plan.target_vehicle->uid().get_value() ) ) {
                veh = live;
                dir_door = plan.blocker_part_idx;
            }
        }
    }
    if( dir_door < 0 && veh != nullptr ) {
        dir_door = veh->find_directional_door_part( who, target.xy() - who_pos.xy(), true );
    }
    if( dir_door >= 0 || who_pos.z() != target.z() ) {
        return { veh, dir_door };
    }
    const int z_min = std::max( -OVERMAP_DEPTH, target.z() - 1 );
    const int z_max = std::min( OVERMAP_HEIGHT, target.z() + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const level_cache *const zcache = here.get_cache_lazy( z );
        if( zcache == nullptr ) {
            continue;
        }
        for( vehicle *const v : zcache->vehicle_list ) {
            if( v == nullptr || v == veh ||
                ( z != target.z() && !v->has_multi_z_parts ) ||
                !is_near_subtile_vehicle( here, *v, who_pos, target ) ) {
                continue;
            }
            if( who_pos == target ) {
                const subtile_world_tile_cell *const cell =
                    v->find_world_tile_cell( target - v->pos_bub( here ) );
                if( cell == nullptr || !cell->has_closed_door ) {
                    continue;
                }
            }
            const int cand =
                v->find_directional_door_part( who, target.xy() - who_pos.xy(), true );
            if( cand >= 0 ) {
                return { v, cand };
            }
        }
    }
    return { veh, -1 };
}

int find_closed_curtain_at_mount( const vehicle &veh, const tripoint_rel_ms &mount_pos3 )
{
    for( const int elem : veh.parts_at_relative( mount_pos3, true, false ) ) {
        if( elem < 0 || elem >= veh.part_count() ) {
            continue;
        }
        const vehicle_part &cvp = veh.part( elem );
        if( !cvp.removed && !cvp.is_fake && cvp.is_available() && cvp.open == 0 &&
            cvp.info().has_flag( VPFLAG_CURTAIN ) ) {
            return elem;
        }
    }
    return -1;
}

vehicle *find_nearby_subtile_vehicle_for_finish( map &here, const Character &who,
        const tripoint_bub_ms &who_pos, const tripoint_bub_ms &target,
        const doors::opening &started )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;

    if( who_pos != target ) {
        step_actor_ctx ctx;
        ctx.ch = &who;
        ctx.allow_interior_slide = false;
        ctx.allow_threshold_step = false;
        ctx.assume_inside_if_on_boardable = false;
        const subtile_step_plan plan = evaluate_vehicle_step( here, who_pos, target, ctx );
        if( plan.verdict == step_verdict::blocked_door && plan.target_vehicle != nullptr &&
            plan.blocker_part_idx == started.vehicle_part ) {
            if( vehicle *const live = vehicle::find_vehicle_by_uid(
                                          here, plan.target_vehicle->uid().get_value() ) ) {
                return live;
            }
        }
    }
    const int z_min = std::max( -OVERMAP_DEPTH, target.z() - 1 );
    const int z_max = std::min( OVERMAP_HEIGHT, target.z() + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const level_cache *const zcache = here.get_cache_lazy( z );
        if( zcache == nullptr ) {
            continue;
        }
        for( vehicle *const v : zcache->vehicle_list ) {
            if( v == nullptr || ( z != target.z() && !v->has_multi_z_parts ) ||
                !is_near_subtile_vehicle( here, *v, who_pos, target ) ||
                !is_subtile_door_or_curtain_target( *v, started ) ) {
                continue;
            }
            const vehicle_part &cand_vp = v->part( started.vehicle_part );
            if( cand_vp.removed || cand_vp.is_fake || !cand_vp.is_available() ||
                cand_vp.open != 0 || cand_vp.locked ) {
                continue;
            }
            const int dir_door =
                v->find_directional_door_part( who, target.xy() - who_pos.xy(), true );
            if( dir_door == started.vehicle_part ||
                ( dir_door >= 0 && dir_door < v->part_count() &&
                  v->part( dir_door ).mount_pos3() == cand_vp.mount_pos3() ) ) {
                return v;
            }
        }
    }
    return nullptr;
}

} // namespace

bool try_begin_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                  doors::opening &out_opening )
{
    const tripoint_bub_ms who_pos = who.pos_bub( here );
    const auto [veh, dir_door] = resolve_subtile_door_for_open( here, who, who_pos, target );
    if( veh == nullptr || dir_door < 0 || dir_door >= veh->part_count() ||
        !ccb::domains::vehicles::subtile::is_openable_door_part( veh->part( dir_door ).info() ) ) {
        return false;
    }
    const int64_t vid = veh->uid().get_value();
    if( !veh->handle_potential_theft( who ) ) {
        out_opening = {};
        return true;
    }
    vehicle *const rveh = vehicle::find_vehicle_by_uid( here, vid );
    if( rveh == nullptr || dir_door >= rveh->part_count() ) {
        out_opening = {};
        return true;
    }
    const vehicle_part &door_vp = rveh->part( dir_door );
    if( door_vp.removed || door_vp.is_fake || !door_vp.is_available() || door_vp.open != 0 ) {
        out_opening = {};
        return true;
    }
    const bool outside = rveh->find_passenger_part( who ) < 0;
    if( !outside ) {
        if( const int curtain_idx = find_closed_curtain_at_mount( *rveh, door_vp.mount_pos3() );
            curtain_idx >= 0 ) {
            out_opening = { open_tile_result::OPEN_VEHICLE_SINGLE, curtain_idx };
            return true;
        }
    }
    if( door_vp.locked ) {
        const tripoint_bub_ms door_pos = rveh->bub_part_pos( here, dir_door );
        if( !rveh->try_unlock_with_key( who, &door_pos ) || rveh->part( dir_door ).locked ) {
            if( rveh->part_has_electronic_lock( dir_door ) ) {
                const char *const elock_msg =
                    _( "That %s is electronically locked.  "
                       "Use a paired car key fob or an electrohack." );
                who.add_msg_if_player( m_info, elock_msg, door_vp.name() );
            } else {
                who.add_msg_if_player( m_info, _( "That %s is locked." ), door_vp.name() );
            }
            out_opening = {};
            return true;
        }
    }
    if( outside && rveh->part( dir_door ).info().has_flag( "OPENCLOSE_INSIDE" ) ) {
        who.add_msg_if_player( m_info, _( "That %s can only be opened from the inside." ),
                               rveh->part( dir_door ).name() );
        out_opening = {};
        return true;
    }
    const open_tile_result open_res = outside ? open_tile_result::OPEN_VEHICLE_ALL
                                      : open_tile_result::OPEN_VEHICLE_SINGLE;
    out_opening = { open_res, dir_door };
    return true;
}

bool try_finish_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                   const doors::opening &started, bool &out_result )
{
    if( started.result != open_tile_result::OPEN_VEHICLE_SINGLE &&
        started.result != open_tile_result::OPEN_VEHICLE_ALL ) {
        return false;
    }
    const tripoint_bub_ms who_pos = who.pos_bub( here );
    vehicle *veh = pick_primary_subtile_vehicle( here, who, who_pos, target );
    if( ( veh == nullptr || !is_subtile_door_or_curtain_target( *veh, started ) ) &&
        who_pos.z() == target.z() ) {
        if( vehicle *const found = find_nearby_subtile_vehicle_for_finish(
                                       here, who, who_pos, target, started ) ) {
            veh = found;
        }
    }
    if( veh == nullptr || !is_subtile_door_or_curtain_target( *veh, started ) ) {
        return false;
    }

    const vehicle_part &door_vp = veh->part( started.vehicle_part );
    if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
        door_vp.open == 0 && !door_vp.locked ) {
        who.add_msg_if_player( _( "You open the %1$s's %2$s." ), veh->name, door_vp.name() );
        if( started.result == open_tile_result::OPEN_VEHICLE_ALL ) {
            ccb::domains::vehicles::interaction::open_all_at( *veh, here, started.vehicle_part );
        } else {
            ccb::domains::vehicles::interaction::open( *veh, here, started.vehicle_part );
        }
        out_result = true;
    } else {
        out_result = false;
    }
    return true;
}

const vehicle_part *find_locked_door_at( map &m, vehicle &veh, const tripoint_bub_ms &lockp )
{
    const std::vector<vehicle_part *> doors_here = veh.get_parts_at( &m, lockp, "LOCKABLE_DOOR",
            part_status_flag::available );
    for( const vehicle_part *door_vp : doors_here ) {
        if( !door_vp->open && door_vp->locked ) {
            return door_vp;
        }
    }
    return nullptr;
}

bool try_unlock_vehicle_door_with_key( map &m, Creature &who, vehicle &veh,
                                       const tripoint_bub_ms &lockp,
                                       const vehicle_part *locked_door_vp )
{
    if( locked_door_vp == nullptr ) {
        return false;
    }
    Character *const ch = who.as_character();
    if( ch != nullptr && veh.try_unlock_with_key( *ch, &lockp ) ) {
        who.mod_moves( -90 );
        return true;
    }
    ( void )m;
    return false;
}

bool has_key_unlockable_door_at( const map &m, const vehicle &veh, const tripoint_bub_ms &lockp,
                                 const Creature &who )
{
    const Character *const ch = who.as_character();
    if( ch == nullptr || !veh.character_has_matching_key( *ch ) ) {
        return false;
    }
    const tripoint_rel_ms rel = lockp - veh.pos_bub( m );
    const std::vector<int> &parts_here = veh.is_subtile()
                                         ? veh.parts_at_world_tile( rel )
                                         : veh.parts_at_relative( rel, true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &door_vp = veh.part( elem );
        if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
            door_vp.info().has_flag( "LOCKABLE_DOOR" ) && !door_vp.open && door_vp.locked ) {
            return true;
        }
    }
    return false;
}

} // namespace ccb::internal::gates_subtile
