#include "domains/game/world_ops.h"

#include <limits>
#include <stdexcept>

#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::game
{

unsigned int get_seed( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_split::sim_world_ref( wr ).seed;
}

void set_seed( ccb::sim::WorldRuntime &wr, const unsigned int s )
{
    ccb::internal::game_split::sim_world_ref( wr ).seed = s;
}

dimension_id get_dimension_prefix( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_split::sim_world_ref( wr ).dimension_prefix;
}

void set_npcs_dirty( ccb::sim::WorldRuntime &wr )
{
    ccb::internal::game_split::sim_world_ref( wr ).npcs_dirty = true;
}

void set_critter_died( ccb::sim::WorldRuntime &wr )
{
    ccb::internal::game_split::sim_world_ref( wr ).critter_died = true;
}

character_id assign_npc_id( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.next_npc_id.get_value() == std::numeric_limits<int>::max() ) {
        throw std::overflow_error( "Character ID space exhausted" );
    }
    character_id ret = sw.next_npc_id;
    ++sw.next_npc_id;
    return ret;
}

void observe_npc_id( ccb::sim::WorldRuntime &wr, const character_id id )
{
    if( !id.is_valid() || id.get_value() == std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "Invalid persisted character ID" );
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !( id < sw.next_npc_id ) ) {
        sw.next_npc_id = character_id( id.get_value() + 1 );
    }
}

int assign_mission_id( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const int ret = sw.next_mission_id;
    sw.next_mission_id++;
    return ret;
}

std::int64_t assign_item_uid( ccb::sim::WorldRuntime &wr )
{
    return wr.assign_item_uid();
}

std::int64_t assign_monster_uid( ccb::sim::WorldRuntime &wr )
{
    return wr.assign_monster_uid();
}

void observe_monster_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    wr.observe_monster_uid( uid );
}

std::int64_t assign_vehicle_uid( ccb::sim::WorldRuntime &wr )
{
    return wr.assign_vehicle_uid();
}

void observe_vehicle_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    wr.observe_vehicle_uid( uid );
}

std::int64_t assign_construction_uid( ccb::sim::WorldRuntime &wr )
{
    return wr.assign_construction_uid();
}

void observe_construction_uid( ccb::sim::WorldRuntime &wr, const std::int64_t uid )
{
    wr.observe_construction_uid( uid );
}

bool overmap_only_auto_travel( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_split::sim_world_ref( wr ).overmap_nav.overmap_only_auto_travel;
}

bool overmap_distance_limit_line( const ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &omp )
{
    const ccb::sim::SimOvermapNavState &nav =
        ccb::internal::game_split::sim_world_ref( wr ).overmap_nav;
    return wr.overmaps()->distance_limit_line( nav.distance, nav.origin_pos, omp );
}

} // namespace ccb::domains::game
