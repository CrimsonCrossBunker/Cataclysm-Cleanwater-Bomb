#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"


#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <stdexcept>
#include <cstddef>
#include <functional>
#include <list>
#include <utility>

#include "domains/game/action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const itype_id itype_power_cord( "power_cord" );

using namespace ccb::internal::iuse_split;

std::optional<int> link_up_actor::link_to_veh_app( Character *p, item &it,
        const bool to_ports ) const
{
    map &here = target_map( p );
    // Selection: Attach electrical cable to vehicle ports / appliances, OR vehicle batteries.

    const auto can_link = [&here, &to_ports]( const tripoint_bub_ms & point ) {
        const optional_vpart_position ovp = here.veh_at( point );
        return ovp && ovp->vehicle().avail_linkable_part_at(
                   ovp->mount_pos3(),
                   ovp->vehicle().part( ovp->part_index() ).precalc[0], to_ports ) != -1;
    };
    std::vector<ccb::protocol::ChoiceOption> hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        if( can_link( cand ) ) {
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            hints.push_back( { cid, cid, true } );
        }
    }
    const ccb::protocol::ChoiceAnswer *const link_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::target_coord(
                    "iuse_actor::link_to_veh", _( "Attach the cable where?" ), std::move( hints ) ) );
    if( !link_ans || link_ans->cancelled || !link_ans->target_coord ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }
    const tripoint_bub_ms selection = here.get_bub( tripoint_abs_ms(
                                          link_ans->target_coord->x, link_ans->target_coord->y, link_ans->target_coord->z ) );
    const optional_vpart_position sel_vp = here.veh_at( selection );
    if( !sel_vp ) {
        p->add_msg_if_player( _( "There's no vehicle there." ) );
        return std::nullopt;
    }

    // You used to be able to plug cables in anywhere on a vehicle, so there's extra effort here
    // to inform players that they can only plug them into dashboards or electrical controls now.
    if( !can_link( selection ) ) {
        if( to_ports && sel_vp && sel_vp->vehicle().has_part( "CABLE_PORTS" ) ) {
            p->add_msg_if_player( m_info,
                                  _( "You can't attach it there - try the dashboard or electronics controls." ) );
        } else if( !to_ports && sel_vp && !sel_vp->vehicle().batteries.empty() ) {
            p->add_msg_if_player( m_info,
                                  _( "You can't attach it there - try the battery." ) );
        } else {
            p->add_msg_if_player( m_info, _( "You can't attach it there." ) );
        }
        return std::nullopt;
    }

    return attach_to_vehicle( *p, it, here, *sel_vp, to_ports ).value_or( 0 );
}

std::optional<int> link_up_actor::attach_to_vehicle( Character &who, item &it, map &here,
        const vpart_position &endpoint, const bool to_ports ) const
{
    const bool joining_vehicles = ccb::domains::items::link_has_state( it,
                                  link_state::vehicle_port ) ||
                                  ccb::domains::items::link_has_state( it,  link_state::vehicle_battery );
    const bool power_cord = it.typeId() == itype_power_cord;
    vehicle &destination = endpoint.vehicle();
    const int target_part_index = destination.avail_linkable_part_at(
                                      endpoint.mount_pos3(),
                                      destination.part( endpoint.part_index() ).precalc[0],
                                      to_ports );
    const tripoint_rel_ms target_mount = target_part_index >= 0
                                         ? destination.part( target_part_index ).mount_pos3()
                                         : endpoint.mount_pos3();
    if( joining_vehicles ) {
        vehicle *previous = ccb::domains::items::link( it ).t_veh.get();
        if( !previous ) {
            previous = vehicle::find_vehicle( here, ccb::domains::items::link( it ).t_abs_pos );
        }
        if( !previous ) {
            who.add_msg_if_player( m_bad, _( "The first end of the cable is no longer connected." ) );
            return std::nullopt;
        }
        const item::link_data &first = ccb::domains::items::link( it );
        const int port = previous->avail_linkable_part( first.t_mount,
                         first.target == link_state::vehicle_port );
        if( port < 0 || ( first.t_part_uid > 0 &&
                          previous->part( port ).get_base().uid().get_value() != first.t_part_uid ) ) {
            who.add_msg_if_player( m_bad, _( "The first end of the cable is no longer connected." ) );
            return std::nullopt;
        }
        if( power_cord && previous->is_powergrid() && destination.is_powergrid() ) {
            const tripoint_abs_ms from = ccb::domains::vehicles::topology::mount_to_tripoint_abs( *( previous ),
                                         ccb::domains::items::link( it ).t_mount );
            const tripoint_abs_ms to = ccb::domains::vehicles::topology::mount_to_tripoint_abs( destination,
                                       target_mount );
            if( from.z() == to.z() && from.xy().raw().distance( to.xy().raw() ) <= 1.5f &&
                ccb::domains::vehicles::topology::merge_appliance_into_grid( *( previous ),  &here,
                        destination ) ) {
                ccb::domains::vehicles::topology::part_removal_cleanup( *( previous ),  here );
                who.add_msg_if_player( _( "You merge the two power grids." ) );
                return 1;
            }
            // Fall back to a physical cord if the grids cannot merge.
        }
    }

    const bool had_bio_link = ccb::domains::items::link_has_state( it,  link_state::bio_cable );
    const ret_val<void> result = ccb::domains::items::link_to( it, destination, target_mount,
                                 to_ports ? link_state::vehicle_port : link_state::vehicle_battery );
    if( !result.success() ) {
        who.add_msg_if_player( m_bad, result.str() );
        return std::nullopt;
    }

    if( joining_vehicles ) {
        if( power_cord || who.has_item( it ) ) {
            who.add_msg_if_player( m_good, result.str() );
        }
        if( power_cord ) {
            // The installed cable parts now maintain the connection.
            ccb::domains::items::reset_link( it,  true, &who );
        }
    } else {
        const std::string name = target_part_index == -1 ? destination.name :
                                 destination.part( target_part_index ).name( false );
        if( had_bio_link ) {
            who.add_msg_if_player( m_good, _( "You are now plugged into the %s." ), name );
            ccb::domains::items::link( it ).source = link_state::bio_cable;
        } else {
            who.add_msg_if_player( _( "You connect the %1$s to the %2$s." ), it.type_name(), name );
        }
        ccb::domains::items::process( it,  here, &who, who.pos_bub( here ) );
    }
    who.mod_moves( -move_cost );
    return joining_vehicles ? 1 : 0; // The caller consumes a completed cable.
}

std::optional<int> link_up_actor::link_tow_cable( Character *p, item &it,
        const bool to_towing ) const
{
    map &here = target_map( p );

    const auto can_link = [&here]( const tripoint_bub_ms & point ) {
        const optional_vpart_position ovp = here.veh_at( point );
        return ovp && ccb::domains::vehicles::topology::is_external_part( ovp->vehicle(),  &here,  point );
    };

    std::vector<ccb::protocol::ChoiceOption> hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
        if( can_link( cand ) ) {
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            hints.push_back( { cid, cid, true } );
        }
    }
    const ccb::protocol::ChoiceAnswer *const tow_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::target_coord(
                    "iuse_actor::link_tow_cable",
                    to_towing ? _( "Attach cable to the vehicle that will do the towing." )
                    : _( "Attach cable to the vehicle that will be towed." ),
                    std::move( hints ) ) );
    if( !tow_ans || tow_ans->cancelled || !tow_ans->target_coord ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }
    const tripoint_bub_ms selection = here.get_bub( tripoint_abs_ms(
                                          tow_ans->target_coord->x, tow_ans->target_coord->y, tow_ans->target_coord->z ) );
    const optional_vpart_position sel_vp = here.veh_at( selection );
    if( !sel_vp ) {
        p->add_msg_if_player( _( "There's no vehicle there." ) );
        return std::nullopt;
    }

    return attach_tow_cable( *p, it, here, *sel_vp, to_towing ).value_or( 0 );
}

std::optional<int> link_up_actor::attach_tow_cable( Character &who, item &it, map &here,
        const vpart_position &endpoint, const bool to_towing ) const
{
    const bool starting = ccb::domains::items::has_no_links( it );
    if( !starting &&
        !ccb::domains::items::link_has_states( it,
                to_towing ? link_state::no_link : link_state::vehicle_tow,
                to_towing ? link_state::vehicle_tow : link_state::no_link ) ) {
        return std::nullopt;
    }
    vehicle &destination = endpoint.vehicle();
    const ret_val<void> result = ccb::domains::items::link_to( it,  destination, endpoint.mount_pos3(),
                                 link_state::vehicle_tow );
    if( !result.success() ) {
        who.add_msg_if_player( m_bad, result.str() );
        return std::nullopt;
    }

    if( starting ) {
        ccb::domains::items::link( it ).source = to_towing ? link_state::vehicle_tow : link_state::no_link;
        ccb::domains::items::link( it ).target = to_towing ? link_state::no_link : link_state::vehicle_tow;
        who.add_msg_if_player( _( "You connect the %1$s to the %2$s." ), it.type_name(),
                               destination.name );
        ccb::domains::items::process( it,  here, &who, who.pos_bub( here ) );
    } else if( who.has_item( it ) ) {
        who.add_msg_if_player( m_good, result.str() );
    }

    who.mod_moves( -move_cost );
    return starting ? 0 : 1;
}

bool link_up_actor::compatible_extension( const item &cable, const item &selected ) const
{
    const bool spool = cable.has_flag( flag_CABLE_SPOOL );
    const bool loose = spool ? ccb::domains::items::link_has_state( cable,
                       link_state::no_link ) : ccb::domains::items::has_no_links( cable );
    if( &cable == &selected || !loose || !selected.can_link_up() ||
        ccb::domains::items::link_length( cable ) == -1 ||
        ccb::domains::items::link_length( selected ) == -1 ||
        ccb::domains::items::link_has_state( cable,  link_state::vehicle_tow ) ||
        ccb::domains::items::link_has_state( selected,  link_state::vehicle_tow ) ||
        cable.has_item( selected ) ||
        selected.has_item( cable ) || ( !ccb::domains::items::has_no_links( cable ) &&
                                        !ccb::domains::items::has_no_links( selected ) ) ) {
        return false;
    }
    if( spool ) {
        const bool device = !selected.has_flag( flag_CABLE_SPOOL );
        return ( !device || can_extend.count( "ELECTRICAL_DEVICES" ) ) &&
               can_extend.count( selected.typeId().str() );
    }
    const use_function *use = selected.type->get_use( "link_up" );
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    return selected.has_flag( flag_CABLE_SPOOL ) && actor &&
           actor->can_extend_electrical_devices();
}

item_location link_up_actor::query_cable_extension( Character &who,
        const item_location &cable ) const
{
    if( !( who.world() != nullptr && &who == &who.world()->player() ) || !cable ) {
        return {};
    }
    const bool spool = cable->has_flag( flag_CABLE_SPOOL );
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> ext_opts;
    for( const item_location &cand : who.all_items_loc() ) {
        if( cand && cable && compatible_extension( *cable, *cand ) ) {
            ext_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    if( candidates.empty() ) {
        who.add_msg_if_player( m_info, _( "You don't have a compatible cable." ) );
        return {};
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::cable_extension",
                    spool ? _( "Extend which cable?" ) : _( "Extend with which cable?" ),
                    std::move( ext_opts ) ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= candidates.size() ) {
        return {};
    }
    return candidates[*ans->selected_index];
}

namespace
{
struct prepared_cable_extension {
    item_location extension;
    item_location receiver;
    item combined;
    std::vector<item> additions;
    bool relocate = false;
    bool needs_spill = false;
};

std::optional<prepared_cable_extension> prepare_cable_extension( Character &who,
        const link_up_actor &actor, item_location cable, item_location selected )
{
    if( !cable || !selected || !selected.held_by( who ) || !selected->is_owned_by( who, true ) ||
        !actor.compatible_extension( *cable, *selected ) ||
        !can_remove_from_item_pockets( who, cable ) || !can_remove_from_item_pockets( who, selected ) ) {
        return std::nullopt;
    }
    prepared_cable_extension work;
    const bool spool = cable->has_flag( flag_CABLE_SPOOL );
    work.extension = spool ? cable : selected;
    work.receiver = spool ? selected : cable;
    work.combined = *work.receiver;
    std::vector<const item *> cables = ccb::domains::items::cables( *( work.extension ) );
    cables.push_back( work.extension.get_item() );
    for( const item *part : cables ) {
        if( part->count_by_charges() ) {
            return std::nullopt;
        }
        item copy( *part );
        copy.get_contents().clear_items();
        ccb::domains::items::reset_link( copy,  false, nullptr, -2 );
        if( !work.combined.put_in( copy, pocket_type::CABLE, false, nullptr, true ).success() ) {
            return std::nullopt;
        }
        work.additions.push_back( std::move( copy ) );
    }

    if( !ccb::domains::items::has_no_links( *( work.extension ) ) ) {
        ccb::domains::items::link( work.combined ) = ccb::domains::items::link( *( work.extension ) );
    }
    ccb::domains::items::update_link_traits( work.combined, calendar::now( who.world() ) );
    if( work.receiver.has_parent() && work.receiver.parent_pocket() != work.extension.parent_pocket() &&
        ( work.receiver.volume_capacity() < work.combined.volume() - work.receiver->volume() ||
          work.receiver.weight_capacity() < work.combined.weight() - work.receiver->weight() ) ) {
        const item_location parent = work.receiver.parent_item();
        work.relocate = parent &&
                        ccb::domains::items::can_contain( *( parent ),  work.combined, false, false, false, false,
                                item_location(), 10000000_ml, false ).success();
        work.needs_spill = !work.relocate;
    }
    return work;
}
} // namespace

bool link_up_actor::confirm_cable_extension( Character &who, item_location cable,
        item_location selected, bool &allow_spill ) const
{
    const auto work = prepare_cable_extension( who, *this, cable, selected );
    if( !work ) {
        return false;
    }
    if( work->needs_spill ) {
        const std::string prompt_msg = string_format(
                                           _( "The %1$s can't contain the %2$s with the %3$s attached.  Continue?" ),
                                           work->receiver.parent_item()->type_name(), work->receiver->type_name(),
                                           work->extension->type_name() );
        const ccb::protocol::ChoiceAnswer *const spill_ans = ccb::sim::ChoiceSession::query_active(
                    who.world(),
                    ccb::protocol::ChoiceSpec::confirm( "iuse_actor::cable_extension_spill", prompt_msg ) );
        allow_spill = spill_ans && !spill_ans->cancelled && spill_ans->confirmed;
    } else {
        allow_spill = false;
    }
    return !work->needs_spill || allow_spill;
}

static bool append_cable_additions( item_location &receiver, const item &extension,
                                    const std::vector<item> &additions, const time_point &now )
{
    std::vector<item *> inserted;
    for( const item &part : additions ) {
        const auto placed = receiver->get_contents().insert_item( part, pocket_type::CABLE );
        if( placed.success() ) {
            inserted.push_back( placed.value() );
            continue;
        }
        for( item *entry : inserted ) {
            if( item_pocket *pocket = ccb::domains::items::contained_where( *receiver, *entry ) ) {
                pocket->remove_item( *entry );
            }
        }
        receiver.on_contents_changed();
        return false;
    }
    if( !ccb::domains::items::has_no_links( extension ) ) {
        ccb::domains::items::link( *receiver ) = ccb::domains::items::link( extension );
    }
    ccb::domains::items::update_link_traits( *receiver, now );
    return true;
}

std::optional<int> link_up_actor::extend_cable( Character &who, map &here, item_location cable,
        item_location selected, bool allow_spill ) const
{
    const auto work = prepare_cable_extension( who, *this, cable, selected );
    if( !work || ( work->needs_spill && !allow_spill ) ) {
        return std::nullopt;
    }
    item_location receiver = work->receiver;
    item_location extension = work->extension;
    const std::string extension_name = extension->type_name();
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();

    if( work->relocate ) {
        item_location parent = receiver.parent_item();
        const auto inserted = parent->get_contents().insert_item( work->combined, pocket_type::CONTAINER );
        if( !inserted.success() ) {
            return std::nullopt;
        }
        receiver.remove_item();
        receiver = item_location( parent, inserted.value() );
    } else if( !append_cable_additions( receiver, *extension, work->additions,
                                        calendar::now( who.world() != nullptr ? who.world() : here.world() ) ) ) {
        return std::nullopt;
    }

    extension.remove_item();
    if( !lifetime || !context || !receiver ) {
        return 0;
    }
    receiver.on_contents_changed();
    receiver.make_active();
    who.add_msg_if_player( _( "You extend the %1$s with the %2$s." ),
                           ccb::domains::items::link_name( *( receiver ) ),
                           extension_name );
    ccb::domains::items::process( *( receiver ),  here, &who, who.pos_bub( here ) );
    if( lifetime && context ) {
        ccb::domains::character::invalidate_inventory_validity_cache( who );
        ccb::domains::character::drop_invalid_inventory( who );
        if( lifetime ) {
            who.mod_moves( -move_cost );
        }
    }
    return 0;
}

std::optional<int> link_up_actor::link_extend_cable( Character *p, item &it, map *here,
        const tripoint_bub_ms &pnt ) const
{
    const character_action_guard lifetime( *p );
    const auto context = here->get_context_reference();
    const item_location cable = form_loc( *p, here, pnt, it );
    const item_location selected = query_cable_extension( *p, cable );
    bool allow_spill = false;
    if( !lifetime || !context || !confirm_cable_extension( *p, cable, selected, allow_spill ) ||
        !lifetime || !context ) {
        return std::nullopt;
    }
    return extend_cable( *p, *here, cable, selected, allow_spill );
}

std::optional<int> link_up_actor::remove_extensions( Character *p, item &it ) const
{
    std::list<item *> all_cables = ccb::domains::items::all_items_ptr( it,  pocket_type::CABLE );
    all_cables.remove_if( []( const item * cable ) {
        return !cable->has_flag( flag_CABLE_SPOOL ) || !cable->can_link_up();
    } );

    if( all_cables.empty() ) {
        // Delete any non-cables that somehow got into the pocket.
        it.get_contents().clear_pockets_if( []( item_pocket const & pocket ) {
            return pocket.is_type( pocket_type::CABLE );
        } );
        return 0;
    }

    item cable_main_copy( *all_cables.back() );
    all_cables.pop_back();
    if( !all_cables.empty() ) {
        for( item *cable : all_cables ) {
            item cable_copy( *cable );
            cable_copy.get_contents().clear_items();
            ccb::domains::items::reset_link( cable_copy,  false, nullptr, -2 );
            if( !cable_main_copy.put_in( cable_copy, pocket_type::CABLE, false, nullptr, true ).success() ) {
                return std::nullopt;
            }
        }
    }
    p->add_msg_if_player( _( "You disconnect the %1$s from the %2$s." ),
                          cable_main_copy.type_name(), it.type_name() );

    it.get_contents().clear_pockets_if( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::CABLE );
    } );

    if( ccb::domains::items::has_link_data( it ) ) {
        // If the item was linked, keep the extension cables linked.
        ccb::domains::items::link( cable_main_copy ) = ccb::domains::items::link( it );
        ccb::domains::items::reset_link( it,  true, p );
        ccb::domains::items::update_link_traits( cable_main_copy, calendar::now( p->world() ) );
        ccb::domains::items::process( cable_main_copy,  target_map( p ), p, p->pos_bub() );
    }

    p->i_add_or_drop( cable_main_copy );
    p->mod_moves( -move_cost );
    return 0;
}

