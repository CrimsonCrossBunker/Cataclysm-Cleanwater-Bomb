#include "activities/activity_actor.h"
#include "activities/activity_item_handling.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/actor_defs_zone_multi.h"

#include "domains/vehicles/vehicle_uid.h"
#include <cmath>
#include <cstdlib>
#include <list>
#include <stdexcept>

#include "activities/activity_liquid_handling.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "activities/repair_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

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

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const vpart_id vpart_ap_wall_wiring( "ap_wall_wiring" );
static const vpart_location_id vpart_location_structure( "structure" );

vehicle_activity_actor::vehicle_activity_actor( vehicle_action sub_activity,
        time_duration vehicle_act_duration, vehicle *vehicle_target,
        const tripoint_abs_ms &vp_location, const tripoint_rel_ms &vp_mount_location,
        int vp_index, vpart_id vp_id, const item_location &refill_location ) :
    sub_activity( sub_activity ), vehicle_act_duration( vehicle_act_duration ),
    vp_location( vp_location ), vp_mount_location( vp_mount_location ),
    vp_mount_location_opp( -vp_mount_location ), vp_index( vp_index ), vp_id( vp_id ),
    refill_location( refill_location )
{
    if( vehicle_target ) {
        vehicle_uid = vehicle_target->uid().get_value();
        if( vp_index >= 0 && vp_index < vehicle_target->part_count() ) {
            part_uid = vehicle_target->part( vp_index ).get_base().uid().get_value();
        }
        for( const tripoint_abs_ms &point : vehicle_target->get_points( true ) ) {
            vehicle_points.insert( point );
        }
    }
}

std::optional<int> vehicle_activity_actor::target_part_index( const vehicle &target ) const
{
    if( vehicle_uid <= 0 || target.uid().get_value() != vehicle_uid || part_uid <= 0 ||
        sub_activity == VEHICLE_INSTALL || sub_activity == VEHICLE_UNPLUG ) {
        return std::nullopt;
    }
    std::optional<int> found;
    for( int index = 0; index < target.part_count(); ++index ) {
        const vehicle_part &part = target.part( index );
        if( !part.removed && part.get_base().uid().get_value() == part_uid && part.info().id == vp_id ) {
            if( found ) {
                return std::nullopt;
            }
            found = index;
        }
    }
    return found;
}

vehicle *vehicle_activity_actor::resolve_target( map &here )
{
    vehicle *target = nullptr;
    if( vehicle_uid > 0 ) {
        target = vehicle::find_vehicle_by_uid( here, vehicle_uid );
    } else {
        // Bind legacy save activities once. Modern activities never substitute
        // a different vehicle occupying one of the old coordinates.
        target = veh_pointer_or_null( here.veh_at( vp_location ) );
        if( !target ) {
            for( const tripoint_abs_ms &point : vehicle_points ) {
                target = veh_pointer_or_null( here.veh_at( point ) );
                if( target ) {
                    break;
                }
            }
        }
        if( target ) {
            vehicle_uid = target->uid().get_value();
            if( vp_index >= 0 && vp_index < target->part_count() && !target->part( vp_index ).removed &&
                target->part( vp_index ).info().id == vp_id ) {
                part_uid = target->part( vp_index ).get_base().uid().get_value();
            }
        }
    }
    if( !target ) {
        return nullptr;
    }
    if( sub_activity != VEHICLE_INSTALL && sub_activity != VEHICLE_UNPLUG ) {
        const auto index = target_part_index( *target );
        if( !index || target->abs_part_pos( *index ) != vp_location ) {
            return nullptr;
        }
        vp_index = *index;
    }
    return target;
}

std::optional<time_duration> vehicle_activity_actor::validate_owned_work( Character &who,
        map &here, vehicle &target )
{
    const vehicle_work_selection &selection = *owned_work;
    const vehicle_part *part = sub_activity == VEHICLE_INSTALL ? nullptr : &target.part( vp_index );
    if( sub_activity == VEHICLE_REPAIR &&
        initial_repair_damage >= 0 && part->get_base().damage() != initial_repair_damage ) {
        return std::nullopt;
    }
    const item_location fuel = sub_activity == VEHICLE_REFILL ?
                               resolve_item_source( who, here, selection.refill ) : item_location();
    const auto duration = validate_vehicle_work( who, here, target, selection, part, fuel );
    if( duration && fuel ) {
        refill_location = part->is_tank() ? fuel.parent_item() : fuel;
    }
    return duration;
}

bool vehicle_activity_actor::can_continue_owned_work( const Character &who, map &here )
{
    if( !owned_work || who.getID() != operator_id || who.is_dead_state() ||
        who.pos_abs() != owned_work->origin || who.body_state().controlling_vehicle ) {
        return false;
    }
    vehicle *target = resolve_target( here );
    return target && !target->magic && std::abs( target->velocity ) <= 100 &&
           target->get_owner() == owned_work->owner &&
           ( sub_activity != VEHICLE_INSTALL ||
             ccb::domains::vehicles::topology::mount_to_tripoint_abs( *( target ),
                     owned_work->mount ) == vp_location );
}

bool vehicle_activity_actor::start_owned_work( Character &who, map &here,
        vehicle_work_selection selection )
{
    if( who.mind().activity || who.is_dead_state() || who.get_moves() <= 0 ||
        selection.vehicle_uid <= 0 ||
        ( selection.action != VEHICLE_INSTALL && selection.part_uid <= 0 ) ) {
        return false;
    }
    vehicle_activity_actor actor;
    actor.sub_activity = selection.action;
    actor.operator_id = who.getID();
    actor.vehicle_uid = selection.vehicle_uid;
    actor.part_uid = selection.part_uid;
    actor.vp_id = selection.part_type;
    actor.vp_location = selection.position;
    actor.owned_work = std::move( selection );
    vehicle *target = actor.resolve_target( here );
    if( !target || ( target->has_owner() && !target->is_owned_by( who ) &&
                     !actor.owned_work->allow_theft ) ) {
        return false;
    }
    const auto duration = actor.validate_owned_work( who, here, *target );
    if( !duration ) {
        return false;
    }
    // Validate the wire mount before negating it for the legacy activity fields.
    actor.vp_mount_location_opp = actor.sub_activity == VEHICLE_INSTALL ?
                                  actor.owned_work->mount : target->part( actor.vp_index ).mount_pos3();
    actor.vp_mount_location = -actor.vp_mount_location_opp;
    actor.vehicle_act_duration = *duration;
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto vehicle_ref = target->get_safe_reference();
    if( !target->handle_potential_theft( who, false, false ) ||
        !lifetime || !context || !vehicle_ref || who.pos_abs() != actor.owned_work->origin ||
        who.mind().activity ) {
        return false;
    }
    target = actor.resolve_target( here );
    if( !target || target != vehicle_ref.get() ) {
        return false;
    }
    actor.owned_work->owner = target->get_owner();
    const vehicle_part *part = actor.sub_activity == VEHICLE_INSTALL ? nullptr : &target->part(
                                   actor.vp_index );
    if( actor.sub_activity == VEHICLE_REPAIR ) {
        actor.initial_repair_damage = part->get_base().damage();
    }
    if( actor.owned_work->allow_flight_loss ) {
        const vpart_info &info = actor.vp_id.obj();
        const bool loses_flight = actor.sub_activity == VEHICLE_INSTALL ?
                                  ccb::domains::vehicles::kinematics::would_install_prevent_flyable( *( target ),  info, who ) :
                                  actor.sub_activity == VEHICLE_REPAIR ?
                                  ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( *( target ),  *part, who ) :
                                  ( actor.sub_activity == VEHICLE_REMOVE || actor.sub_activity == VEHICLE_REMOVE_APPLIANCE ) &&
                                  ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( *( target ),  *part, who );
        if( loses_flight ) {
            ccb::domains::vehicles::kinematics::set_flyable( *( target ),  false );
        }
    }
    player_activity activity{ actor };
    activity.set_execution( activity_execution::authoritative );
    who.set_moves( 0 );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.execution() == activity_execution::authoritative &&
           who.mind().activity.id() == actor.get_type();
}

void vehicle_activity_actor::start( player_activity &act, Character &who )
{
    if( operator_id.is_valid() && operator_id != who.getID() ) {
        act.set_to_null();
        return;
    }
    operator_id = who.getID();
    act.moves_left = to_moves<int>( vehicle_act_duration );
    if( owned_work ) {
        act.moves_total = act.moves_left;
    }
}

bool vehicle_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const vehicle_activity_actor &next = static_cast<const vehicle_activity_actor &>( other );
    if( sub_activity != next.sub_activity ||
        ( operator_id.is_valid() && operator_id != who.getID() ) ||
        ( next.operator_id.is_valid() && next.operator_id != who.getID() ) ||
        vehicle_uid != next.vehicle_uid ||
        vp_location != next.vp_location ||
        vp_mount_location != next.vp_mount_location ||
        vp_mount_location_opp != next.vp_mount_location_opp ||
        vp_id != next.vp_id ||
        owned_work.has_value() != next.owned_work.has_value() ) {
        return false;
    }
    if( sub_activity != VEHICLE_INSTALL && sub_activity != VEHICLE_UNPLUG &&
        part_uid != next.part_uid ) {
        return false;
    }
    if( sub_activity == VEHICLE_REFILL && refill_location != next.refill_location ) {
        return false;
    }
    if( owned_work &&
        ( owned_work->mount != next.owned_work->mount ||
          owned_work->variant != next.owned_work->variant ||
          owned_work->direction != next.owned_work->direction ) ) {
        return false;
    }
    return true;
}

void vehicle_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const vehicle_activity_actor &next = static_cast<const vehicle_activity_actor &>( other );
    vp_index = next.vp_index;
    refill_location = next.refill_location;
    if( next.owned_work ) {
        owned_work = next.owned_work;
    }
}

void vehicle_activity_actor::finish( player_activity &act, Character &you )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const std::uint64_t identity = act.identity_generation();
    vehicle *target = resolve_target( here );
    const safe_reference<vehicle> target_ref = target ? target->get_safe_reference() :
            safe_reference<vehicle>();
    const point_rel_ms mount_loc = vp_mount_location.xy();
    const int deck = vp_mount_location_opp.z();
    complete_vehicle( act, you );
    if( !lifetime || ( act && act.identity_generation() != identity ) ) {
        return;
    }
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( you.world() );
    if( cs != nullptr && cs->has_pending_choice() ) {
        return;
    }
    // complete_vehicle set activity type to NULL if the vehicle
    // was completely dismantled, otherwise the vehicle still exist and
    // is to be examined again.
    if( act.is_null() ) {
        if( you.tracks_activity_output_items() ) {
            you.revert_after_activity();
            you.set_moves( 0 );
        }
        return;
    }
    act.set_to_null();
    if( you.world() != nullptr && &you == you.world()->primary_character() ) {
        if( target_ref ) {
            here.invalidate_map_cache( here.get_abs_sub().z() );
            if( you.mind().backlog.empty() || !you.mind().backlog.front().is_multi_type() ) {
                if( target_ref->is_appliance() ) {
                    ccb::domains::game::exam_appliance( *you.world(), *target_ref, mount_loc );
                } else {
                    ccb::domains::game::exam_vehicle( *you.world(), *target_ref, mount_loc, deck );
                }
            }
            return;
        } else {
            debugmsg( "process_activity ACT_VEHICLE: vehicle not found" );
        }
    }
}

namespace
{

bool select_vehicle_reqs( Character &you, const requirement_data &reqs,
                          const std::function<bool( const item & )> &filter,
                          std::vector<comp_selection<item_comp>> &items_out,
                          std::vector<comp_selection<tool_comp>> &tools_out )
{
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( you.pos_bub(), pickup_range, &you );
    items_out.reserve( reqs.get_components().size() );
    for( const std::vector<item_comp> &e : reqs.get_components() ) {
        comp_selection<item_comp> sel =
            ccb::domains::character::select_item_component( you, e, 1, map_inv, false, filter );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        items_out.push_back( std::move( sel ) );
    }
    tools_out.reserve( reqs.get_tools().size() );
    for( const std::vector<tool_comp> &e : reqs.get_tools() ) {
        comp_selection<tool_comp> sel =
            ccb::domains::character::select_tool_component( you, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        tools_out.push_back( std::move( sel ) );
    }
    return true;
}

void complete_vehicle_install( Character &you, map &here, vehicle &veh,
                               const tripoint_rel_ms &deck_mount, const vpart_id &part_id,
                               const std::optional<vehicle_work_selection> &owned_work )
{
    const point_rel_ms d = deck_mount.xy();
    const vpart_info &vpinfo = part_id.obj();
    const ret_val<void> valid_mount = ccb::domains::vehicles::topology::can_mount( veh, deck_mount,
                                      vpinfo );
    if( !valid_mount.success() ) {
        you.add_msg_player_or_npc( m_info,
                                   _( "You cannot install %2$s on vehicle deck %1$d: %3$s" ),
                                   _( "<npcname> cannot install %2$s on vehicle deck %1$d: %3$s" ),
                                   deck_mount.z() + 1, vpinfo.name(), valid_mount.str() );
        return;
    }
    const temp_crafting_inventory &inv = you.crafting_inventory();
    const requirement_data reqs = vpinfo.install_requirements();
    if( !reqs.can_make_with_inventory( &you, inv, veh_utils::is_installable_component, 1,
                                       craft_flags::none, false ) ) {
        you.add_msg_player_or_npc( m_info,
                                   _( "You don't meet the requirements to install the %s." ),
                                   _( "<npcname> doesn't meet the requirements to install the %s." ),
                                   vpinfo.name() );
        return;
    }

    item base;
    std::vector<item> installed_with;
    if( you.has_trait( trait_DEBUG_HS ) ) {
        base = item( vpinfo.base_item );
    } else {
        std::vector<comp_selection<item_comp>> sel_items;
        std::vector<comp_selection<tool_comp>> sel_tools;
        if( !select_vehicle_reqs( you, reqs, veh_utils::is_installable_component, sel_items, sel_tools ) ) {
            return;
        }
        for( const comp_selection<item_comp> &sel : sel_items ) {
            for( item &obj : you.consume_items( sel, 1, veh_utils::is_installable_component,
                                                sel.comp.type == vpinfo.base_item, true, true ) ) {
                if( obj.typeId() == vpinfo.base_item ) {
                    base = obj;
                } else {
                    installed_with.push_back( obj );
                }
            }
        }
        if( base.is_null() ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( you.world() );
            if( cs == nullptr || !cs->has_pending_choice() ) {
                ccb::sim::messages::push( you.world(),  m_info,
                                          _( "Could not find base part in requirements for %s." ), vpinfo.name() );
            }
            return;
        }
        for( const comp_selection<tool_comp> &sel : sel_tools ) {
            ccb::domains::character::consume_tools( you, sel, 1 );
        }
    }

    you.invalidate_crafting_inventory();
    const int partnum = ccb::domains::vehicles::topology::install_part( veh, here, deck_mount, part_id,
                        std::move( base ), installed_with );
    if( partnum < 0 ) {
        debugmsg( "complete_vehicle install part fails dx=%d dy=%d dz=%d id=%s",
                  d.x(), d.y(), deck_mount.z(), part_id.c_str() );
        return;
    }
    ::vehicle_part &vp_new = veh.part( partnum );
    const point_rel_ms q = ccb::domains::vehicles::topology::coord_translate( veh, d );
    if( owned_work ) {
        if( !owned_work->variant.empty() ) {
            vp_new.variant = owned_work->variant;
        }
        if( owned_work->direction ) {
            vp_new.direction = units::from_degrees( *owned_work->direction );
        }
    } else {
        if( vp_new.info().variants.size() > 1 ) {
            ccb::sim::prompts::change_vehicle_part_shape( here, veh, partnum );
        }
        if( vpinfo.has_flag( VPFLAG_CONE_LIGHT ) || vpinfo.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
            vpinfo.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ||
            vpinfo.has_flag( "SELECTABLE_ORIENTATION" ) ) {
            ccb::sim::prompts::orient_vehicle_part(
                here, &veh, vpinfo, partnum, ccb::protocol::world_coord{ q.x(), q.y(), 0 } );
        }
    }

    veh.refresh();
    ccb::domains::maps::add_vehicle_to_cache( here, &veh );

    const tripoint_bub_ms vehp = veh.bub_part_pos( here, partnum );
    // TODO: allow boarding for non-players as well.
    Character *const pl = ( you.world() != nullptr && you.world()->creatures() != nullptr ) ?
                          you.world()->creatures()->creature_at<Character>( vehp ) : nullptr;
    if( vpinfo.has_flag( VPFLAG_BOARDABLE ) && pl ) {
        ccb::domains::maps::board_vehicle( here, vehp, pl );
    }

    you.add_msg_if_player( m_good, _( "You install a %1$s into the %2$s." ), vp_new.name(), veh.name );

    for( const auto &sk : vpinfo.install_skills ) {
        you.practice( sk.first, veh_utils::calc_xp_gain( vpinfo, sk.first, you ) );
    }
}

void complete_vehicle_refill( Character &you, vehicle &veh, int vp_ind, item_location &src )
{
    if( !src ) {
        debugmsg( "Activity ACT_VEHICLE: missing refill source" );
        return;
    }

    vehicle_part &vp = veh.part( vp_ind );
    if( vp.is_tank() ) {
        // The source and tank may have changed while the activity was running.
        if( !src->is_container() || ccb::domains::items::num_item_stacks( *( src ) ) != 1 ) {
            you.add_msg_if_player( m_info, _( "You can no longer refill this tank from that container." ) );
            return;
        }
        item_location contained( src, &src->only_item() );
        if( !vp.fill_with( *contained ) ) {
            you.add_msg_if_player( m_info, _( "You can no longer refill this tank from that container." ) );
            return;
        }

        contents_change_handler handler;
        handler.unseal_pocket_containing( contained );

        const int remaining_ammo_capacity = vp.ammo_capacity( contained->ammo_type() ) -
                                            vp.ammo_remaining();
        if( remaining_ammo_capacity ) {
            //~ 1$s vehicle name, 2$s tank name
            you.add_msg_if_player( m_good, _( "You refill the %1$s's %2$s." ), veh.name, vp.name() );
        } else {
            //~ 1$s vehicle name, 2$s tank name
            you.add_msg_if_player( m_good, _( "You completely refill the %1$s's %2$s." ), veh.name, vp.name() );
        }

        if( contained->charges == 0 ) {
            contained.remove_item();
        } else {
            you.add_msg_if_player( m_good, _( "There's some left over!" ) );
        }

        handler.handle_by( you );
    } else if( vp.is_fuel_store() ) {
        contents_change_handler handler;
        handler.unseal_pocket_containing( src );

        const int qty = src->charges;
        ccb::domains::items::reload( vp.base, you, std::move( src ), qty );

        //~ 1$s vehicle name, 2$s reactor name
        you.add_msg_if_player( m_good, _( "You refuel the %1$s's %2$s." ), veh.name, vp.name() );

        handler.handle_by( you );
    } else {
        debugmsg( "vehicle part is not reloadable" );
        return;
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( veh );
}

void salvage_removed_part_components( Character &you, const map &here, vehicle_part &vp,
                                      std::list<item> &resulting_items )
{
    // damage reduces chance of success (0.8^damage_level)
    const double component_success_chance = std::pow( 0.8, vp.damage_level() );
    const double charges_min = std::clamp( component_success_chance, 0.0, 1.0 );
    const double charges_max = std::clamp( component_success_chance + 0.1, 0.0, 1.0 );
    const time_point now = calendar::now( you.world() != nullptr ? you.world() : here.world() );
    for( item &it : vp.get_salvageable( now ) ) {
        if( it.count_by_charges() ) {
            const int charges_befor = it.charges;
            it.charges *= rng_float( you.world(), charges_min, charges_max );
            const int charges_destroyed = charges_befor - it.charges;
            if( charges_destroyed > 0 ) {
                you.add_msg_player_or_npc( m_bad,
                                           _( "You fail to recover %1$d %2$s." ),
                                           _( "<npcname> fails to recover %1$d %2$s." ),
                                           charges_destroyed, it.type_name( charges_destroyed ) );
            }
            if( it.charges > 0 ) {
                resulting_items.push_back( it );
            }
        } else if( component_success_chance > rng_float( you.world(), 0, 1 ) ) {
            resulting_items.push_back( it );
        } else {
            you.add_msg_player_or_npc( m_bad,
                                       _( "You fail to recover %1$s." ),
                                       _( "<npcname> fails to recover %1$s." ),
                                       it.type_name() );
        }
    }
}

std::list<item> collect_removed_part_items( Character &you, map &here, vehicle &veh,
        vehicle_part &vp, const vpart_info &vpi, bool wall_wire_removal, bool broken,
        bool smash_remove )
{
    std::list<item> resulting_items;
    vehicle_stack contents = veh.get_items( vp );
    resulting_items.insert( resulting_items.end(), contents.begin(), contents.end() );
    contents.clear();

    if( broken ) {
        you.add_msg_if_player( _( "You remove the broken %1$s from the %2$s." ), vp.name(), veh.name );
    } else if( smash_remove ) {
        you.add_msg_if_player( _( "You smash the %1$s to bits, removing it from the %2$s." ),
                               vp.name(), veh.name );
    } else {
        you.add_msg_if_player( _( "You remove the %1$s from the %2$s." ), vp.name(), veh.name );
    }

    if( wall_wire_removal ) {
        ccb::domains::vehicles::topology::part_to_item( veh, here, vp );
    } else if( vpi.has_flag( "TOW_CABLE" ) ) {
        ccb::domains::vehicles::kinematics::invalidate_towing( veh, here, true, &you );
    } else if( broken || smash_remove ) {
        item_group::ItemList pieces = vp.pieces_for_broken_part( calendar::now( here.world() ) );
        resulting_items.insert( resulting_items.end(), pieces.begin(), pieces.end() );
    } else {
        resulting_items.push_back( ccb::domains::vehicles::topology::removed_part( veh, here, vp ) );
        salvage_removed_part_components( you, here, vp, resulting_items );
        for( const std::pair<const skill_id, int> &sk : vpi.install_skills ) {
            // removal is half as educational as installation
            you.practice( sk.first, veh_utils::calc_xp_gain( vpi, sk.first, you ) / 2 );
        }
    }
    return resulting_items;
}

void complete_vehicle_remove( player_activity &act, Character &you, map &here, vehicle &veh,
                              int vp_ind, const tripoint_abs_ms &act_pos, bool appliance_removal )
{
    vehicle_part *vp = &veh.part( vp_ind );
    const vpart_info &vpi = vp->info();
    const bool wall_wire_removal = appliance_removal && vpi.id == vpart_ap_wall_wiring;
    const bool broken = vp->is_broken();
    const bool smash_remove = vpi.has_flag( "SMASH_REMOVE" );
    const ccb::sim::WorldRuntime *const res_world = you.world() != nullptr ? you.world()
            : here.world();
    if( const craft_reservation_index *const res_idx = try_get_craft_reservations( res_world ) ) {
        if( res_idx->vehicle_part_reserved( vp->get_base().uid().get_value() ) ) {
            //~  1$s is the vehicle part name
            ccb::sim::messages::push( you.world(),  m_info, _( "The %1$s is in use by an unattended craft." ),
                                      vpi.name() );
            return;
        }
    }
    const temp_crafting_inventory &inv = you.crafting_inventory();
    const requirement_data &reqs = vpi.removal_requirements();
    if( !reqs.can_make_with_inventory( &you, inv, is_crafting_component ) ) {
        //~  1$s is the vehicle part name
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You don't meet the requirements to remove the %1$s." ), vpi.name() );
        return;
    }
    std::vector<comp_selection<item_comp>> sel_items;
    std::vector<comp_selection<tool_comp>> sel_tools;
    if( !select_vehicle_reqs( you, reqs, is_crafting_component, sel_items, sel_tools ) ) {
        return;
    }
    for( const comp_selection<item_comp> &sel : sel_items ) {
        you.consume_items( sel, 1, is_crafting_component );
    }
    for( const comp_selection<tool_comp> &sel : sel_tools ) {
        ccb::domains::character::consume_tools( you, sel, 1 );
    }
    you.invalidate_crafting_inventory();

    std::list<item> resulting_items = collect_removed_part_items(
                                          you, here, veh, *vp, vpi, wall_wire_removal, broken, smash_remove );

    // Power cables must remove parts from the target vehicle, too.
    if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
        ccb::domains::vehicles::topology::remove_remote_part( veh, here, *vp );
    }

    vehicle *removal_target = &veh;
    if( appliance_removal && veh.part_count() > 1 ) {
        // Split up power grids
        ccb::domains::vehicles::topology::find_and_split_vehicles( veh, here, { vp_ind } );
        ccb::domains::vehicles::topology::part_removal_cleanup( veh, here );
        // Ensure the position, pivot, and precalc points are up-to-date
        veh.pos -= veh.pivot_anchor[0];
        ccb::domains::vehicles::topology::precalc_mounts( veh, 0, veh.turn_dir, point_rel_ms::zero );
        ccb::domains::maps::rebuild_vehicle_level_caches( here );

        if( auto newpart = here.veh_at( act_pos ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
            removal_target = &newpart->vehicle();
            vp = &newpart->part();
        } else {
            debugmsg( "No appliance part left to remove after splitting vehicle!" );
            vp = nullptr;
        }
        //always stop after removing an appliance
        act.set_to_null();
    }

    if( vp ) {
        // Splitting a grid can move the selected part to another vehicle.
        const tripoint_rel_ms part_mount = vp->mount_pos3();
        const tripoint_bub_ms part_pos = removal_target->bub_part_pos( here, *vp );
        ccb::domains::vehicles::topology::unlink_cables( *( removal_target ), here, part_mount, you, false,
                appliance_removal || vpi.location == vpart_location_structure,
                appliance_removal || vpi.has_flag( VPFLAG_CABLE_PORTS ) ||
                vpi.has_flag( VPFLAG_BATTERY ) );
        if( removal_target->part_count_real() <= 1 ) {
            you.add_msg_if_player( _( "You completely dismantle the %s." ), removal_target->name );
            act.set_to_null();
            here.destroy_vehicle( removal_target );
        } else {
            ccb::domains::vehicles::topology::remove_part( *( removal_target ), *vp );
            ccb::domains::vehicles::topology::part_removal_cleanup( *( removal_target ), here );
            if( removal_target->parts_at_relative( part_mount, true ).empty() ) {
                ccb::domains::maps::clear_vehicle_point_from_cache( here, removal_target, part_pos );
            }
        }
    }
    if( you.tracks_activity_output_items() ) {
        for( item &it : resulting_items ) {
            activity_helpers::mark_activity_item( it, you );
        }
    }
    std::vector<item_location> locs = put_into_vehicle_or_drop_ret_locs( you,
                                      item_drop_reason::deliberate, resulting_items );
    if( you.tracks_activity_output_items() ) {
        for( const item_location &itl : locs ) {
            you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( itl );
        }
    }
}

} // namespace

void vehicle_activity_actor::complete_vehicle( player_activity &act, Character &you )
{
    map &here = target_map( you );
    vehicle *target = resolve_target( here );
    if( !target || !vp_id.is_valid() || ( operator_id.is_valid() && operator_id != you.getID() ) ) {
        you.add_msg_if_player( m_info, _( "The vehicle work target is no longer available." ) );
        act.set_to_null();
        return;
    }
    if( owned_work ) {
        you.invalidate_crafting_inventory();
        if( !validate_owned_work( you, here, *target ) ) {
            you.add_msg_if_player( m_info, _( "The vehicle work requirements are no longer met." ) );
            act.set_to_null();
            return;
        }
    }
    operator_id = you.getID();
    vehicle &veh = *target;

    switch( sub_activity ) {
        case VEHICLE_INSTALL:
            complete_vehicle_install( you, here, veh, vp_mount_location_opp, vp_id, owned_work );
            break;
        case VEHICLE_REPAIR:
            veh_utils::repair_part( here, veh, veh.part( vp_index ), you );
            break;
        case VEHICLE_REFILL:
            complete_vehicle_refill( you, veh, vp_index, refill_location );
            break;
        case VEHICLE_REMOVE_APPLIANCE:
        case VEHICLE_REMOVE:
            complete_vehicle_remove( act, you, here, veh, vp_index, vp_location,
                                     sub_activity == VEHICLE_REMOVE_APPLIANCE );
            break;
        case VEHICLE_SHAPE:
            if( owned_work ) {
                veh.part( vp_index ).variant = owned_work->variant;
                here.invalidate_map_cache( vp_location.z() );
            }
            break;
        case VEHICLE_UNPLUG:
            // Unplug action just sheds loose connections,
            // assuming vehicle::shed_loose_parts was already called so that
            // the removed parts have had time to be processed
            you.add_msg_if_player( _( "You disconnect the %s's power connection." ), veh.name );
            break;
        default:
            break;
    }
    you.invalidate_crafting_inventory();
    you.invalidate_weight_carried_cache();
}

void vehicle_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "sub_activity", sub_activity );
    jsout.member( "vehicle_act_duration", vehicle_act_duration );
    jsout.member( "vehicle_points", vehicle_points );
    jsout.member( "vehicle_uid", vehicle_uid );
    jsout.member( "part_uid", part_uid );
    jsout.member( "operator_id", operator_id );
    jsout.member( "vp_location", vp_location );
    jsout.member( "vp_mount_location", vp_mount_location );
    jsout.member( "vp_mount_location_opp", vp_mount_location_opp );
    jsout.member( "vp_index", vp_index );
    jsout.member( "vp_id", vp_id );
    jsout.member( "refill_location", refill_location );
    if( owned_work ) {
        jsout.member( "owned_work", *owned_work );
        jsout.member( "initial_repair_damage", initial_repair_damage );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> vehicle_activity_actor::deserialize( JsonValue &jsin )
{
    vehicle_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "sub_activity", actor.sub_activity );
    data.read( "vehicle_act_duration", actor.vehicle_act_duration );
    data.read( "vehicle_points", actor.vehicle_points );
    data.read( "vehicle_uid", actor.vehicle_uid );
    data.read( "part_uid", actor.part_uid );
    data.read( "operator_id", actor.operator_id );
    data.read( "vp_location", actor.vp_location );
    data.read( "vp_mount_location", actor.vp_mount_location );
    data.read( "vp_mount_location_opp", actor.vp_mount_location_opp );
    data.read( "vp_index", actor.vp_index );
    data.read( "vp_id", actor.vp_id );
    data.read( "refill_location", actor.refill_location );
    if( data.has_object( "owned_work" ) ) {
        actor.owned_work.emplace();
        data.read( "owned_work", *actor.owned_work, true );
        data.read( "initial_repair_damage", actor.initial_repair_damage );
    }

    return actor.clone();
}

std::optional<requirement_id> multi_vehicle_deconstruct_activity_actor::multi_activity_requirements(
    Character &you,
    activity_reason_info &act_info, const tripoint_bub_ms &src_loc, const zone_data * )
{
    return multi_activity_actor::vehicle_work_requirements( you, act_info, src_loc );
}

std::unique_ptr<activity_actor> multi_vehicle_deconstruct_activity_actor::deserialize(
    JsonValue &jsin )
{
    multi_vehicle_deconstruct_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

std::optional<requirement_id> multi_vehicle_repair_activity_actor::multi_activity_requirements(
    Character &you,
    activity_reason_info &act_info, const tripoint_bub_ms &src_loc, const zone_data * )
{
    return multi_activity_actor::vehicle_work_requirements( you, act_info, src_loc );
}

std::unique_ptr<activity_actor> multi_vehicle_repair_activity_actor::deserialize( JsonValue &jsin )
{
    multi_vehicle_repair_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}


