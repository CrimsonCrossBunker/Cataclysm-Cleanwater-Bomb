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
#include "bodypart.h"
#include "calendar.h"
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
#include "game_constants.h"
#include "generic_factory.h"
#include "gun_mode.h"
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
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const ammotype ammo_battery( "battery" );
static const fault_id fault_overheat_safety( "fault_overheat_safety" );
static const itype_id itype_battery( "battery" );
static const skill_id skill_archery( "archery" );

int item::charge_linked_batteries( vehicle &linked_veh, int turns_elapsed )
{
    map &here = get_map();

    if( !has_link_data() || link().charge_rate == 0 || link().charge_interval < 1 ) {
        return 0;
    }

    // Find a battery-flavored magazine to charge; on multimag items only
    // the battery well is meaningful here.
    item *parent_mag = nullptr;
    for( item *mag : magazines_current() ) {
        if( mag && mag->ammo_capacity( ammo_battery ) > 0 ) {
            parent_mag = mag;
            break;
        }
    }
    if( !is_battery() ) {
        if( !parent_mag || !parent_mag->has_flag( flag_RECHARGE ) ) {
            return 0;
        }
    }

    const int battery_charges = parent_mag ? parent_mag->ammo_remaining() : ammo_remaining();
    const int battery_capacity = parent_mag
                                 ? parent_mag->ammo_capacity( ammo_battery )
                                 : ammo_capacity( ammo_battery );
    const bool power_in = link().charge_rate > 0;
    if( power_in ? battery_charges >= battery_capacity : battery_charges <= 0 ) {
        return 0;
    }
    // Direct receiver for ammo_set so multimag items don't add charges to
    // the wrong well.
    item *charge_target = parent_mag ? parent_mag : this;

    // Normally efficiency is the chance to get a charge every charge_interval, but if we're catching up from
    // time spent outside the reality bubble it should be applied as a percentage of the total instead.
    bool short_time_passed = turns_elapsed <= link().charge_interval;

    if( turns_elapsed < 1 || ( short_time_passed &&
                               !calendar::once_every( time_duration::from_turns( link().charge_interval ) ) ) ) {
        // Too early to get any charge
        return link().charge_rate;
    }

    if( power_in ) {
        int available_charges = linked_veh.connected_battery_power_level( here ).first;
        int wanted_charges = battery_capacity - battery_charges;

        // Nothing to charge or nothing to charge with
        if( wanted_charges == 0 || available_charges == 0 ) {
            return link().charge_rate;
        }

        if( short_time_passed ) {
            // Single charge - subtract one from source, roll against efficiency to add one to destination
            int deficit = linked_veh.discharge_battery( here, 1, true );
            if( deficit == 0 && rng_float( 0.0, 1.0 ) <= link().efficiency ) {
                charge_target->ammo_set( itype_battery, charge_target->ammo_remaining() + 1 );
            }
        } else {
            // Multiple charges - get minimum from available charges, possible transfer in given time and
            // amount of charges destination needs to charge itself to full with given efficiency.
            // Subtract that value from the source and after reduction by efficiency add it to the destination.
            int possible_transfer =
                static_cast<int>( turns_elapsed * 1.0f / link().charge_interval );
            int required_charges = static_cast<int>( wanted_charges / link().efficiency );
            int spent_charges = std::min( { possible_transfer, available_charges, required_charges } );
            int deficit = linked_veh.discharge_battery( here, spent_charges, true );
            int actual_spent = spent_charges - deficit;
            // Avoid rounding error on full charge
            int received_charges = actual_spent >= required_charges
                                   ? wanted_charges
                                   : static_cast<int>( actual_spent * link().efficiency );

            charge_target->ammo_set( itype_battery,
                                     charge_target->ammo_remaining() + received_charges );
        }
    } else {
        const auto [bat_remaining, bat_capacity] = linked_veh.connected_battery_power_level( here );
        int available_charges = battery_charges;
        int wanted_charges = bat_capacity - bat_remaining;

        // Nothing to charge or nothing to charge with
        if( wanted_charges == 0 || available_charges == 0 ) {
            return link().charge_rate;
        }

        if( short_time_passed ) {
            // Single charge - subtract one from source, roll against efficiency to add one to destination
            charge_target->ammo_set( itype_battery, charge_target->ammo_remaining() - 1 );
            if( rng_float( 0.0, 1.0 ) <= link().efficiency ) {
                int surplus = linked_veh.charge_battery( here, 1, true );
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
                static_cast<int>( turns_elapsed * 1.0f / link().charge_interval );
            int required_charges = static_cast<int>( wanted_charges / link().efficiency );
            int spent_charges = std::min( { possible_transfer, available_charges, required_charges } );
            // Avoid rounding error on full charge
            int received_charges = spent_charges == required_charges
                                   ? wanted_charges
                                   : static_cast<int>( spent_charges * link().efficiency );

            int surplus = linked_veh.charge_battery( here, received_charges, true );
            int actual_received = received_charges - surplus;
            // Only deduct from source what was actually accepted (accounting for efficiency)
            int actual_spent = actual_received == wanted_charges
                               ? required_charges
                               : static_cast<int>( actual_received / link().efficiency );
            // Ensure we don't spend more than planned
            actual_spent = std::min( actual_spent, spent_charges );

            charge_target->ammo_set( itype_battery,
                                     charge_target->ammo_remaining() - actual_spent );
        }
    }
    return link().charge_rate;
}

bool item::reset_link( bool unspool_if_too_long, Character *p, int vpart_index,
                       const bool loose_message, const tripoint_bub_ms cable_position )
{
    if( !has_link_data() ) {
        return has_flag( flag_NO_DROP );
    }
    if( unspool_if_too_long && link_has_state( link_state::needs_reeling ) ) {
        // Cables that need reeling should be reset with a reel_cable_activity_actor instead.
        return false;
    }

    if( vpart_index != -2 && link().t_veh ) {
        if( vpart_index == -1 ) {
            vehicle *t_veh = link().t_veh.get();
            const auto matches_port = [&]( int index ) {
                const vehicle_part &part = t_veh->part( index );
                return part.mount_pos3() == link().t_mount &&
                       ( link().t_part_uid <= 0 || part.get_base().uid().get_value() == link().t_part_uid );
            };
            if( link().target == link_state::vehicle_port ) {
                for( int idx : t_veh->cable_ports ) {
                    if( matches_port( idx ) ) {
                        vpart_index = idx;
                        break;
                    }
                }
            } else if( link().target == link_state::vehicle_battery ) {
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
            } else if( link_has_state( link_state::vehicle_tow ) ) {
                for( const int port : t_veh->parts_at_relative( link().t_mount, true ) ) {
                    if( matches_port( port ) ) {
                        vpart_index = port;
                        break;
                    }
                }
            }
        }
        if( vpart_index != -1 ) {
            link().t_veh->part( vpart_index ).remove_flag( vp_flag::linked_flag );
        }
    }

    if( loose_message ) {
        if( p != nullptr ) {
            p->add_msg_if_player( m_warning, _( "Your %s has come loose." ), link_name() );
        } else {
            add_msg_if_player_sees( cable_position, m_warning, _( "The %s has come loose." ),
                                    link_name() );
        }
    }

    if( unspool_if_too_long && link().length > LINK_RESPOOL_THRESHOLD ) {
        // Cables that are too long need to be manually rewound before reuse.
        link().source = link_state::needs_reeling;
        return false;
    }

    if( loose_message && p ) {
        p->add_msg_if_player( m_info, _( "You reel in the %s and wind it up." ), link_name() );
    }

    link_.reset();
    if( !cables().empty() ) {
        // If there are extensions, keep link active to maintain max_length.
        update_link_traits();
    }
    return has_flag( flag_NO_DROP );
}

bool item::process_linked_item( Character *carrier, const tripoint_bub_ms & /*pos*/,
                                const link_state required_state )
{
    if( carrier == nullptr ) {
        erase_var( "cable" );
        active = false;
        return false;
    }
    const int64_t supply_uid = uid().get_value();
    const bool has_connected_cable = carrier->cache_has_item_with( "can_link_up", &item::can_link_up,
    [&]( const item & cable ) {
        return cable.has_link_data() && cable.link_has_state( required_state ) &&
               ( cable.link().s_item_uid <= 0 || cable.link().s_item_uid == supply_uid );
    } );
    if( !has_connected_cable ) {
        erase_var( "cable" );
        active = false;
    }
    return false;
}

units::energy item::energy_per_second() const
{
    units::energy energy_to_burn;
    if( type->tool->turns_per_charge > 0 ) {
        energy_to_burn += units::from_kilojoule( std::max<int64_t>( ammo_required(),
            1 ) ) / type->tool->turns_per_charge;
    } else if( type->tool->power_draw > 0_mW ) {
        energy_to_burn += type->tool->power_draw * 1_seconds;
    }
    return energy_to_burn;
}

bool item::process_tool( Character *carrier, const tripoint_bub_ms &pos )
{
    map &here = get_map();

    // FIXME: remove this once power armors don't need to be TOOL_ARMOR anymore
    if( is_power_armor() && carrier && ccb::domains::character::can_interface_armor( *(carrier) ) && ccb::domains::character::has_power( *(carrier) ) ) {
        return false;
    }

    if( uses_firing_requirements() ) {
        // Per-turn drain throttled by turns_per_charge; shut down when empty.
        if( tool_uses_remaining( here, carrier ) == 0 ) {
            if( carrier ) {
                carrier->add_msg_if_player( m_info, _( "The %s ran out of charge!" ), tname() );
            }
            if( type->transform_into.has_value() ) {
                deactivate( carrier );
                return false;
            }
            return true;
        }
        const int interval = std::max( 1, type->tool->turns_per_charge );
        if( to_turn<int>( calendar::turn ) % interval == 0 ) {
            consume_tool_uses( 1, here, pos, carrier );
        }
        const int charges_used = type->tick( carrier, *this, pos );
        const bool destroy = has_flag( flag_DESTROY_ON_CHARGE_USE );
        if( !destroy && charges_used > 0 ) {
            debugmsg( "Item %s consumes charges via tick_action, but should not", tname() );
        }
        return destroy && charges_used > 0;
    }

    // if insufficient available charges shutdown the tool
    if( ( type->tool->power_draw > 0_W || type->tool->turns_per_charge > 0 ) &&
        ( ( uses_energy() && energy_remaining( carrier ) < energy_per_second() ) ||
          ( !uses_energy() && ammo_remaining_linked( here, carrier ) == 0 ) ) ) {
        if( carrier && has_flag( flag_USE_UPS ) ) {
            carrier->add_msg_if_player( m_info, _( "You need an UPS to run the %s!" ), tname() );
        }
        if( carrier ) {
            carrier->add_msg_if_player( m_info, _( "The %s ran out of energy!" ), tname() );
        }
        if( type->transform_into.has_value() ) {
            deactivate( carrier );
            return false;
        } else {
            return true;
        }
    }

    if( energy_remaining( carrier ) > 0_J ) {
        energy_consume( energy_per_second(), pos, carrier );
    } else {
        // Non-electrical charge consumption.
        int charges_to_use = 0;
        if( type->tool->turns_per_charge > 0 &&
            to_turn<int>( calendar::turn ) % type->tool->turns_per_charge == 0 ) {
            charges_to_use = std::max( ammo_required(), 1 );
        }

        if( charges_to_use > 0 ) {
            ammo_consume( charges_to_use, pos, carrier );
        }
    }

    // FIXME: some iuse functions return 1+ expecting to be destroyed (molotovs), others
    // to use charges, and others just because?
    // allow some items to opt into requesting destruction
    const int charges_used = type->tick( carrier, *this, pos );
    const bool destroy = has_flag( flag_DESTROY_ON_CHARGE_USE );
    if( !destroy && charges_used > 0 ) {
        debugmsg( "Item %s consumes charges via tick_action, but should not", tname() );
    }
    return destroy && charges_used > 0;
}

bool item::process_blackpowder_fouling( Character *carrier )
{
    // Rust is deterministic. At a total modifier of 1 (the max): 12 hours for first rust, then 24 (36 total), then 36 (72 total) and finally 48 (120 hours to go to XX)
    // this speeds up by the amount the gun is dirty, 2-6x as fast depending on dirt level. At minimum dirt, the modifier is 0.3x the speed of the above mentioned figures.
    set_var( "rust_timer", get_var( "rust_timer", 0 ) + std::min( 0.3 + get_var( "dirt", 0 ) / 200,
            1.0 ) );
    double time_mult = 1.0 + ( 4.0 * static_cast<double>( damage() ) ) / static_cast<double>
                       ( max_damage() );
    if( damage() < max_damage() && get_var( "rust_timer", 0 ) > 43200.0 * time_mult ) {
        inc_damage();
        set_var( "rust_timer", 0 );
        if( carrier ) {
            carrier->add_msg_if_player( m_bad, _( "Your %s rusts due to corrosive powder fouling." ), tname() );
        }
    }
    return false;
}

bool item::process_gun_cooling( Character *carrier )
{
    double heat = get_var( "gun_heat", 0 );
    double overheat_modifier = 0;
    float overheat_multiplier = 1.0f;
    double cooling_modifier = 0;
    float cooling_multiplier = 1.0f;
    for( const item *mod : gunmods() ) {
        overheat_modifier += mod->type->gunmod->overheat_threshold_modifier;
        overheat_multiplier *= mod->type->gunmod->overheat_threshold_multiplier;
        cooling_modifier += mod->type->gunmod->cooling_value_modifier;
        cooling_multiplier *= mod->type->gunmod->cooling_value_multiplier;
    }
    double threshold = std::max( ( type->gun->overheat_threshold * overheat_multiplier ) +
                                 overheat_modifier, 5.0 );
    heat -= std::max( ( type->gun->cooling_value * cooling_multiplier ) + cooling_modifier, 0.5 );
    set_var( "gun_heat", std::max( 0.0, heat ) );
    if( has_fault( fault_overheat_safety ) && heat < threshold * 0.2 ) {
        remove_fault( fault_overheat_safety );
        if( carrier ) {
            carrier->add_msg_if_player( m_good, _( "Your %s beeps as its cooling cycle concludes." ), tname() );
        }
    }
    if( carrier ) {
        if( heat > threshold ) {
            carrier->add_msg_if_player( m_bad,
                                        _( "You can feel the struggling systems of your %s beneath the blare of the overheat alarm." ),
                                        tname() );
        } else if( heat > threshold * 0.8 ) {
            carrier->add_msg_if_player( m_bad, _( "Your %s frantically sounds an overheat alarm." ), tname() );
        } else if( heat > threshold * 0.6 ) {
            carrier->add_msg_if_player( m_warning, _( "Your %s sounds a heat warning chime!" ), tname() );
        }
    }
    return false;
}

bool item::is_reloadable() const
{
    if( ( has_flag( flag_NO_RELOAD ) && !has_flag( flag_VEHICLE ) ) ||
        ( is_gun() && !ammo_default() ) ) {
        // turrets ignore NO_RELOAD flag
        // don't show guns without default ammo defined in reload ui
        return false;
    }

    for( const item_pocket *pocket : contents.get_all_reloadable_pockets() ) {
        if( pocket->is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( pocket->empty() || !pocket->front().is_magazine_full() ) {
                return true;
            }
        } else if( pocket->is_type( pocket_type::MAGAZINE ) ) {
            // Parent aggregate stays correct when the integral mag is full
            // of casings (not counted against ammo_remaining()).
            if( remaining_ammo_capacity() > 0 ) {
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

    for( const item *gunmod : gunmods() ) {
        if( gunmod->is_reloadable() ) {
            return true;
        }
    }

    return false;
}

units::energy item::get_gun_energy_drain() const
{
    units::energy draincount = 0_kJ;
    if( type->gun ) {
        units::energy modifier = 0_kJ;
        float multiplier = 1.0f;
        for( const item *mod : gunmods() ) {
            modifier += mod->type->gunmod->energy_drain_modifier;
            multiplier *= mod->type->gunmod->energy_drain_multiplier;
        }
        draincount = ( type->gun->energy_drain * multiplier ) + modifier;
    }
    return draincount;
}

units::energy item::get_gun_ups_drain() const
{
    if( has_flag( flag_USE_UPS ) ) {
        return get_gun_energy_drain();
    }
    return 0_kJ;
}

units::energy item::get_gun_bionic_drain() const
{
    if( has_flag( flag_USES_BIONIC_POWER ) ) {
        return get_gun_energy_drain();
    }
    return 0_kJ;
}

int item::get_to_hit() const
{
    int to_hit = type->m_to_hit;
    for( const item *mod : gunmods() ) {
        to_hit += mod->type->gunmod->to_hit_mod;
    }

    return to_hit;
}

int item::get_min_str() const
{
    const Character &p = get_player_character();
    if( type->gun ) {
        // Installed turrets are supported by their mount. part_to_item clears
        // VEHICLE on removal, restoring the handheld strength requirement.
        if( has_flag( flag_VEHICLE ) ) {
            return 0;
        }
        int min_str = type->min_str;
        // we really need some better check for bows than its skill
        if( type->gun->skill_used == skill_archery ) {
            min_str -= ccb::domains::character::get_proficiency_bonus( p,  "archery", proficiency_bonus_type::strength );
        }
        for( const item *mod : gunmods() ) {
            min_str += mod->type->gunmod->min_str_required_mod;
        }
        if( p.is_prone() ) {
            for( const item *mod : gunmods() ) {
                min_str += mod->type->gunmod->min_str_required_mod_if_prone;
            }
        }
        return min_str > 0 ? min_str : 0;
    } else {
        return type->min_str;
    }
}

disp_mod_by_barrel::disp_mod_by_barrel() = default;
void disp_mod_by_barrel::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "barrel_length", barrel_length );
    mandatory( jo, false, "dispersion", dispersion_modifier );
}
