#include "activities/activity_actor.h"
#include "activities/activity_type.h"
#include "domains/movement/grab.h"
#include "activities/tool_activity_target.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/event.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/safecracking.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather_type.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const furn_str_id furn_f_crate_o( "f_crate_o" );
static const furn_str_id furn_f_safe_c( "f_safe_c" );
static const furn_str_id furn_f_safe_o( "f_safe_o" );
static const proficiency_id proficiency_prof_safecracking( "prof_safecracking" );
static const skill_id skill_traps( "traps" );

namespace io
{
template<>
std::string enum_to_string<open_tile_result>( open_tile_result data )
{
    switch( data ) {
            // *INDENT-OFF*
        case open_tile_result::OPEN_DOOR: return "OPEN_DOOR";
        case open_tile_result::OPEN_VEHICLE_SINGLE: return "OPEN_VEHICLE_SINGLE";
        case open_tile_result::OPEN_VEHICLE_ALL: return "OPEN_VEHICLE_ALL";
            // *INDENT-ON*
        default:
            cata_fatal( "Invalid based_on_type in enum_to_string" );
    }
}
template<>
std::string enum_to_string<close_tile_result>( close_tile_result data )
{
    switch( data ) {
            // *INDENT-OFF*
        case close_tile_result::CLOSE_DOOR: return "CLOSE_DOOR";
        case close_tile_result::CLOSE_VEHICLE: return "CLOSE_VEHICLE";
            // *INDENT-ON*
        default:
            cata_fatal( "Invalid based_on_type in enum_to_string" );
    }
}
} // namespace io

void open_gate_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void open_gate_activity_actor::finish( player_activity &act, Character &who )
{
    gates::open_gate( target_map( who ), placement );
    act.set_to_null();
}

void open_gate_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves_total );
    jsout.member( "placement", placement );

    jsout.end_object();
}

std::unique_ptr<activity_actor> open_gate_activity_actor::deserialize( JsonValue &jsin )
{
    open_gate_activity_actor actor( 0, tripoint_bub_ms::zero );

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves_total );
    data.read( "placement", actor.placement );

    return actor.clone();
}

void open_tile_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = doors::opening_moves();
    act.moves_left = act.moves_total;
    map &here = target_map( who );
    if( !tile_location ) {
        if( const std::optional<ccb::protocol::world_coord> wc =
                ccb::sim::prompts::choose_adjacent_highlight_action( here, _( "Open where?" ),
                    pgettext( "no door, gate, curtain, etc.", "There is nothing that can be opened nearby." ),
                    ACTION_OPEN, false ) ) {
            tile_location = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
    }
    if( !tile_location ) {
        act.set_to_null();
        return;
    }
    const doors::opening started = doors::begin_open( here, who, *tile_location );
    open_success = started.result;
    opened_vehicle_part = started.vehicle_part;
    if( open_success == open_tile_result::OPEN_FAIL ) {
        act.set_to_null();
    }
}

void open_tile_activity_actor::finish( player_activity &act, Character &who )
{
    if( tile_location ) {
        doors::finish_open( target_map( who ), who, *tile_location, { open_success, opened_vehicle_part } );
    }
    act.set_to_null();
}

void open_tile_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "tile_location", tile_location );
    jsout.member( "open_success", open_success );
    jsout.member( "opened_vehicle_part", opened_vehicle_part );

    jsout.end_object();
}

std::unique_ptr<activity_actor> open_tile_activity_actor::deserialize( JsonValue &jsin )
{
    open_tile_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "tile_location", actor.tile_location );
    data.read( "open_success", actor.open_success );
    data.read( "opened_vehicle_part", actor.opened_vehicle_part );

    return actor.clone();
}

bool close_tile_activity_actor::close_immediately( Character &who, const tripoint_bub_ms &target )
{
    close_tile_activity_actor door( target );
    player_activity pending( door );
    door.start( pending, who );
    if( pending.is_null() ) {
        return false;
    }
    who.mod_moves( -pending.moves_total );
    door.finish( pending, who );
    return true;
}

void close_tile_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = 90; // TODO: Vary this? Based on strength, broken legs, and so on.
    map &here = target_map( who );

    const bool inside = !here.is_outside( who.pos_bub() );
    const tripoint_bub_ms closep = tile_location;
    target_location = here.get_abs( closep );

    if( !here.inbounds( closep ) || !here.inbounds( who.pos_abs() ) ||
        who.pos_bub().z() != closep.z() ||
        square_dist( who.pos_bub().xy(), closep.xy() ) > 1 || who.is_dead_state() ) {
        act.set_to_null();
        return;
    }

    if( doors::check_mon_blocking_door( who, here.get_abs( closep ) ) ) {
        act.set_to_null();
        return;
    }

    if( optional_vpart_position vp = here.veh_at( closep ) ) {
        // There is a vehicle part here; see if it has anything that can be closed
        vehicle *const veh = &vp->vehicle();
        const int vpart = vp->part_index();
        closed_vehicle_part = ccb::domains::vehicles::interaction::next_part_to_close( *(veh),  vpart,
            veh_pointer_or_null( here.veh_at( who.pos_bub() ) ) != veh );
        const int inside_closable = ccb::domains::vehicles::interaction::next_part_to_close( *(veh),  vpart );
        const int openable = ccb::domains::vehicles::interaction::next_part_to_open( *(veh),  vpart );
        if( closed_vehicle_part >= 0 ) {
            if( !veh->handle_potential_theft( who ) ) {
                act.set_to_null();
                return;
            }
            if( ccb::domains::vehicles::interaction::can_close( *(veh),  closed_vehicle_part, who ) ) {
                vehicle_uid = veh->uid().get_value();
                part_uid = veh->part( veh->get_non_fake_part( closed_vehicle_part ) ).get_base().uid().get_value();
                close_success = close_tile_result::CLOSE_VEHICLE;
                act.moves_left = act.moves_total;
                return;
            }
        } else if( inside_closable >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s can only be closed from the inside." ),
                                   veh->part( inside_closable ).name() );
        } else if( openable >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s is already closed." ),
                                   veh->part( openable ).name() );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot close the %s." ), veh->part( vpart ).name() );
        }
        act.set_to_null();
        return;
    } else if( here.furn( closep ) == furn_f_crate_o ) {
        who.add_msg_if_player( m_info, _( "You'll need to construct a seal to close the crate!" ) );
        act.set_to_null();
        return;
    } else if( !here.close_door( closep, inside, true ) ) {
        if( here.close_door( closep, true, true ) ) {
            who.add_msg_if_player( m_info,
                                   _( "You cannot close the %s from outside.  You must be inside the building." ),
                                   here.name( closep ) );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot close the %s." ), here.name( closep ) );
        }
        act.set_to_null();
        return;
    } else {
        map_stack items_in_way = here.i_at( closep );
        // Scoot up to 25 liters of items out of the way
        if( here.furn( closep ) != furn_f_safe_o && !items_in_way.empty() ) {
            const units::volume max_nudge = 25_liter;

            const auto toobig = std::find_if( items_in_way.begin(), items_in_way.end(),
            [&max_nudge]( const item & it ) {
                return it.volume() > max_nudge;
            } );
            if( toobig != items_in_way.end() ) {
                who.add_msg_if_player( m_info, _( "The %s is too big to just nudge out of the way." ),
                                       toobig->tname() );
                act.set_to_null();
                return;
            } else if( items_in_way.stored_volume() > max_nudge ) {
                who.add_msg_if_player( m_info, _( "There is too much stuff in the way." ) );
                act.set_to_null();
                return;
            }
            act.moves_total += std::min( items_in_way.stored_volume() / ( max_nudge / 50 ), 100 );
        }
        close_success = close_tile_result::CLOSE_DOOR;
    }

    act.moves_left = act.moves_total;
}

void close_tile_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms closep = target_location ? here.get_bub( *target_location ) : tile_location;
    if( !here.inbounds( closep ) || !here.inbounds( who.pos_abs() ) ||
        who.pos_bub().z() != closep.z() ||
        square_dist( who.pos_bub().xy(), closep.xy() ) > 1 || who.is_dead_state() ) {
        act.set_to_null();
        return;
    }
    const bool inside = !here.is_outside( who.pos_bub() );
    map_stack items_in_way = here.i_at( closep );

    if( close_success == close_tile_result::CLOSE_FAIL ) {
        debugmsg( "invalid close_tile_activity_actor finish state" );
        act.set_to_null();
        return;
    }

    if( close_success == close_tile_result::CLOSE_VEHICLE ) {
        optional_vpart_position vp = here.veh_at( closep );
        if( !vp || vehicle_uid <= 0 || part_uid <= 0 ||
            vp->vehicle().uid().get_value() != vehicle_uid ) {
            act.set_to_null();
            return;
        }
        vehicle *const veh = &vp->vehicle();
        int target_part = -1;
        for( int index = 0; index < veh->part_count(); ++index ) {
            const vehicle_part &part = veh->part( index );
            if( !part.removed && !part.is_fake && part.get_base().uid().get_value() == part_uid ) {
                target_part = index;
                break;
            }
        }
        const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub() ) ) != veh;
        const int closing_part = ccb::domains::vehicles::interaction::next_part_to_close( *(veh),  vp->part_index(), outside );
        if( target_part < 0 || closing_part < 0 ||
            veh->get_non_fake_part( closing_part ) != target_part || !ccb::domains::vehicles::interaction::can_close( *(veh),  closing_part, who ) ) {
            act.set_to_null();
            return;
        }
        who.add_msg_if_player( _( "You close the %1$s's %2$s." ), veh->name,
                               veh->part( closing_part ).name() );
        // close vehicle part
        ccb::domains::vehicles::interaction::close( *(veh),  here, closing_part );
    } else if( close_success == close_tile_result::CLOSE_DOOR ) {

        const std::string door_name = ccb::domains::maps::obstacle_name( here,  closep );
        who.add_msg_if_player( _( "You close the %s." ), door_name );
        here.close_door( closep, inside, false );
        // push items if necessary
        if( !items_in_way.empty() ) {
            who.add_msg_if_player( m_info, _( "You push the %s out of the way." ),
                                   items_in_way.size() == 1 ? items_in_way.only_item().tname() : _( "stuff" ) );

            if( here.has_flag( ter_furn_flag::TFLAG_NOITEM, closep ) ) {
                // Just plopping items back on their origin square will displace them to adjacent squares
                // since the door is closed now.
                for( item &elem : items_in_way ) {
                    here.add_item_or_charges( closep, elem );
                }
                here.i_clear( closep );
            }
        }
    }
    act.set_to_null();
}

void close_tile_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "tile_location", tile_location );
    jsout.member( "close_success", close_success );
    jsout.member( "closed_vehicle_part", closed_vehicle_part );
    jsout.member( "target_location", target_location );
    jsout.member( "vehicle_uid", vehicle_uid );
    jsout.member( "part_uid", part_uid );

    jsout.end_object();
}

std::unique_ptr<activity_actor> close_tile_activity_actor::deserialize( JsonValue &jsin )
{
    close_tile_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "tile_location", actor.tile_location );
    data.read( "close_success", actor.close_success );
    data.read( "closed_vehicle_part", actor.closed_vehicle_part );
    data.read( "target_location", actor.target_location );
    data.read( "vehicle_uid", actor.vehicle_uid );
    data.read( "part_uid", actor.part_uid );

    return actor.clone();
}

time_duration safecracking_activity_actor::safecracking_time( const Character &who )
{
    time_duration cracking_time = 150_minutes;
    /** @EFFECT_DEVICES decreases time needed for safe cracking */
    cracking_time -= 20_minutes * ( who.get_skill_level( skill_traps ) - 3 ) ;
    /** @EFFECT_PER decreases time needed for safe cracking */
    cracking_time -= 10_minutes * ( who.get_per() - 8 );
    cracking_time = std::max( 30_minutes, cracking_time );

    if( !who.has_proficiency( proficiency_prof_safecracking ) ) {
        cracking_time *= 3;
    }

    return cracking_time;
}

void safecracking_activity_actor::start( player_activity &act, Character &who )
{
    time_duration cracking_time = safecracking_time( who );

    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        who.add_msg_if_player( m_info, _( "You start cracking the safe." ) );
    } else {
        add_msg_if_player_sees( who, _( "%1$s starts cracking the safe." ), who.disp_name() );
    }

    add_msg_debug( debugmode::DF_ACT_SAFECRACKING, "safecracking time = %s",
                   to_string_writable( cracking_time ) );

    act.moves_total = to_moves<int>( cracking_time );
    act.moves_left = act.moves_total;
}

std::optional<tripoint_abs_ms> safecracking_activity_actor::work_location() const
{
    return target_ ? std::make_optional( target_->position ) : std::nullopt;
}

bool safecracking_activity_actor::valid_work( const Character &who, map &here )
{
    // Old activities saved only bubble coordinates. Resolve them after the
    // character and map are restored, and require a reachable locked safe.
    if( !target_ && legacy_safe_ && here.has_loaded_submap( *legacy_safe_ ) ) {
        const safe_interaction legacy{ safe_action::crack, who.pos_abs(),
                                       here.get_abs( *legacy_safe_ ), here.furn( *legacy_safe_ ).id() };
        if( legacy.matches( who, here ) ) {
            target_ = legacy;
            operator_id_ = who.getID();
            legacy_safe_.reset();
        }
    }
    return target_ && target_->action == safe_action::crack && operator_id_ == who.getID() &&
           target_->matches( who, here ) && has_safecracking_tool( who ) && can_hear_safe_lock( who );
}

bool safecracking_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const auto &proposed = static_cast<const safecracking_activity_actor &>( other );
    if( !proposed.target_ || proposed.target_->action != safe_action::crack ||
        proposed.operator_id_ != who.getID() ) {
        return false;
    }
    if( !target_ ) {
        return legacy_safe_ && target_map( who ).get_abs( *legacy_safe_ ) == proposed.target_->position;
    }
    return operator_id_ == proposed.operator_id_ && target_->origin == proposed.target_->origin &&
           target_->position == proposed.target_->position &&
           target_->furniture == proposed.target_->furniture;
}

void safecracking_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character &who )
{
    if( !target_ ) {
        const auto &proposed = static_cast<const safecracking_activity_actor &>( other );
        target_ = proposed.target_;
        operator_id_ = who.getID();
        legacy_safe_.reset();
    }
}

void safecracking_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !valid_work( who, target_map( who ) ) ) {
        act.set_to_null();
        return;
    }

    if( calendar::once_every( who.world(), 5_minutes ) ) {
        add_msg_debug( debugmode::DF_ACT_SAFECRACKING, "safecracking time left = %s",
                       to_string_writable( time_duration::from_moves( act.moves_left ) ) );
    }

    /* Split experience gain in 20 parts, each giving 5% of the total*/
    const int current_step =
        ( 100 * ( act.moves_total - act.moves_left ) / act.moves_total ) / 5;
    const int difference = current_step - exp_step ;
    if( difference > 0 ) {
        const character_action_guard lifetime( who );
        const auto identity = act.identity_generation();
        exp_step += difference;
        if( !who.has_proficiency( proficiency_prof_safecracking ) ) {
            who.practice_proficiency( proficiency_prof_safecracking, 3_minutes * difference );
            if( !lifetime || act.identity_generation() != identity ) {
                return;
            }
            // player gained the proficiency mid-way through cracking
            if( who.has_proficiency( proficiency_prof_safecracking ) ) {
                int new_time = to_moves<int>( safecracking_time( who ) );
                act.moves_total = act.moves_total > new_time ? new_time : act.moves_total;
                act.moves_left = act.moves_left > new_time ? new_time : act.moves_left;
            }
        }

        const float skill_level = who.get_skill_level( skill_traps );
        who.practice( skill_traps, std::max( 1.0f,  skill_level / 2 ) );
        if( !lifetime || act.identity_generation() != identity ) {
            return;
        }
        if( who.get_skill_level( skill_traps ) > skill_level ) {
            int new_time = to_moves<int>( safecracking_time( who ) );
            act.moves_total = act.moves_total > new_time ? new_time : act.moves_total;
            act.moves_left = act.moves_left > new_time ? new_time : act.moves_left;
        }
    }
}

void safecracking_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    if( valid_work( who, here ) &&
        here.furn_set( here.get_bub( target_->position ), furn_f_safe_c ) ) {
        who.add_msg_if_player( m_good, _( "With a satisfying click, the lock on the safe opens!" ) );
    }
    act.set_to_null();
}

void safecracking_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    if( target_ ) {
        jsout.member( "work", *target_ );
        jsout.member( "operator", operator_id_ );
    } else if( legacy_safe_ ) {
        jsout.member( "safe", *legacy_safe_ );
    }
    jsout.member( "exp_step", exp_step );
    jsout.end_object();
}

std::unique_ptr<activity_actor> safecracking_activity_actor::deserialize( JsonValue &jsin )
{
    safecracking_activity_actor actor;

    JsonObject data = jsin.get_object();
    if( data.read( "work", actor.target_ ) ) {
        data.read( "operator", actor.operator_id_, true );
    } else {
        data.read( "safe", actor.legacy_safe_, true );
    }
    data.read( "exp_step", actor.exp_step );
    return actor.clone();
}

