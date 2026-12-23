#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <queue>
#include <tuple>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"

#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

std::vector < vehicle_part * > ccb::domains::vehicles::power_grid::lights( vehicle &veh_self )
{
    std::vector < vehicle_part * > res;
    if( veh_self.light_parts.empty() ) {
        return res;
    }
    res.reserve( veh_self.light_parts.size() );
    for( const int idx : veh_self.light_parts ) {
        if( idx < 0 || static_cast<std::size_t>( idx ) >= veh_self.parts.size() ) {
            continue;
        }
        vehicle_part &e = veh_self.parts[idx];
        if( !e.removed && e.enabled && e.is_available() && e.is_light() ) {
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
    const ccb::sim::WorldRuntime *const wr =
        start->world() != nullptr ? start->world() : here.world();
    ccb::domains::vehicles::power_grid::PowerGraphScope *const scope =
        ccb::domains::vehicles::power_grid::active_power_graph_scope( wr );
    const bool cacheable = scope != nullptr && scope->terrain == &here && scope->root == start;
    if( cacheable && scope->ready ) {
        std::map<Vehicle *, float> cached;
        for( const auto &entry : scope->distances ) {
            cached.emplace( const_cast<Vehicle *>( entry.first ), entry.second );
        }
        return cached;
    }

    std::map < Vehicle *, float > distances; // distance represents sum of cable losses
    struct queue_entry {
        float dist;
        Vehicle *veh;
        bool operator>( const queue_entry &rhs ) const {
            if( dist != rhs.dist ) {
                return dist > rhs.dist;
            }
            if( veh->pos_abs() != rhs.veh->pos_abs() ) {
                return rhs.veh->pos_abs() < veh->pos_abs();
            }
            return std::greater<const Vehicle *> {}( veh, rhs.veh );
        }
    };
    std::priority_queue<queue_entry, std::vector<queue_entry>, std::greater<queue_entry>> queue;
    const auto can_conduct_power = []( const vehicle & veh ) {
        return !veh.is_appliance() || !veh.cable_ports.empty() || !veh.batteries.empty();
    };

    distances[start] = 0.0f;
    if( !can_conduct_power( *start ) ) {
        return distances;
    }
    queue.push( { 0.0f, start } );
    constexpr float infinity_distance = 10000.0f; // should be enough to represent "infinity"

    while( !queue.empty() ) {
        const queue_entry top = queue.top();
        queue.pop();
        Vehicle *const veh = top.veh;
        const float cur_dist = top.dist;
        if( cur_dist > distances[veh] ) {
            continue;
        }

        for( const int part_idx : veh->loose_parts ) { // graph "edges" are POWER_TRANSFER parts
            const vehicle_part &vp = veh->part( part_idx );
            const vpart_info &vpi = vp.info();
            if( !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                continue;
            }

            Vehicle *const v_next = vehicle::find_vehicle_using_parts( here, vp.target.second );
            if( v_next == nullptr || !can_conduct_power( *v_next ) ) {
                continue;
            }
            const auto [it_next, inserted] = distances.emplace( v_next, infinity_distance );
            ( void )inserted;

            const float loss = std::max( 0.0f, units::to_kilowatt < float > ( vpi.epower ) / 100.0f );
            const float new_dist = loss + cur_dist;
            if( it_next->second > new_dist ) {
                it_next->second = new_dist;
                queue.push( { new_dist, v_next } );
            }
        }
    }
    if( cacheable && distances.size() > 1 ) {
        scope->distances.clear();
        scope->distances.insert( distances.begin(), distances.end() );
        scope->ready = true;
    }
    return distances;
}

std::shared_ptr<ccb::domains::vehicles::power_grid::PowerGraphState>
get_or_create_power_graph_state(
    const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return std::static_pointer_cast<ccb::domains::vehicles::power_grid::PowerGraphState>(
               world->get_or_init_cache_slot( ccb::sim::WorldDomainSlot::vehicle_power_graph,
    []() -> std::shared_ptr<void> {
        return std::make_shared<ccb::domains::vehicles::power_grid::PowerGraphState>();
    } ) );
}

} // namespace

namespace ccb::domains::vehicles::power_grid
{

ScopedPowerGraph::ScopedPowerGraph( const ccb::sim::WorldRuntime *const world, const map &here,
                                    const vehicle &veh )
    : state_( get_or_create_power_graph_state( world ) )
{
    scope_.terrain = &here;
    scope_.root = &veh;
    if( state_ ) {
        state_->scopes.push_back( &scope_ );
    }
}

ScopedPowerGraph::~ScopedPowerGraph()
{
    if( state_ && !state_->scopes.empty() && state_->scopes.back() == &scope_ ) {
        state_->scopes.pop_back();
    } else if( state_ ) {
        const auto it = std::find( state_->scopes.begin(), state_->scopes.end(), &scope_ );
        if( it != state_->scopes.end() ) {
            state_->scopes.erase( it );
        }
    }
}

PowerGraphScope *active_power_graph_scope( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    const auto state = std::static_pointer_cast<PowerGraphState>(
                           world->domain_slot( ccb::sim::WorldDomainSlot::vehicle_power_graph ) );
    return ( state && !state->scopes.empty() ) ? state->scopes.back() : nullptr;
}

void invalidate_power_graphs( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return;
    }
    ccb::domains::vehicles::sleep::wake_world_appliances_and_power( world );
    const auto state = std::static_pointer_cast<PowerGraphState>(
                           world->domain_slot( ccb::sim::WorldDomainSlot::vehicle_power_graph ) );
    if( !state ) {
        return;
    }
    for( PowerGraphScope *scope : state->scopes ) {
        if( scope != nullptr ) {
            scope->ready = false;
        }
    }
}

} // namespace ccb::domains::vehicles::power_grid

void ccb::domains::vehicles::topology::translate_cables( vehicle &veh_self,
        const tripoint_rel_ms &offset )
{
    ccb::domains::vehicles::power_grid::invalidate_power_graphs( veh_self.world() );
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

std::map < vehicle *, float > ccb::domains::vehicles::power_grid::search_connected_vehicles(
    vehicle &veh_self,  const map &here )
{
    return search_connected_vehicles_impl( here, &veh_self );
}

std::map < const vehicle *, float > ccb::domains::vehicles::power_grid::search_connected_vehicles(
    const vehicle &veh_self,  const map &here )
{
    return search_connected_vehicles_impl( here, &veh_self );
}

void ccb::domains::vehicles::power_grid::get_connected_vehicles( vehicle &veh_self,
        const map &here, std::unordered_set < vehicle * > &dest )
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
        ccb::domains::vehicles::power_grid::get_connected_vehicles( *( v_next ),  here, dest );
    }
}

std::map < vpart_reference, float > ccb::domains::vehicles::power_grid::search_connected_batteries(
    vehicle &veh_self,  map &here )
{
    std::map < vpart_reference, float > result;

    for( const std::pair < vehicle *const, float > &pair :
         ccb::domains::vehicles::power_grid::search_connected_vehicles( veh_self,  here ) ) {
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
    for( const std::pair < const vehicle *const, float > &pair :
         ccb::domains::vehicles::power_grid::search_connected_vehicles( *this,  here ) ) {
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

    if( veh_self.has_enabled_smart_controller &&
        !ccb::domains::vehicles::power_grid::has_available_electric_engine( veh_self ) &&
        get_force_smart_controller_off_when_engine_stop() ) {
        for( const vpart_reference &vp : veh_self.get_avail_parts( "SMART_ENGINE_CONTROLLER" ) ) {
            vp.part().enabled = false;
            ccb::sim::messages::push( veh_self.world(),  _( "Turned off %s." ), vp.part().name() );
        }
    }
}
