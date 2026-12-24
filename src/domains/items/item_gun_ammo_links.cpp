#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <stack>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/map/power_network.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "item_core_internal.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const std::string EOC_CABLE_RELOCATION_TURN_VAR( "eoc_cable_relocation_turn" );
static constexpr int EOC_CABLE_RELOCATION_TURNS = 100;
static const itype_id itype_power_cord( "power_cord" );

item::link_data &ccb::domains::items::link( item &item_self )
{
    if( item_self.runtime_state().link_ ) {
        return *item_self.runtime_state().link_;
    }
    if( !item_self.can_link_up() ) {
        debugmsg( "%s is creating link_data even though it doesn't have a link_up action!  can_link_up() should be checked before using link().",
                  item_self.tname() );
    }
    return *( item_self.runtime_state().link_ = cata::make_value<item::link_data>() );
}

const item::link_data &ccb::domains::items::link( const item &item_self )
{
    if( item_self.runtime_state().link_ ) {
        return *item_self.runtime_state().link_;
    }
    if( !item_self.can_link_up() ) {
        debugmsg( "%s is creating link_data even though it doesn't have a link_up action!  can_link_up() should be checked before using link().",
                  item_self.tname() );
    }
    return *( item_self.runtime_state().link_ = cata::make_value<item::link_data>() );
}

bool ccb::domains::items::has_link_data( const item &item_self )
{
    return !!item_self.runtime_state().link_;
}

bool item::can_link_up() const
{
    const bool can_link = ccb::domains::items::has_link_data( *this ) || type->can_use( "link_up" );
    if( can_link && !get_use( "link_up" ) ) {
        debugmsg( "can_link_up() found no link_up use function for %s. Most likely missing link_up in item transform",
                  type_name() );
        return false;
    }
    return can_link;
}

bool ccb::domains::items::link_has_state( const item &item_self,  link_state state )
{
    return !ccb::domains::items::has_link_data( item_self ) ? state == link_state::no_link :
           item_self.runtime_state().link_->source == state ||
           item_self.runtime_state().link_->target == state;
}

bool ccb::domains::items::link_has_states( const item &item_self,  link_state source,
        link_state target )
{
    return !ccb::domains::items::has_link_data( item_self ) ? source == link_state::no_link &&
           target == link_state::no_link :
           ( item_self.runtime_state().link_->source == source ||
             item_self.runtime_state().link_->source == link_state::automatic ) &&
           ( item_self.runtime_state().link_->target == target ||
             item_self.runtime_state().link_->target == link_state::automatic );
}

bool ccb::domains::items::has_no_links( const item &item_self )
{
    return !ccb::domains::items::has_link_data( item_self ) ? true :
           item_self.runtime_state().link_->source == link_state::no_link &&
           item_self.runtime_state().link_->target == link_state::no_link;
}

std::string ccb::domains::items::link_name( const item &item_self )
{
    return item_self.has_flag( flag_CABLE_SPOOL ) ? ccb::domains::items::label( item_self,
            1 ) : string_format( _( " %s's cable" ), ccb::domains::items::label( item_self,  1 ) );
}

ret_val<void> ccb::domains::items::link_to( item &item_self,
        const optional_vpart_position &linked_vp, link_state link_type )
{
    return linked_vp ? ccb::domains::items::link_to( item_self,  linked_vp->vehicle(),
            linked_vp->mount_pos3(), link_type ) :
           ret_val<void>::make_failure();
}

ret_val<void> ccb::domains::items::link_to( item &item_self,
        const optional_vpart_position &first_linked_vp,
        const optional_vpart_position &second_linked_vp, link_state link_type )
{
    if( !first_linked_vp || !second_linked_vp ) {
        return ret_val<void>::make_failure();
    }
    // Link up the second vehicle first so, if it's a tow cable, the first vehicle will tow the second.
    ret_val<void> result = ccb::domains::items::link_to( item_self,  second_linked_vp->vehicle(),
                           second_linked_vp->mount_pos3(),
                           link_type );
    if( !result.success() ) {
        return result;
    }
    return ccb::domains::items::link_to( item_self,  first_linked_vp->vehicle(),
                                         first_linked_vp->mount_pos3(), link_type );
}

ret_val<void> ccb::domains::items::link_to( item &item_self,  vehicle &veh,
        const point_rel_ms &mount, link_state link_type )
{
    return ccb::domains::items::link_to( item_self,  veh, tripoint_rel_ms( mount, 0 ), link_type );
}

namespace
{

ret_val<void> validate_vehicle_link_target( const item &item_self, map &here, vehicle &veh,
        const tripoint_rel_ms &mount, link_state &link_type, int &tow_port )
{
    if( link_type == link_state::vehicle_tow ) {
        if( veh.has_tow_attached() || veh.is_towed() || veh.is_towing() ) {
            return ret_val<void>::make_failure( _( "That vehicle already has a tow-line attached." ) );
        }
        if( !ccb::domains::vehicles::topology::is_external_part( veh, &here,
                ccb::domains::vehicles::topology::mount_to_tripoint( veh, &here, mount ) ) ) {
            return ret_val<void>::make_failure( _( "You can't attach a tow-line to an internal part." ) );
        }
        const auto mounted_parts = veh.parts_at_relative( mount, true );
        tow_port = mounted_parts.empty() ? -1 : mounted_parts.front();
        if( tow_port < 0 || veh.part( tow_port ).is_broken() ) {
            return ret_val<void>::make_failure( _( "You can't attach the tow-line there." ) );
        }
        if( !veh.part( tow_port ).carried_stack.empty() ) {
            return ret_val<void>::make_failure( _( "You can't attach a tow-line to a racked part." ) );
        }
        return ret_val<void>::make_success();
    }

    const link_up_actor *it_actor = static_cast<const link_up_actor *>
                                    ( item_self.get_use( "link_up" )->get_actor_ptr() );
    bool can_link_port = ( link_type == link_state::vehicle_port ||
                           link_type == link_state::automatic ) &&
                         it_actor->targets.find( link_state::vehicle_port ) != it_actor->targets.end() &&
                         veh.avail_linkable_part( mount, true ) != -1;

    bool can_link_battery = ( link_type == link_state::vehicle_battery ||
                              link_type == link_state::automatic ) &&
                            it_actor->targets.find( link_state::vehicle_battery ) != it_actor->targets.end() &&
                            veh.avail_linkable_part( mount, false ) != -1;

    if( !can_link_port && !can_link_battery ) {
        return ret_val<void>::make_failure( _( "The %s can't connect to that." ), item_self.type_name() );
    }
    if( link_type == link_state::automatic ) {
        link_type = can_link_port ? link_state::vehicle_port : link_state::vehicle_battery;
    }
    return ret_val<void>::make_success();
}

ret_val<void> connect_two_vehicles_with_cable( item &item_self, map &here, vehicle &veh,
        const tripoint_rel_ms &mount, link_state link_type )
{
    if( !ccb::domains::items::link_has_state( item_self, link_state::no_link ) ) {
        debugmsg( "Failed to connect the %s, both ends are already connected!", item_self.tname() );
        return ret_val<void>::make_failure();
    }
    if( !ccb::domains::items::link( item_self ).t_veh ) {
        vehicle *found_veh = vehicle::find_vehicle( here,
                             ccb::domains::items::link( item_self ).t_abs_pos );
        if( found_veh ) {
            ccb::domains::items::link( item_self ).t_veh = found_veh->get_safe_reference();
        } else {
            debugmsg( "Failed to connect the %s, it lost its vehicle pointer!", item_self.tname() );
            return ret_val<void>::make_failure();
        }
    }
    vehicle *prev_veh = ccb::domains::items::link( item_self ).t_veh.get();
    if( prev_veh == &veh ) {
        return ret_val<void>::make_failure( _( "You cannot connect the %s to itself." ), prev_veh->name );
    }

    // Prepare target tripoints for the cable parts that'll be added to the selected/previous vehicles
    const std::pair<tripoint_abs_ms, tripoint_abs_ms> prev_part_target = std::make_pair(
                ccb::domains::vehicles::topology::mount_to_tripoint_abs( veh, mount ),
                veh.pos_abs() );
    const std::pair<tripoint_abs_ms, tripoint_abs_ms> sel_part_target = std::make_pair(
                ccb::domains::vehicles::topology::mount_to_tripoint_abs( *prev_veh,
                        ccb::domains::items::link( item_self ).t_mount ),
                prev_veh->pos_abs() );

    for( const vpart_reference &vpr : prev_veh->get_any_parts( VPFLAG_POWER_TRANSFER ) ) {
        if( vpr.part().target.first == prev_part_target.first &&
            vpr.part().target.second == prev_part_target.second ) {
            return ret_val<void>::make_failure( _( "The %1$s and %2$s are already connected." ),
                                                veh.name, prev_veh->name );
        }
    }

    if( rl_dist( prev_part_target.first, sel_part_target.first ) >
        ccb::domains::items::link( item_self ).max_length ) {
        return ret_val<void>::make_failure( _( "The %s can't stretch that far!" ), item_self.type_name() );
    }

    const itype_id item_id = item_self.typeId();
    vpart_id vpid = vpart_id::NULL_ID();
    for( const vpart_info &e : ::vehicles::parts::get_all() ) {
        if( e.base_item == item_id ) {
            vpid = e.id;
            break;
        }
    }

    if( vpid.is_null() ) {
        debugmsg( "item %s is not base item of any vehicle part!", item_id.c_str() );
        return ret_val<void>::make_failure();
    }

    const tripoint_rel_ms prev_mount = ccb::domains::items::link( item_self ).t_mount;

    const ret_val<void> can_mount1 = ccb::domains::vehicles::topology::can_mount( *prev_veh,
                                     prev_mount, *vpid );
    if( !can_mount1.success() ) {
        //~ %1$s - cable name, %2$s - the reason why it failed
        return ret_val<void>::make_failure( _( "You can't attach the %1$s: %2$s" ),
                                            item_self.type_name(), can_mount1.str() );
    }
    const ret_val<void> can_mount2 = ccb::domains::vehicles::topology::can_mount( veh, mount, *vpid );
    if( !can_mount2.success() ) {
        //~ %1$s - cable name, %2$s - the reason why it failed
        return ret_val<void>::make_failure( _( "You can't attach the %1$s: %2$s" ),
                                            item_self.type_name(), can_mount2.str() );
    }

    vehicle_part prev_veh_part( vpid, item( item_self ) );
    prev_veh_part.target.first = prev_part_target.first;
    prev_veh_part.target.second = prev_part_target.second;
    ccb::domains::vehicles::topology::install_part( *prev_veh, here, prev_mount,
            std::move( prev_veh_part ) );
    ccb::domains::vehicles::topology::precalc_mounts( *prev_veh, 1, prev_veh->pivot_rotation[1],
            prev_veh->pivot_anchor[1] );

    vehicle_part sel_veh_part( vpid, item( item_self ) );
    sel_veh_part.target.first = sel_part_target.first;
    sel_veh_part.target.second = sel_part_target.second;
    ccb::domains::vehicles::topology::install_part( veh, here, mount, std::move( sel_veh_part ) );
    ccb::domains::vehicles::topology::precalc_mounts( veh, 1, veh.pivot_rotation[1],
            veh.pivot_anchor[1] );

    if( link_type == link_state::vehicle_tow ) {
        if( ccb::domains::items::link( item_self ).source == link_state::vehicle_tow ) {
            veh.tow_data.set_towing( prev_veh, &veh ); // Previous vehicle is towing.
        } else {
            veh.tow_data.set_towing( &veh, prev_veh ); // Previous vehicle is being towed.
        }
    }

    if( item_self.typeId() != itype_power_cord ) {
        // Remove linked_flag from attached parts - the just-added cable vehicle parts do the same thing.
        ccb::domains::items::reset_link( item_self );
    }
    //~ %1$s - first vehicle name, %2$s - second vehicle name - %3$s - cable name,
    return ret_val<void>::make_success( _( "You connect the %1$s and %2$s with the %3$s." ),
                                        prev_veh->disp_name(), veh.disp_name(), item_self.type_name() );
}

} // namespace

ret_val<void> ccb::domains::items::link_to( item &item_self, vehicle &veh,
        const tripoint_rel_ms &mount, link_state link_type )
{
    if( veh.world() == nullptr ) {
        throw std::logic_error( "ccb::domains::items::link_to requires vehicle bound to WorldRuntime" );
    }
    map &here = veh.world()->current_map();

    if( !item_self.can_link_up() ) {
        return ret_val<void>::make_failure( _( "The %s doesn't have a cable!" ), item_self.type_name() );
    }

    // First, check if the desired link is actually possible.
    int tow_port = -1;
    const ret_val<void> valid = validate_vehicle_link_target( item_self, here, veh, mount,
                                link_type, tow_port );
    if( !valid.success() ) {
        return valid;
    }

    const bool bio_link = ccb::domains::items::link_has_states( item_self, link_state::no_link,
                          link_state::bio_cable );
    if( bio_link || ccb::domains::items::has_no_links( item_self ) ) {
        // No link exists, so start a new link to a vehicle/appliance.
        ccb::domains::items::link( item_self ).source = bio_link ? link_state::bio_cable :
                link_state::no_link;
        ccb::domains::items::link( item_self ).target = link_type;
        ccb::domains::items::link( item_self ).t_veh = veh.get_safe_reference();
        ccb::domains::items::link( item_self ).t_abs_pos = ccb::domains::items::link(
                    item_self ).t_veh->pos_abs();
        ccb::domains::items::link( item_self ).t_mount = mount;
        const int port = link_type == link_state::vehicle_tow ?
                         tow_port :
                         veh.avail_linkable_part( mount, link_type == link_state::vehicle_port );
        ccb::domains::items::link( item_self ).t_part_uid = port >= 0 ? veh.part(
                    port ).get_base().uid().get_value() : 0;
        ccb::domains::items::link( item_self ).s_bub_pos =
            tripoint_bub_ms::min; // Forces the item to check the length during process_link.

        ccb::domains::items::update_link_traits( item_self, calendar::now( here.world() ) );
        here.cache_state().appliance_power_dirty = true;
        if( here.world() != nullptr && here.world()->power_networks() != nullptr ) {
            here.world()->power_networks()->mark_topology_dirty();
        }
        ccb::domains::vehicles::sleep::wake_vehicle_grid( here, veh );
        return ret_val<void>::make_success();
    }

    // There's already a link, so connect the previous vehicle/appliance to the new one.
    const ret_val<void> multi = connect_two_vehicles_with_cable( item_self, here, veh, mount,
                                link_type );
    if( multi.success() ) {
        here.cache_state().appliance_power_dirty = true;
        if( here.world() != nullptr && here.world()->power_networks() != nullptr ) {
            here.world()->power_networks()->mark_topology_dirty();
        }
        ccb::domains::vehicles::sleep::wake_vehicle_grid( here, veh );
    }
    return multi;
}

void ccb::domains::items::update_link_traits( item &item_self, const time_point &now )
{
    if( !item_self.can_link_up() ) {
        return;
    }

    const link_up_actor *it_actor = static_cast<const link_up_actor *>
                                    ( item_self.get_use( "link_up" )->get_actor_ptr() );
    ccb::domains::items::link( item_self ).max_length = it_actor->cable_length == -1 ?
            item_self.type->maximum_charges() : it_actor->cable_length;
    ccb::domains::items::link( item_self ).efficiency = it_actor->efficiency <
            ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ?
            0.0f : it_actor->efficiency;
    // Reset s_bub_pos to force the item to check the length during process_link.
    ccb::domains::items::link( item_self ).s_bub_pos = tripoint_bub_ms::min;
    ccb::domains::items::link( item_self ).last_processed = now;

    for( const item *cable : ccb::domains::items::cables( item_self ) ) {
        if( !cable->can_link_up() ) {
            continue;
        }
        const link_up_actor *actor = static_cast<const link_up_actor *>
                                     ( cable->get_use( "link_up" )->get_actor_ptr() );
        ccb::domains::items::link( item_self ).max_length += actor->cable_length == -1 ?
                cable->type->maximum_charges() :
                actor->cable_length;
        ccb::domains::items::link( item_self ).efficiency = ccb::domains::items::link(
                    item_self ).efficiency < ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ? 0.0f :
                ccb::domains::items::link( item_self ).efficiency * actor->efficiency;
    }

    if( ccb::domains::items::link( item_self ).efficiency >=
        ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
        ccb::domains::items::link( item_self ).charge_rate = it_actor->charge_rate.value();
        // Convert charge_rate to how long it takes to charge 1 kW, the unit batteries use.
        // 0 means batteries won't be charged, but it can still provide power to devices unless efficiency is also 0.
        if( it_actor->charge_rate != 0_W ) {
            double charge_rate = std::floor( 1000000.0 / abs( it_actor->charge_rate.value() ) + 0.5 );
            ccb::domains::items::link( item_self ).charge_interval = std::max( 1,
                    static_cast<int>( charge_rate ) );
        }
    }
}

int ccb::domains::items::link_length( const item &item_self )
{
    return ccb::domains::items::has_no_links( item_self ) ? -2 :
           ccb::domains::items::link_has_state( item_self,
                   link_state::needs_reeling ) ? -1 : ccb::domains::items::link( item_self ).length;
}

int ccb::domains::items::max_link_length( const item &item_self )
{
    return !ccb::domains::items::has_link_data( item_self ) ? -2 :
           ccb::domains::items::link( item_self ).max_length != -1 ? ccb::domains::items::link(
               item_self ).max_length : item_self.type->maximum_charges();
}

int ccb::domains::items::link_sort_key( const item &item_self )
{
    const int length = ccb::domains::items::link_length( item_self );
    int key = length >= 0 ? -1000000000 : length == -1 ? 0 : 1000000000;
    key += ccb::domains::items::max_link_length( item_self ) * 100000;
    return key - length;
}

namespace
{

bool validate_link_supply_source( item &item_self, const ccb::sim::WorldRuntime *world,
                                  Character *carrier, const tripoint_bub_ms &pos,
                                  bool &early_ret )
{
    // Old cables without a device UID retain the original flag-based lookup.
    const int64_t supply_uid = ccb::domains::items::link( item_self ).s_item_uid;
    const auto is_linked_supply = [&]( const item & device ) {
        return device.get_var( "cable" ) == "plugged_in" &&
               ( supply_uid <= 0 || device.uid().get_value() == supply_uid );
    };
    if( ccb::domains::items::link( item_self ).source == link_state::solarpack ) {
        const bool has_pack = carrier && ( supply_uid <= 0 ?
                                           carrier->worn_with_flag( flag_SOLARPACK_ON ) :
        carrier->cache_has_item_with( flag_SOLARPACK_ON, [&]( const item & device ) {
            return is_linked_supply( device ) && carrier->is_worn( device );
        } ) );
        if( !has_pack ) {
            add_msg_if_player_sees( world, pos, m_bad, _( "The %s has come loose from the solar pack." ),
                                    ccb::domains::items::link_name( item_self ) );
            ccb::domains::items::reset_link( item_self, true, carrier );
            early_ret = false;
            return false;
        }
    }
    if( ccb::domains::items::link( item_self ).source == link_state::ups &&
        ( !carrier || !carrier->cache_has_item_with( flag_IS_UPS, is_linked_supply ) ) ) {
        add_msg_if_player_sees( world, pos, m_bad, _( "The %s has come loose from the UPS." ),
                                ccb::domains::items::link_name( item_self ) );
        ccb::domains::items::reset_link( item_self, true, carrier );
        early_ret = false;
        return false;
    }
    // Certain cable states should skip processing and also become inactive if dropped.
    if( ( ccb::domains::items::link( item_self ).target == link_state::no_link &&
          ccb::domains::items::link( item_self ).source != link_state::vehicle_tow ) ||
        ccb::domains::items::link( item_self ).target == link_state::bio_cable ) {
        early_ret = carrier == nullptr ?
                    ccb::domains::items::reset_link( item_self, true, nullptr, -1, true, pos ) : false;
        return false;
    }
    return true;
}

bool check_link_length_limit( item &item_self, const ccb::sim::WorldRuntime *world,
                              Character *carrier, const tripoint_bub_ms &pos,
                              bool last_t_abs_pos_is_oob, bool is_cable_item )
{
    if( debug_mode ) {
        add_msg_debug( debugmode::DF_IUSE, "%s linked to %s%s, length %d/%d", item_self.type_name(),
                       ccb::domains::items::link( item_self ).t_abs_pos.to_string_writable(),
                       last_t_abs_pos_is_oob ? " (OoB)" : "",
                       ccb::domains::items::link( item_self ).length,
                       ccb::domains::items::link( item_self ).max_length );
    }
    if( ccb::domains::items::link( item_self ).length >
        ccb::domains::items::link( item_self ).max_length ) {
        std::string cable_name = is_cable_item ?
                                 string_format( _( "over-extended %s" ), ccb::domains::items::label( item_self, 1 ) ) :
                                 string_format( _( "%s's over-extended cable" ), ccb::domains::items::label( item_self, 1 ) );
        if( carrier != nullptr ) {
            carrier->add_msg_if_player( m_bad, _( "Your %s breaks loose!" ), cable_name );
        } else {
            add_msg_if_player_sees( world, pos, m_bad, _( "Your %s breaks loose!" ), cable_name );
        }
        return true;
    }
    if( ccb::domains::items::link( item_self ).length + M_SQRT2 >=
        ccb::domains::items::link( item_self ).max_length + 1 && carrier != nullptr ) {
        carrier->add_msg_if_player( m_warning, _( "Your %s is stretched to its limit!" ),
                                    ccb::domains::items::link_name( item_self ) );
    }
    return false;
}

int find_linked_vehicle_part_index( item &item_self, vehicle &t_veh, bool is_eoc_relocation )
{
    const auto matches_port = [&]( int index ) {
        const vehicle_part &part = t_veh.part( index );
        return !part.removed && !part.is_fake && !part.is_broken() &&
               part.mount_pos3() == ccb::domains::items::link( item_self ).t_mount &&
               ( ccb::domains::items::link( item_self ).t_part_uid <= 0 || is_eoc_relocation ||
                 part.get_base().uid().get_value() == ccb::domains::items::link( item_self ).t_part_uid );
    };
    if( ccb::domains::items::link( item_self ).target == link_state::vehicle_port ) {
        for( int idx : t_veh.cable_ports ) {
            if( matches_port( idx ) ) {
                return idx;
            }
        }
    } else if( ccb::domains::items::link( item_self ).target == link_state::vehicle_battery ) {
        for( int idx : t_veh.batteries ) {
            if( matches_port( idx ) ) {
                return idx;
            }
        }
        // Check cable_ports, since that includes appliances
        for( int idx : t_veh.cable_ports ) {
            if( matches_port( idx ) ) {
                return idx;
            }
        }
    } else if( ccb::domains::items::link_has_state( item_self, link_state::vehicle_tow ) ) {
        for( const int port : t_veh.parts_at_relative( ccb::domains::items::link( item_self ).t_mount,
                true ) ) {
            if( matches_port( port ) ) {
                return port;
            }
        }
    }
    return -1;
}

bool apply_linked_item_power_draw( item &item_self, map &here, vehicle &t_veh, bool is_cable_item,
                                   int turns_elapsed )
{
    if( !is_cable_item ) {
        int power_draw = 0;

        if( ccb::domains::items::link( item_self ).efficiency <
            ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
            return false;
        }
        // Recharge or charge linked batteries
        power_draw -= ccb::domains::items::charge_linked_batteries( item_self, here, t_veh, turns_elapsed );

        // Tool power draw display
        if( item_self.active && item_self.type->tool && item_self.type->tool->power_draw > 0_W ) {
            power_draw -= item_self.type->tool->power_draw.value();
        }

        // Send total power draw to the vehicle so it can be displayed.
        if( power_draw != 0 ) {
            t_veh.linked_item_epower_this_turn += units::from_milliwatt( power_draw );
        }
    } else if( item_self.has_flag( flag_NO_DROP ) ) {
        debugmsg( "%s shouldn't exist outside of an item or vehicle part.", item_self.tname() );
        return true;
    }
    return false;
}

} // namespace

static bool resolve_linked_vehicle_for_process(
    item &item_self, map &here, Character *carrier, const tripoint_bub_ms &pos,
    const bool last_t_abs_pos_is_oob, const bool is_eoc_relocation, vehicle *&out_veh )
{
    if( !ccb::domains::items::link( item_self ).t_veh ) {
        vehicle *found_veh = vehicle::find_vehicle( here,
                             ccb::domains::items::link( item_self ).t_abs_pos );
        if( !found_veh ) {
            if( last_t_abs_pos_is_oob || is_eoc_relocation ) {
                return false;
            }
            item_self.erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
            return ccb::domains::items::reset_link( item_self, true, carrier, -2, true, pos );
        }
        if( debug_mode ) {
            add_msg_debug( debugmode::DF_IUSE, "Re-established link of %s to %s.", item_self.type_name(),
                           found_veh->disp_name() );
        }
        ccb::domains::items::link( item_self ).t_veh = found_veh->get_safe_reference();
    }

    vehicle *t_veh = ccb::domains::items::link( item_self ).t_veh.get();
    if( is_eoc_relocation && ccb::domains::items::link( item_self ).t_abs_pos != t_veh->pos_abs() ) {
        if( vehicle *translated_veh = vehicle::find_vehicle( here,
                                      ccb::domains::items::link( item_self ).t_abs_pos ) ) {
            ccb::domains::items::link( item_self ).t_veh = translated_veh->get_safe_reference();
            t_veh = translated_veh;
        } else {
            return false;
        }
    }
    if( is_eoc_relocation ) {
        item_self.erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
    }
    out_veh = t_veh;
    return true;
}

bool ccb::domains::items::process_link( item &item_self, map &here, Character *carrier,
                                        const tripoint_bub_ms &pos )
{
    if( ccb::domains::items::link_length( item_self ) < 0 ) {
        return false;
    }

    const bool is_cable_item = item_self.has_flag( flag_CABLE_SPOOL );
    bool early_ret = false;
    if( !validate_link_supply_source( item_self, here.world(), carrier, pos, early_ret ) ) {
        return early_ret;
    }

    const bool last_t_abs_pos_is_oob = !here.inbounds( ccb::domains::items::link(
                                           item_self ).t_abs_pos );
    const int current_turn = to_turns<int>( calendar::now( here.world() ) - calendar::turn_zero );
    const bool has_eoc_relocation = item_self.has_var( EOC_CABLE_RELOCATION_TURN_VAR );
    int eoc_relocation_turn = static_cast<int>( item_self.get_var( EOC_CABLE_RELOCATION_TURN_VAR,
                              -1 ) );
    if( has_eoc_relocation && eoc_relocation_turn < 0 ) {
        eoc_relocation_turn = current_turn + EOC_CABLE_RELOCATION_TURNS;
        item_self.set_var( EOC_CABLE_RELOCATION_TURN_VAR, eoc_relocation_turn );
    }
    const bool is_eoc_relocation = has_eoc_relocation && eoc_relocation_turn >= current_turn;
    if( has_eoc_relocation && !is_eoc_relocation ) {
        item_self.erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
    }

    bool length_check_needed = false;
    if( ccb::domains::items::link( item_self ).s_bub_pos != pos ) {
        ccb::domains::items::link( item_self ).s_bub_pos = pos;
        length_check_needed = true;
    }

    vehicle *t_veh = nullptr;
    if( !resolve_linked_vehicle_for_process(
            item_self, here, carrier, pos, last_t_abs_pos_is_oob, is_eoc_relocation, t_veh ) ) {
        return false;
    }

    // We should skip processing if the last saved target point is out of bounds, since vehicles give innacurate absolute coordinates when out of bounds.
    // However, if the linked vehicle is moving fast enough, we should always do processing to avoid erroneously skipping linked items riding inside of it.
    if( last_t_abs_pos_is_oob && t_veh->velocity < HALF_MAPSIZE_X * 400 ) {
        if( !length_check_needed ) {
            return false;
        }
        ccb::domains::items::link( item_self ).length =
            rl_dist( here.get_abs( pos ), ccb::domains::items::link( item_self ).t_abs_pos ) +
            ccb::domains::items::link( item_self ).t_mount.abs().x() +
            ccb::domains::items::link( item_self ).t_mount.abs().y() +
            ccb::domains::items::link( item_self ).t_mount.abs().z();
        if( check_link_length_limit( item_self, here.world(), carrier, pos, last_t_abs_pos_is_oob,
                                     is_cable_item ) ) {
            return ccb::domains::items::reset_link( item_self, true, carrier );
        }
        return false;
    }

    const int link_vp_index = find_linked_vehicle_part_index( item_self, *t_veh, is_eoc_relocation );
    if( link_vp_index == -1 ) {
        // The part with cable ports was lost, so disconnect the cable.
        return ccb::domains::items::reset_link( item_self, true, carrier, -2, true, pos );
    }

    if( ccb::domains::items::link( item_self ).last_processed <=
        t_veh->part( link_vp_index ).last_disconnected ) {
        add_msg_if_player_sees( here.world(), pos, m_warning, string_format( _( "You detached the %s." ),
                                item_self.type_name() ) );
        return ccb::domains::items::reset_link( item_self, true, carrier, -2 );
    }
    vehicle_part &linked_part = t_veh->part( link_vp_index );
    if( ccb::domains::items::link( item_self ).t_part_uid <= 0 || is_eoc_relocation ) {
        ccb::domains::items::link( item_self ).t_part_uid = linked_part.get_base().uid().get_value();
    }
    linked_part.set_flag( vp_flag::linked_flag );

    const time_point now = calendar::now( here.world() );
    int turns_elapsed = to_turns<int>( now - ccb::domains::items::link( item_self ).last_processed );
    ccb::domains::items::link( item_self ).last_processed = now;

    // Set the new absolute position to the vehicle's origin.
    tripoint_abs_ms new_t_abs_pos = t_veh->pos_abs();
    tripoint_bub_ms t_veh_bub_pos = here.get_bub( new_t_abs_pos );
    if( ccb::domains::items::link( item_self ).t_abs_pos != new_t_abs_pos ) {
        ccb::domains::items::link( item_self ).t_abs_pos = new_t_abs_pos;
        length_check_needed = true;
    }

    // If either of the link's connected sides moved, check the cable's length.
    if( length_check_needed ) {
        ccb::domains::items::link( item_self ).length =
            rl_dist( pos, t_veh_bub_pos + t_veh->part( link_vp_index ).precalc[0].raw() );
        if( check_link_length_limit( item_self, here.world(), carrier, pos, last_t_abs_pos_is_oob,
                                     is_cable_item ) ) {
            return ccb::domains::items::reset_link( item_self, true, carrier, link_vp_index );
        }
    }

    return apply_linked_item_power_draw( item_self, here, *t_veh, is_cable_item, turns_elapsed );
}
