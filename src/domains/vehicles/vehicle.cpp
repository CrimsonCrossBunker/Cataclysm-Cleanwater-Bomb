#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h" // IWYU pragma: associated
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h" // IWYU pragma: associated
#include "domains/vehicles/vpart_range.h" // IWYU pragma: associated

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "sim/world/world_runtime.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_plut_cell( "plut_cell" );

// Vehicle class methods.

vehicle::vehicle( const vproto_id &proto_id, const ccb::sim::WorldRuntime *const world )
{
    face.init( 0_degrees );
    move.init( 0_degrees );
    if( world != nullptr ) {
        world_.bind( const_cast<ccb::sim::WorldRuntime *>( world ) );
    }

    if( proto_id.is_empty() ) {
        refresh( ); // we're not using any blueprint, just return an empty initialized vehicle
    } else if( !proto_id.is_valid() ) {
        debugmsg( "trying to construct vehicle from invalid prototype '%s'", proto_id.str() );
    } else {
        type = proto_id;
        const vehicle_prototype &proto = *type;
        // Copy the already made vehicle. The blueprint is created when the json data is loaded
        // and is guaranteed to be valid (has valid parts etc.).
        *this = *proto.blueprint;
        // The game language may have changed after the blueprint was created,
        // so translated the prototype name again.
        name = proto.name.translated();
        // Roll a random color scheme for this instance from the prototype's
        // palette (each spawned vehicle gets its own colors). Saved vehicles are
        // restored via deserialize instead, so they are not re-rolled here.
        apply_color_palette( proto );
        refresh( );
    }
    if( world_.get() != nullptr ) {
        bind_world( world_.get() );
    }
}

void vehicle::bind_world( ccb::sim::WorldRuntime *const w ) noexcept
{
    world_.bind( w );
    if( w != nullptr ) {
        ensure_uid();
        for( vehicle_part &vp : parts ) {
            ccb::domains::items::bind_item_world( vp.base, w );
            for( item &carg : vp.items ) {
                ccb::domains::items::bind_item_world( carg, w );
            }
        }
    }
}

void vehicle::ensure_uid()
{
    if( !uid_.is_valid() ) {
        uid_.deserialize( generate_next_vehicle_uid( world() ) );
    }
}

void vehicle::apply_color_palette( const vehicle_prototype &proto )
{
    if( !proto.color_palette.is_valid() || proto.color_match.empty() ) {
        return;
    }
    const std::vector<std::optional<RGBColor>> colors = proto.color_palette->pick_colors();
    if( colors.empty() ) {
        return;
    }
    for( vehicle_part &vp : parts ) {
        const auto it = proto.color_match.find( vp.info().id.str() );
        if( it == proto.color_match.end() ) {
            continue;
        }
        const int idx = it->second;
        // idx indexes color groups 1:1 (see VehiclePalette::pick_colors); a group
        // that rolled no color leaves an empty slot, so skip painting that part.
        if( idx >= 0 && idx < static_cast<int>( colors.size() ) && colors[idx] ) {
            vp.set_color( *colors[idx], *colors[idx] );
        }
    }
}

vehicle::~vehicle() = default;

safe_reference<vehicle> vehicle::get_safe_reference()
{
    return anchor.reference_to( this );
}

namespace
{

struct vehicle_init_flags {
    bool destroy_seats = false;
    bool destroy_controls = false;
    bool destroy_tank = false;
    bool destroy_engine = false;
    bool destroy_tires = false;
    bool blood_covered = false;
    bool blood_inside = false;
    bool has_no_key = false;
    bool destroy_alarm = false;
};

void roll_non_mint_vehicle_variety( vehicle &veh, int init_veh_fuel, vehicle_init_flags &flags )
{
    //Leave engine running in some vehicles, if the engine has not been destroyed
    //chance decays from 1 in 4 vehicles on day 0 to 1 in (day + 4) in the future.
    int current_day = std::max( to_days<int>( calendar::now( veh.world() ) - calendar::turn_zero ), 0 );
    if( init_veh_fuel != 0 && !veh.engines.empty() &&
        ccb::sim::random::chance( veh.world(),  current_day + 4 ) && !flags.destroy_engine &&
        !flags.has_no_key &&
        ccb::domains::vehicles::fuel::has_engine_type_not( veh, fuel_type_muscle, true ) ) {
        veh.engine_on = true;
    }

    bool light_head  = ccb::sim::random::chance( veh.world(),  20 );
    bool light_whead  = ccb::sim::random::chance( veh.world(),  20 ); // wide-angle headlight
    bool light_dome  = ccb::sim::random::chance( veh.world(),  16 );
    bool light_aisle = ccb::sim::random::chance( veh.world(),  8 );
    bool light_hoverh = ccb::sim::random::chance( veh.world(),  4 ); // half circle overhead light
    bool light_overh = ccb::sim::random::chance( veh.world(),  4 );
    bool light_atom  = ccb::sim::random::chance( veh.world(),  2 );
    for( vehicle_part &vp : veh.parts ) {
        const vpart_info vpi = vp.info();
        if( vpi.has_flag( VPFLAG_CONE_LIGHT ) ) {
            vp.enabled = light_head;
        } else if( vpi.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
            vp.enabled = light_whead;
        } else if( vpi.has_flag( VPFLAG_DOME_LIGHT ) ) {
            vp.enabled = light_dome;
        } else if( vpi.has_flag( VPFLAG_AISLE_LIGHT ) ) {
            vp.enabled = light_aisle;
        } else if( vpi.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
            vp.enabled = light_hoverh;
        } else if( vpi.has_flag( VPFLAG_CIRCLE_LIGHT ) ) {
            vp.enabled = light_overh;
        } else if( vpi.has_flag( VPFLAG_ATOMIC_LIGHT ) ) {
            vp.enabled = light_atom;
        }
    }

    if( ccb::sim::random::chance( veh.world(),  10 ) ) {
        flags.blood_covered = true;
    }
    if( ccb::sim::random::chance( veh.world(),  8 ) ) {
        flags.blood_inside = true;
    }

    for( const vpart_reference &vp : veh.get_parts_including_carried( "FRIDGE" ) ) {
        vp.part().enabled = true;
    }
    for( const vpart_reference &vp : veh.get_parts_including_carried( "FREEZER" ) ) {
        vp.part().enabled = true;
    }
    for( const vpart_reference &vp : veh.get_parts_including_carried( "WATER_PURIFIER" ) ) {
        vp.part().enabled = true;
    }
}

void apply_part_initial_damage( vehicle &veh, const vpart_reference &vp, vehicle_part &pt,
                                veh_spawn_status init_veh_status, const vehicle_init_flags &flags,
                                std::optional<point_rel_ms> &blood_inside_pos )
{
    //a bit of initial damage :)
    //clamp 4d8 to the range of [8,20]. 8=broken, 20=undamaged.
    int broken = 8;
    int unhurt = 20;
    int roll = dice( veh.world(),  4, 8 );
    if( roll < unhurt ) {
        if( roll <= broken ) {
            veh.set_hp( pt, 0, false );
            pt.ammo_unset(); //empty broken batteries and fuel tanks
        } else {
            veh.set_hp( pt, ( roll - broken ) / static_cast<double>( unhurt - broken ) * vp.info().durability,
                        false );
        }
    } else {
        veh.set_hp( pt, vp.info().durability, false );
    }

    if( vp.has_feature( VPFLAG_ENGINE ) ) {
        // If possible set an engine fault rather than destroying the engine outright
        if( flags.destroy_engine && pt.faults_potential().empty() ) {
            veh.set_hp( pt, 0, false );
        } else if( flags.destroy_engine ) {
            do {
                ccb::domains::items::set_random_fault_of_type( pt.base, "engine_maintenance" );
            } while( ccb::sim::random::chance( veh.world(),  3 ) );
        }

    } else if( ( flags.destroy_seats && ( vp.has_feature( "SEAT" ) || vp.has_feature( "SEATBELT" ) ) ) ||
               ( flags.destroy_controls && ( vp.has_feature( "CONTROLS" ) || vp.has_feature( "SECURITY" ) ) ) ||
               ( flags.destroy_alarm && vp.has_feature( "SECURITY" ) ) ) {
        veh.set_hp( pt, 0, false );
    }

    // Fuel tanks should be emptied as well
    if( flags.destroy_tank && pt.is_fuel_store() ) {
        veh.set_hp( pt, 0, false );
        pt.ammo_unset();
    }

    //Solar panels have 25% of being destroyed
    if( vp.has_feature( "SOLAR_PANEL" ) && ccb::sim::random::chance( veh.world(),  4 ) &&
        init_veh_status != veh_spawn_status::PRISTINE ) {
        veh.set_hp( pt, 0, false );
    }

    /* Bloodsplatter the front-end parts. Assume anything with x > 0 is
    * the "front" of the vehicle (since the driver's seat is at (0, 0).
    * We'll be generous with the blood, since some may disappear before
    * the player gets a chance to see the vehicle. */
    if( flags.blood_covered && vp.mount_pos().x() > 0 ) {
        if( ccb::sim::random::chance( veh.world(),  3 ) ) {
            //Loads of blood. (200 = completely red vehicle part)
            pt.blood = ccb::sim::random::range( veh.world(),  200, 600 );
        } else {
            //Some blood
            pt.blood = ccb::sim::random::range( veh.world(),  50, 200 );
        }
    }

    if( flags.blood_inside ) {
        // blood is splattered around (blood_inside_pos),
        // coordinates relative to mount point; the center is always a seat
        if( blood_inside_pos ) {
            const int distSq = std::pow( blood_inside_pos->x() - vp.mount_pos().x(), 2 ) +
                               std::pow( blood_inside_pos->y() - vp.mount_pos().y(), 2 );
            if( distSq <= 1 ) {
                pt.blood = ccb::sim::random::range( veh.world(),  200, 400 ) - distSq * 100;
            }
        } else if( vp.has_feature( "SEAT" ) ) {
            // Set the center of the bloody mess inside
            blood_inside_pos.emplace( vp.mount_pos() );
        }
    }
}

void init_vehicle_parts_state( vehicle &veh, map &placed_on, int init_veh_fuel,
                               veh_spawn_status init_veh_status, veh_spawn_status veh_status,
                               const vehicle_init_flags &flags )
{
    std::map<itype_id, double> fuels; // lets tanks of same fuel type have even contents
    const ccb::sim::WorldRuntime *const fuel_world = ( veh.world() != nullptr ? veh.world() :
            placed_on.world() );
    const time_point now = calendar::now( fuel_world );
    const auto rng_fuel_amount = [&fuels, init_veh_fuel, now, fuel_world]( vehicle_part & vp,
    const itype_id & fuel ) {
        if( !fuel ) {
            vp.ammo_unset(); // clear if no valid fuel
            return;
        }
        const int max = vp.item_capacity( fuel );
        if( init_veh_fuel < 0 ) {
            // map.emplace(...).first returns iterator to the new or existing element
            const double roll = fuels.emplace( fuel, normal_roll( fuel_world, 0.3, 0.15 ) ).first->second;
            vp.ammo_set( fuel, max * std::clamp( roll, 0.05, 0.95 ), now );
        } else if( init_veh_fuel == 0 ) {
            vp.ammo_unset();
        } else if( init_veh_fuel > 0 && init_veh_fuel < 100 ) {
            vp.ammo_set( fuel, max * init_veh_fuel / 100, now );
        } else { // init_veh_fuel >= 100
            vp.ammo_set( fuel, max, now );
        }
    };

    std::optional<point_rel_ms> blood_inside_pos;
    for( const vpart_reference &vp : veh.get_all_parts() ) {
        const size_t p = vp.part_index();
        vehicle_part &pt = vp.part();

        if( vp.has_feature( VPFLAG_REACTOR ) ) {
            // De-hardcoded reactors. Should always start active
            pt.enabled = true;
        }

        if( pt.is_reactor() ) {
            rng_fuel_amount( pt, itype_plut_cell );
        } else if( pt.is_battery() ) {
            rng_fuel_amount( pt, itype_battery );
        } else if( pt.is_tank() || pt.is_fuel_store() ) {
            rng_fuel_amount( pt, pt.ammo_current() );
        }

        if( vp.has_feature( "OPENABLE" ) ) { // doors are closed
            if( !pt.open && ccb::sim::random::chance( fuel_world,  4 ) ) {
                ccb::domains::vehicles::interaction::open( veh, placed_on, p );
            }
        }
        if( vp.has_feature( "BOARDABLE" ) ) {   // no passengers
            pt.remove_flag( vp_flag::passenger_flag );
        }

        // initial vehicle damage
        if( veh_status == veh_spawn_status::UNDAMAGED ) {
            // Completely mint condition vehicle
            veh.set_hp( pt, vp.info().durability, false );
        } else {
            apply_part_initial_damage( veh, vp, pt, init_veh_status, flags, blood_inside_pos );
        }
        //sets the vehicle to locked, if there is no key and an alarm part exists
        if( vp.has_feature( "SECURITY" ) && flags.has_no_key && pt.is_available() ) {
            veh.is_locked = true;

            if( ccb::sim::random::chance( fuel_world,  2 ) ) {
                // if vehicle has immobilizer 50% chance to add additional fault
                pt.fault_set( fault_engine_immobiliser );
            }
        }
    }
}

} // namespace

void vehicle::init_state( map &placed_on, int init_veh_fuel, veh_spawn_status init_veh_status,
                          const bool force_status/* = false*/ )
{
    // vehicle parts excluding engines in non-owned vehicles are by default turned off
    for( vehicle_part &pt : parts ) {
        pt.enabled = !has_owner() && pt.is_engine();
    }

    vehicle_init_flags flags;

    // More realistically it should be -5 days old
    last_update = calendar::turn_zero;

    const auto *opts = world() != nullptr ? world()->options() : nullptr;
    if( options_manager::get_option<bool>( opts, "OVERRIDE_VEHICLE_INIT_STATE" ) ) {
        if( !force_status ) {
            init_veh_status = static_cast<veh_spawn_status>( options_manager::get_option<int>
                ( opts, "VEHICLE_STATUS_AT_SPAWN" ) );
        }
        init_veh_fuel = options_manager::get_option<int>( opts, "VEHICLE_FUEL_AT_SPAWN" );
    }

    veh_spawn_status veh_status = veh_spawn_status::DEFAULT_LIGHT_DMG;
    if( init_veh_status == veh_spawn_status::UNDAMAGED ) {
        veh_status = veh_spawn_status::UNDAMAGED;
    }
    if( init_veh_status == veh_spawn_status::DISABLED ) {
        veh_status = veh_spawn_status::DISABLED;

        const int rand = ccb::sim::random::range( placed_on.world(),  1, 5 );
        switch( rand ) {
            case 1:
                flags.destroy_seats = true;
                break;
            case 2:
                flags.destroy_controls = true;
                break;
            case 3:
                flags.destroy_tank = true;
                break;
            case 4:
                flags.destroy_engine = true;
                break;
            case 5:
                flags.destroy_tires = true;
                break;
        }
    }

    if( ccb::sim::random::chance( placed_on.world(),  3 ) ) {
        //33% chance for a locked vehicle
        flags.has_no_key = true;
    }

    if( !ccb::sim::random::chance( placed_on.world(),  3 ) ) {
        //most cars should have a destroyed alarm
        flags.destroy_alarm = true;
    }
    // Make engine faults more likely
    flags.destroy_engine = flags.destroy_engine || ccb::sim::random::chance( placed_on.world(),  3 );

    if( init_veh_status == veh_spawn_status::PRISTINE ) {
        veh_status = veh_spawn_status::UNDAMAGED;
        flags.has_no_key = false;
        flags.destroy_alarm = false;
        flags.destroy_engine = false;
    }

    //Provide some variety to non-mint vehicles
    if( veh_status != veh_spawn_status::UNDAMAGED ) {
        roll_non_mint_vehicle_variety( *this, init_veh_fuel, flags );
    }

    init_vehicle_parts_state( *this, placed_on, init_veh_fuel, init_veh_status, veh_status, flags );

    // destroy tires until the vehicle is not drivable
    if( flags.destroy_tires && !wheelcache.empty() ) {
        int tries = 0;
        while( ccb::domains::vehicles::kinematics::valid_wheel_config( *this, placed_on ) && tries < 100 ) {
            // wheel config is still valid, destroy the tire.
            set_hp( parts[random_entry( placed_on.world(),  wheelcache )], 0, false );
            tries++;
        }
    }

    // Additional 50% chance for heavy damage to disabled vehicles
    if( veh_status == veh_spawn_status::DISABLED &&
        ccb::sim::random::chance( placed_on.world(),  2 ) ) {
        ccb::domains::vehicles::collision::damage_all_parts( *this, 0.5 );
    }

    for( const int p : engines ) {
        ccb::domains::vehicles::fuel::auto_select_fuel( *this, placed_on, parts[p] );
    }

    refresh( );
}

void vehicle::rename( const std::string &new_name )
{
    name = new_name;
    if( tracking_on && world() != nullptr && world()->overmaps() != nullptr ) {
        overmapbuffer &omb = *world()->overmaps();
        omb.remove_vehicle( this );
        omb.add_vehicle( this );
    }
}

void vehicle::make_active( item_location &loc )
{
    item &target = *loc;
    auto cargo_parts = get_parts_at( loc.pos_abs(), "CARGO", part_status_flag::any );
    if( cargo_parts.empty() ) {
        return;
    }
    // System insures that there is only one part in this vector.
    vehicle_part *cargo_part = cargo_parts.front();
    active_items.add( target, cargo_part->mount_pos3() );
}

bool vehicle::decrement_summon_timer( map &here )
{
    if( !summon_time_limit ) {
        return false;
    }
    if( *summon_time_limit <= 0_turns ) {
        for( const vpart_reference &vpr : get_all_parts() ) {
            vehicle_part &vp = vpr.part();
            const tripoint_bub_ms pos = bub_part_pos( here, vp );
            for( item &it : vp.items ) {
                here.add_item_or_charges( pos, it );
            }
            vp.items.clear();
        }
        add_msg_if_player_sees( here.world() != nullptr ? here.world() : world(),
                                pos_bub( here ), m_info, _( "Your %s winks out of existence." ),
                                name );
        here.destroy_vehicle( this );
        return true;
    } else {
        *summon_time_limit -= 1_turns;
    }
    return false;
}

void vehicle::suspend_refresh()
{
    // disable refresh and cache recalculation
    no_refresh = true;
    mass_dirty = false;
    mass_center_precalc_dirty = false;
    mass_center_no_precalc_dirty = false;
    coeff_rolling_dirty = false;
    coeff_air_dirty = false;
    coeff_water_dirty = false;
    coeff_air_changed = false;
}

void vehicle::enable_refresh()
{
    // force all caches to recalculate
    no_refresh = false;
    mass_dirty = true;
    mass_center_precalc_dirty = true;
    mass_center_no_precalc_dirty = true;
    coeff_rolling_dirty = true;
    coeff_air_dirty = true;
    coeff_water_dirty = true;
    coeff_air_changed = true;
    refresh( );
}

void vehicle::refresh_active_item_cache()
{
    // Need to manually backfill the active item cache since the part loader can't call its vehicle.
    for( const vpart_reference &vp : get_any_parts( VPFLAG_CARGO ) ) {
        vehicle_stack vs = vp.items();
        auto it = vs.begin();
        auto end = vs.end();
        for( ; it != end; ++it ) {
            active_items.add( *it, vp.mount_pos3() );
        }
    }
}

std::unique_ptr<talker> talker::create( vehicle &me )
{
    return std::make_unique<talker_vehicle>( &me );
}

std::unique_ptr<const_talker> talker::create( const vehicle &me )
{
    return std::make_unique<talker_vehicle_const>( &me );
}

std::unique_ptr<talker> talker::create( vehicle *me )
{
    return std::make_unique<talker_vehicle>( me );
}
