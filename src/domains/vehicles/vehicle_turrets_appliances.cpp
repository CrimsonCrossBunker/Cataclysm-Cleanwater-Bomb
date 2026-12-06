#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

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
#include "sim/world/world_runtime.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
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
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_water_purifier( "water_purifier" );

turret_cpu::~turret_cpu() = default;

// rhs is intentionally ignored; assignment resets the cached brain.
// NOLINTNEXTLINE(bugprone-unhandled-self-assignment,cert-oop54-cpp)
turret_cpu &turret_cpu::operator=( const turret_cpu & )
{
    brain = nullptr;
    return *this;
}

turret_cpu::turret_cpu( const turret_cpu & ) {}

bool vehicle::is_auto_cookable( const item &it )
{
    return it.is_comestible() && !it.get_comestible()->cook_result.is_null() &&
           !it.get_comestible()->cook_result.is_empty();
}

static item *find_unfinished_cookable( item &it )
{
    if( vehicle::is_auto_cookable( it ) ) {
        const islot_comestible &comest = *it.get_comestible();
        const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );
        const int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );

        if( energy_done < target_energy_kj ) {
            return &it;
        }
    }

    for( item *content : it.all_items_top( pocket_type::CONTAINER ) ) {
        item *found = find_unfinished_cookable( *content );
        if( found != nullptr ) {
            return found;
        }
    }
    return nullptr;
}

item *ccb::domains::vehicles::interaction::auto_cooker_current_item( vehicle &veh_self,  vehicle_part &vp )
{
    vehicle_stack items = veh_self.get_items( vp );
    for( item &it : items ) {
        item *found = find_unfinished_cookable( it );
        if( found != nullptr ) {
            return found;
        }
    }
    return nullptr;
}

void vehicle::finish_auto_cooked_item( item &it, const islot_comestible &comest,
                                       const time_point &now )
{
    item result( comest.cook_result, now );
    if( it.count_by_charges() ) {
        result.charges = it.charges;
    }

    ccb::domains::items::set_relative_rot( result,  ccb::domains::items::get_relative_rot( it ), now );

    recipe rec;
    ccb::domains::items::inherit_flags( result,  it, rec );
    if( !result.has_flag( flag_NUTRIENT_OVERRIDE ) && !comest.cooks_like.is_empty() ) {
        item component( comest.cooks_like, ccb::domains::items::birthday( it ), 1 );
        result.components.add( component );
        result.recipe_charges = it.count();
    }
    ccb::domains::items::set_flag_recursive( result,  flag_COOKED );

    it = result;
}

bool vehicle::advance_auto_cooker_item_once( item &it, int energy_per_turn_kj,
        const time_point &now )
{
    const islot_comestible &comest = *it.get_comestible();
    const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );

    int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );
    const int energy_remaining = target_energy_kj - energy_done;
    if( energy_remaining > 0 ) {
        energy_done += std::min( energy_per_turn_kj, energy_remaining );
    }

    it.set_var( "cook_energy_done", std::to_string( energy_done ) );

    const bool finished = energy_done >= target_energy_kj;
    if( finished ) {
        finish_auto_cooked_item( it, comest, now );
    }
    return finished;
}

void ccb::domains::vehicles::interaction::process_auto_cooker_part( vehicle &veh_self,  map &here, int p )
{
    static_cast < void >( here );
    vehicle_part &vp = veh_self.parts[p];
    item *current = ccb::domains::vehicles::interaction::auto_cooker_current_item( veh_self,  vp );

    if( current == nullptr ) {
        vp.enabled = false;
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "The electric cooker has finished and turns off." ) );
        return;
    }

    // The part's epower is drained by power_parts(); here we just advance cooking progress.
    const units::power cook_power = -vp.info().epower;
    const int energy_per_turn_kj = std::max( 1,
                                   ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  cook_power, 1_turns ) );
    vehicle::advance_auto_cooker_item_once( *current, energy_per_turn_kj,
                                            calendar::now( veh_self.world() ) );
}

void ccb::domains::vehicles::interaction::catch_up_auto_cooker( vehicle &veh_self,  map &here,
        int p, const time_duration &elapsed )
{
    vehicle_part &vp = veh_self.parts[p];
    if( !vp.enabled || !vp.info().has_flag( VPFLAG_AUTO_COOKER ) ) {
        return;
    }

    if( to_turns < int > ( elapsed ) <= 0 ) {
        return;
    }

    // Pay the standby/accessory cost for all enabled drains over the elapsed period.
    // The auto-cooker's epower is included here, so its cooking energy is already paid.
    const units::power standby_power = ccb::domains::vehicles::power_grid::total_accessory_epower( veh_self );
    if( standby_power < 0_W ) {
        const int standby_energy = std::abs( ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  standby_power, elapsed ) );
        const int standby_deficit = ccb::domains::vehicles::power_grid::discharge_battery( veh_self,  here, standby_energy );
        if( standby_deficit > 0 ) {
            // Battery couldn't even cover standby drain. Shut everything down,
            // matching power_parts() behavior when the battery dies.
            for( const vpart_reference &drain_vp : veh_self.get_enabled_parts( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
                vehicle_part &pt = drain_vp.part();
                if( pt.info().epower < 0_W ) {
                    pt.enabled = false;
                    pt.power_disabled = true;
                }
            }
            return;
        }
    }

    // Gather all unfinished cookable items in one scan (including items inside containers).
    struct pending_item {
        item *it;
        int target_energy_kj;
        int energy_done;
    };
    std::vector < pending_item > pending;
    pending.reserve( 64 );

    const auto gather_pending = [&]( item & it, auto & gather ) -> void {
        if( vehicle::is_auto_cookable( it ) )
    {
        const islot_comestible &comest = *it.get_comestible();
            const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );
            const int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );

            if( energy_done < target_energy_kj ) {
                pending.push_back( { &it, target_energy_kj, energy_done } );
            }
        }
for( item *content : it.all_items_top( pocket_type::CONTAINER ) )
    {
        gather( *content, gather );
        }
    };

    {
        vehicle_stack items = veh_self.get_items( vp );
        for( item &it : items ) {
            gather_pending( it, gather_pending );
        }
    }

    if( pending.empty() ) {
        vp.enabled = false;
        return;
    }

    // Cooking energy available over the elapsed time (already paid via the standby drain above).
    const units::power cook_power = -vp.info().epower;
    int energy_remaining = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  cook_power, elapsed );

    // Apply energy to items in order until exhausted.
    for( pending_item &pi : pending ) {
        const int needed = pi.target_energy_kj - pi.energy_done;
        const int applied = std::min( needed, energy_remaining );
        pi.energy_done += applied;
        energy_remaining -= applied;

        pi.it->set_var( "cook_energy_done", std::to_string( pi.energy_done ) );
        if( pi.energy_done >= pi.target_energy_kj ) {
            vehicle::finish_auto_cooked_item( *pi.it, *pi.it->get_comestible(),
                                              calendar::now( veh_self.world() ) );
        }
        if( energy_remaining <= 0 ) {
            break;
        }
    }
}

void ccb::domains::vehicles::power_grid::update_time( vehicle &veh_self,  map &here, const time_point &update_to )
{
    const time_point update_from = veh_self.last_update;
    if( update_to < update_from || update_from == time_point( 0 ) ) {
        // Special case going backwards in time - that happens
        veh_self.last_update = update_to;
        return;
    }

    if( veh_self.sm_pos.z() < 0 ) {
        veh_self.last_update = update_to;
        return;
    }

    if( update_to >= update_from && update_to - update_from < 1_minutes ) {
        // We don't need to check every turn
        return;
    }
    time_duration elapsed = update_to - veh_self.last_update;
    veh_self.last_update = update_to;

    // Weather stuff, only for z-levels >= 0
    // TODO: Have it wash cars from blood?
    if( ( !veh_self.funnels.empty() || !veh_self.solar_panels.empty() ||
          !veh_self.wind_turbines.empty() || !veh_self.water_wheels.empty() ) &&
        veh_self.world() != nullptr && veh_self.world()->weather() != nullptr ) {
        // Get one weather data set per vehicle, they don't differ much across vehicle area
        const weather_sum accum_weather = sum_conditions( *veh_self.world()->weather(),
            update_from, update_to, veh_self.pos_abs() );
        // make some reference objects to use to check for reload
        const item water( itype_water );
        const item water_clean( itype_water_clean );

        for( int idx : veh_self.funnels ) {
            const vehicle_part &pt = veh_self.parts[idx];

            // we need an unbroken funnel mounted on the exterior of the vehicle
            if( pt.is_unavailable() || !is_sm_tile_outside( veh_self.world(), veh_self.abs_part_pos( pt ) ) ) {
                continue;
            }

            // we need an empty tank (or one already containing water) below the funnel
            auto tank = std::find_if( veh_self.parts.begin(), veh_self.parts.end(), [&]( const vehicle_part & e ) {
                return pt.mount_pos3() == e.mount_pos3() && e.is_tank() &&
                       ( e.can_reload( water ) || e.can_reload( water_clean ) );
            } );

            if( tank == veh_self.parts.end() ) {
                continue;
            }

            const double area_in_mm2 = std::pow( pt.info().bonus, 2 ) * M_PI;
            const int qty = roll_remainder( here.world(),  funnel_charges_per_turn( area_in_mm2,
                                            accum_weather.rain_amount ) );
            int c_qty = qty + ( tank->can_reload( water_clean ) ?  tank->ammo_remaining( ) : 0 );

            if( qty > 0 ) {
                const std::optional < vpart_reference > vp_purifier = vpart_position( veh_self, idx )
                    .part_with_tool( here, itype_water_purifier );
                const int64_t per_use = itype_water_purifier->charges_to_use();
                const bool can_purify_all = vp_purifier &&
                                            veh_self.fuel_left( here, itype_battery ) >=
                                            static_cast < int64_t >( c_qty ) * per_use;

                if( can_purify_all ) {
                    ccb::domains::vehicles::interaction::run_legacy_charge_tool_uses( veh_self,  here, itype_water_purifier, c_qty );
                    tank->ammo_set( itype_water_clean, c_qty );
                } else {
                    tank->ammo_set( itype_water, tank->ammo_remaining( ) + qty );
                }
                ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
            }
        }
        if( !veh_self.solar_panels.empty() ) {
            units::power epower = 0_W;
            for( const int p : veh_self.solar_panels ) {
                const vehicle_part &vp = veh_self.parts[p];
                const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
                if( vp.is_unavailable() ||
                    !is_sm_tile_outside( here.world() != nullptr ? here.world() : veh_self.world(),
                                         here.get_abs( pos ) ) ) {
                    continue;
                }
                epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
            }
            double intensity = accum_weather.radiant_exposure / max_sun_irradiance() / to_seconds < float >
                               ( elapsed );
            int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower * intensity, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from solar panels", veh_self.name, energy_bat );
                ccb::domains::vehicles::power_grid::charge_battery( veh_self,  here, energy_bat );
            }
        }
        if( !veh_self.wind_turbines.empty() ) {
            // TODO: use accum_weather wind data to backfill wind turbine
            // generation capacity.
            units::power epower = ccb::domains::vehicles::power_grid::total_wind_epower( veh_self,  here );
            int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from wind turbines", veh_self.name, energy_bat );
                ccb::domains::vehicles::power_grid::charge_battery( veh_self,  here, energy_bat );
            }
        }
        if( !veh_self.water_wheels.empty() ) {
            units::power epower = ccb::domains::vehicles::power_grid::total_water_wheel_epower( veh_self,  here );
            int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from water wheels", veh_self.name, energy_bat );
                ccb::domains::vehicles::power_grid::charge_battery( veh_self,  here, energy_bat );
            }
        }
    }

    // Catch up auto cookers that were running while the vehicle was off-map.
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( vp.info().has_flag( VPFLAG_AUTO_COOKER ) && vp.part().enabled ) {
            ccb::domains::vehicles::interaction::catch_up_auto_cooker( veh_self,  here, vp.part_index(), elapsed );
        }
    }
}

int ccb::domains::vehicles::power_grid::catchup_off_map_renewables( vehicle &veh_self,  const time_point &now )
{
    const time_point update_from = veh_self.last_update;
    if( now <= update_from || update_from == time_point( 0 ) ) {
        veh_self.last_update = now;
        return 0;
    }

    if( veh_self.sm_pos.z() < 0 ) {
        veh_self.last_update = now;
        return 0;
    }

    if( now - update_from < 1_minutes ) {
        return 0;
    }

    if( veh_self.solar_panels.empty() && veh_self.wind_turbines.empty() && veh_self.water_wheels.empty() ) {
        return 0;
    }

    const time_duration elapsed = now - update_from;
    veh_self.last_update = now;

    int total_energy = 0;
    if( veh_self.world() == nullptr || veh_self.world()->weather() == nullptr ) {
        return total_energy;
    }
    const weather_sum accum_weather = sum_conditions( *veh_self.world()->weather(), update_from, now,
        veh_self.pos_abs() );

    if( !veh_self.solar_panels.empty() ) {
        units::power epower = 0_W;
        for( const int p : veh_self.solar_panels ) {
            const vehicle_part &vp = veh_self.parts[p];
            if( vp.is_unavailable() || !is_sm_tile_outside( veh_self.world(), veh_self.abs_part_pos( vp ) ) ) {
                continue;
            }
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
        double intensity = accum_weather.radiant_exposure / max_sun_irradiance() /
                           to_seconds < float > ( elapsed );
        int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower * intensity, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from solar panels", veh_self.name, energy_bat );
            total_energy += energy_bat;
        }
    }

    if( !veh_self.wind_turbines.empty() && veh_self.world()->overmaps() != nullptr ) {
        // Same TODO as update_time: uses current wind, not weather backfill
        overmapbuffer &omb = *veh_self.world()->overmaps();
        const oter_id &cur_om_ter = omb.ter( veh_self.pos_abs_omt() );
        weather_manager &weather = *veh_self.world()->weather();
        units::power epower = 0_W;
        for( const int p : veh_self.wind_turbines ) {
            const vehicle_part &vp = veh_self.parts[p];
            if( vp.is_unavailable() || !is_sm_tile_outside( veh_self.world(), veh_self.abs_part_pos( vp ) ) ) {
                continue;
            }
            int windpower = get_local_windpower( nullptr, weather.windspeed, cur_om_ter,
                                                 veh_self.abs_part_pos( vp ),
                                                 weather.winddirection, false );
            if( windpower <= ( weather.windspeed / 10.0 ) ) {
                continue;
            }
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ) * windpower;
        }
        int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from wind turbines", veh_self.name, energy_bat );
            total_energy += energy_bat;
        }
    }

    if( !veh_self.water_wheels.empty() ) {
        units::power epower = 0_W;
        for( const int p : veh_self.water_wheels ) {
            const vehicle_part &vp = veh_self.parts[p];
            if( vp.is_unavailable() || !is_sm_tile_over_water( veh_self.world(), veh_self.abs_part_pos( vp ) ) ) {
                continue;
            }
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
        int energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from water wheels", veh_self.name, energy_bat );
            total_energy += energy_bat;
        }
    }

    return total_energy;
}
