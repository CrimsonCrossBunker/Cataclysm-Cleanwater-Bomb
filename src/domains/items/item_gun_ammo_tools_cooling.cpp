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

#include "domains/items/ammo.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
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
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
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
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const ammotype ammo_battery( "battery" );
static const fault_id fault_overheat_safety( "fault_overheat_safety" );
static const itype_id itype_battery( "battery" );
static const skill_id skill_archery( "archery" );

int ccb::domains::items::charge_linked_batteries( item &item_self,  map &here, vehicle &linked_veh, int turns_elapsed )
{
    if( !ccb::domains::items::has_link_data( item_self ) || ccb::domains::items::link( item_self ).charge_rate == 0 || ccb::domains::items::link( item_self ).charge_interval < 1 ) {
        return 0;
    }

    // Find a battery-flavored magazine to charge; on multimag items only
    // the battery well is meaningful here.
    item *parent_mag = nullptr;
    for( item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        if( mag && ccb::domains::items::ammo_capacity( *( mag ), ammo_battery, true, here.world() ) > 0 ) {
            parent_mag = mag;
            break;
        }
    }
    if( !ccb::domains::items::is_battery( item_self ) ) {
        if( !parent_mag || !parent_mag->has_flag( flag_RECHARGE ) ) {
            return 0;
        }
    }

    const int battery_charges = parent_mag ? parent_mag->ammo_remaining() : item_self.ammo_remaining();
    const int battery_capacity = parent_mag
                                 ? ccb::domains::items::ammo_capacity( *( parent_mag ), ammo_battery, true, here.world() )
                                 : ccb::domains::items::ammo_capacity( item_self, ammo_battery, true, here.world() );
    const bool power_in = ccb::domains::items::link( item_self ).charge_rate > 0;
    if( power_in ? battery_charges >= battery_capacity : battery_charges <= 0 ) {
        return 0;
    }
    // Direct receiver for ammo_set so multimag items don't add charges to
    // the wrong well.
    item *charge_target = parent_mag ? parent_mag : ( &item_self );

    // Normally efficiency is the chance to get a charge every charge_interval, but if we're catching up from
    // time spent outside the reality bubble it should be applied as a percentage of the total instead.
    bool short_time_passed = turns_elapsed <= ccb::domains::items::link( item_self ).charge_interval;

    if( turns_elapsed < 1 || ( short_time_passed &&
                               !calendar::once_every( here.world(),
                                       time_duration::from_turns( ccb::domains::items::link( item_self ).charge_interval ) ) ) ) {
        // Too early to get any charge
        return ccb::domains::items::link( item_self ).charge_rate;
    }

    if( power_in ) {
        int available_charges = linked_veh.connected_battery_power_level( here ).first;
        int wanted_charges = battery_capacity - battery_charges;

        // Nothing to charge or nothing to charge with
        if( wanted_charges == 0 || available_charges == 0 ) {
            return ccb::domains::items::link( item_self ).charge_rate;
        }

        if( short_time_passed ) {
            // Single charge - subtract one from source, roll against efficiency to add one to destination
            int deficit = ccb::domains::vehicles::power_grid::discharge_battery( linked_veh,  here, 1, true );
            if( deficit == 0 &&
                rng_float( here.world(),  0.0, 1.0 ) <= ccb::domains::items::link( item_self ).efficiency ) {
                charge_target->ammo_set( itype_battery, charge_target->ammo_remaining() + 1 );
            }
        } else {
            // Multiple charges - get minimum from available charges, possible transfer in given time and
            // amount of charges destination needs to charge itself to full with given efficiency.
            // Subtract that value from the source and after reduction by efficiency add it to the destination.
            int possible_transfer =
                static_cast<int>( turns_elapsed * 1.0f / ccb::domains::items::link( item_self ).charge_interval );
            int required_charges = static_cast<int>( wanted_charges / ccb::domains::items::link( item_self ).efficiency );
            int spent_charges = std::min( { possible_transfer, available_charges, required_charges } );
            int deficit = ccb::domains::vehicles::power_grid::discharge_battery( linked_veh,  here, spent_charges, true );
            int actual_spent = spent_charges - deficit;
            // Avoid rounding error on full charge
            int received_charges = actual_spent >= required_charges
                                   ? wanted_charges
                                   : static_cast<int>( actual_spent * ccb::domains::items::link( item_self ).efficiency );

            charge_target->ammo_set( itype_battery,
                                     charge_target->ammo_remaining() + received_charges );
        }
    } else {
        const auto [bat_remaining, bat_capacity] = linked_veh.connected_battery_power_level( here );
        int available_charges = battery_charges;
        int wanted_charges = bat_capacity - bat_remaining;

        // Nothing to charge or nothing to charge with
        if( wanted_charges == 0 || available_charges == 0 ) {
            return ccb::domains::items::link( item_self ).charge_rate;
        }

        if( short_time_passed ) {
            // Single charge - subtract one from source, roll against efficiency to add one to destination
            charge_target->ammo_set( itype_battery, charge_target->ammo_remaining() - 1 );
            if( rng_float( here.world(),  0.0, 1.0 ) <= ccb::domains::items::link( item_self ).efficiency ) {
                int surplus = ccb::domains::vehicles::power_grid::charge_battery( linked_veh,  here, 1, true );
                if( surplus != 0 ) {
                    // Battery couldn't accept the charge, refund it
                    charge_target->ammo_set( itype_battery, charge_target->ammo_remaining() + 1 );
                }
            }
        } else {
            // Multiple charges - get minimum from available charges, possible transfer in given time and
            // amount of charges destination needs to charge itself to full with given efficiency.
            // Subtract that value from the source and after reduction by efficiency add it to the destination.
            int possible_transfer =
                static_cast<int>( turns_elapsed * 1.0f / ccb::domains::items::link( item_self ).charge_interval );
            int required_charges = static_cast<int>( wanted_charges / ccb::domains::items::link( item_self ).efficiency );
            int spent_charges = std::min( { possible_transfer, available_charges, required_charges } );
            // Avoid rounding error on full charge
            int received_charges = spent_charges == required_charges
                                   ? wanted_charges
                                   : static_cast<int>( spent_charges * ccb::domains::items::link( item_self ).efficiency );

            int surplus = ccb::domains::vehicles::power_grid::charge_battery( linked_veh,  here, received_charges, true );
            int actual_received = received_charges - surplus;
            // Only deduct from source what was actually accepted (accounting for efficiency)
            int actual_spent = actual_received == wanted_charges
                               ? required_charges
                               : static_cast<int>( actual_received / ccb::domains::items::link( item_self ).efficiency );
            // Ensure we don't spend more than planned
            actual_spent = std::min( actual_spent, spent_charges );

            charge_target->ammo_set( itype_battery,
                                     charge_target->ammo_remaining() - actual_spent );
        }
    }
    return ccb::domains::items::link( item_self ).charge_rate;
}

bool ccb::domains::items::reset_link( item &item_self,  bool unspool_if_too_long, Character *p, int vpart_index,
                       const bool loose_message, const tripoint_bub_ms cable_position )
{
    if( !ccb::domains::items::has_link_data( item_self ) ) {
        return item_self.has_flag( flag_NO_DROP );
    }
    if( unspool_if_too_long && ccb::domains::items::link_has_state( item_self,  link_state::needs_reeling ) ) {
        // Cables that need reeling should be reset with a reel_cable_activity_actor instead.
        return false;
    }

    if( vpart_index != -2 && ccb::domains::items::link( item_self ).t_veh ) {
        if( vpart_index == -1 ) {
            vehicle *t_veh = ccb::domains::items::link( item_self ).t_veh.get();
            const auto matches_port = [&]( int index ) {
                const vehicle_part &part = t_veh->part( index );
                return part.mount_pos3() == ccb::domains::items::link( item_self ).t_mount &&
                       ( ccb::domains::items::link( item_self ).t_part_uid <= 0 || part.get_base().uid().get_value() == ccb::domains::items::link( item_self ).t_part_uid );
            };
            if( ccb::domains::items::link( item_self ).target == link_state::vehicle_port ) {
                for( int idx : t_veh->cable_ports ) {
                    if( matches_port( idx ) ) {
                        vpart_index = idx;
                        break;
                    }
                }
            } else if( ccb::domains::items::link( item_self ).target == link_state::vehicle_battery ) {
                for( int idx : t_veh->batteries ) {
                    if( matches_port( idx ) ) {
                        vpart_index = idx;
                        break;
                    }
                }
                if( vpart_index == -1 ) {
                    for( int idx : t_veh->cable_ports ) {
                        if( matches_port( idx ) ) {
                            vpart_index = idx;
                            break;
                        }
                    }
                }
            } else if( ccb::domains::items::link_has_state( item_self,  link_state::vehicle_tow ) ) {
                for( const int port : t_veh->parts_at_relative( ccb::domains::items::link( item_self ).t_mount, true ) ) {
                    if( matches_port( port ) ) {
                        vpart_index = port;
                        break;
                    }
                }
            }
        }
        if( vpart_index != -1 ) {
            ccb::domains::items::link( item_self ).t_veh->part( vpart_index ).remove_flag( vp_flag::linked_flag );
        }
    }

    if( loose_message ) {
        if( p != nullptr ) {
            p->add_msg_if_player( m_warning, _( "Your %s has come loose." ), ccb::domains::items::link_name( item_self ) );
        } else {
            const vehicle *const linked_veh = ccb::domains::items::link( item_self ).t_veh.get();
            const ccb::sim::WorldRuntime *const link_world =
                item_self.runtime_state().world != nullptr
                ? item_self.runtime_state().world
                : ( linked_veh != nullptr ? linked_veh->world() : nullptr );
            add_msg_if_player_sees( link_world, cable_position, m_warning, _( "The %s has come loose." ),
                                    ccb::domains::items::link_name( item_self ) );
        }
    }

    if( unspool_if_too_long && ccb::domains::items::link( item_self ).length > item::LINK_RESPOOL_THRESHOLD ) {
        // Cables that are too long need to be manually rewound before reuse.
        ccb::domains::items::link( item_self ).source = link_state::needs_reeling;
        return false;
    }

    if( loose_message && p ) {
        p->add_msg_if_player( m_info, _( "You reel in the %s and wind it up." ), ccb::domains::items::link_name( item_self ) );
    }

    item_self.runtime_state().link_.reset();
    if( !ccb::domains::items::cables( item_self ).empty() ) {
        // If there are extensions, keep link active to maintain max_length.
        ccb::domains::items::update_link_traits( item_self );
    }
    return item_self.has_flag( flag_NO_DROP );
}

bool ccb::domains::items::process_linked_item( item &item_self,  Character *carrier, const tripoint_bub_ms & /*pos*/,
                                const link_state required_state )
{
    if( carrier == nullptr ) {
        item_self.erase_var( "cable" );
        item_self.active = false;
        return false;
    }
    const int64_t supply_uid = item_self.uid().get_value();
    const bool has_connected_cable = carrier->cache_has_item_with( "can_link_up", &item::can_link_up,
    [&]( const item & cable ) {
        return ccb::domains::items::has_link_data( cable ) && ccb::domains::items::link_has_state( cable,  required_state ) &&
               ( ccb::domains::items::link( cable ).s_item_uid <= 0 || ccb::domains::items::link( cable ).s_item_uid == supply_uid );
    } );
    if( !has_connected_cable ) {
        item_self.erase_var( "cable" );
        item_self.active = false;
    }
    return false;
}

units::energy ccb::domains::items::energy_per_second( const item &item_self )
{
    units::energy energy_to_burn;
    if( item_self.type->tool->turns_per_charge > 0 ) {
        energy_to_burn += units::from_kilojoule( std::max<int64_t>( ccb::domains::items::ammo_required( item_self ),
            1 ) ) / item_self.type->tool->turns_per_charge;
    } else if( item_self.type->tool->power_draw > 0_mW ) {
        energy_to_burn += item_self.type->tool->power_draw * 1_seconds;
    }
    return energy_to_burn;
}

bool ccb::domains::items::process_tool( item &item_self,  map &here, Character *carrier, const tripoint_bub_ms &pos )
{
    // FIXME: remove this once power armors don't need to be TOOL_ARMOR anymore
    if( ccb::domains::items::is_power_armor( item_self ) && carrier && ccb::domains::character::can_interface_armor( *(carrier) ) && ccb::domains::character::has_power( *(carrier) ) ) {
        return false;
    }

    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        // Per-turn drain throttled by turns_per_charge; shut down when empty.
        if( ccb::domains::items::tool_uses_remaining( item_self,  here, carrier ) == 0 ) {
            if( carrier ) {
                carrier->add_msg_if_player( m_info, _( "The %s ran out of charge!" ), item_self.tname() );
            }
            if( item_self.type->transform_into.has_value() ) {
                item_self.deactivate( carrier );
                return false;
            }
            return true;
        }
        const int interval = std::max( 1, item_self.type->tool->turns_per_charge );
        if( to_turn<int>( calendar::now( carrier != nullptr &&
                                         carrier->world() != nullptr ? carrier->world() : here.world() ) ) % interval == 0 ) {
            ccb::domains::items::consume_tool_uses( item_self,  1, here, pos, carrier );
        }
        const int charges_used = item_self.type->tick( carrier, item_self, &here, pos );
        const bool destroy = item_self.has_flag( flag_DESTROY_ON_CHARGE_USE );
        if( !destroy && charges_used > 0 ) {
            debugmsg( "Item %s consumes charges via tick_action, but should not", item_self.tname() );
        }
        return destroy && charges_used > 0;
    }

    // if insufficient available charges shutdown the tool
    if( ( item_self.type->tool->power_draw > 0_W || item_self.type->tool->turns_per_charge > 0 ) &&
        ( ( ccb::domains::items::uses_energy( item_self ) && ccb::domains::items::energy_remaining( item_self,  carrier ) < ccb::domains::items::energy_per_second( item_self ) ) ||
          ( !ccb::domains::items::uses_energy( item_self ) && ccb::domains::items::ammo_remaining_linked( item_self,  here, carrier ) == 0 ) ) ) {
        if( carrier && item_self.has_flag( flag_USE_UPS ) ) {
            carrier->add_msg_if_player( m_info, _( "You need an UPS to run the %s!" ), item_self.tname() );
        }
        if( carrier ) {
            carrier->add_msg_if_player( m_info, _( "The %s ran out of energy!" ), item_self.tname() );
        }
        if( item_self.type->transform_into.has_value() ) {
            item_self.deactivate( carrier );
            return false;
        } else {
            return true;
        }
    }

    if( ccb::domains::items::energy_remaining( item_self,  carrier ) > 0_J ) {
        ccb::domains::items::energy_consume( item_self,
                                             ccb::domains::items::energy_per_second( item_self ), &here, pos, carrier );
    } else {
        // Non-electrical charge consumption.
        int charges_to_use = 0;
        if( item_self.type->tool->turns_per_charge > 0 &&
            to_turn<int>( calendar::now( carrier != nullptr &&
                                         carrier->world() != nullptr ? carrier->world() : here.world() ) ) %
            item_self.type->tool->turns_per_charge == 0 ) {
            charges_to_use = std::max( ccb::domains::items::ammo_required( item_self ), 1 );
        }

        if( charges_to_use > 0 ) {
            ccb::domains::items::ammo_consume( item_self, charges_to_use, here, pos, carrier );
        }
    }

    // FIXME: some iuse functions return 1+ expecting to be destroyed (molotovs), others
    // to use charges, and others just because?
    // allow some items to opt into requesting destruction
    const int charges_used = item_self.type->tick( carrier, item_self, &here, pos );
    const bool destroy = item_self.has_flag( flag_DESTROY_ON_CHARGE_USE );
    if( !destroy && charges_used > 0 ) {
        debugmsg( "Item %s consumes charges via tick_action, but should not", item_self.tname() );
    }
    return destroy && charges_used > 0;
}

bool ccb::domains::items::process_blackpowder_fouling( item &item_self,  Character *carrier )
{
    // Rust is deterministic. At a total modifier of 1 (the max): 12 hours for first rust, then 24 (36 total), then 36 (72 total) and finally 48 (120 hours to go to XX)
    // this speeds up by the amount the gun is dirty, 2-6x as fast depending on dirt level. At minimum dirt, the modifier is 0.3x the speed of the above mentioned figures.
    item_self.set_var( "rust_timer", item_self.get_var( "rust_timer", 0 ) + std::min( 0.3 + item_self.get_var( "dirt", 0 ) / 200,
            1.0 ) );
    double time_mult = 1.0 + ( 4.0 * static_cast<double>( item_self.damage() ) ) / static_cast<double>
                       ( item_self.max_damage() );
    if( item_self.damage() < item_self.max_damage() && item_self.get_var( "rust_timer", 0 ) > 43200.0 * time_mult ) {
        ccb::domains::items::inc_damage( item_self );
        item_self.set_var( "rust_timer", 0 );
        if( carrier ) {
            carrier->add_msg_if_player( m_bad, _( "Your %s rusts due to corrosive powder fouling." ), item_self.tname() );
        }
    }
    return false;
}

bool ccb::domains::items::process_gun_cooling( item &item_self,  Character *carrier )
{
    double heat = item_self.get_var( "gun_heat", 0 );
    double overheat_modifier = 0;
    float overheat_multiplier = 1.0f;
    double cooling_modifier = 0;
    float cooling_multiplier = 1.0f;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        overheat_modifier += mod->type->gunmod->overheat_threshold_modifier;
        overheat_multiplier *= mod->type->gunmod->overheat_threshold_multiplier;
        cooling_modifier += mod->type->gunmod->cooling_value_modifier;
        cooling_multiplier *= mod->type->gunmod->cooling_value_multiplier;
    }
    double threshold = std::max( ( item_self.type->gun->overheat_threshold * overheat_multiplier ) +
                                 overheat_modifier, 5.0 );
    heat -= std::max( ( item_self.type->gun->cooling_value * cooling_multiplier ) + cooling_modifier, 0.5 );
    item_self.set_var( "gun_heat", std::max( 0.0, heat ) );
    if( ccb::domains::items::has_fault( item_self,  fault_overheat_safety ) && heat < threshold * 0.2 ) {
        ccb::domains::items::remove_fault( item_self,  fault_overheat_safety );
        if( carrier ) {
            carrier->add_msg_if_player( m_good, _( "Your %s beeps as its cooling cycle concludes." ), item_self.tname() );
        }
    }
    if( carrier ) {
        if( heat > threshold ) {
            carrier->add_msg_if_player( m_bad,
                                        _( "You can feel the struggling systems of your %s beneath the blare of the overheat alarm." ),
                                        item_self.tname() );
        } else if( heat > threshold * 0.8 ) {
            carrier->add_msg_if_player( m_bad, _( "Your %s frantically sounds an overheat alarm." ), item_self.tname() );
        } else if( heat > threshold * 0.6 ) {
            carrier->add_msg_if_player( m_warning, _( "Your %s sounds a heat warning chime!" ), item_self.tname() );
        }
    }
    return false;
}

bool ccb::domains::items::is_reloadable( const item &item_self )
{
    if( ( item_self.has_flag( flag_NO_RELOAD ) && !item_self.has_flag( flag_VEHICLE ) ) ||
        ( item_self.is_gun() && !item_self.ammo_default() ) ) {
        // turrets ignore NO_RELOAD flag
        // don't show guns without default ammo defined in reload ui
        return false;
    }

    for( const item_pocket *pocket : item_self.get_contents().get_all_reloadable_pockets() ) {
        if( pocket->is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( pocket->empty() || !ccb::domains::items::is_magazine_full( pocket->front() ) ) {
                return true;
            }
        } else if( pocket->is_type( pocket_type::MAGAZINE ) ) {
            // Parent aggregate stays correct when the integral mag is full
            // of casings (not counted against ammo_remaining()).
            if( ccb::domains::items::remaining_ammo_capacity( item_self ) > 0 ) {
                return true;
            }
        } else if( pocket->is_type( pocket_type::CONTAINER ) ) {
            // Container pockets are reloadable only if they are watertight, not full and do not contain non-liquid item
            if( pocket->full( false ) || !pocket->watertight() ) {
                continue;
            }
            if( pocket->empty() || pocket->front().made_of( phase_id::LIQUID ) ) {
                return true;
            }
        }
    }

    for( const item *gunmod : ccb::domains::items::gunmods( item_self ) ) {
        if( ccb::domains::items::is_reloadable( *(gunmod) ) ) {
            return true;
        }
    }

    return false;
}

units::energy ccb::domains::items::get_gun_energy_drain( const item &item_self )
{
    units::energy draincount = 0_kJ;
    if( item_self.type->gun ) {
        units::energy modifier = 0_kJ;
        float multiplier = 1.0f;
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            modifier += mod->type->gunmod->energy_drain_modifier;
            multiplier *= mod->type->gunmod->energy_drain_multiplier;
        }
        draincount = ( item_self.type->gun->energy_drain * multiplier ) + modifier;
    }
    return draincount;
}

units::energy ccb::domains::items::get_gun_ups_drain( const item &item_self )
{
    if( item_self.has_flag( flag_USE_UPS ) ) {
        return ccb::domains::items::get_gun_energy_drain( item_self );
    }
    return 0_kJ;
}

units::energy ccb::domains::items::get_gun_bionic_drain( const item &item_self )
{
    if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        return ccb::domains::items::get_gun_energy_drain( item_self );
    }
    return 0_kJ;
}

int ccb::domains::items::get_to_hit( const item &item_self )
{
    int to_hit = item_self.type->m_to_hit;
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        to_hit += mod->type->gunmod->to_hit_mod;
    }

    return to_hit;
}

int ccb::domains::items::get_min_str( const item &item_self,
                                      const ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr && world->primary_avatar() != nullptr ) {
        return ccb::domains::items::get_min_str( item_self, world->player() );
    }
    if( item_self.type->gun ) {
        if( item_self.has_flag( flag_VEHICLE ) ) {
            return 0;
        }
        int min_str = item_self.type->min_str;
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            min_str += mod->type->gunmod->min_str_required_mod;
        }
        return min_str > 0 ? min_str : 0;
    }
    return item_self.type->min_str;
}

int ccb::domains::items::get_min_str( const item &item_self, const Character &p )
{
    if( item_self.type->gun ) {
        // Installed turrets are supported by their mount. part_to_item clears
        // VEHICLE on removal, restoring the handheld strength requirement.
        if( item_self.has_flag( flag_VEHICLE ) ) {
            return 0;
        }
        int min_str = item_self.type->min_str;
        // we really need some better check for bows than its skill
        if( item_self.type->gun->skill_used == skill_archery ) {
            min_str -= ccb::domains::character::get_proficiency_bonus( p,  "archery", proficiency_bonus_type::strength );
        }
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            min_str += mod->type->gunmod->min_str_required_mod;
        }
        if( p.is_prone() ) {
            for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
                min_str += mod->type->gunmod->min_str_required_mod_if_prone;
            }
        }
        return min_str > 0 ? min_str : 0;
    } else {
        return item_self.type->min_str;
    }
}

disp_mod_by_barrel::disp_mod_by_barrel() = default;
void disp_mod_by_barrel::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "barrel_length", barrel_length );
    mandatory( jo, false, "dispersion", dispersion_modifier );
}
