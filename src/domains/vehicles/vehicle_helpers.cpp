#include "vehicle_control.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "mp_client_conn.h"
#include "vpart_position.h"
#include "vpart_range.h"

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_uid.h>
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

#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/vehicles/vehicle_internal.h"

namespace ccb::internal::vehicle_split
{

const efftype_id effect_harnessed( "harnessed" );
const fault_id fault_engine_immobiliser( "fault_engine_immobiliser" );
const fault_id fault_flat_tire_riding_on_rims( "fault_flat_tire_riding_on_rims" );
const fault_id fault_punctured_tires( "fault_punctured_tires" );
const itype_id fuel_type_animal( "animal" );
const itype_id fuel_type_battery( "battery" );
const itype_id fuel_type_mana( "mana" );
const itype_id fuel_type_muscle( "muscle" );
const itype_id fuel_type_wind( "wind" );
const itype_id itype_battery( "battery" );
const vpart_location_id vpart_location_on_roof( "on_roof" );
const vpart_location_id vpart_location_structure( "structure" );
const vproto_id vehicle_prototype_none( "none" );
const std::string flag_APPLIANCE( "APPLIANCE" );
const std::string flag_WIRING( "WIRING" );
const translation power_grid_name = to_translation( "power grid" );

int get_turn_from_angle( const units::angle &angle, const tripoint_abs_ms &vehpos,
                         const tripoint_abs_ms &target, bool reverse )
{
    if( angle > 10.0_degrees && angle <= 45.0_degrees ) {
        return reverse ? 4 : 1;
    } else if( angle > 45.0_degrees && angle <= 90.0_degrees ) {
        return 3;
    } else if( angle > 90.0_degrees && angle < 180.0_degrees ) {
        return reverse ? 1 : 4;
    } else if( angle < -10.0_degrees && angle >= -45.0_degrees ) {
        return reverse ? -4 : -1;
    } else if( angle < -45.0_degrees && angle >= -90.0_degrees ) {
        return -3;
    } else if( angle < -90.0_degrees && angle > -180.0_degrees ) {
        return reverse ? -1 : -4;
        // edge case of being exactly on the button for the target.
        // just keep driving, the next path point will be picked up.
    } else if( ( angle == 180_degrees || angle == -180_degrees ) && vehpos == target ) {
        return 0;
    }
    return 0;
}

bool is_sm_tile_over_water( const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    const submap *sm = MAPBUFFER.lookup_submap( smp );
    if( sm == nullptr ) {
        debugmsg( "is_sm_tile_over_water(): couldn't find submap %s", smp.to_string() );
        return false;
    }

    if( p.x() < 0 || p.x() >= SEEX || p.y() < 0 || p.y() >= SEEY ) {
        debugmsg( "err %s", p.to_string() );
        return false;
    }

    return ( sm->get_ter( p ).obj().has_flag( ter_furn_flag::TFLAG_CURRENT ) ||
             sm->get_furn( p ).obj().has_flag( ter_furn_flag::TFLAG_CURRENT ) );
}

bool is_sm_tile_outside( const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    const submap *sm = MAPBUFFER.lookup_submap( smp );
    if( sm == nullptr ) {
        debugmsg( "is_sm_tile_outside(): couldn't find submap %s", smp.to_string() );
        return false;
    }

    if( p.x() < 0 || p.x() >= SEEX || p.y() < 0 || p.y() >= SEEY ) {
        debugmsg( "err %s", p.to_string() );
        return false;
    }

    return !( sm->get_ter( p ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
              sm->get_furn( p ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) );
}

ccb::sim::vehicles::VehicleTopologyGraph build_vehicle_topology_graph( const vehicle &veh )
{
    std::vector<ccb::sim::vehicles::PartNode> nodes;
    const int total_parts = veh.part_count();
    nodes.reserve( static_cast<size_t>( std::max( total_parts, 0 ) ) );
    for( int i = 0; i < total_parts; ++i ) {
        const vehicle_part &vp = veh.part( i );
        const vpart_info &vpi = vp.info();
        ccb::sim::vehicles::PartNode node;
        node.part_index = i;
        node.mount = ccb::sim::vehicles::MountCoord3{ vp.mount.x(), vp.mount.y(), vp.mount_level };
        node.structural = ( vpi.location == vpart_location_structure );
        node.removed = vp.removed;
        node.carried = vp.has_flag( vp_flag::carried_flag );
        node.protrusion = vpi.has_flag( "PROTRUSION" );
        node.fake = vp.is_fake;
        nodes.push_back( node );
    }
    ccb::sim::vehicles::VehicleTopologyGraph graph;
    graph.rebuild( std::move( nodes ) );
    return graph;
}

} // namespace ccb::internal::vehicle_split
