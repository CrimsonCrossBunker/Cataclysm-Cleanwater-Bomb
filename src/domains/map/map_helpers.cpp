#include "map_internal.h"
#include "mp_gamestate.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

static const trap_str_id tr_unfinished_construction( "tr_unfinished_construction" );

namespace ccb::internal::map_split
{

void add_vehicle_to_list( level_cache &ch, vehicle *veh )
{
    ch.vehicle_list.insert( veh );
    if( !veh->loot_zones.empty() ) {
        ch.zone_vehicles.insert( veh );
    }
}

void update_tile_index( std::vector<tripoint_bub_ms> &locations,
                        const tripoint_bub_ms &p, bool present )
{
    if( !present ) {
        locations.erase( std::remove( locations.begin(), locations.end(), p ), locations.end() );
    } else if( std::find( locations.begin(), locations.end(), p ) == locations.end() ) {
        locations.push_back( p );
    }
}

bool is_replica_window( const map &terrain )
{
    return cata_mp::is_client_mode() && &terrain == &reality_bubble();
}

// Sim-side replicas of the per-tile memorise side effects that used to live in
// cata_tiles::draw_* under memorize_only=true.  Each writes player map memory
// for one category; orientation comes from the map:: helpers extracted in
// Stage 1.  The render-only override paths are intentionally omitted: the
// memorise pass always ran after all tile overrides were voided, so the
// override branches were dead there.

void memorize_terrain_at( map &here, avatar &you, const tripoint_bub_ms &p,
                          const std::array<bool, 5> &invisible )
{
    const ter_id &t = here.ter( p );
    if( !t || invisible[0] ) {
        return;
    }
    const std::bitset<NUM_TERCONN> &connect_group = t.obj().connect_to_groups;
    // Connecting terrain must still learn newly visible neighbours.  Other
    // clean terrain cannot write memory, so its orientation work is unused.
    if( connect_group.none() && !ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) ) {
        return;
    }
    const std::string &tname = t.id().str();
    int subtile = 0;
    int rotation = 0;
    const std::bitset<NUM_TERCONN> &rotate_group = t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_connect_values( p, subtile, rotation, connect_group, rotate_group, {} );
        // re-memorize previously seen terrain in case new connections have been seen
        ccb::domains::maps::memory_cache_ter_set_dirty( here,  p, true );
    } else {
        ccb::domains::maps::get_terrain_orientation( p, rotation, subtile, {}, invisible, rotate_group );
    }
    if( ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) ) {
        you.memorize_terrain( here.get_abs( p ), tname, subtile, rotation );
    }
}

void memorize_furniture_at( map &here, avatar &you, const tripoint_bub_ms &p,
                            const std::array<bool, 5> &invisible )
{
    const furn_id &f = here.furn( p );
    if( !f || invisible[0] ) {
        return;
    }
    const std::array<int, 4> neighborhood = {
        static_cast<int>( here.furn( p + point::south ) ),
        static_cast<int>( here.furn( p + point::east ) ),
        static_cast<int>( here.furn( p + point::west ) ),
        static_cast<int>( here.furn( p + point::north ) )
    };
    int subtile = 0;
    int rotation = 0;
    const std::bitset<NUM_TERCONN> &connect_group = f.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = f.obj().rotate_to_groups;
    if( connect_group.any() ) {
        ccb::domains::maps::get_furn_connect_values( p, subtile, rotation, connect_group, rotate_group, {} );
    } else {
        ccb::domains::maps::get_tile_values_with_ter( p, f.to_i(), neighborhood, subtile, rotation, rotate_group );
    }
    const std::string &fname = f.id().str();
    if( !( you.get_grab_type() == object_type::FURNITURE && p == you.pos_bub() + you.body_state().grab_point )
        && ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        you.memorize_decoration( here.get_abs( p ), fname, subtile, rotation );
    }
}

void memorize_trap_at( map &here, avatar &you, const tripoint_bub_ms &p,
                       const std::array<bool, 5> &invisible )
{
    const trap &tr = here.tr_at( p );
    if( tr.is_null() || invisible[0] || !tr.can_see( p, you ) ) {
        return;
    }
    const std::array<int, 4> neighborhood = {
        static_cast<int>( here.tr_at( p + point::south ).loadid ),
        static_cast<int>( here.tr_at( p + point::east ).loadid ),
        static_cast<int>( here.tr_at( p + point::west ).loadid ),
        static_cast<int>( here.tr_at( p + point::north ).loadid )
    };
    int subtile = 0;
    int rotation = 0;
    ccb::domains::maps::get_tile_values( tr.loadid.to_i(), neighborhood, subtile, rotation, 0 );
    if( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        you.memorize_decoration( here.get_abs( p ), tr.loadid.id().str(), subtile, rotation );
    }
}

void memorize_part_con_at( map &here, avatar &you, const tripoint_bub_ms &p,
                           const std::array<bool, 5> &invisible )
{
    if( ccb::domains::maps::partial_con_at( here,  p ) != nullptr && !invisible[0] ) {
        if( ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
            you.memorize_decoration( here.get_abs( p ), tr_unfinished_construction.str(), 0, 0 );
        }
    }
}

void memorize_vpart_at( map &here, avatar &you, const tripoint_bub_ms &p,
                        const std::array<bool, 5> &invisible )
{
    const optional_vpart_position ovp = here.veh_at( p );
    if( !ovp || invisible[0] ) {
        return;
    }
    const vehicle &veh = ovp->vehicle();
    const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile( veh,  ovp->mount_pos3() );
    if( vd.id.is_null() ) {
        return;
    }
    const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
    const int rotation = angle_to_dir4( veh.face.dir() - 270_degrees );
    if( !veh.forward_velocity() && !veh.player_in_control( here, you )
        && !( you.get_grab_type() == object_type::VEHICLE
              && veh.get_points().count( ( you.pos_abs() + you.body_state().grab_point ) ) )
        && ccb::domains::maps::memory_cache_dec_is_dirty( here,  p ) ) {
        you.memorize_decoration( here.get_abs( p ), vd.get_tileset_id(), subtile, rotation );
    }
}

} // namespace ccb::internal::map_split

