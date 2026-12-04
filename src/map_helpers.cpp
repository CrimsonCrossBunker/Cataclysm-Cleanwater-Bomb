#include "map_helpers.h"

#include <bitset>
#include <memory>
#include <unordered_map>
#include <vector>

#include "avatar.h"
#include "character.h"
#include "clzones.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "domains/game/world_ops.h"
#include "field.h"
#include "game.h"
#include "mapbuffer.h"
#include "map.h"
#include "map_scale_constants.h"
#include "npc.h"
#include "overmapbuffer.h"
#include "point.h"
#include "sim/world/world_runtime.h"
#include "submap.h"
#include "type_id.h"
#include "weather.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );

static std::bitset<24 * 24> impassable_omt;
static std::bitset<24 * 24> passable_omt{ ~impassable_omt };

namespace
{

void clear_vehicles_impl( map &here )
{
    for( wrapped_vehicle &veh : here.get_vehicles() ) {
        here.destroy_vehicle( veh.v );
    }
}

void clear_radiation_impl( map &here )
{
    const int mapsize = here.getmapsize() * SEEX;
    for( int z = -1; z <= OVERMAP_HEIGHT; ++z ) {
        for( int x = 0; x < mapsize; ++x ) {
            for( int y = 0; y < mapsize; ++y ) {
                ccb::domains::maps::set_radiation( here, tripoint_bub_ms{ x, y, z }, 0 );
            }
        }
    }
}

void wipe_map_terrain_with_vision_impl( map &here, const bool with_vision )
{
    const int mapsize = here.getmapsize() * SEEX;
    for( int z = -1; z <= OVERMAP_HEIGHT; ++z ) {
        ter_id terrain = z == 0 ? ter_t_grass : z < 0 ? ter_t_rock : ter_t_open_air;
        for( int x = 0; x < mapsize; ++x ) {
            for( int y = 0; y < mapsize; ++y ) {
                here.set( tripoint_bub_ms{ x, y, z }, terrain, furn_str_id::NULL_ID() );
                if( with_vision ) {
                    ccb::domains::maps::partial_con_remove( here, { x, y, z } );
                } else {
                    ccb::domains::maps::partial_con_remove_no_vision_for_testing( here, { x, y, z } );
                }
            }
        }
    }
    clear_vehicles_impl( here );
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here, 0, true );
}

void clear_creatures_impl( ccb::sim::WorldRuntime &wr )
{
    if( wr.creatures() != nullptr ) {
        wr.creatures()->clear();
    }
}

void clear_npcs_impl( ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();
    // Reload to ensure that all active NPCs are in the overmap_buffer.
    ccb::domains::game::reload_npcs( wr );
    if( wr.creatures() != nullptr ) {
        for( npc &n : wr.creatures()->all_npcs() ) {
            n.die( &here, nullptr );
        }
    }
    ccb::domains::game::cleanup_dead( wr );
}

void clear_fields_impl( map &here, const int zlevel )
{
    const int mapsize = here.getmapsize() * SEEX;
    for( int x = 0; x < mapsize; ++x ) {
        for( int y = 0; y < mapsize; ++y ) {
            const tripoint_bub_ms p( x, y, zlevel );
            point_sm_ms offset;

            submap *sm = here.get_submap_at( p, offset );
            if( sm ) {
                sm->field_count = 0;
                sm->get_field( offset ).clear();
            }
        }
    }
}

void clear_items_impl( map &here, const int zlevel )
{
    const int mapsize = here.getmapsize() * SEEX;
    for( int x = 0; x < mapsize; ++x ) {
        for( int y = 0; y < mapsize; ++y ) {
            here.i_clear( tripoint_bub_ms{ x, y, zlevel } );
        }
    }
}

void clear_zones_impl( ccb::sim::WorldRuntime &wr )
{
    zone_manager &zm = *wr.zones();
    zm.clear();
}

void clear_basecamps_impl( ccb::sim::WorldRuntime &wr )
{
    wr.overmaps()->clear_camps( wr.u().pos_abs_omt().xy() );
}

void clear_map_with_vision_impl( ccb::sim::WorldRuntime &wr, const int zmin, const int zmax,
                                 const bool with_vision )
{
    map &here = wr.current_map();
    if( const tripoint_abs_sm &abs_sub = here.get_abs_sub(); abs_sub.z() != 0 ) {
        // Reset z level to 0
        here.load( tripoint_abs_sm( abs_sub.xy(), 0 ), false );
    }
    // Clearing all z-levels is rather slow, so just clear the ones I know the
    // tests use for now.
    for( int z = zmin; z <= zmax; ++z ) {
        clear_fields_impl( here, z );
    }
    clear_zones_impl( wr );
    clear_reservations();
    clear_npcs_impl( wr );
    wipe_map_terrain_with_vision_impl( here, with_vision );
    clear_creatures_impl( wr );
    ccb::domains::maps::clear_traps( here );
    for( int z = zmin; z <= zmax; ++z ) {
        clear_items_impl( here, z );
    }
    ccb::domains::maps::process_items( here );
    clear_basecamps_impl( wr );
    ( *wr.weather() ).snow_depth_map.clear();
    // Set a chunk of overmap passability cache to all passable.
    const tripoint_abs_sm &abs_sub = here.get_abs_sub();
    const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_sub );
    overmapbuffer &omb = *wr.overmaps();
    omb.clear_mongroups();
    for( int y = -4; y < 10; ++y ) {
        for( int x = -4; x < 10; ++x ) {
            tripoint_abs_omt this_omt{ abs_omt.x() + x, abs_omt.y() + y, 0 };
            omb.set_passable( this_omt, passable_omt );
        }
    }
}

void clear_map_and_put_player_underground_impl( ccb::sim::WorldRuntime &wr )
{
    map &here = wr.current_map();
    clear_map_with_vision_impl( wr, -2, 0, false );
    // Make sure the player doesn't block the path of the monster being tested.
    wr.player().setpos( here, tripoint_bub_ms{ 0, 0, -2 } );
}

void clear_overmaps_impl( ccb::sim::WorldRuntime &wr )
{
    // Just drop all generated overmaps.
    wr.overmaps()->clear();
    // Also all generated submaps.
    wr.submaps()->clear();
    // Just make a new map.
    wr.current_map() = map();
    ccb::domains::game::place_player_overmap( wr, tripoint_abs_omt() );
}

} // namespace

// Remove all vehicles from the map
void clear_vehicles( map *target )
{
    if( target != nullptr ) {
        clear_vehicles_impl( *target );
        return;
    }
    // STEP3-LEGACY-WRAPPER
    clear_vehicles_impl( g->runtime().current_map() );
}

// STEP3-LEGACY-WRAPPER
void clear_radiation()
{
    clear_radiation_impl( g->runtime().current_map() );
}

void wipe_map_terrain( map *target )
{
    wipe_map_terrain_with_vision( target, true );
}

void wipe_map_terrain_with_vision( map *target, bool with_vision )
{
    if( target != nullptr ) {
        wipe_map_terrain_with_vision_impl( *target, with_vision );
        return;
    }
    // STEP3-LEGACY-WRAPPER
    wipe_map_terrain_with_vision_impl( g->runtime().current_map(), with_vision );
}

// STEP3-LEGACY-WRAPPER
void clear_creatures()
{
    // Remove any interfering monsters.
    clear_creatures_impl( g->runtime() );
}

// STEP3-LEGACY-WRAPPER
void clear_npcs()
{
    clear_npcs_impl( g->runtime() );
}

// STEP3-LEGACY-WRAPPER
void clear_fields( const int zlevel )
{
    clear_fields_impl( g->runtime().current_map(), zlevel );
}

void clear_reservations()
{
    // Records outlive the items they claim, and tests never advance calendar::turn, so
    // nothing would expire between them.
    get_craft_reservations().clear();
}

// STEP3-LEGACY-WRAPPER
void clear_items( const int zlevel )
{
    clear_items_impl( g->runtime().current_map(), zlevel );
}

// STEP3-LEGACY-WRAPPER
void clear_zones()
{
    clear_zones_impl( g->runtime() );
}

// STEP3-LEGACY-WRAPPER
void clear_basecamps()
{
    clear_basecamps_impl( g->runtime() );
}

void clear_map( int zmin, int zmax )
{
    clear_map_with_vision( zmin, zmax, true );
}

void clear_map_without_vision( int zmin, int zmax )
{
    clear_map_with_vision( zmin, zmax, false );
}

// STEP3-LEGACY-WRAPPER
void clear_map_with_vision( int zmin, int zmax, bool with_vision )
{
    clear_map_with_vision_impl( g->runtime(), zmin, zmax, with_vision );
}

// STEP3-LEGACY-WRAPPER
void clear_map_and_put_player_underground()
{
    clear_map_and_put_player_underground_impl( g->runtime() );
}

// STEP3-LEGACY-WRAPPER
void clear_overmaps()
{
    clear_overmaps_impl( g->runtime() );
}
