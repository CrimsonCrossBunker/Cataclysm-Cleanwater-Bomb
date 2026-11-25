#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ammo.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enums.h"
#include "explosion.h"
#include "faction.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "gun_mode.h"
#include "item.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_uid.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_scale_constants.h"
#include "material.h"
#include "math_defines.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "item_core_internal.h"

static const std::string EOC_CABLE_RELOCATION_TURN_VAR( "eoc_cable_relocation_turn" );
static constexpr int EOC_CABLE_RELOCATION_TURNS = 100;
static const itype_id itype_power_cord( "power_cord" );

item::link_data &item::link()
{
    if( link_ ) {
        return *link_;
    }
    if( !can_link_up() ) {
        debugmsg( "%s is creating link_data even though it doesn't have a link_up action!  can_link_up() should be checked before using link().",
                  tname() );
    }
    return *( link_ = cata::make_value<item::link_data>() );
}

const item::link_data &item::link() const
{
    if( link_ ) {
        return *link_;
    }
    if( !can_link_up() ) {
        debugmsg( "%s is creating link_data even though it doesn't have a link_up action!  can_link_up() should be checked before using link().",
                  tname() );
    }
    return *( link_ = cata::make_value<item::link_data>() );
}

bool item::has_link_data() const
{
    return !!link_;
}

bool item::can_link_up() const
{
    const bool can_link = has_link_data() || type->can_use( "link_up" );
    if( can_link && !get_use( "link_up" ) ) {
        debugmsg( "can_link_up() found no link_up use function for %s. Most likely missing link_up in item transform",
                  type_name() );
        return false;
    }
    return can_link;
}

bool item::link_has_state( link_state state ) const
{
    return !has_link_data() ? state == link_state::no_link :
           link_->source == state || link_->target == state;
}

bool item::link_has_states( link_state source, link_state target ) const
{
    return !has_link_data() ? source == link_state::no_link && target == link_state::no_link :
           ( link_->source == source || link_->source == link_state::automatic ) &&
           ( link_->target == target || link_->target == link_state::automatic );
}

bool item::has_no_links() const
{
    return !has_link_data() ? true :
           link_->source == link_state::no_link && link_->target == link_state::no_link;
}

std::string item::link_name() const
{
    return has_flag( flag_CABLE_SPOOL ) ? label( 1 ) : string_format( _( " %s's cable" ), label( 1 ) );
}

ret_val<void> item::link_to( const optional_vpart_position &linked_vp, link_state link_type )
{
    return linked_vp ? link_to( linked_vp->vehicle(), linked_vp->mount_pos3(), link_type ) :
           ret_val<void>::make_failure();
}

ret_val<void> item::link_to( const optional_vpart_position &first_linked_vp,
                             const optional_vpart_position &second_linked_vp, link_state link_type )
{
    if( !first_linked_vp || !second_linked_vp ) {
        return ret_val<void>::make_failure();
    }
    // Link up the second vehicle first so, if it's a tow cable, the first vehicle will tow the second.
    ret_val<void> result = link_to( second_linked_vp->vehicle(), second_linked_vp->mount_pos3(),
                                    link_type );
    if( !result.success() ) {
        return result;
    }
    return link_to( first_linked_vp->vehicle(), first_linked_vp->mount_pos3(), link_type );
}

ret_val<void> item::link_to( vehicle &veh, const point_rel_ms &mount, link_state link_type )
{
    return link_to( veh, tripoint_rel_ms( mount, 0 ), link_type );
}

ret_val<void> item::link_to( vehicle &veh, const tripoint_rel_ms &mount, link_state link_type )
{
    map &here = get_map();

    if( !can_link_up() ) {
        return ret_val<void>::make_failure( _( "The %s doesn't have a cable!" ), type_name() );
    }

    // First, check if the desired link is actually possible.

    int tow_port = -1;
    if( link_type == link_state::vehicle_tow ) {
        if( veh.has_tow_attached() || veh.is_towed() || veh.is_towing() ) {
            return ret_val<void>::make_failure( _( "That vehicle already has a tow-line attached." ) );
        } else if( !veh.is_external_part( &here, veh.mount_to_tripoint( &here, mount ) ) ) {
            return ret_val<void>::make_failure( _( "You can't attach a tow-line to an internal part." ) );
        } else {
            const auto mounted_parts = veh.parts_at_relative( mount, true );
            tow_port = mounted_parts.empty() ? -1 : mounted_parts.front();
            if( tow_port < 0 || veh.part( tow_port ).is_broken() ) {
                return ret_val<void>::make_failure( _( "You can't attach the tow-line there." ) );
            }
            if( !veh.part( tow_port ).carried_stack.empty() ) {
                return ret_val<void>::make_failure( _( "You can't attach a tow-line to a racked part." ) );
            }
        }
    } else {
        const link_up_actor *it_actor = static_cast<const link_up_actor *>
                                        ( get_use( "link_up" )->get_actor_ptr() );
        bool can_link_port = ( link_type == link_state::vehicle_port ||
                               link_type == link_state::automatic ) &&
                             it_actor->targets.find( link_state::vehicle_port ) != it_actor->targets.end() &&
                             veh.avail_linkable_part( mount, true ) != -1;

        bool can_link_battery = ( link_type == link_state::vehicle_battery ||
                                  link_type == link_state::automatic ) &&
                                it_actor->targets.find( link_state::vehicle_battery ) != it_actor->targets.end() &&
                                veh.avail_linkable_part( mount, false ) != -1;

        if( !can_link_port && !can_link_battery ) {
            return ret_val<void>::make_failure( _( "The %s can't connect to that." ), type_name() );
        } else if( link_type == link_state::automatic ) {
            link_type = can_link_port ? link_state::vehicle_port : link_state::vehicle_battery;
        }
    }

    const bool bio_link = link_has_states( link_state::no_link, link_state::bio_cable );
    if( bio_link || has_no_links() ) {

        // No link exists, so start a new link to a vehicle/appliance.

        link().source = bio_link ? link_state::bio_cable : link_state::no_link;
        link().target = link_type;
        link().t_veh = veh.get_safe_reference();
        link().t_abs_pos = link().t_veh->pos_abs();
        link().t_mount = mount;
        const int port = link_type == link_state::vehicle_tow ?
                         tow_port :
                         veh.avail_linkable_part( mount, link_type == link_state::vehicle_port );
        link().t_part_uid = port >= 0 ? veh.part( port ).get_base().uid().get_value() : 0;
        link().s_bub_pos = tripoint_bub_ms::min; // Forces the item to check the length during process_link.

        update_link_traits();
        return ret_val<void>::make_success();
    }

    // There's already a link, so connect the previous vehicle/appliance to the new one.

    if( !link_has_state( link_state::no_link ) ) {
        debugmsg( "Failed to connect the %s, both ends are already connected!", tname() );
        return ret_val<void>::make_failure();
    }
    if( !link().t_veh ) {
        vehicle *found_veh = vehicle::find_vehicle( here, link().t_abs_pos );
        if( found_veh ) {
            link().t_veh = found_veh->get_safe_reference();
        } else {
            debugmsg( "Failed to connect the %s, it lost its vehicle pointer!", tname() );
            return ret_val<void>::make_failure();
        }
    }
    vehicle *prev_veh = link().t_veh.get();
    if( prev_veh == &veh ) {
        return ret_val<void>::make_failure( _( "You cannot connect the %s to itself." ), prev_veh->name );
    }

    // Prepare target tripoints for the cable parts that'll be added to the selected/previous vehicles
    const std::pair<tripoint_abs_ms, tripoint_abs_ms> prev_part_target = std::make_pair(
            veh.mount_to_tripoint_abs( mount ),
            veh.pos_abs() );
    const std::pair<tripoint_abs_ms, tripoint_abs_ms> sel_part_target = std::make_pair(
            prev_veh->mount_to_tripoint_abs( link().t_mount ),
            prev_veh->pos_abs() );

    for( const vpart_reference &vpr : prev_veh->get_any_parts( VPFLAG_POWER_TRANSFER ) ) {
        if( vpr.part().target.first == prev_part_target.first &&
            vpr.part().target.second == prev_part_target.second ) {
            return ret_val<void>::make_failure( _( "The %1$s and %2$s are already connected." ),
                                                veh.name, prev_veh->name );
        }
    }

    if( rl_dist( prev_part_target.first, sel_part_target.first ) > link().max_length ) {
        return ret_val<void>::make_failure( _( "The %s can't stretch that far!" ), type_name() );
    }

    const itype_id item_id = typeId();
    vpart_id vpid = vpart_id::NULL_ID();
    for( const vpart_info &e : vehicles::parts::get_all() ) {
        if( e.base_item == item_id ) {
            vpid = e.id;
            break;
        }
    }

    if( vpid.is_null() ) {
        debugmsg( "item %s is not base item of any vehicle part!", item_id.c_str() );
        return ret_val<void>::make_failure();
    }

    const tripoint_rel_ms prev_mount = link().t_mount;

    const ret_val<void> can_mount1 = prev_veh->can_mount( prev_mount, *vpid );
    if( !can_mount1.success() ) {
        //~ %1$s - cable name, %2$s - the reason why it failed
        return ret_val<void>::make_failure( _( "You can't attach the %1$s: %2$s" ),
                                            type_name(), can_mount1.str() );
    }
    const ret_val<void> can_mount2 = veh.can_mount( mount, *vpid );
    if( !can_mount2.success() ) {
        //~ %1$s - cable name, %2$s - the reason why it failed
        return ret_val<void>::make_failure( _( "You can't attach the %1$s: %2$s" ),
                                            type_name(), can_mount2.str() );
    }

    vehicle_part prev_veh_part( vpid, item( *this ) );
    prev_veh_part.target.first = prev_part_target.first;
    prev_veh_part.target.second = prev_part_target.second;
    prev_veh->install_part( here, prev_mount, std::move( prev_veh_part ) );
    prev_veh->precalc_mounts( 1, prev_veh->pivot_rotation[1], prev_veh->pivot_anchor[1] );

    vehicle_part sel_veh_part( vpid, item( *this ) );
    sel_veh_part.target.first = sel_part_target.first;
    sel_veh_part.target.second = sel_part_target.second;
    veh.install_part( here, mount, std::move( sel_veh_part ) );
    veh.precalc_mounts( 1, veh.pivot_rotation[1], veh.pivot_anchor[1] );

    if( link_type == link_state::vehicle_tow ) {
        if( link().source == link_state::vehicle_tow ) {
            veh.tow_data.set_towing( prev_veh, &veh ); // Previous vehicle is towing.
        } else {
            veh.tow_data.set_towing( &veh, prev_veh ); // Previous vehicle is being towed.
        }
    }

    if( typeId() != itype_power_cord ) {
        // Remove linked_flag from attached parts - the just-added cable vehicle parts do the same thing.
        reset_link();
    }
    //~ %1$s - first vehicle name, %2$s - second vehicle name - %3$s - cable name,
    return ret_val<void>::make_success( _( "You connect the %1$s and %2$s with the %3$s." ),
                                        prev_veh->disp_name(), veh.disp_name(), type_name() );
}

void item::update_link_traits()
{
    if( !can_link_up() ) {
        return;
    }

    const link_up_actor *it_actor = static_cast<const link_up_actor *>
                                    ( get_use( "link_up" )->get_actor_ptr() );
    link().max_length = it_actor->cable_length == -1 ? type->maximum_charges() : it_actor->cable_length;
    link().efficiency = it_actor->efficiency < ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ?
                        0.0f : it_actor->efficiency;
    // Reset s_bub_pos to force the item to check the length during process_link.
    link().s_bub_pos = tripoint_bub_ms::min;
    link().last_processed = calendar::turn;

    for( const item *cable : cables() ) {
        if( !cable->can_link_up() ) {
            continue;
        }
        const link_up_actor *actor = static_cast<const link_up_actor *>
                                     ( cable->get_use( "link_up" )->get_actor_ptr() );
        link().max_length += actor->cable_length == -1 ? cable->type->maximum_charges() :
                             actor->cable_length;
        link().efficiency = link().efficiency < ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ? 0.0f :
                            link().efficiency * actor->efficiency;
    }

    if( link().efficiency >= ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
        link().charge_rate = it_actor->charge_rate.value();
        // Convert charge_rate to how long it takes to charge 1 kW, the unit batteries use.
        // 0 means batteries won't be charged, but it can still provide power to devices unless efficiency is also 0.
        if( it_actor->charge_rate != 0_W ) {
            double charge_rate = std::floor( 1000000.0 / abs( it_actor->charge_rate.value() ) + 0.5 );
            link().charge_interval = std::max( 1, static_cast<int>( charge_rate ) );
        }
    }
}

int item::link_length() const
{
    return has_no_links() ? -2 :
           link_has_state( link_state::needs_reeling ) ? -1 : link().length;
}

int item::max_link_length() const
{
    return !has_link_data() ? -2 :
           link().max_length != -1 ? link().max_length : type->maximum_charges();
}

int item::link_sort_key() const
{
    const int length = link_length();
    int key = length >= 0 ? -1000000000 : length == -1 ? 0 : 1000000000;
    key += max_link_length() * 100000;
    return key - length;
}

bool item::process_link( map &here, Character *carrier, const tripoint_bub_ms &pos )
{
    if( link_length() < 0 ) {
        return false;
    }

    const bool is_cable_item = has_flag( flag_CABLE_SPOOL );

    // Old cables without a device UID retain the original flag-based lookup.
    const int64_t supply_uid = link().s_item_uid;
    const auto is_linked_supply = [&]( const item & device ) {
        return device.get_var( "cable" ) == "plugged_in" &&
               ( supply_uid <= 0 || device.uid().get_value() == supply_uid );
    };
    if( link().source == link_state::solarpack ) {
        const bool has_pack = carrier && ( supply_uid <= 0 ?
                                           carrier->worn_with_flag( flag_SOLARPACK_ON ) :
        carrier->cache_has_item_with( flag_SOLARPACK_ON, [&]( const item & device ) {
            return is_linked_supply( device ) && carrier->is_worn( device );
        } ) );
        if( !has_pack ) {
            add_msg_if_player_sees( pos, m_bad, _( "The %s has come loose from the solar pack." ),
                                    link_name() );
            reset_link( true, carrier );
            return false;
        }
    }
    if( link().source == link_state::ups &&
        ( !carrier || !carrier->cache_has_item_with( flag_IS_UPS, is_linked_supply ) ) ) {
        add_msg_if_player_sees( pos, m_bad, _( "The %s has come loose from the UPS." ), link_name() );
        reset_link( true, carrier );
        return false;
    }
    // Certain cable states should skip processing and also become inactive if dropped.
    if( ( link().target == link_state::no_link && link().source != link_state::vehicle_tow ) ||
        link().target == link_state::bio_cable ) {
        if( carrier == nullptr ) {
            return reset_link( true, nullptr, -1, true, pos );
        }
        return false;
    }

    const bool last_t_abs_pos_is_oob = !here.inbounds( link().t_abs_pos );
    const int current_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool has_eoc_relocation = has_var( EOC_CABLE_RELOCATION_TURN_VAR );
    int eoc_relocation_turn = static_cast<int>( get_var( EOC_CABLE_RELOCATION_TURN_VAR, -1 ) );
    if( has_eoc_relocation && eoc_relocation_turn < 0 ) {
        eoc_relocation_turn = current_turn + EOC_CABLE_RELOCATION_TURNS;
        set_var( EOC_CABLE_RELOCATION_TURN_VAR, eoc_relocation_turn );
    }
    const bool is_eoc_relocation = has_eoc_relocation &&
                                   eoc_relocation_turn >= current_turn;
    if( has_eoc_relocation && !is_eoc_relocation ) {
        erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
    }

    // Lambda function for checking if a cable has been stretched too long, resetting it if so.
    // @return True if the cable is disconnected.
    const auto check_length = [this, carrier, pos, last_t_abs_pos_is_oob, is_cable_item]() {
        if( debug_mode ) {
            add_msg_debug( debugmode::DF_IUSE, "%s linked to %s%s, length %d/%d", type_name(),
                           link().t_abs_pos.to_string_writable(), last_t_abs_pos_is_oob ? " (OoB)" : "",
                           link().length, link().max_length );
        }
        if( link().length > link().max_length ) {
            std::string cable_name = is_cable_item ? string_format( _( "over-extended %s" ), label( 1 ) ) :
                                     string_format( _( "%s's over-extended cable" ), label( 1 ) );
            if( carrier != nullptr ) {
                carrier->add_msg_if_player( m_bad, _( "Your %s breaks loose!" ), cable_name );
            } else {
                add_msg_if_player_sees( pos, m_bad, _( "Your %s breaks loose!" ), cable_name );
            }
            return true;
        } else if( link().length + M_SQRT2 >= link().max_length + 1 && carrier != nullptr ) {
            carrier->add_msg_if_player( m_warning, _( "Your %s is stretched to its limit!" ), link_name() );
        }
        return false;
    };

    // Check if the item has moved positions this turn.
    bool length_check_needed = false;
    if( link().s_bub_pos != pos ) {
        link().s_bub_pos = pos;
        length_check_needed = true;
    }

    // Re-establish vehicle pointer if it got lost or if this item just got loaded.
    if( !link().t_veh ) {
        vehicle *found_veh = vehicle::find_vehicle( here, link().t_abs_pos );
        if( !found_veh ) {
            if( last_t_abs_pos_is_oob ) {
                // Target is outside the reality bubble -- its submap is probably
                // just unloaded. Skip processing this turn; the cable will
                // reconnect when the target submap loads back in.
                return false;
            }
            if( is_eoc_relocation ) {
                return false;
            }
            erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
            return reset_link( true, carrier, -2, true, pos );
        }
        if( debug_mode ) {
            add_msg_debug( debugmode::DF_IUSE, "Re-established link of %s to %s.", type_name(),
                           found_veh->disp_name() );
        }
        link().t_veh = found_veh->get_safe_reference();
    }

    // Regular pointers are faster, so make one now that we know the reference is valid.
    vehicle *t_veh = link().t_veh.get();

    // copy_location moves map items before matching vehicle EOCs run.  During
    // that interval t_abs_pos already names the destination, while t_veh may
    // still point to the vehicle at the source.  Prefer the translated target
    // during the short relocation window.
    if( is_eoc_relocation && link().t_abs_pos != t_veh->pos_abs() ) {
        if( vehicle *translated_veh = vehicle::find_vehicle( here, link().t_abs_pos ) ) {
            link().t_veh = translated_veh->get_safe_reference();
            t_veh = translated_veh;
        } else {
            return false;
        }
    }
    if( is_eoc_relocation ) {
        erase_var( EOC_CABLE_RELOCATION_TURN_VAR );
    }

    // We should skip processing if the last saved target point is out of bounds, since vehicles give innacurate absolute coordinates when out of bounds.
    // However, if the linked vehicle is moving fast enough, we should always do processing to avoid erroneously skipping linked items riding inside of it.
    if( last_t_abs_pos_is_oob && t_veh->velocity < HALF_MAPSIZE_X * 400 ) {
        if( !length_check_needed ) {
            return false;
        }
        link().length = rl_dist( here.get_abs( pos ), link().t_abs_pos ) +
                        link().t_mount.abs().x() + link().t_mount.abs().y() + link().t_mount.abs().z();
        if( check_length() ) {
            return reset_link( true, carrier );
        }
        return false;
    }

    // Find the vp_part index the cable is linked to.
    const auto matches_port = [&]( int index ) {
        const vehicle_part &part = t_veh->part( index );
        return !part.removed && !part.is_fake && !part.is_broken() && part.mount_pos3() == link().t_mount &&
               ( link().t_part_uid <= 0 || is_eoc_relocation ||
                 part.get_base().uid().get_value() == link().t_part_uid );
    };
    int link_vp_index = -1;
    if( link().target == link_state::vehicle_port ) {
        for( int idx : t_veh->cable_ports ) {
            if( matches_port( idx ) ) {
                link_vp_index = idx;
                break;
            }
        }
    } else if( link().target == link_state::vehicle_battery ) {
        for( int idx : t_veh->batteries ) {
            if( matches_port( idx ) ) {
                link_vp_index = idx;
                break;
            }
        }
        if( link_vp_index == -1 ) {
            // Check cable_ports, since that includes appliances
            for( int idx : t_veh->cable_ports ) {
                if( matches_port( idx ) ) {
                    link_vp_index = idx;
                    break;
                }
            }
        }
    } else if( link_has_state( link_state::vehicle_tow ) ) {
        for( const int port : t_veh->parts_at_relative( link().t_mount, true ) ) {
            if( matches_port( port ) ) {
                link_vp_index = port;
                break;
            }
        }
    }
    if( link_vp_index == -1 ) {
        // The part with cable ports was lost, so disconnect the cable.
        return reset_link( true, carrier, -2, true, pos );
    }

    if( link().last_processed <= t_veh->part( link_vp_index ).last_disconnected ) {
        add_msg_if_player_sees( pos, m_warning, string_format( _( "You detached the %s." ),
                type_name() ) );
        return reset_link( true, carrier, -2 );
    }
    vehicle_part &linked_part = t_veh->part( link_vp_index );
    if( link().t_part_uid <= 0 || is_eoc_relocation ) {
        link().t_part_uid = linked_part.get_base().uid().get_value();
    }
    linked_part.set_flag( vp_flag::linked_flag );

    int turns_elapsed = to_turns<int>( calendar::turn - link().last_processed );
    link().last_processed = calendar::turn;

    // Set the new absolute position to the vehicle's origin.
    tripoint_abs_ms new_t_abs_pos = t_veh->pos_abs();
    tripoint_bub_ms t_veh_bub_pos = here.get_bub( new_t_abs_pos );
    if( link().t_abs_pos != new_t_abs_pos ) {
        link().t_abs_pos = new_t_abs_pos;
        length_check_needed = true;
    }

    // If either of the link's connected sides moved, check the cable's length.
    if( length_check_needed ) {
        link().length = rl_dist( pos, t_veh_bub_pos + t_veh->part( link_vp_index ).precalc[0].raw() );
        if( check_length() ) {
            return reset_link( true, carrier, link_vp_index );
        }
    }

    // Extra behaviors for the cabled item.
    if( !is_cable_item ) {
        int power_draw = 0;

        if( link().efficiency < ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
            return false;
        }
        // Recharge or charge linked batteries
        power_draw -= charge_linked_batteries( *t_veh, turns_elapsed );

        // Tool power draw display
        if( active && type->tool && type->tool->power_draw > 0_W ) {
            power_draw -= type->tool->power_draw.value();
        }

        // Send total power draw to the vehicle so it can be displayed.
        if( power_draw != 0 ) {
            t_veh->linked_item_epower_this_turn += units::from_milliwatt( power_draw );
        }
    } else if( has_flag( flag_NO_DROP ) ) {
        debugmsg( "%s shouldn't exist outside of an item or vehicle part.", tname() );
        return true;
    }

    return false;
}
