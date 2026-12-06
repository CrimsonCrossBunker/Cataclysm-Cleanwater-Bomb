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
#include "sim/world/world_runtime.h"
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

#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"

std::vector < vehicle_part * > ccb::domains::vehicles::power_grid::lights( vehicle &veh_self )
{
    std::vector < vehicle_part * > res;
    for( vehicle_part &e : veh_self.parts ) {
        if( e.enabled && e.is_available() && e.is_light() ) {
            res.push_back( &e );
        }
    }
    return res;
}

vehicle *vehicle::find_vehicle( const map &here, const tripoint_abs_ms &where )
{
    // Is it in the reality bubble?
    if( const optional_vpart_position vp = here.veh_at( where ) ) {
        return &vp->vehicle();
    }
    // Nope. Load up its submap...
    point_sm_ms_ib veh_in_sm;
    tripoint_abs_sm veh_sm;
    std::tie( veh_sm, veh_in_sm ) = project_remain < coords::sm > ( where );
    mapbuffer *const mb = here.world() != nullptr ? here.world()->submaps() : nullptr;
    const submap *sm = mb != nullptr ? mb->lookup_submap( veh_sm ) : nullptr;
    if( sm == nullptr ) {
        return nullptr;
    }

    for( const auto &elem : sm->vehicles ) {
        vehicle *found_veh = elem.get();
        if( veh_in_sm == found_veh->pos ) {
            return found_veh;
        }
    }

    return nullptr;
}

vehicle *vehicle::find_vehicle_by_uid( map &here, const int64_t uid )
{
    if( uid <= 0 ) {
        return nullptr;
    }

    vehicle *found = nullptr;
    for( const wrapped_vehicle &wrapped : here.get_vehicles() ) {
        if( wrapped.v == nullptr || wrapped.v->uid().get_value() != uid ) {
            continue;
        }
        if( found != nullptr && found != wrapped.v ) {
            return nullptr;
        }
        found = wrapped.v;
    }
    return found;
}

vehicle *vehicle::find_vehicle_using_parts( const map &here,  const tripoint_abs_ms &where )
{
    // Is it in the reality bubble?
    if( const optional_vpart_position vp = here.veh_at( where ) ) {
        return &vp->vehicle();
    }
    // Nope. Load up its submap...
    const tripoint_abs_sm veh_sm = project_to < coords::sm > ( where );
    mapbuffer *const mb = here.world() != nullptr ? here.world()->submaps() : nullptr;
    const submap *sm = mb != nullptr ? mb->lookup_submap( veh_sm ) : nullptr;
    if( sm == nullptr ) {
        return nullptr;
    }

    for( const auto &elem : sm->vehicles ) {
        vehicle *found_veh = elem.get();
        for( const vpart_reference &vp : found_veh->get_all_parts() ) {
            if( vp.pos_abs() == where ) {
                return found_veh;
            }
        }
    }

    return nullptr;
}

namespace
{
template < typename Vehicle > // Templated to support const and non-const vehicle*
std::map < Vehicle *, float > search_connected_vehicles_impl( const map &here, Vehicle *start )
{
    std::map < Vehicle *, float > distances; // distance represents sum of cable losses
    std::vector < Vehicle * > queue;

    distances[start] = 0;
    queue.emplace_back( start );
    constexpr float infinity_distance = 10000.0f; // should be enough to represent "infinity"

    // Run dijkstra to get shortest distance tree of paths
    // Tree will span from self(root) to other connected vehicles
    // where distance metric is power transfer loss ( resistance to heat inefficiency )
    while( !queue.empty() ) {
        Vehicle *const veh = queue.back();
        queue.pop_back();

        for( const int part_idx : veh->loose_parts ) { // graph "edges" are POWER_TRANSFER parts
            const vehicle_part &vp = veh->part( part_idx );
            const vpart_info &vpi = vp.info();
            if( !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                continue;
            }

            Vehicle *const v_next = vehicle::find_vehicle_using_parts( here, vp.target.second );
            if( v_next == nullptr ) { // vehicle's rolled away or off-map
                continue;
            }
            // try insert infinity for initial unvisited node distance
            distances.insert( { v_next, infinity_distance } );

            const float loss = units::to_kilowatt < float > ( vpi.epower ) / 100.0f;
            const float new_dist = loss + distances[veh];
            if( distances[v_next] > new_dist ) {
                distances[v_next] = new_dist;
                queue.emplace_back( v_next );
            }
        }
    }
    return distances;
}
} // namespace

void ccb::domains::vehicles::topology::translate_cables( vehicle &veh_self,  const tripoint_rel_ms &offset )
{
    for( const int part_idx : veh_self.loose_parts ) {
        vehicle_part &vp = veh_self.part( part_idx );
        const vpart_info &vpi = vp.info();
        if( !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            continue;
        }
        vp.target.first += offset;
        vp.target.second += offset;
    }
}

std::map < vehicle *, float > ccb::domains::vehicles::power_grid::search_connected_vehicles( vehicle &veh_self,  const map &here )
{
    return search_connected_vehicles_impl( here, &veh_self );
}

std::map < const vehicle *, float > ccb::domains::vehicles::power_grid::search_connected_vehicles( const vehicle &veh_self,  const map &here )
{
    return search_connected_vehicles_impl( here, &veh_self );
}

void ccb::domains::vehicles::power_grid::get_connected_vehicles( vehicle &veh_self,  const map &here, std::unordered_set < vehicle * > &dest )
{
    for( const int part_idx : veh_self.loose_parts ) {
        const vehicle_part &vp = veh_self.part( part_idx );
        if( !vp.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            continue;
        }
        vehicle *v_next = vehicle::find_vehicle( here, vp.target.second );
        if( v_next == nullptr ) {
            continue;
        }
        if( dest.find( v_next ) != dest.end() ) {
            continue; // Already found
        }
        dest.insert( v_next );
        ccb::domains::vehicles::power_grid::get_connected_vehicles( *(v_next),  here, dest );
    }
}

std::map < vpart_reference, float > ccb::domains::vehicles::power_grid::search_connected_batteries( vehicle &veh_self,  map &here )
{
    std::map < vpart_reference, float > result;

    for( const std::pair < vehicle *const, float > &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( veh_self,  here ) ) {
        vehicle *veh = pair.first;
        const float efficiency = pair.second;
        for( const int part_idx : veh->batteries ) {
            const vpart_reference vpr( *veh, part_idx );
            if( vpr.part().is_fake ) {
                continue;
            }
            result.emplace( vpr, efficiency );
        }
    }

    return result;
}

bool vehicle::is_battery_available( map &here ) const
{
    for( const std::pair < const vehicle *const, float > &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( *this,  here ) ) {
        const vehicle &veh = *pair.first;
        for( const int part_idx : veh.batteries ) {
            const vehicle_part &vp = veh.parts[part_idx];
            if( vp.ammo_remaining( ) > 0 ) {
                return true;
            }
        }
    }
    return false;
}

void ccb::domains::vehicles::power_grid::disable_smart_controller_if_needed( vehicle &veh_self )
{
    const auto get_force_smart_controller_off_when_engine_stop = [&veh_self] {
        std::string force_stop_option = options_manager::get_option<std::string>( veh_self.world() != nullptr ? veh_self.world()->options() : nullptr, "FORCE_SMART_CONTROLLER_OFF_ON_ENGINE_STOP" );
        if( force_stop_option == "enabled" )
        {
            return true;
        }
        if( force_stop_option == "disabled" )
        {
            return false;
        }
        if( force_stop_option != "ask" )
        {
            debugmsg( "Unexpected option \"%s\" for \"FORCE_SMART_CONTROLLER_OFF_ON_ENGINE_STOP\"",
                      force_stop_option );
        }
        const std::string msg = _( "Smart controller engine may turn on engine back.  Disable it?" );
        return ccb::sim::prompts::confirm_gameplay_yn(
                   "vehicle::disable_smart_controller", msg );
    };

    if( veh_self.has_enabled_smart_controller && !ccb::domains::vehicles::power_grid::has_available_electric_engine( veh_self ) &&
        get_force_smart_controller_off_when_engine_stop() ) {
        for( const vpart_reference &vp : veh_self.get_avail_parts( "SMART_ENGINE_CONTROLLER" ) ) {
            vp.part().enabled = false;
            ccb::sim::messages::push( veh_self.world(),  _( "Turned off %s." ), vp.part().name() );
        }
    }
}
