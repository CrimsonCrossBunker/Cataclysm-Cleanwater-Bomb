#include <calendar.h>
#include <coordinates.h>
#include <enums.h>
#include <algorithm>
#include <cstdlib>

#include "domains/character/player_session_state.h"
#include "grab.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "flag.h"
#include "item_uid.h"
#include "json.h"
#include "sim/prompts/item_prompt_port.h"
#include "line.h"
#include "mapdata.h"
#include "pathfinding.h"
#include "vehicle_uid.h"
#include "cata_assert.h"
#include "debug.h"
#include "domains/game/game_internal.h"
#include "map.h"
#include "messages.h"
#include "monster.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "tileray.h"
#include "translations.h"
#include "units.h"
#include "units_utility.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

namespace
{
grabbed_object capture_grab( const Character &who, const map &here,
                             const tripoint_bub_ms &target )
{
    grabbed_object result;
    result.position = here.get_abs( target );
    if( !here.inbounds( target ) ) {
        return result;
    }
    if( who.get_grab_type() == object_type::FURNITURE ) {
        result.furniture = here.furn( target ).id();
    } else if( const auto vp = here.veh_at( target ) ) {
        result.vehicle_id = vp->vehicle().uid().get_value();
        if( who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE ) {
            if( const auto tiedown = vp->part_with_feature( "FURNITURE_TIEDOWN", true ) ) {
                result.part_id = tiedown->part().get_base().uid().get_value();
                result.furniture = furn_str_id( tiedown->part().get_base().get_var( "tied_down_furniture" ) );
            }
        } else {
            result.part_id = vp->vehicle().part( vp->part_index() ).get_base().uid().get_value();
        }
    }
    return result;
}

std::optional<tripoint_bub_ms> grab_position( const Character &who, map &here,
        tripoint_bub_ms target )
{
    if( !here.inbounds( target ) || target.z() != who.pos_bub().z() ||
        rl_dist( target, who.pos_bub() ) != 1 ) {
        return std::nullopt;
    }
    if( !here.veh_at( target ) && !here.has_furn( target ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, target ) ||
            here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, who.pos_bub() ) ) {
            target.z() += 1;
        } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, target ) ||
                   here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, who.pos_bub() ) ) {
            target.z() -= 1;
        }
    }
    return here.inbounds( target ) ? std::make_optional( target ) : std::nullopt;
}

std::optional<vpart_reference> selected_grab_part( map &here, const grab_selection &choice,
        bool after_split = false )
{
    const auto vp = here.veh_at( here.get_bub( choice.position ) );
    if( !vp || ( !after_split && vp->vehicle().uid().get_value() != choice.vehicle_id ) ) {
        return std::nullopt;
    }
    for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
        if( !part.part().removed && part.part().get_base().uid().get_value() == choice.part_id &&
            part.pos_abs() == choice.position ) {
            return part;
        }
    }
    return std::nullopt;
}
} // namespace

bool grabbed_object::matches( const Character &who, const map &here ) const
{
    const auto target = who.pos_bub( here ) + who.body_state().grab_point;
    if( who.get_grab_type() == object_type::NONE || !here.inbounds( target ) ) {
        return false;
    }
    if( who.get_grab_type() == object_type::FURNITURE ) {
        return !furniture.is_null() && furniture.is_valid() && position == here.get_abs( target ) &&
               !here.veh_at( target ) && here.furn( target ).id() == furniture;
    }
    const auto vp = here.veh_at( target );
    if( !vp || vehicle_id == 0 || part_id == 0 ||
        vp->vehicle().uid().get_value() != vehicle_id ) {
        return false;
    }
    for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
        if( !part.part().removed && part.part().get_base().uid().get_value() == part_id &&
            part.pos_abs() == here.get_abs( target ) ) {
            return who.get_grab_type() == object_type::VEHICLE ||
                   ( who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE &&
                     part.part().info().has_flag( "FURNITURE_TIEDOWN" ) &&
                     !furniture.is_null() && furniture.is_valid() &&
                     part.part().get_base().get_var( "tied_down_furniture" ) == furniture.str() );
        }
    }
    return false;
}

void grabbed_object::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "position", position );
    out.member( "vehicle", vehicle_id );
    out.member( "part", part_id );
    out.member( "furniture", furniture );
    out.end_object();
}

void grabbed_object::deserialize( const JsonObject &data )
{
    data.read( "position", position );
    data.read( "vehicle", vehicle_id );
    data.read( "part", part_id );
    data.read( "furniture", furniture );
}

void Character::grab( object_type type, const tripoint_rel_ms &point )
{
    if( mind_.player_session != nullptr ) {
        ccb::domains::character::refresh_grab_memory( *this, false );
    }
    ++body_state_.grab_generation_;
    body_state_.grab_type = type;
    body_state_.grab_point = type == object_type::NONE ? tripoint_rel_ms::zero : point;
    mind_.path_settings->avoid_rough_terrain = type != object_type::NONE;
    body_state_.grab_target.reset();
    if( type != object_type::NONE ) {
        ccb::sim::WorldRuntime *const wr = world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &here = wr->current_map();
        ccb::domains::character::rebind_grab( *this,  here, pos_bub() + point );
    }
    if( mind_.player_session != nullptr ) {
        ccb::domains::character::refresh_grab_memory( *this );
    }
}

void ccb::domains::character::rebind_grab( Character &char_self,  map &here, const tripoint_bub_ms &target )
{
    if( char_self.body_state().grab_type != object_type::NONE ) {
        char_self.body_state().grab_target = capture_grab( char_self, here, target );
    }
}

bool ccb::domains::character::grab_matches( const Character &char_self,  const map &here )
{
    return char_self.body_state().grab_target ? char_self.body_state().grab_target->matches( char_self, here ) :
           capture_grab( char_self, here, char_self.pos_bub( here ) + char_self.body_state().grab_point ).matches( char_self, here );
}

bool ccb::domains::character::validate_grab( Character &char_self,  map &here )
{
    // Old saves did not record an identity. Bind once, when their map is ready.
    if( !char_self.body_state().grab_target && char_self.body_state().grab_type != object_type::NONE ) {
        ccb::domains::character::rebind_grab( char_self,  here, char_self.pos_bub( here ) + char_self.body_state().grab_point );
    }
    return ccb::domains::character::grab_matches( char_self,  here );
}

int ccb::domains::character::grabbed_vehicle_part( const Character &char_self,  const map &here )
{
    if( !char_self.body_state().grab_target || !char_self.body_state().grab_target->matches( char_self, here ) || char_self.body_state().grab_target->vehicle_id == 0 ) {
        return -1;
    }
    const auto vp = here.veh_at( char_self.pos_bub( here ) + char_self.body_state().grab_point );
    for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
        if( part.part().get_base().uid().get_value() == char_self.body_state().grab_target->part_id ) {
            return part.part_index();
        }
    }
    return -1;
}

void ccb::domains::character::invalidate_grabbed_furniture( Character &char_self,  const tripoint_abs_ms &position )
{
    if( char_self.body_state().grab_type == object_type::FURNITURE &&
        ( char_self.body_state().grab_target ? char_self.body_state().grab_target->position == position : char_self.pos_abs() + char_self.body_state().grab_point == position ) ) {
        char_self.body_state().grab_target.emplace();
        char_self.body_state().grab_target->position = position;
    }
}

void grab_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "release", release );
    out.member( "position", position );
    out.member( "vehicle", vehicle_id );
    out.member( "part", part_id );
    out.member( "furniture", furniture );
    out.member( "separate_grid", separate_grid );
    out.member( "loaded_furniture", loaded_furniture );
    out.member( "allow_theft", allow_theft );
    out.end_object();
}

void grab_selection::deserialize( const JsonObject &data )
{
    data.read( "release", release );
    data.read( "position", position, true );
    data.read( "vehicle", vehicle_id );
    data.read( "part", part_id );
    data.read( "furniture", furniture );
    data.read( "separate_grid", separate_grid );
    data.read( "loaded_furniture", loaded_furniture );
    data.read( "allow_theft", allow_theft );
}

std::optional<grab_selection> query_grab( Character &who, map &here,
        const tripoint_bub_ms &target )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    grab_selection choice;
    if( who.get_grab_type() != object_type::NONE || target == who.pos_bub() ) {
        choice.release = true;
        choice.position = who.pos_abs();
        return choice;
    }
    const auto position = grab_position( who, here, target );
    if( !position ) {
        return std::nullopt;
    }
    choice.position = here.get_abs( *position );
    if( const auto vp = here.veh_at( *position ) ) {
        vehicle &veh = vp->vehicle();
        choice.vehicle_id = veh.uid().get_value();
        choice.part_id = veh.part( vp->part_index() ).get_base().uid().get_value();
        if( vp.part_with_feature( VPFLAG_WALL_MOUNTED, false ) ) {
            who.add_msg_if_player( m_info, _( "You can't move that, it's attached to the wall." ) );
            return std::nullopt;
        }
        const bool foreign_owner = veh.has_owner() && !veh.is_owned_by( who );
        const std::string owner_name = foreign_owner ? veh.get_owner_name() : std::string();
        const std::string vehicle_name = veh.name;
        const bool needs_split = veh.is_powergrid() && veh.part_count() > 1;
        const auto tiedown = vp->has_loaded_furniture() ?
                             vp->part_with_feature( "FURNITURE_TIEDOWN", true ) : std::nullopt;
        const furn_str_id loaded( tiedown ? tiedown->part().get_base().get_var( "tied_down_furniture" ) :
                                  "" );
        const int64_t tiedown_id = tiedown ? tiedown->part().get_base().uid().get_value() : 0;
        // Keep values across modal UI, never a vehicle/part reference that a
        // network refresh may replace while the player is choosing.
        if( foreign_owner ) {
            choice.allow_theft = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                     who, "grab::foreign_vehicle",
                                     string_format(
                                         _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                         owner_name ) );
            if( !lifetime || !choice.allow_theft ) {
                return std::nullopt;
            }
        }
        if( needs_split ) {
            choice.separate_grid = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                       who, "grab::separate_grid",
                                       _( "That's part of a power grid.  Separate it from the grid so you can move it?" ) );
            if( !lifetime || !choice.separate_grid ) {
                return std::nullopt;
            }
        }
        if( loaded.is_valid() && ccb::sim::prompts::confirm_actor_yn_or_decline(
                who, "grab::loaded_furniture",
                string_format( _( "Grab %1$s on %2$s?" ),
                               loaded->name(), vehicle_name ) ) ) {
            choice.loaded_furniture = true;
            choice.furniture = loaded;
            choice.part_id = tiedown_id;
        }
        if( !lifetime ) {
            return std::nullopt;
        }
    } else if( here.has_furn( *position ) && here.furn( *position ).obj().is_movable() ) {
        choice.furniture = here.furn( *position ).id();
        ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
        const std::string warning = wr != nullptr ?
                                    ccb::domains::game::local_faction_action_warning( *wr, who ) : std::string();
        if( !warning.empty() ) {
            choice.allow_theft = ccb::sim::prompts::confirm_actor_yn_or_decline(
                                     who, "grab::faction_warning", warning );
            if( !lifetime || !choice.allow_theft ) {
                return std::nullopt;
            }
        }
    } else {
        who.add_msg_if_player( m_info, _( "There's nothing to grab there!" ) );
        return std::nullopt;
    }
    return choice;
}

bool execute_grab( Character &who, map &here, const grab_selection &choice )
{
    if( who.mind().activity ) {
        return false;
    }
    if( choice.release ) {
        const auto position = who.pos_bub() + who.body_state().grab_point;
        if( who.get_grab_type() == object_type::NONE ) {
            who.add_msg_if_player( _( "You get a hold of yourself." ) );
        } else if( const auto vp = here.veh_at( position ) ) {
            who.add_msg_if_player( _( "You release the %s." ), vp->vehicle().name );
        } else if( here.has_furn( position ) ) {
            who.add_msg_if_player( _( "You release the %s." ), here.furnname( position ) );
        }
        who.grab( object_type::NONE );
        return true;
    }
    if( who.get_moves() <= 0 || who.get_grab_type() != object_type::NONE || who.is_mounted() ||
        who.has_active_mutation( trait_id( "SHELL2" ) ) ||
        who.has_active_mutation( trait_id( "SHELL3" ) ) ||
        who.has_flag( json_character_flag( "TEMPORARY_SHAPESHIFT_NO_HANDS" ) ) ||
        !here.inbounds( choice.position ) ) {
        return false;
    }
    const tripoint_bub_ms position = here.get_bub( choice.position );
    const auto reachable = grab_position( who, here, tripoint_bub_ms( position.xy(),
                                          who.pos_bub().z() ) );
    if( !reachable || *reachable != position ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto operator_position = who.pos_abs();
    if( choice.vehicle_id != 0 ) {
        auto part = selected_grab_part( here, choice );
        if( !part || part->part_with_feature( VPFLAG_WALL_MOUNTED, false ) ||
            ( part->vehicle().has_owner() && !part->vehicle().is_owned_by( who ) && !choice.allow_theft ) ||
            ( part->vehicle().is_powergrid() && part->vehicle().part_count() > 1 && !choice.separate_grid ) ) {
            return false;
        }
        if( choice.loaded_furniture &&
            ( !part->part().info().has_flag( "FURNITURE_TIEDOWN" ) || !choice.furniture.is_valid() ||
              part->part().get_base().get_var( "tied_down_furniture" ) != choice.furniture.str() ) ) {
            return false;
        }
        if( !part->vehicle().handle_potential_theft( who, false, false ) || !lifetime ) {
            return false;
        }
        part = selected_grab_part( here, choice );
        if( !part || who.mind().activity || who.pos_abs() != operator_position ) {
            return false;
        }
        if( part->vehicle().is_powergrid() && part->vehicle().part_count() > 1 ) {
            ccb::domains::character::pause( who );
            if( !lifetime ) {
                return false;
            }
            part = selected_grab_part( here, choice );
            if( !part || who.mind().activity || who.pos_abs() != operator_position ) {
                return false;
            }
            ccb::domains::vehicles::topology::separate_from_grid( part->vehicle(),  here, part->mount_pos(), who );
            part = selected_grab_part( here, choice, true );
            if( !part ) {
                return false;
            }
        }
        if( !lifetime || who.mind().activity || who.pos_abs() != operator_position ||
            ( choice.loaded_furniture &&
              part->part().get_base().get_var( "tied_down_furniture" ) != choice.furniture.str() ) ) {
            return false;
        }
        const auto boarded = here.veh_at( who.pos_bub() );
        if( !choice.loaded_furniture && boarded && &boarded->vehicle() == &part->vehicle() &&
            !empty( part->vehicle().get_avail_parts( VPFLAG_OBSTACLE ) ) ) {
            who.add_msg_if_player( m_info, _( "You can't move the %s while you're boarding it." ),
                                   part->vehicle().name );
            return false;
        }
        who.grab( choice.loaded_furniture ? object_type::FURNITURE_ON_VEHICLE : object_type::VEHICLE,
                  position - who.pos_bub() );
        who.add_msg_if_player( _( "You grab the %s." ),
                               choice.loaded_furniture ? choice.furniture->name() : part->vehicle().name );
    } else {
        ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
        if( choice.part_id != 0 || choice.loaded_furniture || choice.separate_grid ||
            here.veh_at( position ) || here.furn( position ).id() != choice.furniture ||
            !here.furn( position ).obj().is_movable() || wr == nullptr ||
            !ccb::domains::game::warn_character_maybe_anger_local_faction(
                *wr, who, true, false, choice.allow_theft ) ) {
            return false;
        }
        who.grab( object_type::FURNITURE, position - who.pos_bub() );
        who.add_msg_if_player( ccb::domains::maps::can_move_furniture( here,  position, &who ) ?
                               _( "You grab the %s." ) : _( "You grab the %s. It feels really heavy." ),
                               here.furnname( position ) );
    }
    return true;
}

namespace
{
bool grabbed_veh_move_stairs_impl( Character &who, const tripoint_rel_ms &dp );
bool grabbed_veh_move_impl( Character &who, const tripoint_rel_ms &dp );
} // namespace

namespace ccb::domains::game
{

bool grabbed_veh_move_helper( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp,
                              bool stairs_move )
{
    return grabbed_veh_move_helper( wr, wr.u(), dp, stairs_move );
}

bool grabbed_veh_move_stairs( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return grabbed_veh_move_stairs( wr, wr.u(), dp );
}

bool grabbed_veh_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return grabbed_veh_move( wr, wr.u(), dp );
}

bool grabbed_veh_move_helper( ccb::sim::WorldRuntime & /*wr*/, Character &who,
                              const tripoint_rel_ms &dp, bool stairs_move )
{
    if( stairs_move ) {
        return grabbed_veh_move_stairs_impl( who, dp );
    }
    return grabbed_veh_move_impl( who, dp );
}

bool grabbed_veh_move_stairs( ccb::sim::WorldRuntime & /*wr*/, Character &who,
                              const tripoint_rel_ms &dp )
{
    return grabbed_veh_move_stairs_impl( who, dp );
}

bool grabbed_veh_move( ccb::sim::WorldRuntime & /*wr*/, Character &who, const tripoint_rel_ms &dp )
{
    return grabbed_veh_move_impl( who, dp );
}

} // namespace ccb::domains::game

namespace
{
bool grabbed_veh_move_stairs_impl( Character &who, const tripoint_rel_ms &dp )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( who.get_grab_type() != object_type::VEHICLE || !ccb::domains::character::validate_grab( who,  here ) ) {
        who.grab( object_type::NONE );
        return false;
    }
    const character_action_guard lifetime( who );
    tripoint_rel_ms new_dp = dp; // FIXME. We should be passed a copy not a reference.
    const optional_vpart_position grabbed_vehicle_vp = here.veh_at( who.pos_bub(
                here ) + who.body_state().grab_point );
    if( !grabbed_vehicle_vp ) {
        // The vehicle may have been unloaded while changing z-levels.  Clear
        // the grab state so the next movement does not use a stale grab point.
        who.add_msg_if_player( m_info, _( "No vehicle at grabbed point." ) );
        who.grab( object_type::NONE );
        return false;
    }
    vehicle *grabbed_vehicle = &grabbed_vehicle_vp->vehicle();
    if( !grabbed_vehicle ) {
        who.grab( object_type::NONE );
        return false;
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( *(grabbed_vehicle) );
    const int max_str_req = grabbed_vehicle->total_mass( here ) / 10_kilogram;
    int str = ccb::domains::character::get_arm_str( who );
    const bool going_up_stairs = dp.z() > 0;
    if( str < max_str_req && going_up_stairs ) {
        who.grab( object_type::NONE );
        who.add_msg_if_player( _( "You fail to lift the %s up the stairs." ),
                               grabbed_vehicle->disp_name() );
        return false;
    }

    // We need to adjust dp so that the vehicle is fully placed away from us, but also we need to check the tiles.
    // So first let's see what area our vehicle even covers...
    std::set<point_rel_ms> part_positions;
    for( const vpart_reference &some_part : grabbed_vehicle->get_all_parts() ) {
        part_positions.insert( some_part.mount_pos() );
    }

    // Dumb iteration for checking width. I feel like we've got better code for this...
    bool width_greater_than_0 = false;
    bool length_greater_than_0 = false;
    // horrible. don't do this.
    point maximums;
    point minimums;

    for( const point_rel_ms &checked_pos : part_positions ) {
        maximums.x = std::max( maximums.x, checked_pos.x() );
        maximums.y = std::max( maximums.y, checked_pos.y() );
        minimums.x = std::min( minimums.x, checked_pos.x() );
        minimums.y = std::min( minimums.y, checked_pos.y() );

        if( checked_pos.x() != 0 ) {
            width_greater_than_0 = true;
        }
        if( checked_pos.y() != 0 ) {
            length_greater_than_0 = true;
        }
        if( width_greater_than_0 && length_greater_than_0 ) {
            who.grab( object_type::NONE );
            who.add_msg_if_player( _( "The %s is too wide to get through the stairs." ),
                                   grabbed_vehicle->disp_name() );
            return false;
        }
    }

    // double horrible. help, I am being written by an incompetent. You're not supposed to stuff x values into the y value!!
    const point x_bounds = {minimums.x, maximums.x};
    const point y_bounds = {minimums.y, maximums.y};
    // Let's get safe: Blow the game the hell up if we've put the wrong value somewhere that matters.
    cata_assert( maximums.x >= 0 && maximums.y >= 0 && x_bounds.y >= 0 && y_bounds.y >= 0 );
    cata_assert( minimums.x <= 0 && minimums.y <= 0 && x_bounds.x <= 0 && y_bounds.x <= 0 );

    // I **think** we can just use y for moving dp? since we're going to always orientate the vehicle facing away from the player,
    // width will never touch us and never need us to move the center point.
    // In fact, we can just use the minimum value. The maximum values will stick out, but can't touch us (by definition)
    if( y_bounds.x < 0 ) {
        point_rel_ms diff_from_player_pos = dp.xy() - who.body_state().grab_point.xy();
        if( diff_from_player_pos.x() > 0 ) {
            diff_from_player_pos.x() = diff_from_player_pos.x() + std::abs( y_bounds.x );
        } else if( diff_from_player_pos.x() < 0 ) {
            diff_from_player_pos.x() = diff_from_player_pos.x() - std::abs( y_bounds.x );
        } else if( diff_from_player_pos.y() > 0 ) {
            diff_from_player_pos.y() = diff_from_player_pos.y() + std::abs( y_bounds.x );
        } else if( diff_from_player_pos.y() < 0 ) {
            diff_from_player_pos.y() = diff_from_player_pos.y() - std::abs( y_bounds.x );
        }

        new_dp = dp + diff_from_player_pos;
    }

    // Needs to adjust dp to account for vehicle size. e.g. we don't want to put a 1x3 bike right next to us, it'll clip through us!
    // Also we need to change rotation of the vehicle so it always faces away from our current pos. (allowing a degree of choice in how you push/pull something up stairs
    // But we can't turn it while down there, and we can't turn it after putting it up? (I think??)
    const std::string vehicle_name = grabbed_vehicle->disp_name();
    ccb::domains::maps::displace_vehicle( here,  *grabbed_vehicle, new_dp );
    // TODO: Vehicle should angle away.
    ccb::domains::maps::rebuild_vehicle_level_caches( here );

    // FIXME? Update our grab position instead?
    if( !lifetime ) {
        return true;
    }
    who.grab( object_type::NONE );
    who.add_msg_if_player( _( "You finish dragging the %s past the stairs." ), vehicle_name );

    return true;
}
} // namespace

namespace
{
struct grabbed_veh_move_intent {
    tripoint_rel_ms dp_veh;
    tripoint_rel_ms next_grab;
    bool zigzag = false;
    bool pushing = false;
    bool pulling = false;
    bool sideways_only = false;
};

grabbed_veh_move_intent classify_grabbed_veh_move( Character &who, const tripoint_rel_ms &dp,
        const tripoint_rel_ms &prev_grab )
{
    grabbed_veh_move_intent res;
    res.dp_veh = -prev_grab;
    res.next_grab = prev_grab;
    if( dp == prev_grab ) {
        res.dp_veh = dp;
        res.pushing = true;
    } else if( std::abs( dp.x() + res.dp_veh.x() ) != 2 &&
               std::abs( dp.y() + res.dp_veh.y() ) != 2 ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "grabbed_veh_move: SIDEWAYS dp=(%d,%d) grab=(%d,%d)->(%d,%d)",
                       dp.x(), dp.y(), prev_grab.x(), prev_grab.y(),
                       -( dp.x() + res.dp_veh.x() ), -( dp.y() + res.dp_veh.y() ) );
        who.body_state().grab_point = -( dp + res.dp_veh );
        res.sideways_only = true;
        return res;
    } else if( ( dp.x() == prev_grab.x() || dp.y() == prev_grab.y() ) &&
               res.next_grab.x() != 0 && res.next_grab.y() != 0 ) {
        res.dp_veh.x() = dp.x() == -res.dp_veh.x() ? 0 : res.dp_veh.x();
        res.dp_veh.y() = dp.y() == -res.dp_veh.y() ? 0 : res.dp_veh.y();
        res.next_grab = -res.dp_veh;
        res.zigzag = true;
    } else {
        res.next_grab = -dp;
        res.pulling = true;
    }
    add_msg_debug( debugmode::DF_ACTIVITY,
                   "grabbed_veh_move: %s dp=(%d,%d) grab=(%d,%d) dp_veh=(%d,%d) next_grab=(%d,%d)",
                   res.pushing ? "PUSH" : res.pulling ? "PULL" : res.zigzag ? "ZIGZAG" : "???",
                   dp.x(), dp.y(), prev_grab.x(), prev_grab.y(),
                   res.dp_veh.x(), res.dp_veh.y(), res.next_grab.x(), res.next_grab.y() );
    return res;
}

bool check_grabbed_veh_strength( Character &who, map &here, vehicle *grabbed_vehicle,
                                 const tripoint_rel_ms &dp, const bool veh_has_solid,
                                 const bool veh_single_tile,
                                 const character_action_guard &lifetime, const int64_t vehicle_id,
                                 bool &bad_veh_angle, bool &back_of_vehicle )
{
    ccb::domains::vehicles::kinematics::invalidate_mass( *grabbed_vehicle );
    const int max_str_req = grabbed_vehicle->total_mass( here ) / 10_kilogram;
    int str_req = 0;
    const int str = ccb::domains::character::get_arm_str( who );
    bool invalid_veh_turndir = false;
    bool invalid_veh_face = false;

    const bool valid_wheels =
        ccb::domains::vehicles::kinematics::valid_wheel_config( *grabbed_vehicle, here );
    if( valid_wheels ) {
        if( veh_has_solid && !veh_single_tile &&
            ccb::domains::vehicles::kinematics::steering_effectiveness( *grabbed_vehicle, here ) > 0 ) {
            tileray my_dir;
            my_dir.init( dp.xy() );
            const units::angle face_delta = angle_delta( grabbed_vehicle->face.dir(), my_dir.dir() );
            tileray my_pos_dir;
            const tripoint_rel_ms my_angle = who.pos_bub( here ) - grabbed_vehicle->pos_bub( here );
            my_pos_dir.init( my_angle.xy() );
            back_of_vehicle = ( angle_delta( grabbed_vehicle->face.dir(), my_pos_dir.dir() ) > 90_degrees );
            invalid_veh_face = ( face_delta > vehicles::steer_increment * 2 - 1_degrees &&
                                 face_delta < 180_degrees - vehicles::steer_increment * 2 + 1_degrees );
            invalid_veh_turndir = ( normalize( angle_delta( grabbed_vehicle->turn_dir,
                                               grabbed_vehicle->face.dir() ), 180_degrees ) >
                                    vehicles::steer_increment * 4 - 1_degrees );
            bad_veh_angle = invalid_veh_face || invalid_veh_turndir;
            str_req = bad_veh_angle ? max_str_req :
                      ccb::domains::vehicles::kinematics::drag_str_req_at( *grabbed_vehicle, here,
                              grabbed_vehicle->pos_bub( here ) );
        } else {
            str_req = ccb::domains::vehicles::kinematics::drag_str_req_at( *grabbed_vehicle, here,
                      grabbed_vehicle->pos_bub( here ) );
        }
    } else {
        str_req = max_str_req;
    }

    if( str_req <= str ) {
        if( str_req == max_str_req ) {
            sounds::sound( here.world(), grabbed_vehicle->pos_bub( here ), str_req * 2,
                           sounds::sound_t::movement, _( "a scraping noise." ), true, "misc", "scraping" );
        }
        who.mod_moves( -to_moves<int>( 4_seconds ) * str_req / std::max( 1, str ) );
        ccb::domains::character::burn_energy_all( who, -200 * str_req / std::max( 1, str ) );
        const int ex = dice( who.world(),  1, 6 ) - 1 + str_req;
        if( ex > str + 1 ) {
            who.add_msg_if_player( m_bad, _( "You strain yourself to move the %s!" ), grabbed_vehicle->name );
            who.mod_moves( -to_moves<int>( 2_seconds ) );
            who.mod_pain( 1 );
            if( !lifetime || !vehicle::find_vehicle_by_uid( here, vehicle_id ) ) {
                return false;
            }
        } else if( ex >= str ) {
            who.add_msg_if_player( _( "It takes some time to move the %s." ), grabbed_vehicle->name );
            who.mod_moves( -to_moves<int>( 2_seconds ) );
        }
        return true;
    }
    if( invalid_veh_face ) {
        who.add_msg_if_player( m_bad, _( "The %s is at too sharp an angle to move like this!" ),
                               grabbed_vehicle->name );
    }
    if( invalid_veh_turndir ) {
        who.add_msg_if_player( m_bad, _( "The %s is steered too far to move like this!" ),
                               grabbed_vehicle->name );
    }
    if( !bad_veh_angle ) {
        who.add_msg_if_player( m_bad, _( "You lack the strength to move the %s." ), grabbed_vehicle->name );
    }
    add_msg_debug( debugmode::DF_ACTIVITY,
                   "grabbed_veh_move: STR FAIL str_req=%d str=%d angle=%d",
                   str_req, str, bad_veh_angle ? 1 : 0 );
    who.mod_moves( -to_moves<int>( 1_seconds ) );
    return false;
}

tripoint_rel_ms compute_grabbed_veh_move_dir(
    Character &who, map &here, vehicle *grabbed_vehicle, const int grabbed_part,
    const tripoint_rel_ms &dp, const tripoint_rel_ms &md_dp_veh, const tripoint_rel_ms &md_next_grab,
    const bool veh_has_solid, const bool bad_veh_angle, const bool veh_single_tile,
    const bool pushing, const bool pulling, const bool back_of_vehicle,
    std::string &blocker_name )
{
    tileray mdir;
    mdir.init( md_dp_veh.xy() );
    const units::angle turn = normalize( mdir.dir() - grabbed_vehicle->face.dir() );
    if( grabbed_vehicle->is_on_ramp && turn == 180_degrees ) {
        who.add_msg_if_player( m_bad, _( "The %s can't be turned around while on a ramp." ),
                               grabbed_vehicle->name );
        return tripoint_rel_ms::zero;
    }
    units::angle precalc_dir = grabbed_vehicle->face.dir();
    if( veh_has_solid && !bad_veh_angle && !veh_single_tile ) {
        const units::angle abs_turn_delta =
            angle_delta( grabbed_vehicle->face.dir(), grabbed_vehicle->turn_dir );
        if( abs_turn_delta != 0_degrees ) {
            const int clockwise = std::abs( normalize( grabbed_vehicle->face.dir() + abs_turn_delta ).value() -
                                            normalize( grabbed_vehicle->turn_dir ).value() ) < 0.1 ? 1 : -1;
            units::angle turn_delta = abs_turn_delta * clockwise;
            if( ( pushing && !back_of_vehicle ) || ( pulling && back_of_vehicle ) ) {
                turn_delta *= -1;
            }
            grabbed_vehicle->turn_dir = normalize( grabbed_vehicle->face.dir() + turn_delta );
            grabbed_vehicle->face = tileray( grabbed_vehicle->turn_dir );
            precalc_dir = grabbed_vehicle->face.dir();
        }
    } else if( !veh_has_solid || veh_single_tile ) {
        ccb::domains::vehicles::kinematics::turn( *grabbed_vehicle, turn );
        grabbed_vehicle->face = tileray( grabbed_vehicle->turn_dir );
        precalc_dir = mdir.dir();
    }
    ccb::domains::vehicles::topology::precalc_mounts( *grabbed_vehicle, 1, precalc_dir,
            ccb::domains::vehicles::kinematics::pivot_point( *grabbed_vehicle, here ) );
    grabbed_vehicle->pos -= ccb::domains::vehicles::kinematics::pivot_displacement( *grabbed_vehicle ).raw();

    const tripoint_bub_ms new_part_pos = grabbed_vehicle->pos_bub( here ) +
                                         grabbed_vehicle->part( grabbed_part ).precalc[1];
    const tripoint_bub_ms expected_pos = who.pos_bub( here ) + dp + md_next_grab;
    tripoint_rel_ms actual_dir = tripoint_rel_ms( ( expected_pos - new_part_pos ).xy(), 0 );

    bool actual_diff = false;
    const tripoint_rel_ms skip = pushing ? who.body_state().grab_point : dp;
    if( veh_has_solid ) {
        bool no_player_collision = false;
        while( !no_player_collision ) {
            no_player_collision = true;
            for( const vpart_reference &vp : grabbed_vehicle->get_all_parts() ) {
                if( grabbed_vehicle->pos_bub( here ) +
                    vp.part().precalc[1] + actual_dir == who.pos_bub( here ) + skip ) {
                    no_player_collision = false;
                    break;
                }
            }
            if( !no_player_collision ) {
                actual_dir += who.body_state().grab_point;
                actual_diff = true;
            }
        }
        if( actual_diff ) {
            who.add_msg_if_player( _( "You let go of the %s as it turns." ), grabbed_vehicle->disp_name() );
            who.grab( object_type::NONE );
            who.body_state().grab_point = tripoint_rel_ms::zero;
        }
    }
    const tripoint_abs_ms player_prev = who.pos_abs();
    who.setpos( here, tripoint_bub_ms::zero, false );
    std::vector<veh_collision> colls;
    const bool failed =
        ccb::domains::vehicles::collision::collision( *grabbed_vehicle, here, colls, actual_dir, true );
    who.setpos( player_prev );
    if( !colls.empty() ) {
        blocker_name = colls.front().target_name;
    }
    return failed ? tripoint_rel_ms::invalid : actual_dir;
}

bool finish_grabbed_veh_displacement( Character &who, map &here, vehicle *grabbed_vehicle,
                                      const tripoint_rel_ms &final_dp_veh, const int64_t vehicle_id,
                                      const character_action_guard &lifetime )
{
    ccb::domains::maps::displace_vehicle( here, *grabbed_vehicle, final_dp_veh );
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    if( !lifetime ) {
        return true;
    }
    grabbed_vehicle = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( grabbed_vehicle ) {
        ccb::domains::maps::level_vehicle( here, *grabbed_vehicle );
        grabbed_vehicle = vehicle::find_vehicle_by_uid( here, vehicle_id );
        if( !lifetime || !grabbed_vehicle ) {
            return true;
        }
        ccb::domains::vehicles::kinematics::check_falling_or_floating( *grabbed_vehicle );
        if( grabbed_vehicle->is_falling ) {
            who.add_msg_if_player( _( "You let go of the %1$s as it starts to fall." ),
                                   grabbed_vehicle->disp_name() );
            who.grab( object_type::NONE );
            who.body_state().grab_point = tripoint_rel_ms::zero;
            here.set_seen_cache_dirty( grabbed_vehicle->pos_bub( here ) );
            return true;
        }
    } else {
        debugmsg( "Grabbed vehicle disappeared" );
        return false;
    }

    std::vector<int64_t> wheels;
    for( int index : grabbed_vehicle->wheelcache ) {
        wheels.push_back( grabbed_vehicle->part( index ).get_base().uid().get_value() );
    }
    for( int64_t wheel : wheels ) {
        if( ccb::sim::random::chance( who.world(),  2 ) ) {
            for( const vpart_reference &part : grabbed_vehicle->get_all_parts() ) {
                if( part.part().get_base().uid().get_value() == wheel ) {
                    const auto position = part.pos_bub( here );
                    ccb::domains::vehicles::collision::handle_trap( *grabbed_vehicle, &here, position, part.part() );
                    break;
                }
            }
            if( !lifetime ) {
                return true;
            }
            grabbed_vehicle = vehicle::find_vehicle_by_uid( here, vehicle_id );
            if( !grabbed_vehicle ) {
                who.grab( object_type::NONE );
                return true;
            }
        }
    }
    return false;
}

bool grabbed_veh_move_impl( Character &who, const tripoint_rel_ms &dp )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( who.get_grab_type() != object_type::VEHICLE || !ccb::domains::character::validate_grab( who, here ) ) {
        who.grab( object_type::NONE );
        return false;
    }
    const character_action_guard lifetime( who );
    const auto operator_position = who.pos_abs();
    const auto generation = ccb::domains::character::grab_generation( who );

    const optional_vpart_position grabbed_vehicle_vp = here.veh_at( who.pos_bub(
                here ) + who.body_state().grab_point );
    if( !grabbed_vehicle_vp ) {
        who.add_msg_if_player( m_info, _( "No vehicle at grabbed point." ) );
        who.grab( object_type::NONE );
        return false;
    }
    vehicle *grabbed_vehicle = &grabbed_vehicle_vp->vehicle();
    const int64_t vehicle_id = grabbed_vehicle->uid().get_value();
    const int grabbed_part = ccb::domains::character::grabbed_vehicle_part( who, here );
    const int64_t part_id = grabbed_vehicle->part( grabbed_part ).get_base().uid().get_value();
    if( !grabbed_vehicle->handle_potential_theft( who, false,
            who.triggers_grab_theft_prompt() ) || !lifetime ) {
        return true;
    }
    if( who.pos_abs() != operator_position || ccb::domains::character::grab_generation( who ) != generation ) {
        return true;
    }
    grabbed_vehicle = vehicle::find_vehicle_by_uid( here, vehicle_id );
    const auto part_at_grab = here.veh_at( who.pos_bub() + who.body_state().grab_point );
    if( !grabbed_vehicle || !part_at_grab || &part_at_grab->vehicle() != grabbed_vehicle ||
        !ccb::domains::character::grab_matches( who, here ) ||
        ccb::domains::character::grabbed_vehicle_part( who, here ) != grabbed_part ) {
        who.grab( object_type::NONE );
        return true;
    }
    if( monster *mon = ccb::domains::vehicles::fuel::get_harnessed_animal( *grabbed_vehicle, here ) ) {
        who.add_msg_if_player( m_info, _( "You cannot move this vehicle whilst your %s is harnessed!" ),
                               mon->get_name() );
        who.grab( object_type::NONE );
        return false;
    }
    const vehicle *veh_under_player = veh_pointer_or_null( here.veh_at( who.pos_bub( here ) ) );
    if( grabbed_vehicle == veh_under_player ) {
        ccb::domains::character::rebind_grab( who, here, who.pos_bub( here ) );
        who.body_state().grab_point = -dp;
        return false;
    }

    const tripoint_rel_ms prev_grab = who.body_state().grab_point;
    const tileray initial_veh_face = grabbed_vehicle->face;
    const bool veh_has_solid = !empty( grabbed_vehicle->get_avail_parts( VPFLAG_OBSTACLE ) );
    const bool veh_single_tile = grabbed_vehicle->get_points().size() == 1;
    grabbed_veh_move_intent intent = classify_grabbed_veh_move( who, dp, prev_grab );
    if( intent.sideways_only ) {
        return false;
    }

    bool bad_veh_angle = false;
    bool back_of_vehicle = false;
    if( !check_grabbed_veh_strength( who, here, grabbed_vehicle, dp, veh_has_solid, veh_single_tile,
                                     lifetime, vehicle_id, bad_veh_angle, back_of_vehicle ) ) {
        return true;
    }
    if( !lifetime || who.pos_abs() != operator_position ||
        ccb::domains::character::grab_generation( who ) != generation ||
        who.get_grab_type() != object_type::VEHICLE ) {
        return true;
    }
    grabbed_vehicle = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !grabbed_vehicle || grabbed_part >= grabbed_vehicle->part_count() ||
        grabbed_vehicle->part( grabbed_part ).removed ||
        grabbed_vehicle->part( grabbed_part ).get_base().uid().get_value() != part_id ) {
        who.grab( object_type::NONE );
        return true;
    }

    std::string blocker_name = _( "errors in movement code" );
    tripoint_rel_ms final_dp_veh = compute_grabbed_veh_move_dir(
                                       who, here, grabbed_vehicle, grabbed_part, dp, intent.dp_veh, intent.next_grab,
                                       veh_has_solid, bad_veh_angle, veh_single_tile, intent.pushing, intent.pulling,
                                       back_of_vehicle, blocker_name );
    if( final_dp_veh == tripoint_rel_ms::invalid && intent.zigzag ) {
        final_dp_veh = compute_grabbed_veh_move_dir(
                           who, here, grabbed_vehicle, grabbed_part, dp, -prev_grab, -dp,
                           veh_has_solid, bad_veh_angle, veh_single_tile, intent.pushing, intent.pulling,
                           back_of_vehicle, blocker_name );
        intent.next_grab = -dp;
    }
    if( final_dp_veh == tripoint_rel_ms::invalid ) {
        who.add_msg_if_player( _( "The %s collides with %s." ), grabbed_vehicle->name, blocker_name );
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "grabbed_veh_move: COLLISION with '%s' dp_veh=(%d,%d)",
                       blocker_name, intent.dp_veh.x(), intent.dp_veh.y() );
        who.body_state().grab_point = prev_grab;
        grabbed_vehicle->face = initial_veh_face;
        return true;
    }
    if( who.body_state().grab_point != tripoint_rel_ms::zero ) {
        who.body_state().grab_point = intent.next_grab;
    }
    add_msg_debug( debugmode::DF_ACTIVITY,
                   "grabbed_veh_move: SUCCESS displacing veh by (%d,%d) new_grab=(%d,%d)",
                   final_dp_veh.x(), final_dp_veh.y(), intent.next_grab.x(), intent.next_grab.y() );
    return finish_grabbed_veh_displacement( who, here, grabbed_vehicle, final_dp_veh, vehicle_id,
                                            lifetime );
}
} // namespace

namespace ccb::internal::game_split
{

bool dispatch_grabbed_veh_move( Character &who, const tripoint_rel_ms &dp, bool stairs_move )
{
    if( stairs_move ) {
        return grabbed_veh_move_stairs_impl( who, dp );
    }
    return grabbed_veh_move_impl( who, dp );
}

} // namespace ccb::internal::game_split
