#include "domains/movement/grappling.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"

#include "domains/character/player_session_state.h"
#include "domains/movement/grab.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/flag.h"
#include "domains/items/item_uid.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/map/mapdata.h"
#include "domains/map/pathfinding.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/game/game_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/systems/messages.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/character.h"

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

void ccb::domains::character::rebind_grab( Character &char_self,  map &here,
        const tripoint_bub_ms &target )
{
    if( char_self.body_state().grab_type != object_type::NONE ) {
        char_self.body_state().grab_target = capture_grab( char_self, here, target );
    }
}

bool ccb::domains::character::grab_matches( const Character &char_self,  const map &here )
{
    return char_self.body_state().grab_target ? char_self.body_state().grab_target->matches( char_self,
            here ) :
           capture_grab( char_self, here,
                         char_self.pos_bub( here ) + char_self.body_state().grab_point ).matches( char_self, here );
}

bool ccb::domains::character::validate_grab( Character &char_self,  map &here )
{
    // Old saves did not record an identity. Bind once, when their map is ready.
    if( !char_self.body_state().grab_target && char_self.body_state().grab_type != object_type::NONE ) {
        ccb::domains::character::rebind_grab( char_self,  here,
                                              char_self.pos_bub( here ) + char_self.body_state().grab_point );
    }
    return ccb::domains::character::grab_matches( char_self,  here );
}

int ccb::domains::character::grabbed_vehicle_part( const Character &char_self,  const map &here )
{
    if( !char_self.body_state().grab_target ||
        !char_self.body_state().grab_target->matches( char_self, here ) ||
        char_self.body_state().grab_target->vehicle_id == 0 ) {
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

void ccb::domains::character::invalidate_grabbed_furniture( Character &char_self,
        const tripoint_abs_ms &position )
{
    if( char_self.body_state().grab_type == object_type::FURNITURE &&
        ( char_self.body_state().grab_target ? char_self.body_state().grab_target->position == position :
          char_self.pos_abs() + char_self.body_state().grab_point == position ) ) {
        char_self.body_state().grab_target.emplace();
        char_self.body_state().grab_target->position = position;
    }
}

void grab_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "release", release );
    out.member( "monster", monster_id );
    out.member( "character", character_id );
    out.member( "attack", attack );
    out.member( "throw_target", throw_target );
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
    data.read( "monster", monster_id );
    data.read( "character", character_id );
    data.read( "attack", attack );
    data.read( "throw_target", throw_target );
    data.read( "position", position, true );
    data.read( "vehicle", vehicle_id );
    data.read( "part", part_id );
    data.read( "furniture", furniture );
    data.read( "separate_grid", separate_grid );
    data.read( "loaded_furniture", loaded_furniture );
    data.read( "allow_theft", allow_theft );
}

std::optional<grab_selection> query_object_grab( Character &who, map &here,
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
    ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    const bool is_local_actor = wr != nullptr && wr->primary_character() == &who;
    const auto confirm_actor_choice = [&]( const char *const choice_id, const std::string & msg,
    bool & out_pending ) {
        out_pending = false;
        if( !is_local_actor ) {
            return false;
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, ccb::protocol::ChoiceSpec::confirm( choice_id, msg, false ) );
        if( ans == nullptr ) {
            out_pending = ccb::sim::active_choice_session( wr ) != nullptr &&
                          ccb::sim::active_choice_session( wr )->has_pending_choice();
            return false;
        }
        return ans->confirmed;
    };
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
        bool pending = false;
        if( foreign_owner ) {
            choice.allow_theft = confirm_actor_choice(
                                     "grab::foreign_vehicle",
                                     string_format(
                                         _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                         owner_name ),
                                     pending );
            if( !lifetime || !choice.allow_theft ) {
                return std::nullopt;
            }
        }
        if( needs_split ) {
            choice.separate_grid = confirm_actor_choice(
                                       "grab::separate_grid",
                                       _( "That's part of a power grid.  Separate it from the grid so you can move it?" ),
                                       pending );
            if( !lifetime || !choice.separate_grid ) {
                return std::nullopt;
            }
        }
        if( loaded.is_valid() ) {
            const bool grab_loaded = confirm_actor_choice(
                                         "grab::loaded_furniture",
                                         string_format( _( "Grab %1$s on %2$s?" ),
                                                 loaded->name(), vehicle_name ),
                                         pending );
            if( pending || !lifetime ) {
                return std::nullopt;
            }
            if( grab_loaded ) {
                choice.loaded_furniture = true;
                choice.furniture = loaded;
                choice.part_id = tiedown_id;
            }
        }
        if( !lifetime ) {
            return std::nullopt;
        }
    } else if( here.has_furn( *position ) && here.furn( *position ).obj().is_movable() ) {
        choice.furniture = here.furn( *position ).id();
        const std::string warning = wr != nullptr ?
                                    ccb::domains::game::local_faction_action_warning( *wr, who ) : std::string();
        if( !warning.empty() ) {
            bool pending = false;
            choice.allow_theft = confirm_actor_choice(
                                     "grab::faction_warning", warning, pending );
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

bool execute_object_grab( Character &who, map &here, const grab_selection &choice )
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
            ccb::domains::vehicles::topology::separate_from_grid( part->vehicle(),  here, part->mount_pos(),
                    who );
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
