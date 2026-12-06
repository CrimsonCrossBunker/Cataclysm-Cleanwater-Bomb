#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>

#include "domains/items/ammo.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/hsv_color.h"
#include "domains/vehicles/vehicle_part_split_internal.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

static const ammotype ammo_battery( "battery" );
static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_none( "null" );
static const itype_id itype_seed_buckwheat( "seed_buckwheat" );

int vehicle_part::ammo_consume( int qty, map *here, const tripoint_bub_ms &pos )
{
    if( is_tank() && !base.empty() ) {
        const int res = std::min( ammo_remaining( ), qty );
        item &liquid = ccb::domains::items::legacy_front( base );
        liquid.charges -= res;
        if( liquid.charges == 0 ) {
            ccb::domains::items::clear_items( base );
        }
        return res;
    }
    return ccb::domains::items::ammo_consume( base,  qty, *here, pos, nullptr );
}

units::energy vehicle_part::consume_energy( const itype_id &ftype, units::energy wanted_energy )
{
    if( !is_fuel_store() || has_flag( vp_flag::carried_flag ) ) {
        return 0_J;
    }

    for( item *const fuel : base.all_items_top() ) {
        if( fuel->typeId() != ftype || !ccb::domains::items::is_fuel( *(fuel) ) ) {
            continue;
        }
        const units::energy energy_per_charge = ccb::domains::items::fuel_energy( *(fuel) );
        const int charges_wanted = static_cast<int>( wanted_energy / energy_per_charge );
        const int charges_to_use = std::min( charges_wanted, fuel->charges );
        fuel->charges -= charges_to_use;
        if( fuel->charges == 0 ) {
            base.remove_item( *fuel );
        }

        return charges_to_use * energy_per_charge;
    }
    return 0_J;
}

bool vehicle_part::can_reload( const item &obj ) const
{
    // first check part is not destroyed and can contain ammo
    if( !is_fuel_store() ) {
        return false;
    }

    if( is_battery() ) {
        return false;
    }

    if( !obj.is_null() ) {
        const itype_id obj_type = obj.typeId();
        if( is_reactor() ) {
            return ccb::domains::items::can_reload_with( base,  obj, true );
        }

        // forbid filling tanks with solids or non-material things
        if( is_tank() && ( obj.made_of( phase_id::SOLID ) || obj.made_of( phase_id::PNULL ) ) ) {
            return false;
        }
        // forbid putting liquids, gasses, and plasma in things that aren't tanks
        if( !obj.made_of( phase_id::SOLID ) && !is_tank() ) {
            return false;
        }
        // prevent mixing of different ammo
        if( !ammo_current().is_null() && ammo_current() != obj_type ) {
            return false;
        }
        // For storage with set type, prevent filling with different types
        if( info().fuel_type != fuel_type_none && info().fuel_type != obj_type ) {
            return false;
        }
        // don't fill magazines with inappropriate fuel
        if( !is_tank() && !ccb::domains::items::can_reload_with( base,  obj, true ) ) {
            return false;
        }
    }
    if( base.is_gun() ) {
        return false;
    }

    if( is_reactor() ) {
        return true;
    }

    if( is_tank() ) {
        if( !obj.is_null() && obj.made_of( phase_id::LIQUID ) ) {
            return ccb::domains::items::get_remaining_capacity_for_liquid( base,  obj, true ) > 0;
        }
        return ammo_current().is_null() || ammo_remaining() < item_capacity( ammo_current() );
    }

    if( ammo_current().is_null() ) {
        return true; // empty tank
    }

    // Despite checking for an empty tank, item::find_type can still turn up with an empty ammo pointer
    if( cata::value_ptr<islot_ammo> a_val = item::find_type( ammo_current() )->ammo ) {
        return ammo_remaining( ) < ammo_capacity( a_val->type );
    }

    // Nothing in tank
    return ammo_capacity( obj.ammo_type() ) > 0;
}

void vehicle_part::process_contents( map &here, const tripoint_bub_ms &pos, const bool e_heater )
{
    // for now we only care about processing food containers since things like
    // fuel don't care about temperature yet
    temperature_flag flag = temperature_flag::NORMAL;
    if( e_heater ) {
        flag = temperature_flag::HEATER;
    }
    if( enabled && info().has_flag( VPFLAG_FRIDGE ) ) {
        flag = temperature_flag::FRIDGE;
    } else if( enabled && info().has_flag( VPFLAG_FREEZER ) ) {
        flag = temperature_flag::FREEZER;
    } else if( enabled && info().has_flag( VPFLAG_HEATED_TANK ) ) {
        flag = temperature_flag::HEATER;
    }
    ccb::domains::items::process( base,  here, nullptr, pos, 1, flag,
                  std::min( 1.0f, info().cargo_spoil_multiplier / 100.0f ) );
}

bool vehicle_part::fill_with( item &liquid, int qty )
{
    if( ( is_tank() && !liquid.made_of( phase_id::LIQUID ) ) || !can_reload( liquid ) ) {
        return false;
    }

    int charges_max = 0;
    if( is_tank() ) {
        charges_max = ccb::domains::items::get_remaining_capacity_for_liquid( base,  liquid, true );
    } else if( cata::value_ptr<islot_ammo> a_val = item::find_type( ammo_current() )->ammo ) {
        charges_max = ammo_capacity( a_val->type ) - ammo_remaining( );
    } else {
        // Nothing in tank
        charges_max = ammo_capacity( liquid.ammo_type() );
    }
    qty = std::min( { qty, liquid.charges, charges_max } );
    if( qty <= 0 ) {
        return false;
    }

    const int transferred = ccb::domains::items::fill_with( base,  liquid, qty, false, false, false,
                                            /*into_bottom=*/false, /*allow_nested=*/false );
    liquid.charges -= transferred;
    return transferred > 0;
}

const std::set<fault_id> &vehicle_part::faults() const
{
    return base.faults;
}

bool vehicle_part::has_fault_flag( const std::string &searched_flag ) const
{
    return ccb::domains::items::has_fault_flag( base,  searched_flag );
}

bool vehicle_part::has_fault( const fault_id &fault ) const
{
    return ccb::domains::items::has_fault( base,  fault );
}

std::set<fault_id> vehicle_part::faults_potential() const
{
    return ccb::domains::items::faults_potential( base );
}

bool vehicle_part::fault_set( const fault_id &f )
{
    if( !faults_potential().count( f ) ) {
        return false;
    }
    ccb::domains::items::set_fault( base,  f );
    return true;
}

bool vpart_position::can_load_furniture() const
{
    std::optional<vpart_reference> loader = part_with_feature( "FURNITURE_TIEDOWN", true );
    if( !loader.has_value() ) {
        return false;
    }
    if( !loader->items().empty() ) {
        return false;
    }
    if( loader->part().get_base().has_var( "tied_down_furniture" ) ) {
        return false;
    }
    return true;
}

bool vpart_position::has_loaded_furniture() const
{
    std::optional<vpart_reference> loader = part_with_feature( "FURNITURE_TIEDOWN", true );
    if( !loader.has_value() ) {
        return false;
    }
    return loader->part().get_base().has_var( "tied_down_furniture" );
}

void vehicle_part::load_furniture( map &here, const tripoint_bub_ms &from )
{
    if( base.has_var( "tied_down_furniture" ) ) {
        return;
    }

    // The awful hack that makes this all work. We store the furniture's string id directly on the item as an item var.
    base.set_var( "tied_down_furniture", here.furn( from ).id().str() );
    here.furn_clear( from );
}

void vehicle_part::unload_furniture( map &here, const tripoint_bub_ms &to )
{
    if( !base.has_var( "tied_down_furniture" ) ) {
        return;
    }
    furn_str_id carried_furn( base.get_var( "tied_down_furniture" ) );
    if( !carried_furn.is_valid() ) {
        debugmsg( "Invalid carried furniture %s", carried_furn.str() );
        return;
    }
    if( here.has_furn( to ) ) {
        return;
    }
    ccb::domains::items::remove_var( base,  "tied_down_furniture" );
    here.furn_set( to, carried_furn );
}

npc *vehicle_part::crew( const ccb::sim::WorldRuntime *world ) const
{
    if( is_broken() || !crew_id.is_valid() || world == nullptr || world->creatures() == nullptr ) {
        return nullptr;
    }

    npc *const res = world->creatures()->critter_by_id<npc>( crew_id );
    if( !res ) {
        return nullptr;
    }
    return res->is_player_ally() ? res : nullptr;
}

bool vehicle_part::set_crew( const npc &who )
{
    if( who.is_dead_state() || !( who.is_walking_with() || who.is_player_ally() ) ) {
        return false;
    }
    if( is_broken() || ( !is_seat() && !is_turret() ) ) {
        return false;
    }
    crew_id = who.getID();
    return true;
}

void vehicle_part::unset_crew()
{
    crew_id = character_id();
}

void vehicle_part::reset_target( const tripoint_abs_ms &pos )
{
    target.first = pos;
    target.second = pos;
}

bool vehicle_part::is_engine() const
{
    return info().has_flag( VPFLAG_ENGINE );
}

bool vehicle_part::is_light() const
{
    const vpart_info &vp = info();
    return vp.has_flag( VPFLAG_CONE_LIGHT ) ||
           vp.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
           vp.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ||
           vp.has_flag( VPFLAG_CIRCLE_LIGHT ) ||
           vp.has_flag( VPFLAG_AISLE_LIGHT ) ||
           vp.has_flag( VPFLAG_DOME_LIGHT ) ||
           vp.has_flag( VPFLAG_ATOMIC_LIGHT );
}

bool vehicle_part::is_fuel_store( bool skip_broke ) const
{
    if( skip_broke && is_broken() ) {
        return false;
    }
    return is_tank() || base.is_magazine() || is_reactor();
}

bool vehicle_part::is_tank() const
{
    return ccb::domains::items::is_watertight_container( base );
}

bool vehicle_part::contains_liquid() const
{
    return is_tank() && !base.empty() &&
           base.only_item().made_of( phase_id::LIQUID );
}

bool vehicle_part::is_battery() const
{
    return info().has_flag( VPFLAG_BATTERY ) ||
           ( base.is_magazine() && base.ammo_types().count( ammo_battery ) );
}

bool vehicle_part::is_reactor() const
{
    return info().has_flag( VPFLAG_REACTOR );
}

bool vehicle_part::is_leaking() const
{
    return  health_percent() <= 0.5 && ( is_tank() || is_battery() || is_reactor() );
}

bool vehicle_part::is_turret() const
{
    return base.is_gun();
}

bool vehicle_part::is_seat() const
{
    return info().has_flag( "SEAT" );
}

bool vehicle_part::is_wheel() const
{
    return info().wheel_info.has_value();
}

const vpart_info &vehicle_part::info() const
{
    return *info_;
}

void vehicle::set_hp( vehicle_part &pt, int qty, bool keep_degradation, int new_degradation )
{
    int dur = pt.info().durability;
    if( qty == dur || dur <= 0 ) {
        pt.base.set_damage( keep_degradation ? pt.base.degradation() : 0 );

    } else if( qty == 0 ) {
        pt.base.set_damage( pt.base.max_damage() );

    } else {
        int amt = pt.base.max_damage() - pt.base.max_damage() * qty / dur;
        amt = std::max( amt, pt.base.degradation() );
        pt.base.set_damage( amt );
    }
    if( !keep_degradation ) {
        if( new_degradation >= 0 ) {
            pt.base.set_degradation( new_degradation );
        } else {
            ccb::domains::items::rand_degradation( pt.base, world() );
        }
    } else if( new_degradation >= 0 ) {
        pt.base.set_degradation( new_degradation );
    }
}

bool vehicle::mod_hp( vehicle_part &pt, int qty )
{
    const int dur = pt.info().durability;
    if( dur <= 0 ) {
        return false;
    }
    return ccb::domains::items::mod_damage( pt.base,  -qty * pt.base.max_damage() / dur );
}

bool vehicle::can_enable( map &here, const vehicle_part &pt, bool alert ) const
{
    const ccb::sim::WorldRuntime *wr = world() != nullptr ? world() : here.world();
    return wr != nullptr && can_enable_vehicle_part( wr->player(), here, *this, pt, alert );
}

bool can_enable_vehicle_part( const Character &who, map &here, const vehicle &target,
                              const vehicle_part &pt, bool alert )
{
    const auto parts = target.get_all_parts_with_fakes( true );
    if( std::none_of( parts.begin(), parts.end(), [&pt]( const vpart_reference & part ) {
    return &part.part() == &pt;
    } ) || pt.removed ) {
        debugmsg( "Cannot enable removed or non-existent part" );
        return false;
    }

    if( pt.is_broken() ) {
        return false;
    }

    if( pt.info().has_flag( "PLANTER" ) ) {
        // FIXME/HACK: Always checks buckwheat seeds!
        if( who.world() == nullptr || who.world()->weather() == nullptr ) {
            return false;
        }
        const ret_val<void> can_plant = warm_enough_to_plant( *who.world()->weather(), who.pos_bub(),
                                        itype_seed_buckwheat );
        if( !can_plant.success() ) {
            if( alert ) {
                who.add_msg_if_player( m_bad, can_plant.c_str() );
            }
            return false;
        }
    }

    // TODO: check fuel for combustion engines

    if( pt.info().epower < 0_W && target.fuel_left( here, fuel_type_battery ) <= 0 ) {
        if( alert ) {
            who.add_msg_if_player( m_bad, _( "Insufficient power to enable %s" ), pt.name() );
        }
        return false;
    }

    return true;
}

bool vehicle::assign_seat( vehicle_part &pt, const npc &who )
{
    if( !pt.is_seat() || !pt.set_crew( who ) ) {
        return false;
    }

    // NPC's can only be assigned to one seat in the vehicle
    for( vehicle_part &e : parts ) {
        if( &e == &pt ) {
            // skip this part
            continue;
        }

        if( e.is_seat() ) {
            const npc *n = e.crew( who.world() );
            if( n && n->getID() == who.getID() ) {
                e.unset_crew();
            }
        }
    }

    return true;
}
