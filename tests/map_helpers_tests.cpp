#include "map_helpers_tests.h"

#include <memory>
#include <vector>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/map/submap.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"

static const itype_id itype_blindfold( "blindfold" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const itype_id itype_wearable_light_on( "wearable_light_on" );

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );

monster &spawn_test_monster( const std::string &monster_type, const tripoint_bub_ms &start,
                             const bool death_drops )
{
    mtype_id type( monster_type );
    REQUIRE( !type.is_null() );
    REQUIRE( get_creature_tracker().creature_at( start ) == nullptr );
    monster mon( type );
    map &here = get_map();
    mon.bind_world( here.world() );
    CAPTURE( here.ter( start ) );
    CAPTURE( here.furn( start ) );
    CAPTURE( here.tr_at( start ) );
    CAPTURE( here.move_cost( start ) );
    REQUIRE( mon.will_move_to( &here, start ) );
    REQUIRE( mon.know_danger_at( &here, start ) );

    monster *const test_monster_ptr = g->place_critter_at( type, start );
    REQUIRE( test_monster_ptr );
    test_monster_ptr->death_drops = death_drops;
    return *test_monster_ptr;
}

// Build a map of size MAPSIZE_X x MAPSIZE_Y around tripoint::zero with a given
// terrain, and no furniture, traps, or items.
void build_test_map( const ter_id &terrain )
{
    map &here = get_map();
    for( const tripoint_bub_ms &p : here.points_in_rectangle( tripoint_bub_ms::zero,
            tripoint_bub_ms( MAPSIZE * SEEX, MAPSIZE * SEEY, 0 ) ) ) {
        here.furn_set( p, furn_id( "f_null" ) );
        here.ter_set( p, terrain );
        here.trap_set( p, trap_id( "tr_null" ) );
        here.i_clear( p );
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );
}

void build_water_test_map( const ter_id &surface, const ter_id &mid, const ter_id &bottom )
{
    constexpr int z_surface = 0;
    constexpr int z_bottom = -2;

    clear_map_with_vision( z_bottom - 1, z_surface + 1, /* with_vision = */ false );

    map &here = get_map();
    const tripoint_bub_ms p1( 0, 0, z_bottom - 1 );
    const tripoint_bub_ms p2( MAPSIZE * SEEX, MAPSIZE * SEEY, z_surface + 1 );
    for( const tripoint_bub_ms &p : here.points_in_rectangle( p1, p2 ) ) {

        if( p.z() == z_surface ) {
            here.ter_set( p, surface );
        } else if( p.z() < z_surface && p.z() > z_bottom ) {
            here.ter_set( p, mid );
        } else if( p.z() == z_bottom ) {
            here.ter_set( p, bottom );
        } else if( p.z() < z_bottom ) {
            here.ter_set( p, ter_t_rock );
        } else if( p.z() > z_surface ) {
            here.ter_set( p, ter_t_open_air );
        }
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );
}

void player_add_headlamp()
{
    item headlamp( itype_wearable_light_on );
    item battery( itype_medium_battery_cell );
    battery.ammo_set( battery.ammo_default(), -1 );
    headlamp.put_in( battery, pocket_type::MAGAZINE_WELL );
    Character &you = get_player_character();
    you.inventory_state().worn.wear_item( you, headlamp, false, true );
}

void player_wear_blindfold()
{
    item blindfold( itype_blindfold );
    Character &you = get_player_character();
    you.inventory_state().worn.wear_item( you, blindfold, false, true );
}

void set_time_to_day()
{
    time_point noon = calendar::turn - time_past_midnight( calendar::turn ) + 12_hours;
    if( noon < calendar::turn ) {
        noon = noon + 1_days;
    }
    set_time( noon );
}

// Set current time of day, and refresh map and caches for the new light level
void set_time( const time_point &time )
{
    calendar::turn = time;
    g->reset_light_level();
    Character &you = get_player_character();
    int z = you.posz();
    ccb::domains::character::recalc_sight_limits( you );
    map &here = get_map();
    here.invalidate_visibility_cache();
    here.update_visibility_cache( z );
    here.invalidate_map_cache( z );
    ccb::domains::maps::build_map_cache( here,  z );
}

bool map_meddler::has_altered_submaps( map &m )
{
    for( submap *sm : m.grid_view().raw_grid() ) {
        if( sm->player_adjusted_map ) {
            return true;
        }
    }
    return false;
}

submap *map_meddler::unsafe_get_submap_at( tripoint_bub_ms &p, point_sm_ms &l )
{
    return get_map().unsafe_get_submap_at( p, l );
}

submap *map_meddler::get_submap_at_grid( map &m, const tripoint_rel_sm &p )
{
    return m.get_submap_at_grid( p );
}

void map_meddler::spawn_monsters_submap_group( map &m, const tripoint_rel_sm &p,
        mongroup &group, bool ignore_sight )
{
    ccb::domains::maps::spawn_monsters_submap_group( m,  p, group, ignore_sight );
}

void map_meddler::set_abs_sub( map &m, const tripoint_abs_sm &p )
{
    m.set_abs_sub( p );
}
