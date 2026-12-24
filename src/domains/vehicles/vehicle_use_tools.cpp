#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_water.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/vehicles/vpart_tool_source.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/map_selector.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/flat_set.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_use_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const flag_id json_flag_IRREMOVABLE( "IRREMOVABLE" );
static const flag_id json_flag_PSEUDO( "PSEUDO" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_pseudo_magazine( "pseudo_magazine" );
static const itype_id itype_pseudo_magazine_mod( "pseudo_magazine_mod" );
static const itype_id itype_water_faucet( "water_faucet" );

void vpart_position::form_inventory( map &here, temp_crafting_inventory &inv,
                                     std::set<::vehicle *> &veh ) const
{
    if( const std::optional<vpart_reference> vp_cargo = part_with_feature( VPFLAG_CARGO, true ) ) {
        for( item &it : vp_cargo->items() ) {
            // crafting query walks the whole tree under each entry, so a container
            // holding a reserved provider is hidden with it
            if( craft_reservation::contains_reserved( here.world(), it ) ) {
                continue;
            }
            if( ccb::domains::items::empty_container( it ) &&
                ccb::domains::items::is_watertight_container( it ) ) {
                const int count = it.count_by_charges() ? it.charges : 1;
                inv.update_liq_container_count( it.typeId(), count );
            }
            inv.add_item_loc( item_location( vehicle_cursor( vp_cargo->vehicle(), vp_cargo->part_index() ),
                                             &it ) );
        }
    }

    // HACK: water_faucet pseudo tool gives access to liquids in tanks
    const std::optional<vpart_reference> vp_faucet =
        part_with_unreserved_tool( here, itype_water_faucet );
    if( vp_faucet ) {
        if( veh.find( &vehicle() ) == veh.end() ) {
            inv.add_pseudo_item( itype_water_faucet );
            for( const item *it : ccb::domains::vehicles::fuel::fuel_items_left( vehicle() ) ) {
                if( it->made_of( phase_id::LIQUID ) ) {
                    item fuel( *it );
                    inv.add_item_copy( fuel );
                }
            }
            veh.insert( &vehicle() );
        }
    }

    const craft_reservation_index *const idx = try_get_craft_reservations( here.world() );
    for( const vpart_tool_source &src_tool : get_tools_with_sources( here ) ) {
        if( idx != nullptr && idx->vehicle_part_reserved( src_tool.part_base_uid ) ) {
            continue;
        }
        inv.add_pseudo_item( src_tool.tool );
        const std::string part_name = vehicle().part( src_tool.part_index ).name( false );
        std::string source;
        if( vehicle().is_appliance() ) {
            //~ Source of a crafting tool. %s: appliance name.
            source = string_format( _( "%s (appliance)" ), part_name );
        } else {
            //~ Source of a crafting tool. %s: vehicle part name.
            source = string_format( _( "%s (vehicle)" ), part_name );
        }
        inv.add_pseudo_source( src_tool.tool.typeId(), source );
    }
}

std::map<std::string, multimag_pocket_state>
vehicle::prepare_multimag_pockets( vehicle &veh, map &here, item &tool )
{
    return prepare_multimag_pockets( veh, here, tool, gun_mode_DEFAULT, itype_id::NULL_ID() );
}

namespace
{

void prepare_multimag_battery_pocket( vehicle &veh, map &here, item &tool,
                                      const pocket_consumption_entry &pce,
                                      item_pocket *pkt, const pocket_data *pdat,
                                      int &battery_claimed,
                                      std::map<std::string, multimag_pocket_state> &out )
{
    using state_t = multimag_pocket_state;
    const int batt_total = static_cast<int>(
                               std::min<int64_t>( ccb::domains::vehicles::power_grid::battery_left( veh,  here ), INT_MAX ) );
    const int batt_avail = std::max( 0, batt_total - battery_claimed );
    if( pdat->type == pocket_type::MAGAZINE_WELL ) {
        itype_id mag_type = pdat->default_magazine;
        if( mag_type.is_null() && !pdat->item_id_restriction.empty() ) {
            mag_type = *pdat->item_id_restriction.begin();
        }
        if( mag_type.is_null() ) {
            return;
        }
        item mag( mag_type );
        ccb::domains::items::clear_items( mag );
        const int cap = ccb::domains::items::ammo_capacity( mag,
                        ccb::internal::vehicle_use_split::ammo_battery_id(), false, here.world() );
        const int set_qty = std::min( batt_avail, cap );
        mag.ammo_set( itype_battery, set_qty );
        if( pkt->insert_item( mag ).success() ) {
            battery_claimed += set_qty;
            state_t st;
            st.kind = state_t::source_kind::BATTERY;
            st.initial_qty = ccb::domains::items::ammo_remaining_in_pocket( tool,  pce.pocket );
            out.emplace( pce.pocket, st );
        }
    } else if( pdat->type == pocket_type::MAGAZINE ) {
        // Direct MAGAZINE battery pocket: insert raw battery items
        // capped by the pocket's own capacity (no synthesized mag).
        const int set_qty = std::min( batt_avail,
                                      pkt->remaining_ammo_capacity( ccb::internal::vehicle_use_split::ammo_battery_id() ) );
        if( set_qty > 0 ) {
            item ammo_it( itype_battery, calendar::now( veh.world() ), set_qty );
            if( pkt->insert_item( ammo_it ).success() ) {
                battery_claimed += set_qty;
                state_t st;
                st.kind = state_t::source_kind::BATTERY;
                st.initial_qty = ccb::domains::items::ammo_remaining_in_pocket( tool,  pce.pocket );
                out.emplace( pce.pocket, st );
            }
        }
    }
}

void prepare_multimag_tank_pocket( vehicle &veh, item &tool,
                                   const pocket_consumption_entry &pce,
                                   item_pocket *pkt, const pocket_data *pdat,
                                   const itype_id &preferred_primary,
                                   std::map<int, int> &tank_claimed_by_vpart,
                                   std::map<std::string, multimag_pocket_state> &out )
{
    using state_t = multimag_pocket_state;
    // Resolve which ammo_restriction map to feed from a vehicle tank.
    // - Direct MAGAZINE: pocket's own ammo_restriction.
    // - MAGAZINE_WELL: synthesize a magazine of the well's accepted itype
    //   and use that magazine's MAGAZINE pocket ammo_restriction.
    const std::map<ammotype, int> *target_restriction = nullptr;
    itype_id synth_mag_type = itype_id::NULL_ID();
    if( pdat->type == pocket_type::MAGAZINE && !pdat->ammo_restriction.empty() ) {
        target_restriction = &pdat->ammo_restriction;
    } else if( pdat->type == pocket_type::MAGAZINE_WELL && !pdat->item_id_restriction.empty() ) {
        synth_mag_type = pdat->default_magazine.is_null() ?
                         *pdat->item_id_restriction.begin() : pdat->default_magazine;
        if( !synth_mag_type->magazine ) {
            return;
        }
        for( const pocket_data &mp : synth_mag_type->pockets ) {
            if( mp.type == pocket_type::MAGAZINE && !mp.ammo_restriction.empty() ) {
                target_restriction = &mp.ammo_restriction;
                break;
            }
        }
        if( target_restriction == nullptr ) {
            return;
        }
    } else {
        return;
    }

    bool placed = false;
    // Two-pass tank picker: first pass honors `preferred_primary` if set
    // (ammo_select preference for multi-tank turrets). Second pass falls
    // back to first-match. Skips entirely if preference is not set.
    for( int pass = 0; pass < 2 && !placed; pass++ ) {
        const bool prefer_only = pass == 0 && !preferred_primary.is_null();
        if( pass == 0 && preferred_primary.is_null() ) {
            continue;
        }
        for( const std::pair<const ammotype, int> &ar : *target_restriction ) {
            // Scan tanks; record the exact vpart and ammo itype so
            // drain_back_multimag bills the same store with no re-search.
            for( const vpart_reference &tvp :
                 veh.get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
                const itype_id &tank_ammo = tvp.part().ammo_current();
                if( tank_ammo.is_null() || !tank_ammo->ammo ) {
                    continue;
                }
                if( tank_ammo->ammo->type != ar.first ) {
                    continue;
                }
                if( prefer_only && tank_ammo != preferred_primary ) {
                    continue;
                }
                const int vp_idx = static_cast<int>( tvp.part_index() );
                // Per-part ammo so two same-fuel tanks each have their own
                // budget; whole-vehicle fuel_left would let two pockets
                // double-claim the same global total.
                const int total = tvp.part().ammo_remaining();
                const int avail = std::max( 0, total - tank_claimed_by_vpart[vp_idx] );
                // Skip tanks that cannot fully cover one shot's requirement.
                // Otherwise a low tank would bind the pocket and starve a
                // sibling tank that could feed the gun. Use effective_qty
                // so gunmod ammo_to_fire / energy_drain modifiers count.
                if( avail < ccb::domains::items::effective_qty( tool,  pce ) ) {
                    continue;
                }
                const int set_qty = std::min( avail, ar.second );
                bool inserted = false;
                if( synth_mag_type.is_null() ) {
                    item ammo_it( tank_ammo, calendar::now( veh.world() ), set_qty );
                    inserted = pkt->insert_item( ammo_it ).success();
                } else {
                    item mag( synth_mag_type );
                    ccb::domains::items::clear_items( mag );
                    mag.ammo_set( tank_ammo, set_qty );
                    inserted = pkt->insert_item( mag ).success();
                }
                if( inserted ) {
                    tank_claimed_by_vpart[vp_idx] += set_qty;
                    state_t st;
                    st.kind = state_t::source_kind::TANK;
                    st.vpart_index = vp_idx;
                    st.initial_qty = ccb::domains::items::ammo_remaining_in_pocket( tool,  pce.pocket );
                    out.emplace( pce.pocket, st );
                    placed = true;
                    break;
                }
            }
            if( placed ) {
                break;
            }
        }
    }
}

} // namespace

std::map<std::string, multimag_pocket_state>
vehicle::prepare_multimag_pockets( vehicle &veh, map &here, item &tool,
                                   const gun_mode_id &mode, const itype_id &preferred_primary )
{
    using state_t = multimag_pocket_state;
    std::map<std::string, state_t> out;
    if( !ccb::domains::items::uses_firing_requirements( tool ) ) {
        return out;
    }
    // TODO(multimag): this reads the base itype firing_requirements and raw
    // per-pocket qty. It does not resolve gunmod-owned modes
    // (mode_firing_requirements), nor apply consumption_mods / capacity_mods.
    // Mods on a vehicle-mounted multimag host are out of scope here.
    const std::vector<pocket_consumption_entry> *entries =
        tool.type->firing_requirements.for_mode( mode );
    if( entries == nullptr ) {
        return out;
    }
    // Accumulate "claimed" budget per source so two pockets cannot double-load
    // the same store. Battery network is a single global pool; tanks track
    // per vpart index so live per-part reads stay accurate.
    int battery_claimed = 0;
    std::map<int, int> tank_claimed_by_vpart;

    for( const pocket_consumption_entry &pce : *entries ) {
        item_pocket *pkt = ccb::domains::items::pocket_by_id( tool,  pce.pocket );
        if( pkt == nullptr ) {
            continue;
        }
        const pocket_data *pdat = pkt->get_pocket_data();
        if( pdat == nullptr ) {
            continue;
        }
        // Any existing content blocks prep, else drain_back would bill the
        // vehicle for player-owned charges via the initial_qty delta.
        if( !pkt->empty() ) {
            continue;
        }

        if( ccb::domains::items::pocket_accepts_battery( tool,  pkt ) ) {
            prepare_multimag_battery_pocket( veh, here, tool, pce, pkt, pdat,
                                             battery_claimed, out );
            continue;
        }
        prepare_multimag_tank_pocket( veh, tool, pce, pkt, pdat, preferred_primary,
                                      tank_claimed_by_vpart, out );
    }
    return out;
}

void vehicle::drain_back_multimag( vehicle &veh, map &here, const item &tool,
                                   const std::map<std::string, multimag_pocket_state> &bindings )
{
    using state_t = multimag_pocket_state;
    if( !ccb::domains::items::uses_firing_requirements( tool ) ) {
        return;
    }
    for( const std::pair<const std::string, state_t> &b : bindings ) {
        const std::string &pocket_id = b.first;
        const state_t &st = b.second;
        const int after = ccb::domains::items::ammo_remaining_in_pocket( tool,  pocket_id );
        const int delta = st.initial_qty - after;
        if( delta <= 0 ) {
            continue;
        }
        switch( st.kind ) {
            case state_t::source_kind::BATTERY:
                ccb::domains::vehicles::power_grid::discharge_battery( veh,  here, delta );
                break;
            case state_t::source_kind::TANK:
                if( st.vpart_index >= 0 ) {
                    ccb::domains::vehicles::fuel::drain( veh,  here, st.vpart_index, delta );
                }
                break;
        }
    }
}

int ccb::domains::vehicles::interaction::run_legacy_charge_tool_uses( vehicle &veh_self,  map &here,
        const itype_id &tool_type, int uses )
{
    if( uses <= 0 || !tool_type->tool ) {
        return 0;
    }
    const int per_use = tool_type->charges_to_use();
    if( per_use <= 0 ) {
        return 0;
    }
    item tool( tool_type, calendar::now( veh_self.world() ) );
    const int ammo_in_tool = ccb::domains::vehicles::interaction::prepare_tool( veh_self,  here, tool );
    const int max_uses = ammo_in_tool / per_use;
    const int do_uses = std::min( uses, max_uses );
    if( do_uses <= 0 ) {
        return 0;
    }
    const int got_uses = ccb::domains::items::consume_tool_uses( tool,  do_uses, here,
                         tripoint_bub_ms::zero, nullptr );
    const int consumed = ammo_in_tool - ccb::domains::items::ammo_remaining_linked( tool,  here,
                         nullptr );
    if( consumed > 0 ) {
        ccb::domains::vehicles::power_grid::discharge_battery( veh_self,  here, consumed );
    }
    return got_uses;
}

std::pair<const itype_id &, int> ccb::domains::vehicles::interaction::tool_ammo_available(
    const vehicle &veh_self,  map &here,
    const itype_id &tool_type )
{
    if( !tool_type->tool ) {
        return { itype_id::NULL_ID(), 0 };
    }
    const itype_id &ft = tool_type->tool_slot_first_ammo();
    if( ft.is_null() ) {
        return { itype_id::NULL_ID(), 0 };
    }
    // 2 bil ought to be enough for everyone, and hopefully not overflow int
    const int64_t max = 2000000000;
    if( ft->ammo->type == ccb::internal::vehicle_use_split::ammo_battery_id() ) {
        return { ft, static_cast<int>( std::min<int64_t>( ccb::domains::vehicles::power_grid::battery_left( veh_self,  here ), max ) ) };
    } else {
        return { ft, static_cast<int>( std::min<int64_t>( veh_self.fuel_left( here, ft ), max ) ) };
    }
}

int ccb::domains::vehicles::interaction::prepare_tool( const vehicle &veh_self,  map &here,
        item &tool )
{
    tool.set_flag( json_flag_PSEUDO );

    if( ccb::domains::items::uses_firing_requirements( tool ) ) {
        // const_cast is safe: prepare_multimag_pockets only mutates the tool
        // and re-reads vehicle state. It does not modify vehicle storage.
        const std::map<std::string, multimag_pocket_state> bindings =
            vehicle::prepare_multimag_pockets( const_cast<vehicle &>( veh_self ), here, tool );
        int total = 0;
        for( const std::pair<const std::string, multimag_pocket_state> &b : bindings ) {
            total = std::min( INT_MAX - b.second.initial_qty, total ) + b.second.initial_qty;
        }
        return total;
    }

    const auto &[ammo_itype_id, ammo_amount] = ccb::domains::vehicles::interaction::tool_ammo_available(
                veh_self,  here, tool.typeId() );
    if( ammo_itype_id.is_null() ) {
        return 0; // likely tool needs no ammo
    }
    item mag_mod( itype_pseudo_magazine_mod );
    mag_mod.set_flag( json_flag_IRREMOVABLE );
    if( !tool.put_in( mag_mod, pocket_type::MOD ).success() ) {
        debugmsg( "tool %s has no space for a %s, this is likely a bug",
                  tool.typeId().str(), mag_mod.type->nname( 1 ) );
    }
    itype_id mag_type;
    if( tool.can_link_up() ) {
        mag_type = itype_pseudo_magazine;
    } else {
        mag_type = ccb::domains::items::magazine_default( tool );
    }
    item mag( mag_type );
    ccb::domains::items::clear_items( mag ); // no initial ammo
    if( !tool.put_in( mag, pocket_type::MAGAZINE_WELL ).success() ) {
        debugmsg( "inserting %s into %s's MAGAZINE_WELL pocket failed",
                  mag.typeId().str(), tool.typeId().str() );
        return 0;
    }

    const int ammo_capacity = ccb::domains::items::ammo_capacity( tool, ammo_itype_id->ammo->type,
                              false, here.world() );
    const int ammo_count = std::min( ammo_amount, ammo_capacity );

    tool.ammo_set( ammo_itype_id, ammo_count );

    add_msg_debug( debugmode::DF_VEHICLE, "prepared vehtool %s with %d %s",
                   tool.typeId().str(), ammo_count, ammo_itype_id.str() );

    return ammo_count;
}

bool vehicle::use_vehicle_tool( vehicle &veh, map *here, const tripoint_bub_ms &vp_pos,
                                const itype_id &tool_type, bool no_invoke )
{
    ccb::sim::WorldRuntime *const wr = veh.world() != nullptr ? veh.world() :
                                       ( here != nullptr ? here->world() : nullptr );
    if( wr == nullptr || here == nullptr ) {
        return false;
    }
    return invoke_vehicle_tool( wr->player(), veh, *here, vp_pos, tool_type, {}, no_invoke );
}

bool invoke_vehicle_tool( Character &who, vehicle &veh, map &terrain,
                          const tripoint_bub_ms &vp_pos, const itype_id &tool_type,
                          const std::string &method, bool no_invoke )
{
    map *here = &terrain;
    const character_action_guard lifetime( who );
    const int64_t vehicle_id = veh.uid().get_value();
    item tool( tool_type, calendar::now( who.world() ) );
    const bool is_multimag = !tool_type->firing_requirements.empty();
    std::map<std::string, multimag_pocket_state> mm_bindings;
    int ammo_in_tool = 0;
    int avail_ammo_amount = 0;
    itype_id ammo_type_id = itype_id::NULL_ID();
    if( is_multimag ) {
        tool.set_flag( json_flag_PSEUDO );
        mm_bindings = vehicle::prepare_multimag_pockets( veh, *here, tool );
        if( ccb::domains::items::feasible_tool_uses( tool,  /*external_pool=*/0 ) < 1 ) {
            return false;
        }
    } else {
        const auto &[type_id, amount] = ccb::domains::vehicles::interaction::tool_ammo_available( veh,
                                        *here, tool_type );
        ammo_type_id = type_id;
        avail_ammo_amount = amount;
        ammo_in_tool = ccb::domains::vehicles::interaction::prepare_tool( veh,  *here, tool );
        if( ccb::domains::items::ammo_required( tool ) > avail_ammo_amount ) {
            return false;
        }
    }
    const bool is_battery_tool = !ammo_type_id.is_null() &&
                                 ammo_type_id->ammo->type == ccb::internal::vehicle_use_split::ammo_battery_id();
    if( !no_invoke ) {
        // TODO: pass map or go abs
        if( method.empty() ) {
            who.invoke_item( &tool, vp_pos );
        } else {
            const item_activation_choices choices;
            who.invoke_item( &tool, method, vp_pos, who.get_moves(), &choices );
        }
    }

    if( !lifetime || vehicle::find_vehicle_by_uid( terrain, vehicle_id ) != &veh ) {
        return true;
    }

    player_activity &act = who.mind().activity;
    // Older heater actors still receive the mounted position here. The owned
    // heater already retains the vehicle, hardware and tool identities.
    if( act.actor && act.actor->is_legacy_heat_activity() ) {
        act.coords.push_back( here->get_abs( vp_pos ) );
    }

    if( is_multimag ) {
        vehicle::drain_back_multimag( veh, *here, tool, mm_bindings );
    } else {
        const int used_charges = ammo_in_tool - ccb::domains::items::ammo_remaining_linked( tool,  *here,
                                 nullptr );
        if( used_charges > 0 ) {
            if( is_battery_tool ) {
                // if tool has less battery charges than it started with - discharge from vehicle batteries
                ccb::domains::vehicles::power_grid::discharge_battery( veh,  *here, used_charges );
            } else {
                ccb::domains::vehicles::fuel::drain( veh,  here, tool.ammo_current(), used_charges );
            }
        }
    }
    return true;
}
