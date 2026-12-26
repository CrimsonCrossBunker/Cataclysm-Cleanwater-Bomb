#include "domains/character/character.h"
#include "domains/character/character_components.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_uid.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/point.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_types.h"
#include "item.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/player_activity.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/bionics.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/flag.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/systems/flexbuffer_json.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_literals_json.h"

class activity_actor;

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

static const bionic_id bio_remote( "bio_remote" );
static const itype_id itype_animal( "animal" );
static const itype_id itype_muscle( "muscle" );
static const itype_id itype_remotevehcontrol( "remotevehcontrol" );
static const vpart_location_id vpart_location_structure( "structure" );
static const vproto_id vehicle_prototype_none( "none" );

vehicle *vehicle_folding_activity_actor::resolve_target( Character &who ) const
{
    map &here = target_map( who );
    if( operator_id != who.getID() || vehicle_id <= 0 || part_id <= 0 ||
        !here.inbounds( target_pos ) ) {
        return nullptr;
    }
    vehicle *target = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !target || target->get_owner() != vehicle_owner || target->is_locked ||
        target->velocity != 0 ) {
        return nullptr;
    }
    bool anchor_present = false;
    bool in_reach = false;
    for( const vpart_reference &part : target->get_all_parts() ) {
        if( part.part().removed || part.part().is_fake ) {
            continue;
        }
        anchor_present |= part.part().get_base().uid().get_value() == part_id &&
                          part.pos_abs() == target_pos;
        in_reach |= part.pos_abs().z() == who.pos_abs().z() &&
                    rl_dist( part.pos_abs(), who.pos_abs() ) <= 1;
    }
    return anchor_present && in_reach ? target : nullptr;
}

// The physical item is already committed to the map before its drop action.
// Callbacks may replace activities or remove the recipient; no activity member
// or borrowed vehicle is accessed after they run.
static void finish_folded_item_drop( Character &who, item_location result )
{
    if( !result ) {
        return;
    }
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    const tripoint_bub_ms position = result.pos_bub( here );
    const item_source source = capture_item_source( who, result );
    const int range = std::max( 1, rl_dist( who.pos_abs(), result.pos_abs() ) );
    ccb::domains::maps::update_lum( here,  result, false );
    const bool consumed = ccb::domains::items::on_drop( *result,  position, here, &who );
    if( !context || !lifetime || !result ) {
        return;
    }
    item_location current = resolve_item_source( who, here, source, range );
    if( current != result ) {
        return;
    }
    ccb::domains::maps::update_lum( here,  current, true );
    if( consumed ) {
        current.remove_item();
    } else {
        ccb::domains::maps::make_active( here,  current );
    }
}

static std::optional<tripoint_bub_ms> folded_vehicle_position( const map &here,
        const tripoint_bub_ms &origin, const tripoint_bub_ms &operator_tile )
{
    if( ccb::domains::maps::is_safe_item_drop_tile( here, origin ) ) {
        return origin;
    }
    if( ccb::domains::maps::is_safe_item_drop_tile( here, operator_tile ) ) {
        return operator_tile;
    }
    for( const tripoint_bub_ms &tile : here.points_in_radius( operator_tile, 1, 0 ) ) {
        if( ccb::domains::maps::is_safe_item_drop_tile( here, tile ) && here.passable( tile ) ) {
            return tile;
        }
    }
    return std::nullopt;
}

bool vehicle_folding_activity_actor::fold_vehicle( Character &p, bool check_only ) const
{
    map &here = target_map( p );
    const character_action_guard lifetime( p );
    if( !lifetime ) {
        return false;
    }
    vehicle *target = resolve_target( p );
    if( !target ) {
        return false;
    }
    if( !ccb::domains::vehicles::topology::is_foldable( *target ) || target->is_towing() ||
        target->is_towed() ||
        ccb::domains::vehicles::topology::folding_time( *target ) != folding_time ) {
        p.add_msg_if_player( m_warning, _( "%s cannot be folded." ), target->name );
        return false;
    }
    const tripoint_bub_ms origin = target->pos_bub( here );
    const std::optional<tripoint_bub_ms> output = folded_vehicle_position( here, origin,
            p.pos_bub( here ) );
    if( !output ) {
        p.add_msg_if_player( m_warning, _( "There is no room for the folded %s here.  Move it first." ),
                             target->name );
        return false;
    }
    const temp_crafting_inventory &inv = p.crafting_inventory();
    for( const vpart_reference &part : target->get_all_parts() ) {
        for( const itype_id &tool : part.info().get_folding_tools() ) {
            if( !inv.has_tools( tool, 1 ) ) {
                p.add_msg_if_player( _( "You need %s to do it!" ), item::nname( tool ) );
                return false;
            }
        }
    }
    if( check_only ) {
        return true;
    }

    const auto context = here.get_context_reference();
    const auto target_ref = target->get_safe_reference();
    const std::uint64_t activity_identity = p.mind().activity.identity_generation();
    std::vector<item_location> cargo;
    for( const vpart_reference &part : target->get_any_parts( VPFLAG_CARGO ) ) {
        for( item &entry : part.items() ) {
            cargo.emplace_back( vehicle_cursor( *target, part.part_index() ), &entry );
        }
    }
    for( item_location source : cargo ) {
        if( !source || !ccb::domains::maps::is_safe_item_drop_tile( here, *output ) ) {
            return false;
        }
        const int count = source->count();
        const int range = std::max( 1, rl_dist( p.pos_abs(), source.pos_abs() ) );
        const int dropped = ccb::domains::maps::transfer_item_or_charges( here, *output, source, *source,
                            p, range );
        if( !lifetime || !context || !target_ref ||
            p.mind().activity.identity_generation() != activity_identity || resolve_target( p ) != target ||
            target->pos_bub( here ) != origin || dropped != count ) {
            return false;
        }
    }
    // A callback may have put additional cargo into the vehicle. It must never
    // be hidden inside a folded item or discarded by clearing an old stack.
    for( const vpart_reference &part : target->get_any_parts( VPFLAG_CARGO ) ) {
        if( !part.items().empty() ) {
            return false;
        }
    }
    if( !ccb::domains::maps::is_safe_item_drop_tile( here, *output ) || !fold_vehicle( p, true ) ) {
        return false;
    }
    target->unboard_all( here );
    item folded = ccb::domains::vehicles::topology::get_folded_item( *target,  here );
    // Native insertion here is a source handoff, not a capacity-limited copy:
    // a full pile must not delete the whole vehicle. No drop callback runs
    // until the old vehicle has been removed.
    item &placed = here.add_item( *output, std::move( folded ) );
    if( placed.is_null() ) {
        return false;
    }
    item_location result( map_cursor( here, *output ), &placed );
    const std::string name = target->name;
    const std::unique_ptr<vehicle> removed = ccb::domains::maps::detach_vehicle( here,  target );
    if( !removed ) {
        result.remove_item();
        return false;
    }
    p.add_msg_if_player( _( "You fold the %s." ), name );
    finish_folded_item_drop( p, result );
    return true;
}

vehicle_folding_activity_actor::vehicle_folding_activity_actor( const vehicle &target )
{
    folding_time = ccb::domains::vehicles::topology::folding_time( target );
    vehicle_id = target.uid().get_value();
    vehicle_owner = target.get_owner();
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( !part.part().removed && !part.part().is_fake ) {
            target_pos = part.pos_abs();
            part_id = part.part().get_base().uid().get_value();
            break;
        }
    }
}

void vehicle_folding_activity_actor::start( player_activity &act, Character &p )
{
    if( operator_id.is_valid() && operator_id != p.getID() ) {
        act.set_to_null();
        return;
    }
    operator_id = p.getID();
    if( !fold_vehicle( p, true ) ) {
        act.set_to_null();
        return;
    }
    if( p.get_grab_type() == object_type::VEHICLE ) {
        map &here = target_map( p );
        if( ccb::domains::character::validate_grab( p, here ) ) {
            const optional_vpart_position grabbed = here.veh_at( p.pos_bub() + p.body_state().grab_point );
            if( grabbed && grabbed->vehicle().uid().get_value() == vehicle_id ) {
                const std::string name = grabbed->vehicle().name;
                p.grab( object_type::NONE );
                p.add_msg_if_player( _( "You let go of %s." ), name );
            }
        }
    }
    act.moves_total = to_moves<int>( folding_time );
    act.moves_left = act.moves_total;
}

void vehicle_folding_activity_actor::do_turn( player_activity &act, Character &p )
{
    if( !resolve_target( p ) ||
        ( calendar::once_every( p.world(), 30_seconds ) && !fold_vehicle( p, true ) ) ) {
        act.set_to_null();
    }
}

void vehicle_folding_activity_actor::finish( player_activity &act, Character &p )
{
    vehicle_folding_activity_actor completion( *this );
    act.set_to_null();
    completion.fold_vehicle( p, false );
}

void vehicle_folding_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target_abs", target_pos );
    jsout.member( "vehicle_uid", vehicle_id );
    jsout.member( "part_uid", part_id );
    jsout.member( "operator_id", operator_id );
    jsout.member( "vehicle_owner", vehicle_owner );
    jsout.member( "folding_time", folding_time );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_folding_activity_actor::deserialize( JsonValue &jsin )
{
    vehicle_folding_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "target_abs", actor.target_pos );
    data.read( "vehicle_uid", actor.vehicle_id );
    data.read( "part_uid", actor.part_id );
    data.read( "operator_id", actor.operator_id );
    data.read( "vehicle_owner", actor.vehicle_owner );
    data.read( "folding_time", actor.folding_time );
    // Older saves only knew a bubble position. Cancel their folding activity
    // without touching the vehicle instead of binding a possible replacement.
    if( data.has_member( "target_pos" ) ) {
        data.get_member( "target_pos" );
    }
    return actor.clone();
}

bool vehicle_unfolding_activity_actor::bind_operator( const Character &who )
{
    // Old activities already contain the detached item. Bind their carrier
    // once; new activities save the operator and the working position.
    if( !operator_id.is_valid() ) {
        operator_id = who.getID();
        origin = who.pos_abs();
    }
    return owns_item && operator_id == who.getID() && origin == who.pos_abs();
}

bool vehicle_unfolding_activity_actor::unfold_vehicle( Character &p, bool check_only ) const
{
    const character_action_guard lifetime( p );
    if( !lifetime || p.pos_abs() != origin || p.getID() != operator_id ||
        p.cant_do_underwater() || ccb::domains::character::cant_do_mounted( p ) ) {
        return false;
    }
    map &here = target_map( p );
    const auto layout_fits = [&]( const vehicle & candidate ) {
        const vehicle_part_range parts = candidate.get_all_parts();
        if( parts.begin() == parts.end() ) {
            return false;
        }
        const bool cant_float = !candidate.can_float( here );
        const temp_crafting_inventory &inv = p.crafting_inventory();
        for( const vpart_reference &part : candidate.get_all_parts() ) {
            if( part.part().removed || part.info().location != vpart_location_structure ) {
                continue;
            }
            const auto position = p.pos_bub() + part.part().precalc[0];
            const optional_vpart_position existing = here.inbounds( position ) ? here.veh_at( position ) :
                    optional_vpart_position( std::nullopt );
            if( !here.inbounds( position ) || ( existing && &existing->vehicle() != &candidate ) ||
                ccb::domains::maps::impassable_ter_furn( here,  position ) ||
                ( cant_float && here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, position ) ) ) {
                p.add_msg_if_player( m_info, _( "There's no room to unfold the %s." ), it.tname() );
                return false;
            }
            for( const itype_id &tool : part.info().get_unfolding_tools() ) {
                if( !inv.has_tools( tool, 1 ) ) {
                    p.add_msg_if_player( _( "You need %s to do it!" ), item::nname( tool ) );
                    return false;
                }
            }
        }
        return true;
    };
    {
        // Parse a detached layout. Checks neither publish a temporary vehicle
        // nor redistribute packed-item damage through gameplay RNG.
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( p.world() ) );
        vehicle preview{ vproto_id() };
        if( !ccb::domains::vehicles::topology::restore_folded_parts( preview,  it, false ) ||
            !layout_fits( preview ) ) {
            return false;
        }
    }
    if( check_only ) {
        return true;
    }
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, p.pos_bub(), 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED, false );
    if( !veh ) {
        return false;
    }
    // Damage may change buoyancy. Validate the actual result once before
    // publication, without rerolling damage during the earlier previews.
    if( !ccb::domains::vehicles::topology::restore_folded_parts( *veh,  it ) ||
        !layout_fits( *veh ) ) {
        here.destroy_vehicle( veh );
        return false;
    }
    veh->name = it.get_var( "vehicle_name" );
    veh->set_owner( p );
    ccb::domains::maps::add_vehicle_to_cache( here,  veh );
    if( p.world() != nullptr && &p == p.world()->primary_character() &&
        it.get_var( "tracking", 0 ) == 1 ) {
        veh->toggle_tracking(); // restore position tracking state
    }

    std::string unfold_msg = it.get_var( "unfold_msg" );
    if( unfold_msg.empty() ) {
        unfold_msg = _( "You unfold the %s." );
    } else {
        unfold_msg = _( unfold_msg );
    }
    p.add_msg_if_player( m_neutral, unfold_msg, veh->name );
    // Publication consumes the detached item before boarding can invoke
    // movement callbacks. Read no vehicle or activity afterwards.
    if( here.veh_at( p.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
        ccb::domains::maps::board_vehicle( here,  p.pos_bub(), &p );
    }
    return true;
}

vehicle_unfolding_activity_actor::vehicle_unfolding_activity_actor( item value )
    : it( std::move( value ) )
{
    constexpr int legacy_unfold_moves = 500;
    unfolding_time = time_duration::from_moves( it.get_var( "unfolding_time", legacy_unfold_moves ) );
}

void vehicle_unfolding_activity_actor::start( player_activity &act, Character &p )
{
    if( !bind_operator( p ) ) {
        act.canceled( p );
        return;
    }
    act.moves_total = to_moves<int>( unfolding_time );
    act.moves_left = to_moves<int>( unfolding_time );
    if( !unfold_vehicle( p, /* check_only = */ true ) ) {
        act.canceled( p );
    }
}

void vehicle_unfolding_activity_actor::do_turn( player_activity &act, Character &p )
{
    if( !bind_operator( p ) ||
        ( calendar::once_every( p.world(), 30_seconds ) && !unfold_vehicle( p, true ) ) ) {
        act.canceled( p );
    }
}

static void return_folded_vehicle_item( Character &who, item value )
{
    map &here = target_map( who );
    const tripoint_bub_ms position = who.pos_bub();
    item &placed = here.add_item( position, std::move( value ) );
    if( !placed.is_null() ) {
        finish_folded_item_drop( who, item_location( map_cursor( here, position ), &placed ) );
    }
}

void vehicle_unfolding_activity_actor::finish( player_activity &act, Character &p )
{
    if( !bind_operator( p ) ) {
        act.canceled( p );
        return;
    }
    vehicle_unfolding_activity_actor completion( std::move( it ) );
    completion.operator_id = operator_id;
    completion.origin = origin;
    owns_item = false;
    act.set_to_null();
    if( !completion.unfold_vehicle( p, false ) ) {
        return_folded_vehicle_item( p, std::move( completion.it ) );
    }
}

void vehicle_unfolding_activity_actor::canceled( player_activity &act, Character &p )
{
    const bool return_item = owns_item && ( !operator_id.is_valid() || operator_id == p.getID() );
    item returned( std::move( it ) );
    owns_item = false;
    act.set_to_null();
    if( return_item ) {
        return_folded_vehicle_item( p, std::move( returned ) );
    }
}

void vehicle_unfolding_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "it", it );
    jsout.member( "unfolding_time", unfolding_time );
    jsout.member( "operator_id", operator_id );
    jsout.member( "origin", origin );
    jsout.member( "owns_item", owns_item );
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_unfolding_activity_actor::deserialize( JsonValue &jsin )
{
    vehicle_unfolding_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "it", actor.it );
    data.read( "unfolding_time", actor.unfolding_time );
    data.read( "operator_id", actor.operator_id );
    data.read( "origin", actor.origin );
    data.read( "owns_item", actor.owns_item );
    return actor.clone();
}

void start_engines_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

vehicle *start_engines_activity_actor::target_vehicle( Character &who ) const
{
    map &here = target_map( who );
    vehicle *target = vehicle_id > 0 ? vehicle::find_vehicle_by_uid( here, vehicle_id ) : nullptr;
    if( vehicle_id == 0 ) {
        // Old saves have only a relative engine position. Resolve it for the
        // activity owner, never for the local avatar or another controller.
        target = get_remote_vehicle( who, here );
        if( !target ) {
            target = veh_pointer_or_null( here.veh_at( who.pos_bub() + engine_position ) );
        }
    }
    if( !target || who.is_dead_state() ) {
        return nullptr;
    }
    if( remote_bionic ) {
        const auto bio = who.find_bionic_by_uid( remote_bionic );
        item controller( itype_remotevehcontrol, calendar::turn_zero );
        controller.set_flag( flag_USES_BIONIC_POWER );
        return bio && ( *bio )->id == bio_remote &&
               ( *bio )->incapacitated_time == 0_turns && !target->is_locked &&
               remote_vehicle_accessible( who, here, *target, item_location( who, &controller ) ) ?
               target : nullptr;
    }
    if( remote_source ) {
        const item_location controller = resolve_item_source( who, here, *remote_source );
        return !target->is_locked && remote_vehicle_accessible( who, here, *target, controller ) ?
               target : nullptr;
    }
    if( remote_control || ( vehicle_id == 0 && target->remote_controlled( who ) ) ) {
        return resolve_remote_vehicle( who, here ) == target ? target : nullptr;
    }
    for( const vpart_reference &part : target->get_all_parts() ) {
        if( part.part().is_available() && ( part.has_feature( "CONTROLS" ) ||
                                            ( !take_control && part.has_feature( "CTRL_ELECTRONIC" ) ) ||
                                            part.has_feature( "CONTROL_ANIMAL" ) ) &&
            rl_dist( who.pos_abs(), part.pos_abs() ) <= 1 &&
            ( !take_control || ( who.body_state().controlling_vehicle && who.pos_abs() == part.pos_abs() ) ) ) {
            return target;
        }
    }
    return nullptr;
}

void start_engines_activity_actor::allow_remote_start( Character &who,
        const item_location &controller,
        int64_t target_id )
{
    if( !take_control && vehicle_id == target_id && controller && who.has_item( *controller ) ) {
        remote_source = capture_item_source( who, controller );
        remote_bionic = 0;
    }
}

void start_engines_activity_actor::allow_bionic_remote_start( unsigned int uid, int64_t target_id )
{
    if( !take_control && vehicle_id == target_id ) {
        remote_bionic = uid;
        remote_source.reset();
    }
}

void start_engines_activity_actor::do_turn( player_activity &, Character &who )
{
    if( !target_vehicle( who ) ) {
        who.cancel_activity();
    }
}

void start_engines_activity_actor::canceled( player_activity &, Character &who )
{
    if( take_control ) {
        // Cancel the control acquired for this startup, even if its controls
        // or vehicle disappeared. A newly selected remote vehicle is independent.
        vehicle *remote = resolve_remote_vehicle( who, target_map( who ) );
        if( !remote || remote->uid().get_value() == vehicle_id ) {
            who.body_state().controlling_vehicle = false;
        }
    }
}

void start_engines_activity_actor::finish( player_activity &act, Character &who )
{
    vehicle *veh = target_vehicle( who );
    if( !veh ) {
        who.cancel_activity();
        return;
    }
    act.set_to_null();
    map &here = target_map( who );

    int attempted = 0;
    int non_muscle_attempted = 0;
    int started = 0;
    int non_muscle_started = 0;
    int non_combustion_started = 0;

    for( const int p : veh->engines ) {
        vehicle_part &vp = veh->part( p );
        if( ccb::domains::vehicles::fuel::is_engine_on( *veh,  vp ) ) {
            attempted++;
            if( !ccb::domains::vehicles::fuel::is_engine_type( *veh,  vp, itype_muscle ) &&
                !ccb::domains::vehicles::fuel::is_engine_type( *veh,  vp, itype_animal ) ) {
                non_muscle_attempted++;
            }
            if( veh->start_engine( here, vp, who ) ) {
                started++;
                if( !ccb::domains::vehicles::fuel::is_engine_type( *veh,  vp, itype_muscle ) &&
                    !ccb::domains::vehicles::fuel::is_engine_type( *veh,  vp, itype_animal ) ) {
                    non_muscle_started++;
                } else {
                    non_combustion_started++;
                }
            }
        }
    }

    //Did any engines start?
    veh->engine_on = started;
    if( started > 0 ) {
        ccb::domains::vehicles::sleep::wake_vehicle( here, *veh );
    }
    //init working engine noise
    sfx::do_vehicle_engine_sfx( who.world() );

    const std::string veh_name = veh->name;
    if( attempted == 0 ) {
        who.add_msg_if_player( m_info, _( "The %s doesn't have an engine!" ), veh_name );
    } else if( non_muscle_attempted > 0 ) {
        if( non_muscle_attempted == non_muscle_started ) {
            const std::string message = string_format( n_gettext( "The %s's engine starts up.",
                                        "The %s's engines start up.", non_muscle_started ), veh_name );
            who.add_msg_player_or_npc( message, message );
        } else if( non_muscle_started > 0 ) {
            const std::string message = string_format( n_gettext( "One of the %s's engines start up.",
                                        "Some of the %s's engines start up.", non_muscle_started ), veh_name );
            who.add_msg_player_or_npc( message, message );
        } else if( non_combustion_started > 0 ) {
            who.add_msg_if_player( _( "The %s is ready for movement." ), veh_name );
        } else {
            const std::string message = string_format( n_gettext( "The %s's engine fails to start.",
                                        "The %s's engines fail to start.", non_muscle_attempted ), veh_name );
            who.add_msg_player_or_npc( m_bad, message, message );
        }
    }

    if( take_control && !veh->engine_on && !veh->velocity ) {
        who.body_state().controlling_vehicle = false;
        who.add_msg_if_player( _( "You let go of the controls." ) );
    }
}

void start_engines_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "engine_position", engine_position );
    jsout.member( "take_control", take_control );
    jsout.member( "vehicle_id", vehicle_id );
    jsout.member( "remote_control", remote_control );
    jsout.member( "remote_source", remote_source );
    jsout.member( "remote_bionic", remote_bionic );
    jsout.end_object();
}

std::unique_ptr<activity_actor> start_engines_activity_actor::deserialize( JsonValue &jsin )
{
    start_engines_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "engine_position", actor.engine_position );
    data.read( "take_control", actor.take_control );
    data.read( "vehicle_id", actor.vehicle_id );
    data.read( "remote_control", actor.remote_control );
    data.read( "remote_source", actor.remote_source );
    data.read( "remote_bionic", actor.remote_bionic );
    return actor.clone();
}
