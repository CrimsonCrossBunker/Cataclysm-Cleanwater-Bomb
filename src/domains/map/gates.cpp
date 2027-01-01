#include "domains/map/gates.h"
#include "domains/map/gates_internal.h"

#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <optional>
#include <string_view>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_health_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

static const fault_id fault_broken_window( "fault_broken_window" );

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );

static const material_id material_glass( "glass" );

// Gates namespace

namespace
{

gate_id get_gate_id_on_map( const map &here, const tripoint_bub_ms &pos )
{
    return gate_id( here.ter( pos ).id().str() );
}

bool is_suitable_wall_on_map( const gate_data &gate, const map &here,
                              const tripoint_bub_ms &pos )
{
    const ter_id &wid = here.ter( pos );
    if( gate.walls.empty() ) {
        return wid->has_flag( "WALL" );
    }

    const auto iter = std::find_if( gate.walls.begin(),
    gate.walls.end(), [wid]( const ter_str_id & wall ) {
        return wall.id() == wid;
    } );
    return iter != gate.walls.end();
}

bool displace_creatures_for_gate( map &m, ccb::sim::WorldRuntime *wr, const tripoint_bub_ms &p,
                                  const tripoint_bub_ms &kbp, const std::string &door_name,
                                  const int bash_dmg, const bool can_see )
{
    if( wr->creatures() == nullptr ) {
        return false;
    }
    creature_tracker &creatures = *wr->creatures();
    Character *npc_or_player = creatures.creature_at<Character>( p, false );
    if( npc_or_player != nullptr ) {
        if( bash_dmg <= 0 ) {
            return false;
        }
        npc_or_player->on_gate_hit_message( door_name );
        if( npc_or_player->mind().activity ) {
            npc_or_player->cancel_activity();
        }
        // TODO: make the npc angry?
        ccb::domains::character::hitall( *( npc_or_player ), bash_dmg, 0, nullptr );
        ccb::domains::game::knockback( *wr, kbp, p, std::max( 1, bash_dmg / 10 ), -1, 1 );
        if( creatures.creature_at<Character>( p, false ) != nullptr ) {
            return false;
        }
    }
    monster *const mon_ptr = creatures.creature_at<monster>( p );
    if( mon_ptr == nullptr ) {
        return true;
    }
    monster &critter = *mon_ptr;
    if( bash_dmg <= 0 ) {
        return false;
    }
    if( can_see ) {
        ccb::sim::messages::push( wr, _( "The %1$s hits the %2$s." ), door_name, critter.name() );
    }
    if( critter.get_size() <= creature_size::small ) {
        critter.die_in_explosion( nullptr );
    } else {
        critter.apply_damage( nullptr, bodypart_id( "torso" ), bash_dmg );
        critter.check_dead_state( &m );
    }
    if( !critter.is_dead() && critter.get_size() >= creature_size::huge ) {
        // big critters simply prevent the gate from closing
        return false;
    }
    if( !critter.is_dead() ) {
        // Still alive? Move the critter away so the door can close
        ccb::domains::game::knockback( *wr, kbp, p, std::max( 1, bash_dmg / 10 ), -1, 1 );
        if( creatures.creature_at( p ) ) {
            return false;
        }
    }
    return true;
}

bool handle_items_for_gate( map &m, ccb::sim::WorldRuntime *wr, const tripoint_bub_ms &p,
                            const tripoint_bub_ms &kbp, const ter_id &door_type,
                            const int bash_dmg, const bool can_see )
{
    const point_bub_ms xy = p.xy();
    if( bash_dmg < 0 && !m.i_at( xy ).empty() ) {
        return false;
    }
    if( bash_dmg == 0 ) {
        for( item &elem : m.i_at( xy ) ) {
            if( !elem.made_of( phase_id::LIQUID ) && elem.volume() >= 250_ml ) {
                return false;
            }
        }
    }
    m.ter_set( xy, door_type );
    if( !m.has_flag( ter_furn_flag::TFLAG_NOITEM, xy ) ) {
        return true;
    }
    map_stack items = m.i_at( xy );
    for( map_stack::iterator it = items.begin(); it != items.end(); ) {
        if( it->made_of( phase_id::LIQUID ) ) {
            it = items.erase( it );
            continue;
        }
        const int glass_portion = it->made_of( material_glass );
        const float glass_fraction = glass_portion / static_cast<float>( it->type->mat_portion_total );
        if( glass_portion && rng_float( wr, 0.0f, 1.0f ) < glass_fraction * 0.5f ) {
            if( can_see ) {
                ccb::sim::messages::push( wr, m_warning, _( "A %s shatters!" ), it->tname() );
            } else {
                ccb::sim::messages::push( wr, m_warning, _( "Something shatters!" ) );
            }
            it = items.erase( it );
            continue;
        }
        m.add_item_or_charges( kbp, *it );
        it = items.erase( it );
    }
    return true;
}

bool forced_door_closing_on_map( map &m, const tripoint_bub_ms &p,
                                 const std::vector<tripoint_bub_ms> &affected_tiles,
                                 const ter_id &door_type, int bash_dmg )
{
    ccb::sim::WorldRuntime *const wr = m.world();
    if( wr == nullptr ) {
        return false;
    }
    Character &u = wr->u();
    const int &x = p.x();
    const int &y = p.y();
    const std::string &door_name = door_type.obj().name();
    const auto valid_location = [&]( const tripoint_bub_ms & pvl ) {
        return ( ccb::domains::game::is_empty( *wr, pvl ) && pvl != p &&
                 std::find( affected_tiles.cbegin(), affected_tiles.cend(), pvl ) == std::end( affected_tiles ) );
    };
    const std::optional<tripoint_bub_ms> pos = random_point( wr, m.points_in_radius( p, 2 ),
            valid_location );
    if( !pos.has_value() ) {
        // can't pushback any creatures anywhere, that means the door can't close.
        return false;
    }
    const tripoint_bub_ms displace = pos.value();
    //knockback trajectory requires the line be flipped
    const tripoint_bub_ms kbp( -displace.x() + x * 2, -displace.y() + y * 2, displace.z() );
    const bool can_see = u.sees( m, kbp );
    if( !displace_creatures_for_gate( m, wr, p, kbp, door_name, bash_dmg, can_see ) ) {
        return false;
    }
    if( const optional_vpart_position vp = m.veh_at( p ) ) {
        if( bash_dmg <= 0 ) {
            return false;
        }
        ccb::domains::vehicles::collision::damage( vp->vehicle(), m, vp->part_index(), bash_dmg );
        if( m.veh_at( p ) ) {
            // Check again in case all parts at the door tile
            // have been destroyed, if there is still a vehicle
            // there, the door can not be closed
            return false;
        }
    }
    return handle_items_for_gate( m, wr, p, kbp, door_type, bash_dmg, can_see );
}

} // namespace

generic_factory<gate_data> gates_data( "gate type" );

generic_factory<gate_data> &ccb::domains::registries::gate_registry()
{
    return gates_data;
}

/** @relates string_id */
template<>
bool string_id<gate_data>::is_valid() const
{
    return gates_data.is_valid( *this );
}

/** @relates string_id */
template<>
const gate_data &string_id<gate_data>::obj() const
{
    return gates_data.obj( *this );
}

void gate_data::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "door", door );
    mandatory( jo, was_loaded, "floor", floor );
    mandatory( jo, was_loaded, "walls", walls, string_id_reader<ter_t> {} );

    if( !was_loaded || jo.has_member( "messages" ) ) {
        JsonObject messages_obj = jo.get_object( "messages" );

        optional( messages_obj, was_loaded, "pull", pull_message );
        optional( messages_obj, was_loaded, "open", open_message );
        optional( messages_obj, was_loaded, "close", close_message );
        optional( messages_obj, was_loaded, "fail", fail_message );
    }

    optional( jo, was_loaded, "moves", moves, 0 );
    optional( jo, was_loaded, "bashing_damage", bash_dmg, 0 );
}

void gate_data::check() const
{
    const ter_str_id winch_tid( id.str() );

    if( !winch_tid.is_valid() ) {
        debugmsg( "Gates \"%s\" have no terrain of the same name, working as a winch.", id.c_str() );
    } else if( !winch_tid->has_examine( iexamine::controls_gate ) ) {
        debugmsg( "Terrain \"%s\" can't control gates, but gates \"%s\" depend on it.",
                  winch_tid.c_str(), id.c_str() );
    }

    if( !door.is_valid() ) {
        debugmsg( "Invalid door \"%s\" in \"%s\".", door.c_str(), id.c_str() );
    }
    if( !floor.is_valid() ) {
        debugmsg( "Invalid floor \"%s\" in \"%s\".", floor.c_str(), id.c_str() );
    }
    for( const auto &elem : walls ) {
        if( !elem.is_valid() ) {
            debugmsg( "Invalid wall \"%s\" in \"%s\".", elem.c_str(), id.c_str() );
        }
    }

    if( moves < 0 ) {
        debugmsg( "Gates \"%s\" grant moves.", id.c_str() );
    }
}


void gates::load( const JsonObject &jo, const std::string &src )
{
    gates_data.load( jo, src );
}

void gates::finalize()
{
    gates_data.finalize();
}

void gates::check()
{
    gates_data.check();
}

void gates::reset()
{
    gates_data.reset();
}

namespace
{
void toggle_gate_strip( map &here, const gate_data &gate, const tripoint_bub_ms &gate_pos,
                        const point &gate_offset, bool &open, bool &close, bool &fail )
{
    if( !open ) { // Closing the gate...
        tripoint_bub_ms cur_pos = gate_pos;
        std::vector<tripoint_bub_ms> all_gate_tiles;
        while( here.ter( cur_pos ) == gate.floor.id() ) {
            all_gate_tiles.emplace_back( cur_pos );
            cur_pos += gate_offset;
        }
        cur_pos = gate_pos;
        while( here.ter( cur_pos ) == gate.floor.id() ) {
            fail = !forced_door_closing_on_map( here, cur_pos, all_gate_tiles, gate.door.id(),
                                                gate.bash_dmg ) || fail;
            close = !fail;
            cur_pos += gate_offset;
        }
    }

    if( !close ) { // Opening the gate...
        tripoint_bub_ms cur_pos = gate_pos;
        while( true ) {
            const ter_id &ter = here.ter( cur_pos );

            if( ter == gate.door.id() ) {
                here.ter_set( cur_pos, gate.floor.id() );
                open = !fail;
            } else if( ter != gate.floor.id() ) {
                break;
            }
            cur_pos += gate_offset;
        }
    }
}

void open_gate_on_map( map &here, const tripoint_bub_ms &pos )
{
    const gate_id gid = get_gate_id_on_map( here, pos );

    if( !gates_data.is_valid( gid ) ) {
        return;
    }

    const gate_data &gate = gates_data.obj( gid );

    bool open = false;
    bool close = false;
    bool fail = false;

    for( const point &wall_offset : four_adjacent_offsets ) {
        const tripoint_bub_ms wall_pos = pos + wall_offset;

        if( !is_suitable_wall_on_map( gate, here, wall_pos ) ) {
            continue;
        }

        for( const point &gate_offset : four_adjacent_offsets ) {
            const tripoint_bub_ms gate_pos = wall_pos + gate_offset;

            if( gate_pos == pos ) {
                continue; // Never comes back
            }

            toggle_gate_strip( here, gate, gate_pos, gate_offset, open, close, fail );
        }
    }

    if( here.world() != nullptr && here.world()->player_view() != nullptr &&
        here.world()->player_view()->sees( here, pos ) ) {
        if( open ) {
            ccb::sim::messages::push( here.world(),  gate.open_message );
        } else if( close ) {
            ccb::sim::messages::push( here.world(),  gate.close_message );
        } else if( fail ) {
            ccb::sim::messages::push( here.world(),  gate.fail_message );
        } else {
            ccb::sim::messages::push( here.world(),  _( "Nothing happens." ) );
        }
    }
}
} // namespace

// A gate handle is adjacent to a wall section, and next to that wall section on one side or
// another is the gate.  There may be a handle on the other side, but this is optional.
// The gate continues until it reaches a non-floor tile, so they can be arbitrary length.
//
//   |  !|!  -++-++-  !|++++-
//   +   +      !      +
//   +   +   -++-++-   +
//   +   +             +
//   +   +   !|++++-   +
//  !|   |!        !   |
//

void gates::open_gate( map &here, const tripoint_bub_ms &pos )
{
    open_gate_on_map( here, pos );
}


void gates::open_gate( const tripoint_bub_ms &pos, Character &p )
{
    if( p.world() == nullptr || p.world()->active_map_context() == nullptr ) {
        p.add_msg_if_player( _( "Nothing happens." ) );
        return;
    }
    const gate_id gid = get_gate_id_on_map( p.world()->current_map(), pos );

    if( !gates_data.is_valid( gid ) ) {
        p.add_msg_if_player( _( "Nothing happens." ) );
        return;
    }

    const gate_data &gate = gates_data.obj( gid );

    p.add_msg_if_player( gate.pull_message );
    p.assign_activity( open_gate_activity_actor( gate.moves, pos ) );
}

// Doors namespace
// TODO: move door functions from maps namespace here, or vice versa.

namespace
{
bool can_reach_open_target( map &here, const Character &who,
                            const tripoint_bub_ms &target )
{
    const tripoint_bub_ms position = who.pos_bub( here );
    return !who.is_dead_state() && here.inbounds( who.pos_abs() ) && here.inbounds( target ) &&
           position.z() == target.z() && square_dist( position.xy(), target.xy() ) <= 1 &&
           !who.has_effect( effect_incorporeal ) &&
           !who.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) &&
           !ccb::domains::maps::impassable_field_at( here,  target );
}
} // namespace

int doors::opening_moves()
{
    return to_moves<int>( 1_seconds );
}

doors::opening doors::begin_open( map &here, Character &who, const tripoint_bub_ms &target )
{
    if( !can_reach_open_target( here, who, target ) ) {
        return {};
    }

    doors::opening subtile_opening;
    if( ccb::internal::gates_subtile::try_begin_open_subtile_door(
            here, who, target, subtile_opening ) ) {
        return subtile_opening;
    }

    if( const optional_vpart_position vp = here.veh_at( target ) ) {
        vehicle &veh = vp->vehicle();
        // Keep the existing ownership/consent interaction at activity start,
        // never at completion where it could be applied a second time.
        if( !veh.handle_potential_theft( who ) ) {
            return {};
        }
        int part = ccb::domains::vehicles::interaction::next_part_to_open( veh, vp->part_index() );
        if( part < 0 ) {
            part = ccb::internal::gates_subtile::try_unlock_door_part_with_key(
                       here, who, target, veh, vp->part_index() );
        }
        if( part >= 0 ) {
            const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub( here ) ) ) != &veh;
            if( !outside ) {
                return { open_tile_result::OPEN_VEHICLE_SINGLE, part };
            }
            if( ccb::domains::vehicles::interaction::next_part_to_open( veh, vp->part_index(), true ) >= 0 ) {
                return { open_tile_result::OPEN_VEHICLE_ALL, part };
            }
            who.add_msg_if_player( m_info, _( "That %s can only be opened from the inside." ),
                                   veh.part( part ).name() );
        } else {
            ccb::internal::gates_subtile::report_locked_or_open_vehicle_part(
                here, who, target, veh, *vp );
        }
        return {};
    }

    if( here.open_door( who, target, !here.is_outside( who.pos_bub( here ) ), true ) ) {
        return { open_tile_result::OPEN_DOOR, -1 };
    }
    if( here.has_flag( ter_furn_flag::TFLAG_LOCKED, target ) ) {
        who.add_msg_if_player( m_info, _( "The door is locked!" ) );
    } else if( here.ter( target ).obj().close ) {
        who.add_msg_if_player( m_info, _( "The door is already open." ) );
    } else {
        who.add_msg_if_player( m_info, _( "No door there." ) );
    }
    return {};
}

bool doors::finish_open( map &here, Character &who, const tripoint_bub_ms &target,
                         const opening &started )
{
    if( !can_reach_open_target( here, who, target ) ) {
        return false;
    }
    if( started.result == open_tile_result::OPEN_DOOR ) {
        const bool inside = !here.is_outside( who.pos_bub( here ) );
        // Another actor may have changed the target while this activity ran.
        if( here.veh_at( target ) || !here.open_door( who, target, inside, true ) ) {
            return false;
        }
        who.add_msg_if_player( _( "You open the %s." ), here.name( target ) );
        return here.open_door( who, target, inside );
    }
    if( started.result != open_tile_result::OPEN_VEHICLE_SINGLE &&
        started.result != open_tile_result::OPEN_VEHICLE_ALL ) {
        return false;
    }
    bool subtile_result = false;
    if( ccb::internal::gates_subtile::try_finish_open_subtile_door(
            here, who, target, started, subtile_result ) ) {
        return subtile_result;
    }
    const optional_vpart_position vp = here.veh_at( target );
    if( !vp ) {
        return false;
    }
    vehicle &veh = vp->vehicle();
    const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub( here ) ) ) != &veh;
    const int current_part = ccb::domains::vehicles::interaction::next_part_to_open( veh,
                             vp->part_index() );
    // Never dereference a saved part index before proving it still names the
    // live openable part at this target. Removed/reordered/locked parts fail.
    if( current_part < 0 || current_part != started.vehicle_part ||
        outside != ( started.result == open_tile_result::OPEN_VEHICLE_ALL ) ||
        ( outside &&
          ccb::domains::vehicles::interaction::next_part_to_open( veh, vp->part_index(), true ) < 0 ) ) {
        return false;
    }
    who.add_msg_if_player( _( "You open the %1$s's %2$s." ), veh.name,
                           veh.part( current_part ).name() );
    if( outside ) {
        ccb::domains::vehicles::interaction::open_all_at( veh, here, current_part );
    } else {
        ccb::domains::vehicles::interaction::open( veh, here, current_part );
    }
    return true;
}

bool doors::open_immediately( map &here, Character &who, const tripoint_bub_ms &target )
{
    const opening started = begin_open( here, who, target );
    if( !finish_open( here, who, target, started ) ) {
        return false;
    }
    who.mod_moves( -opening_moves() );
    return true;
}

std::string Creature::blocking_gate_message() const
{
    if( world() != nullptr && this == &world()->u() ) {
        return _( "There's some buffoon in the way!" );
    }
    return string_format( _( "%s is in the way!" ), disp_name() );
}

std::string monster::blocking_gate_message() const
{
    // TODO: Houseflies, mosquitoes, etc shouldn't count
    return string_format( _( "The %s is in the way!" ), get_name() );
}

void npc::on_gate_hit_message( const std::string &door_name ) const
{
    add_msg_if_player_sees( *this, _( "The %1$s hits the %2$s." ), door_name, get_name() );
}

void Character::on_gate_hit_message( const std::string &door_name ) const
{
    if( mind_.player_session != nullptr ) {
        ccb::sim::messages::push( world(), m_bad, _( "The %s hits you." ), door_name );
    }
}

static bool subtile_passenger_clear_of_open_doors( const map &here, const tripoint_bub_ms &bub_p,
        const Creature &mon )
{
    const optional_vpart_position vp = here.veh_at( bub_p );
    const Character *const ch = mon.as_character();
    if( !vp || !vp->vehicle().is_subtile() || ch == nullptr ) {
        return false;
    }
    const vehicle &veh = vp->vehicle();
    const int psg_part = veh.find_passenger_part( *ch );
    if( psg_part < 0 || psg_part >= veh.part_count() ) {
        return false;
    }
    const tripoint_rel_ms rel = bub_p - veh.pos_bub( here );
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    const double px = static_cast<double>( veh.parts[psg_part].mount.x() ) * inv_scale;
    const double py = static_cast<double>( veh.parts[psg_part].mount.y() ) * inv_scale;
    bool has_open_subtile_door = false;
    for( const int idx : veh.parts_at_world_tile( rel ) ) {
        if( idx < 0 || idx >= veh.part_count() ) {
            continue;
        }
        const vehicle_part &dvp = veh.parts[idx];
        if( dvp.removed || dvp.is_fake || !dvp.is_available() || dvp.open == 0 ) {
            continue;
        }
        const vpart_info &dvpi = dvp.info();
        if( !ccb::domains::vehicles::subtile::is_openable_door_part( dvpi ) &&
            !( dvpi.has_flag( VPFLAG_OPENABLE ) && !dvpi.has_flag( "ENGINE_HOOD" ) ) ) {
            continue;
        }
        has_open_subtile_door = true;
        if( psg_part == idx ) {
            return false;
        }
        const ccb::domains::vehicles::subtile::part_subtile_box box =
            ccb::domains::vehicles::subtile::local_part_box( veh, dvp );
        if( px >= box.min_x - 1e-4 && px <= box.max_x + 1e-4 &&
            py >= box.min_y - 1e-4 && py <= box.max_y + 1e-4 ) {
            return false;
        }
    }
    return has_open_subtile_door;
}

bool doors::check_mon_blocking_door( const Creature &who, const tripoint_abs_ms &p )
{
    const ccb::sim::WorldRuntime *const wr = who.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return false;
    }
    const Creature *const mon = wr->creatures()->creature_at( p );
    if( mon == nullptr ) {
        return false;
    }
    if( wr->active_map_context() != nullptr ) {
        const map &here = wr->current_map();
        const tripoint_bub_ms bub_p = here.get_bub( p );
        if( here.inbounds( bub_p ) && subtile_passenger_clear_of_open_doors( here, bub_p, *mon ) ) {
            return false;
        }
    }
    who.add_msg_if_player( m_info, mon->blocking_gate_message() );
    return true;
}

// If you update this, look at doors::can_lock_door too.
bool doors::lock_door( map &m, Creature &who, const tripoint_bub_ms &lockp )
{
    bool didit = false;

    if( const optional_vpart_position &vp = m.veh_at( lockp ) ) {
        vehicle *const veh = &vp->vehicle();
        const int vpart = vp->part_index();
        const optional_vpart_position &veh_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = veh_here &&
                                    &vp->vehicle() == &veh_here->vehicle();
        const int lockable = ccb::domains::vehicles::interaction::next_part_to_lock( *veh, vpart,
                             !inside_vehicle );
        const int inside_lockable = ccb::domains::vehicles::interaction::next_part_to_lock( *veh, vpart );
        const int already_locked_part = ccb::domains::vehicles::interaction::next_part_to_unlock( *veh,
                                        vpart );

        if( lockable >= 0 ) {
            if( const Character *const ch = who.as_character() ) {
                if( !veh->handle_potential_theft( *ch ) ) {
                    return false;
                }
                ccb::domains::vehicles::interaction::lock( *veh, lockable );
                who.add_msg_if_player( _( "You lock the %1$s's %2$s." ), veh->name, veh->part( lockable ).name() );
                didit = true;
            }
        } else if( inside_lockable >= 0 ) {
            if( const Character *const ch = who.as_character();
                ch != nullptr && veh->character_has_matching_key( *ch ) ) {
                if( !veh->handle_potential_theft( *ch ) ) {
                    return false;
                }
                veh->lock_all_closed();
                who.add_msg_if_player( _( "You lock the %s with your paired car key fob." ), veh->name );
                didit = true;
            } else {
                who.add_msg_if_player( m_info, _( "That %s can only be locked from the inside." ),
                                       veh->part( inside_lockable ).name() );
            }
        } else if( already_locked_part >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s is already locked." ),
                                   veh->part( already_locked_part ).name() );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot lock the %s." ), veh->part( vpart ).name() );
        }
    }
    if( didit ) {
        sounds::sound( m.world(), lockp, 1, sounds::sound_t::activity, _( "a soft chk." ) );
        who.mod_moves( -90 );
    }
    return didit;
}

bool doors::can_lock_door( const map &m, const Creature &who, const tripoint_bub_ms &lockp )
{
    int lockable = -1;
    if( const optional_vpart_position vp = m.veh_at( lockp ) ) {
        const vehicle *const veh = &vp->vehicle();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const int vpart = vp->part_index();
        lockable = ccb::domains::vehicles::interaction::next_part_to_lock( *veh, vpart, !inside_vehicle );
        if( lockable < 0 && who.as_character() != nullptr &&
            veh->character_has_matching_key( *who.as_character() ) ) {
            lockable = ccb::domains::vehicles::interaction::next_part_to_lock( *veh, vpart );
        }
    }
    return lockable >= 0;
}

// If you update this, look at doors::can_unlock_door too.
bool doors::unlock_door( map &m, Creature &who, const tripoint_bub_ms &lockp )
{
    bool didit = false;

    if( const optional_vpart_position &vp = m.veh_at( lockp ) ) {
        if( !who.as_character() ) {
            return false;
        }
        vehicle *const veh = &vp->vehicle();
        const int vpart = vp->part_index();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const vehicle_part *const locked_door_vp =
            ccb::internal::gates_subtile::find_locked_door_at( m, *veh, lockp );
        if( ccb::internal::gates_subtile::try_unlock_vehicle_door_with_key(
                m, who, *veh, lockp, locked_door_vp ) ) {
            return true;
        }
        const int already_unlocked_part = ccb::domains::vehicles::interaction::next_part_to_lock( *veh,
                                          vpart );
        const int inside_unlockable = ccb::domains::vehicles::interaction::next_part_to_unlock( *veh,
                                      vpart );
        const int unlockable = ccb::domains::vehicles::interaction::next_part_to_unlock( *veh, vpart,
                               !inside_vehicle );

        if( unlockable >= 0 ) {
            if( const Character *const ch = who.as_character();
                ch != nullptr && !veh->handle_potential_theft( *ch ) ) {
                return false;
            }
            const bool reaches_in = !inside_vehicle && veh->has_broken_window_for_part( unlockable );
            ccb::domains::vehicles::interaction::unlock( *veh, unlockable );
            if( reaches_in ) {
                who.add_msg_player_or_npc(
                    _( "You reach in through the broken glass and unlock the %1$s's %2$s." ),
                    _( "<npcname> reaches in through the broken glass and unlocks the %1$s's %2$s." ),
                    veh->name, veh->part( unlockable ).name() );
            } else {
                who.add_msg_player_or_npc(
                    _( "You unlock the %1$s's %2$s." ),
                    _( "<npcname> unlocks the %1$s's %2$s." ),
                    veh->name, veh->part( unlockable ).name() );
            }
            didit = true;
        } else if( inside_unlockable >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s can only be unlocked from the inside." ),
                                   veh->part( inside_unlockable ).name() );
        } else if( veh->has_locked_electronic_part_at( m, lockp ) ) {
            const std::string lock_name = locked_door_vp != nullptr ? locked_door_vp->name() :
                                          veh->part( vpart ).name();
            who.add_msg_if_player( m_info,
                                   _( "That %s has an electronic lock; you need its paired car key fob or an electrohack." ),
                                   lock_name );
        } else if( already_unlocked_part >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s is already unlocked." ),
                                   veh->part( already_unlocked_part ).name() );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot unlock the %s." ), veh->part( vpart ).name() );
        }
    }
    if( didit ) {
        sounds::sound( m.world(), lockp, 1, sounds::sound_t::activity, _( "a soft click." ) );
        who.mod_moves( -90 );
    }
    return didit;
}

bool doors::can_unlock_door( const map &m, const Creature &who, const tripoint_bub_ms &lockp )
{
    int unlockable = -1;
    if( const optional_vpart_position vp = m.veh_at( lockp ) ) {
        if( !who.as_character() ) {
            return false;
        }
        const vehicle *const veh = &vp->vehicle();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const int vpart = vp->part_index();
        unlockable = ccb::domains::vehicles::interaction::next_part_to_unlock( *veh, vpart,
                     !inside_vehicle );
        if( unlockable < 0 &&
            ccb::internal::gates_subtile::has_key_unlockable_door_at( m, *veh, lockp, who ) ) {
            return true;
        }
    }

    return unlockable >= 0;
}
