#include "character_action_guard.h"
#include "map.h"
#include "vision_preparation.h"

#define MP_ENABLED
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <ostream>
#include <queue>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "active_item_cache.h"
#include "ammo_effect.h"
#include "avatar.h"
#include "basecamp.h"
#include "bodypart.h"
#include "bresenham.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_type_traits.h"
#include "cata_utility.h"
#include "character.h"
#include "character_id.h"
#include "climate_seasons.h"
#include "clzones.h"
#include "colony.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "cursesdef.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "do_turn.h"
#include "drawing_primitives.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "farming.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "finite_water.h"
#include "fragment_cloud.h"
#include "fungal_effects.h"
#include "game.h"
#include "game_constants.h"
#include "harvest.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "input.h"
#include "item.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_location.h"
#include "item_source.h"
#include "item_stack.h"
#include "item_transformation.h"
#include "item_uid.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "level_cache.h"
#include "lightmap.h"
#include "line.h"
#include "lru_cache.h"
#include "magic_ter_furn_transform.h"
#include "map_accessories.h"
#include "map_iterator.h"
#include "map_viewpoint.h"
#include "map_visibility.h"
#include "map_memory.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "map_simulation_regions.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "north_america_elevation.h"
#include "mapgen_primitives.h"
#include "maptile_fwd.h"
#include "mdarray.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif
#include "math_defines.h"
#include "mission.h"
#include "memory_fast.h"
#include "messages.h"
#include "mondeath.h"
#include "mongroup.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "north_america_soil.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_map_data_cache.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "plant_climate.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "power_network.h"
#include "profiling.h"
#include "projectile.h"
#include "ranged.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "shadowcasting.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "tileray.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vehicle_uid.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weighted_list.h"

#if defined(TILES)
    #include "sdltiles.h"
#endif

class weather_generator;

static const ammo_effect_str_id ammo_effect_IGNITE( "IGNITE" );
static const ammo_effect_str_id ammo_effect_INCENDIARY( "INCENDIARY" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );

static const ammotype ammo_battery( "battery" );

static const bionic_id bio_shock_absorber( "bio_shock_absorber" );

static const damage_type_id damage_bash( "bash" );

static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const efftype_id effect_gliding( "gliding" );
static const efftype_id effect_haslight( "haslight" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_slow_descent( "slow_descent" );
static const efftype_id effect_strengthened_gravity( "strengthened_gravity" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_weakened_gravity( "weakened_gravity" );

static const field_type_str_id field_fd_clairvoyant( "fd_clairvoyant" );

static const flag_id json_flag_AVATAR_ONLY( "AVATAR_ONLY" );
static const flag_id json_flag_DIGGABLE( "DIGGABLE" );
static const flag_id json_flag_EASY_DECONSTRUCT( "EASY_DECONSTRUCT" );
static const flag_id json_flag_FLAT( "FLAT" );
static const flag_id json_flag_JETPACK( "JETPACK" );
static const flag_id json_flag_LEVITATION( "LEVITATION" );
static const flag_id json_flag_PHASE_BACK( "PHASE_BACK" );
static const flag_id json_flag_PLOWABLE( "PLOWABLE" );
static const flag_id json_flag_PROXIMITY( "PROXIMITY" );
static const flag_id json_flag_UNDODGEABLE( "UNDODGEABLE" );

static const furn_str_id furn_f_clear( "f_clear" );
static const furn_str_id furn_f_rope_up( "f_rope_up" );
static const furn_str_id furn_f_rubble( "f_rubble" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );
static const furn_str_id furn_f_wreckage( "f_wreckage" );

static const item_group_id Item_spawn_data_EMPTY_GROUP( "EMPTY_GROUP" );
static const item_group_id Item_spawn_data_default_zombie_clothes( "default_zombie_clothes" );
static const item_group_id Item_spawn_data_default_zombie_items( "default_zombie_items" );

static const itype_id itype_HEW_printout_data_amigara( "HEW_printout_data_amigara" );
static const itype_id
itype_HEW_printout_data_barricaded_church( "HEW_printout_data_barricaded_church" );
static const itype_id itype_HEW_printout_data_cabin_reverb( "HEW_printout_data_cabin_reverb" );
static const itype_id
itype_HEW_printout_data_cabin_reverb_dimension( "HEW_printout_data_cabin_reverb_dimension" );
static const itype_id itype_HEW_printout_data_exodii( "HEW_printout_data_exodii" );
static const itype_id itype_HEW_printout_data_highlands( "HEW_printout_data_highlands" );
static const itype_id
itype_HEW_printout_data_inner_cabins_home_cabin( "HEW_printout_data_inner_cabins_home_cabin" );
static const itype_id
itype_HEW_printout_data_inner_cabins_open_field( "HEW_printout_data_inner_cabins_open_field" );
static const itype_id
itype_HEW_printout_data_inner_cabins_warped_cabin( "HEW_printout_data_inner_cabins_warped_cabin" );
static const itype_id itype_HEW_printout_data_labyrinth( "HEW_printout_data_labyrinth" );
static const itype_id itype_HEW_printout_data_lixa( "HEW_printout_data_lixa" );
static const itype_id itype_HEW_printout_data_monster_corpse( "HEW_printout_data_monster_corpse" );
static const itype_id itype_HEW_printout_data_morgantown( "HEW_printout_data_morgantown" );
static const itype_id itype_HEW_printout_data_physics_lab( "HEW_printout_data_physics_lab" );
static const itype_id itype_HEW_printout_data_portal( "HEW_printout_data_portal" );
static const itype_id itype_HEW_printout_data_portal_storm( "HEW_printout_data_portal_storm" );
static const itype_id
itype_HEW_printout_data_portal_storm_dungeon( "HEW_printout_data_portal_storm_dungeon" );
static const itype_id itype_HEW_printout_data_radiosphere( "HEW_printout_data_radiosphere" );
static const itype_id itype_HEW_printout_data_spiral_mine( "HEW_printout_data_spiral_mine" );
static const itype_id itype_HEW_printout_data_strange_temple( "HEW_printout_data_strange_temple" );
static const itype_id
itype_HEW_printout_data_string_dimension( "HEW_printout_data_string_dimension" );
static const itype_id itype_HEW_printout_data_vitrified( "HEW_printout_data_vitrified" );
static const itype_id
itype_HEW_printout_data_void_spider_lair( "HEW_printout_data_void_spider_lair" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_car_key_fob( "car_key_fob" );
static const itype_id itype_maple_sap( "maple_sap" );
static const itype_id itype_mws_monster_corpse_weather_data( "mws_monster_corpse_weather_data" );
static const itype_id itype_mws_portal_storm_weather_data( "mws_portal_storm_weather_data" );
static const itype_id itype_mws_weather_data( "mws_weather_data" );
static const itype_id itype_mws_weather_data_incomplete( "mws_weather_data_incomplete" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_pipe( "pipe" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_salt_water( "salt_water" );
static const itype_id itype_scrap( "scrap" );
static const itype_id itype_splinter( "splinter" );
static const itype_id itype_steel_chunk( "steel_chunk" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_wire( "wire" );


static const json_character_flag json_flag_ONE_STORY_FALL( "ONE_STORY_FALL" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );

static const material_id material_glass( "glass" );
static const material_id material_mushroom( "mushroom" );

static const mtype_id mon_zombie( "mon_zombie" );

static const species_id species_FERAL( "FERAL" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static const ter_str_id ter_t_bars( "t_bars" );
static const ter_str_id ter_t_card_industrial( "t_card_industrial" );
static const ter_str_id ter_t_card_military( "t_card_military" );
static const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
static const ter_str_id ter_t_card_science( "t_card_science" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
static const ter_str_id ter_t_door_b( "t_door_b" );
static const ter_str_id ter_t_door_bar_c( "t_door_bar_c" );
static const ter_str_id ter_t_door_bar_locked( "t_door_bar_locked" );
static const ter_str_id ter_t_door_bar_o( "t_door_bar_o" );
static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_frame( "t_door_frame" );
static const ter_str_id ter_t_door_locked( "t_door_locked" );
static const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );
static const ter_str_id ter_t_door_locked_peep( "t_door_locked_peep" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_floor_wax( "t_floor_wax" );
static const ter_str_id ter_t_gas_pump( "t_gas_pump" );
static const ter_str_id ter_t_gas_pump_smashed( "t_gas_pump_smashed" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_reb_cage( "t_reb_cage" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_rootcellar( "t_rootcellar" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_tree_birch( "t_tree_birch" );
static const ter_str_id ter_t_tree_birch_harvested( "t_tree_birch_harvested" );
static const ter_str_id ter_t_tree_dead( "t_tree_dead" );
static const ter_str_id ter_t_tree_deadpine( "t_tree_deadpine" );
static const ter_str_id ter_t_tree_hickory( "t_tree_hickory" );
static const ter_str_id ter_t_tree_hickory_dead( "t_tree_hickory_dead" );
static const ter_str_id ter_t_tree_hickory_harvested( "t_tree_hickory_harvested" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );
static const ter_str_id ter_t_tree_pine( "t_tree_pine" );
static const ter_str_id ter_t_tree_willow( "t_tree_willow" );
static const ter_str_id ter_t_tree_willow_harvested( "t_tree_willow_harvested" );
static const ter_str_id ter_t_tree_young( "t_tree_young" );
static const ter_str_id ter_t_trunk( "t_trunk" );
static const ter_str_id ter_t_vat( "t_vat" );
static const ter_str_id ter_t_wall_glass( "t_wall_glass" );
static const ter_str_id ter_t_wall_glass_alarm( "t_wall_glass_alarm" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );
static const ter_str_id ter_t_wax( "t_wax" );
static const ter_str_id ter_t_window( "t_window" );
static const ter_str_id ter_t_window_alarm( "t_window_alarm" );
static const ter_str_id ter_t_window_empty( "t_window_empty" );
static const ter_str_id ter_t_window_no_curtains( "t_window_no_curtains" );

static const trap_str_id tr_portal( "tr_portal" );
static const trap_str_id tr_unfinished_construction( "tr_unfinished_construction" );

static void erase_cached_vehicle_ladders( std::map<tripoint_bub_ms, std::pair<vehicle *, int> >
        &cache,
        const vehicle *veh )
{
    erase_if( cache, [veh]( const std::pair<const tripoint_bub_ms, std::pair<vehicle *, int>> &entry ) {
        return entry.second.first == veh;
    } );
}

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

static cata::colony<item> nulitems;          // Returned when &i_at() is asked for an OOB value
static field              nulfield;          // Returned when &field_at() is asked for an OOB value
static level_cache        nullcache;         // Dummy cache for z-levels outside bounds

namespace
{

void for_each_item_at( map &here, const tripoint_bub_ms &p, const Character *ch,
                       bool filter_vehicle_ownership, bool skip_ground_liquids,
                       const std::function<void( const item & )> &fn )
{
    if( here.has_items( p ) && here.accessible_items( p ) ) {
        for( const item &it : here.i_at( p ) ) {
            if( ch && !it.is_owned_by( *ch, true ) ) {
                continue;
            }
            if( !skip_ground_liquids || !it.made_of( phase_id::LIQUID ) ) {
                fn( it );
            }
        }
    }
    if( const optional_vpart_position vpos = here.veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( here, p, ch ) ) {
        for( const vpart_reference &vp : vpos.cargo_parts( true, false ) ) {
            for( const item &it : vp.items() ) {
                if( filter_vehicle_ownership && ch && !it.is_owned_by( *ch, true ) ) {
                    continue;
                }
                fn( it );
            }
        }
    }
}

} // namespace

// Map stack methods.
map_stack::iterator map_stack::erase( map_stack::const_iterator it )
{
    return myorigin->i_rem( location, it );
}

void map_stack::insert( map &, const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}

void map_stack::insert( const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}

units::volume map_stack::max_volume() const
{
    if( !myorigin->inbounds( location ) ) {
        return 0_ml;
    } else if( myorigin->has_furn( location ) ) {
        return myorigin->furn( location ).obj().max_volume;
    }
    return myorigin->ter( location ).obj().max_volume;
}

// Map class methods.

map::map( int mapsize, bool zlev ) : my_MAPSIZE( mapsize ), my_HALF_MAPSIZE( mapsize / 2 ),
    zlevels( zlev )
{

    if( zlevels ) {
        grid.resize( static_cast<size_t>( my_MAPSIZE ) * my_MAPSIZE * OVERMAP_LAYERS, nullptr );
    } else {
        grid.resize( static_cast<size_t>( my_MAPSIZE ) * my_MAPSIZE, nullptr );
    }

    for( auto &ptr : pathfinding_caches ) {
        ptr = std::make_unique<pathfinding_cache>();
    }

    dbg( D_INFO ) << "map::map(): my_MAPSIZE: " << my_MAPSIZE << " z-levels enabled:" << zlevels;
    traplocs.resize( trap::count() );
}

map::~map()
{
    context_lifetime_.reset();
    if( ( _main_requires_cleanup && !_main_cleanup_override ) ||
        ( _main_cleanup_override && *_main_cleanup_override ) ) {
        map &bubble_map = reality_bubble();

        bubble_map.reset_vehicles_sm_pos();
        bubble_map.rebuild_vehicle_level_caches();
        g->load_npcs();
    }
}
// NOLINTNEXTLINE(performance-noexcept-move-constructor)
map &map::operator=( map && ) = default;

static submap null_submap;

std::list<std::unique_ptr<level_cache>> map::free_cache_pool;

std::unique_ptr<level_cache, map::level_cache_free> map::alloc_cache()
{
    std::unique_ptr<level_cache, level_cache_free> cache;
    if( !free_cache_pool.empty() ) {
        cache.reset( free_cache_pool.front().release() );
        free_cache_pool.pop_front();
        cache->clear();
    } else {
        cache.reset( new level_cache{} );
    }
    return cache;
}

void map::set_transparency_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        get_cache( zlev ).transparency_cache_dirty.set();
        set_lightmap_cache_dirty_below( zlev );
    }
}

void map::set_transparency_cache_dirty( const tripoint_bub_ms &p, bool field )
{
    if( inbounds( p ) ) {
        const tripoint_bub_sm smp = coords::project_to<coords::sm>( p );
        get_cache( smp.z() ).transparency_cache_dirty.set( smp.x() * MAPSIZE + smp.y() );
        set_lightmap_cache_dirty_below( smp.z() );
        if( !field ) {
            get_creature_tracker().invalidate_reachability_cache();
        }
    }
}

void map::set_seen_cache_dirty( const tripoint_bub_ms &change_location )
{
    if( inbounds( change_location ) ) {
        level_cache &cache = get_cache( change_location.z() );
        if( cache.seen_cache_dirty ) {
            return;
        }
        if( cache.seen_cache[change_location.x()][change_location.y()] != 0.0 ||
            cache.camera_cache[change_location.x()][change_location.y()] != 0.0 ) {
            cache.seen_cache_dirty = true;
        }
    }
}

void map::set_seen_cache_dirty( const int zlevel )
{
    if( inbounds_z( zlevel ) ) {
        level_cache &cache = get_cache( zlevel );
        cache.seen_cache_dirty = true;
    }
}

void map::set_draw_points_cache_dirty()
{
    // Saturation keeps all observers dirty instead of wrapping to a version
    // they may have already acknowledged.
    if( draw_cache_revision_ != std::numeric_limits<uint64_t>::max() ) {
        ++draw_cache_revision_;
    }
}

void map::set_outside_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        get_cache( zlev ).outside_cache_dirty = true;
        set_lightmap_cache_dirty_below( zlev );
    }
}

void map::set_floor_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        get_cache( zlev ).floor_cache_dirty = true;
        set_lightmap_cache_dirty_below( zlev );
    }
}

void map::set_lightmap_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        get_cache( zlev ).lightmap_dirty = true;
    }
}

void map::set_lightmap_cache_dirty_below( const int zlev )
{
    for( int z = zlev; z >= min_z(); z-- ) {
        if( inbounds_z( z ) ) {
            get_cache( z ).lightmap_dirty = true;
        }
    }
}

bool map::memory_cache_dec_is_dirty( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "memory_cache_dec_is_dirty called on out of bounds position" );
        return true;
    }
    return !get_cache( p.z() ).map_memory_cache_dec[p.x() + p.y() * MAPSIZE_Y];
}

void map::memory_cache_dec_set_dirty( const tripoint_bub_ms &p, bool value ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "memory_cache_dec_set_dirty called on out of bounds position" );
        return;
    }
    get_cache( p.z() ).map_memory_cache_dec[p.x() + p.y() * MAPSIZE_Y] = !value;
}

bool map::memory_cache_ter_is_dirty( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "memory_cache_ter_is_dirty called on out of bounds position" );
        return true;
    }
    return !get_cache( p.z() ).map_memory_cache_ter[p.x() + p.y() * MAPSIZE_Y];
}

void map::memory_cache_ter_set_dirty( const tripoint_bub_ms &p, bool value ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "memory_cache_ter_set_dirty called on out of bounds position" );
        return;
    }
    get_cache( p.z() ).map_memory_cache_ter[p.x() + p.y() * MAPSIZE_Y] = !value;
}

void map::memory_clear_vehicle_points( const vehicle &veh ) const
{
    avatar &player_character = get_avatar();
    for( const tripoint_abs_ms &p : veh.get_points() ) {
        if( !inbounds( p ) ) {
            continue;
        }
        memory_cache_dec_set_dirty( get_bub( p ), true );
        player_character.memorize_clear_decoration( p, "vp_" );
    }
}

namespace
{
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
    if( connect_group.none() && !here.memory_cache_ter_is_dirty( p ) ) {
        return;
    }
    const std::string &tname = t.id().str();
    int subtile = 0;
    int rotation = 0;
    const std::bitset<NUM_TERCONN> &rotate_group = t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        map::get_connect_values( p, subtile, rotation, connect_group, rotate_group, {} );
        // re-memorize previously seen terrain in case new connections have been seen
        here.memory_cache_ter_set_dirty( p, true );
    } else {
        map::get_terrain_orientation( p, rotation, subtile, {}, invisible, rotate_group );
    }
    if( here.memory_cache_ter_is_dirty( p ) ) {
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
        map::get_furn_connect_values( p, subtile, rotation, connect_group, rotate_group, {} );
    } else {
        map::get_tile_values_with_ter( p, f.to_i(), neighborhood, subtile, rotation, rotate_group );
    }
    const std::string &fname = f.id().str();
    if( !( you.get_grab_type() == object_type::FURNITURE && p == you.pos_bub() + you.grab_point )
        && here.memory_cache_dec_is_dirty( p ) ) {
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
    map::get_tile_values( tr.loadid.to_i(), neighborhood, subtile, rotation, 0 );
    if( here.memory_cache_dec_is_dirty( p ) ) {
        you.memorize_decoration( here.get_abs( p ), tr.loadid.id().str(), subtile, rotation );
    }
}

void memorize_part_con_at( map &here, avatar &you, const tripoint_bub_ms &p,
                           const std::array<bool, 5> &invisible )
{
    if( here.partial_con_at( p ) != nullptr && !invisible[0] ) {
        if( here.memory_cache_dec_is_dirty( p ) ) {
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
    const vpart_display vd = veh.is_subtile()
                             ? veh.get_display_of_world_tile( veh.part( ovp->part_index() ).precalc[0] )
                             : veh.get_display_of_tile( ovp->mount_pos3() );
    if( vd.id.is_null() ) {
        return;
    }
    const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
    const int rotation = angle_to_dir4( veh.face.dir() - 270_degrees );
    if( !veh.forward_velocity() && !veh.player_in_control( here, you )
        && !( you.get_grab_type() == object_type::VEHICLE
              && veh.get_points().count( ( you.pos_abs() + you.grab_point ) ) )
        && here.memory_cache_dec_is_dirty( p ) ) {
        const std::vector<vehicle_part_sprite> parts = veh.is_subtile() ?
                veh.get_subtile_sprites( veh.part( ovp->part_index() ).precalc[0], !veh.is_passenger( you ) ) :
                std::vector<vehicle_part_sprite> {};
        you.memorize_decoration( here.get_abs( p ), vd.get_tileset_id(), subtile, rotation, parts );
    }
}
} // namespace

void map::update_map_memory( avatar &you )
{
    CATA_PROFILE_SCOPE();
    map &here = *this;
    const int z = you.posz();
    const bool cross_level_memory = is_draw_tiles_mode() &&
                                    get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && here.supports_zlevels();

    // Map memory must use visibility from the avatar's current position.  The
    // final step of ordinary movement and activity-driven vehicle movement can
    // both happen without an intervening render, leaving this cache at the
    // previous position.  Refresh it here so simulation-side memory never
    // depends on whether a frame happened to be drawn.
    here.build_map_cache( z );
    // Sight/light rebuilds notify visibility; the query also checks perception changes.
    here.update_visibility_cache( z );
    // Refreshed memory must reach presentation even when visibility is reused.
    here.set_draw_points_cache_dirty();

    const visibility_variables &cache = here.get_visibility_variables_cache();
    const tripoint_bub_ms you_pos = you.pos_bub( here );
    // Limit the update area to the maximum view range, matching the render-path
    // memorise loop: a (MAPSIZE-1)*SEE square anchored on the player's submap.
    const point min_visible( you_pos.x() % SEEX, you_pos.y() % SEEY );
    const point max_visible( ( you_pos.x() % SEEX ) + ( MAPSIZE - 1 ) * SEEX,
                             ( you_pos.y() % SEEY ) + ( MAPSIZE - 1 ) * SEEY );
    // update_visibility_cache refreshes the requested level and the observer's
    // downward range. Lower stale caches must never become new memories.
    const int lowest_vis_z = cross_level_memory ?
                             std::max( std::min( z, here.observer_position( you ).z() -
                                       here.observer_z_range( you ) ), here.min_z() ) : z;
    const int highest_mem_z = cross_level_memory ? here.max_z() : z;

    // Ensure the player's map-memory cache covers the window this pass is about
    // to memorize. The render paths (map::draw for curses, cata_tiles for tiles)
    // prepare this region before memorizing, but Stage 1 moved the memorize into
    // this sim pass without bringing the prepare along. Without it, set_tile_*
    // silently no-ops for any tile whose memory submap is not yet allocated
    // (region edge / freshly entered area), and the dirty flag is still cleared
    // afterwards — so non-connecting terrain such as grass, which is memorized
    // exactly once and never re-dirtied, is lost permanently and renders black.
    // Anchoring at the loaded Z origin covers every level rendered by 3D.
    // Other modes retain their existing single-level preparation window.
    const int memory_region_z = cross_level_memory ? here.z_origin() : z;
    you.prepare_map_memory_region(
        here.get_abs( tripoint_bub_ms( min_visible.x, min_visible.y, memory_region_z ) ),
        here.get_abs( tripoint_bub_ms( max_visible.x, max_visible.y, memory_region_z ) ) );

    const auto any_visibility = []( const auto & values ) {
        for( int x = 0; x < MAPSIZE_X; ++x ) {
            for( int y = 0; y < MAPSIZE_Y; ++y ) {
                if( values[x][y] > 0.0f ) {
                    return true;
                }
            }
        }
        return false;
    };

    // Memorize everything the character can currently see, even if it was not
    // displayed this frame. Experimental 3D also records the other visible
    // levels; its renderer remains a pure reader of this simulation-side pass.
    for( int mem_z = lowest_vis_z; mem_z <= highest_mem_z; mem_z++ ) {
        const level_cache &ch = here.access_cache( mem_z );
        // A level with no direct or camera sight coverage cannot contain a new
        // visible memory. Clairvoyance remains a per-tile decision below.
        if( cross_level_memory && mem_z != z && cache.u_clairvoyance <= 0 &&
            !cache.clairvoyance_field && !any_visibility( ch.seen_cache ) &&
            !any_visibility( ch.camera_cache ) ) {
            continue;
        }
        const auto lighting_at = [&]( const tripoint_bub_ms & p ) -> lit_level {
            if( mem_z <= z )
            {
                return ch.visibility_cache[p.x()][p.y()];
            }
            // Upper levels have no freshly rebuilt visibility_cache. Match the
            // 3D renderer: cheap sight rejection, then apparent light on demand.
            if( ch.seen_cache[p.x()][p.y()] <= 0.0f &&
                ch.camera_cache[p.x()][p.y()] <= 0.0f &&
                cache.u_clairvoyance <= 0 && !cache.clairvoyance_field )
            {
                return lit_level::BLANK;
            }
            return here.apparent_light_at( p, cache );
        };
        // Mirrors cata_tiles::apply_visible: a neighbour is "invisible" for
        // orientation purposes if it falls outside the view window or fails the
        // visibility test (anything other than a CLEAR view).
        const auto neighbour_invisible = [&]( const tripoint_bub_ms & np ) -> bool {
            return np.y() < min_visible.y || np.y() > max_visible.y ||
            np.x() < min_visible.x || np.x() > max_visible.x ||
            here.get_visibility( lighting_at( np ), cache ) != visibility_type::CLEAR;
        };
        const auto memorize_visible_tile = [&]( const tripoint_bub_ms & p ) {
            const lit_level lighting = lighting_at( p );
            // Skip tiles that would have vision effects applied (i.e. not a
            // CLEAR view); those are never memorized.
            if( here.get_visibility( lighting, cache ) != visibility_type::CLEAR ) {
                return;
            }
            std::array<bool, 5> invisible;
            invisible[0] = false;
            for( int i = 0; i < 4; i++ ) {
                invisible[1 + i] = neighbour_invisible( p + neighborhood[i] );
            }
            // ASCII drawing may have already consumed the terrain dirty flag.
            // Decoration refresh clears the composite glyph, so refresh both
            // kinds of memory together.  Also repair visible missing glyphs.
            if( !is_draw_tiles_mode() &&
                ( here.memory_cache_dec_is_dirty( p ) ||
                  ( you.should_show_map_memory() &&
                    you.get_memorized_tile( here.get_abs( p ) ).symbol == 0 ) ) ) {
                here.memory_cache_ter_set_dirty( p, true );
            }
            // Bypass the decoration cache check for terrain in case we learn
            // something new about the terrain's connections.
            memorize_terrain_at( here, you, p, invisible );
            const memorized_tile &memory = you.get_memorized_tile( here.get_abs( p ) );
            if( memory.get_vehicle_parts().empty() &&
                string_starts_with( memory.get_dec_id(), "vp_" ) ) {
                const optional_vpart_position part = here.veh_at( p );
                if( part && part->vehicle().is_subtile() ) {
                    here.memory_cache_dec_set_dirty( p, true );
                }
            }
            if( here.memory_cache_dec_is_dirty( p ) ) {
                you.memorize_clear_decoration( here.get_abs( p ), "" );
                memorize_furniture_at( here, you, p, invisible );
                memorize_trap_at( here, you, p, invisible );
                memorize_part_con_at( here, you, p, invisible );
                memorize_vpart_at( here, you, p, invisible );
                here.memory_cache_dec_set_dirty( p, false );
            }
            if( is_draw_tiles_mode() ) {
                here.memory_cache_ter_set_dirty( p, false );
            } else if( here.memory_cache_ter_is_dirty( p ) ) {
                // Use the same glyph selection as ASCII drawing, without
                // waiting for a frame that may occur after this tile is hidden.
                const const_maptile tile = here.maptile_at_internal( p );
                here.draw_maptile( catacurses::window(), p, tile,
                                   drawsq_params().memorize( true ).output( false ).show_items( false ) );
            }
        };
        for( int mem_y = min_visible.y; mem_y <= max_visible.y; mem_y++ ) {
            for( int mem_x = min_visible.x; mem_x <= max_visible.x; mem_x++ ) {
                memorize_visible_tile( tripoint_bub_ms( mem_x, mem_y, mem_z ) );
            }
        }
    }
}

void map::invalidate_map_cache( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        level_cache &ch = get_cache( zlev );
        ch.floor_cache_dirty = true;
        ch.seen_cache_dirty = true;
        ch.outside_cache_dirty = true;
        ch.lightmap_dirty = true;
        set_transparency_cache_dirty( zlev );
    }
}

const_maptile map::maptile_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return const_maptile( &null_submap, point_sm_ms::zero );
    }

    return maptile_at_internal( p );
}

maptile map::maptile_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return maptile( &null_submap, point_sm_ms::zero );
    }

    return maptile_at_internal( p );
}

const_maptile map::maptile_at_internal( const tripoint_bub_ms &p ) const
{
    point_sm_ms l;
    const submap *const sm = get_submap_at( p, l );

    return const_maptile( sm, l );
}

maptile map::maptile_at_internal( const tripoint_bub_ms &p )
{
    point_sm_ms l;
    submap *const sm = get_submap_at( p, l );

    return maptile( sm, l );
}

// Vehicle functions

VehicleList map::get_vehicles()
{
    if( !zlevels ) {
        return get_vehicles( tripoint_bub_ms( 0, 0, abs_sub.z() ),
                             tripoint_bub_ms( SEEX * my_MAPSIZE, SEEY * my_MAPSIZE, abs_sub.z() ) );
    }

    return get_vehicles( tripoint_bub_ms( 0, 0, min_z() ),
                         tripoint_bub_ms( SEEX * my_MAPSIZE, SEEY * my_MAPSIZE, max_z() ) );
}

bool map::place_vehicle( std::unique_ptr<vehicle> &&new_vehicle )
{
    bool collision = false;
    // This works in the dimension shift case specifically because
    // the old map origin and the new map origin are the same,
    // if that is no longer the case something else will need to happen here.
    tripoint_bub_ms vehicle_origin = new_vehicle->pos_bub( *this );
    for( std::pair<const point_rel_ms, std::vector<int>> &mount_point : new_vehicle->relative_parts ) {
        if( impassable( vehicle_origin + mount_point.first ) ) {
            collision = true;
            break;
        }
    }
    submap *place_on_submap = get_submap_at_grid( new_vehicle->sm_pos - get_abs_sub().xy() );
    if( place_on_submap == nullptr ) {
        debugmsg( "Tried to add vehicle at %s but the submap is not loaded",
                  new_vehicle->sm_pos.to_string() );
    } else {
        place_on_submap->ensure_nonuniform();
        place_on_submap->vehicles.push_back( std::move( new_vehicle ) );
    }
    return collision;
}

vehicle *map::restore_vehicle_snapshot( std::unique_ptr<vehicle> replica,
                                        const tripoint_abs_ms &position, vehicle *previous )
{
    if( !replica || !inbounds( position ) ) {
        return nullptr;
    }
    const tripoint_bub_ms pos = get_bub( position );
    point_sm_ms offset;
    submap *const destination = unsafe_get_submap_at( pos, offset );
    if( !destination ) {
        return nullptr;
    }
    replica->sm_pos = project_to<coords::sm>( position );
    replica->pos = offset;
    replica->precalc_mounts( 0, replica->pivot_rotation[0], replica->pivot_anchor[0] );
    if( previous ) {
        destroy_vehicle( previous );
    }
    vehicle *const restored = replica.get();
    restored->refresh_active_item_cache();
    destination->ensure_nonuniform();
    destination->vehicles.push_back( std::move( replica ) );
    invalidate_max_populated_zlev( pos.z() );
    get_cache( pos.z() ).vehicle_list.insert( restored );
    add_vehicle_to_cache( restored );
    on_vehicle_moved( pos.z() );
    return restored;
}

void map::rebuild_vehicle_level_caches()
{
    clear_vehicle_level_caches();

    for( int gridz = min_z(); gridz <= max_z(); gridz++ ) {
        // Cache all vehicles
        level_cache *ch = get_cache_lazy( gridz );

        if( ch ) {
            for( vehicle * const &elem : ch->vehicle_list ) {
                cache_vehicle_parts( *elem );
            }
        }
    }
}

void map::add_vehicle_to_cache( vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }
    cache_vehicle_parts( *veh );
    refresh_vehicle_in_shared_views( *veh, veh->sm_pos, nullptr );
}

void map::cache_vehicle_parts( vehicle &veh )
{
    erase_cached_vehicle_ladders( cached_veh_ladders, &veh );
    veh.rebuild_world_tile_parts();

    std::set<int> occupied_levels;
    std::set<tripoint_bub_ms> cached_tiles;
    // Get parts
    for( const vpart_reference &vpr : veh.get_all_parts_with_fakes() ) {
        if( vpr.part().removed ) {
            continue;
        }
        const tripoint_bub_ms p = veh.bub_part_pos( *this, vpr.part() );
        if( !inbounds_z( p.z() ) ) {
            continue;
        }
        occupied_levels.insert( p.z() );
        if( cached_tiles.insert( p ).second ) {
            level_cache &ch = get_cache( p.z() );
            int rep_idx = static_cast<int>( vpr.part_index() );
            if( veh.is_subtile() ) {
                const int disp_idx = veh.part_displayed_at_world_tile( vpr.part().precalc[0], true );
                if( disp_idx >= 0 ) {
                    rep_idx = disp_idx;
                }
            }
            ch.set_veh_cached_parts( p, veh, rep_idx );
            if( inbounds( p ) ) {
                ch.set_veh_exists_at( p, true );
                set_transparency_cache_dirty( p );
            }
        }
        const int part = veh.avail_part_with_feature( static_cast<int>( vpr.part_index() ),
                         VPFLAG_LADDER );
        if( part != -1 ) {
            const vehicle_part &ladder_part = veh.part( part );
            const int length = ladder_part.info().ladder_length();
            const tripoint_bub_ms ladder_top = veh.bub_part_pos( *this, ladder_part );
            for( int dz = 0; dz <= length; ++dz ) {
                tripoint_bub_ms ladder_pos = ladder_top;
                ladder_pos.z() -= dz;
                if( inbounds_z( ladder_pos.z() ) ) {
                    cached_veh_ladders[ladder_pos] = std::make_pair( &veh, part );
                }
            }
        }
    }
    for( int level : occupied_levels ) {
        on_vehicle_moved( level );
    }
}

void map::clear_vehicle_point_from_cache( vehicle *veh, const tripoint_bub_ms &pt )
{
    if( veh == nullptr ) {
        debugmsg( "Tried to add null vehicle to cache" );
        return;
    }

    level_cache *ch = get_cache_lazy( pt.z() );
    if( ch ) {
        if( inbounds( pt ) ) {
            ch->set_veh_exists_at( pt, false );
        }
        ch->clear_veh_from_veh_cached_parts( pt, veh );
    }
    erase_cached_vehicle_ladders( cached_veh_ladders, veh );
}

void map::clear_vehicle_level_caches( )
{
    for( int gridz = min_z(); gridz <= max_z(); gridz++ ) {
        level_cache *ch = get_cache_lazy( gridz );
        if( ch ) {
            ch->clear_vehicle_cache();
        }
    }
    cached_veh_ladders.clear();
}

void map::remove_vehicle_from_cache( vehicle *veh, int zmin, int zmax )
{
    erase_cached_vehicle_ladders( cached_veh_ladders, veh );
    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *const ch = get_cache_lazy( gridz );
        if( ch != nullptr ) {
            ch->vehicle_list.erase( veh );
            ch->zone_vehicles.erase( veh );
        }
        dirty_vehicle_list.erase( veh );
    }
}

namespace
{
void _add_vehicle_to_list( level_cache &ch, vehicle *veh )
{
    ch.vehicle_list.insert( veh );
    if( !veh->loot_zones.empty() ) {
        ch.zone_vehicles.insert( veh );
    }
}
} // namespace

void map::reset_vehicles_sm_pos()
{
    int const zmin = zlevels ? min_z() : abs_sub.z();
    int const zmax = zlevels ? max_z() : abs_sub.z();
    for( int z = zmin; z <= zmax; z++ ) {
        level_cache &ch = get_cache( z );
        for( int x = 0; x < getmapsize(); x++ ) {
            for( int y = 0; y < getmapsize(); y++ ) {
                tripoint_rel_sm const grid( x, y, z );
                submap *const sm = get_submap_at_grid( grid );
                if( sm != nullptr ) {
                    for( auto const &elem : sm->vehicles ) {
                        // This should be redundant.
                        elem->sm_pos = abs_sub.xy() + grid;
                        cache_vehicle_parts( *elem );
                        _add_vehicle_to_list( ch, &*elem );
                    }
                }
            }
        }
    }
}

void map::clear_vehicle_list( const int zlev )
{
    auto *ch = get_cache_lazy( zlev );
    if( ch ) {
        ch->vehicle_list.clear();
        ch->zone_vehicles.clear();
    }
}

void map::update_vehicle_list( const submap *const to, const int zlev )
{
    // Update vehicle data
    level_cache &ch = get_cache( zlev );
    for( const auto &elem : to->vehicles ) {
        _add_vehicle_to_list( ch, elem.get() );
    }
}

void map::forget_vehicle_projection( vehicle &veh )
{
    for( int z = min_z(); z <= max_z(); ++z ) {
        if( level_cache *cache = get_cache_lazy( z ); cache && cache->forget_vehicle( veh ) ) {
            on_vehicle_moved( z );
        }
    }
    erase_cached_vehicle_ladders( cached_veh_ladders, &veh );
    dirty_vehicle_list.erase( &veh );
}

void map::refresh_vehicle_in_shared_views( vehicle &veh, const tripoint_abs_sm &old_pos,
        const submap *old_storage )
{
    if( !g || !g->multiplayer_session().has_regions() ) {
        return;
    }
    const auto submap_at = []( const map & view, const tripoint_abs_sm & pos ) -> const submap * {
        return view.has_loaded_submap( pos ) ?
        view.get_submap_at_grid( pos - view.abs_sub.xy() ) : nullptr;
    };
    const submap *new_storage = submap_at( *this, veh.sm_pos );
    const auto stores_vehicle = [&veh]( const std::unique_ptr<vehicle> &entry ) {
        return entry.get() == &veh;
    };
    if( new_storage && std::none_of( new_storage->vehicles.begin(), new_storage->vehicles.end(),
                                     stores_vehicle ) ) {
        new_storage = nullptr;
    }
    if( !old_storage && !new_storage ) {
        return;
    }
    for( const auto &entry : g->multiplayer_session().active_maps( reality_bubble() ) ) {
        map &view = entry.get();
        if( &view == this ) {
            continue;
        }
        const bool shared_before = old_storage && submap_at( view, old_pos ) == old_storage;
        const bool shared_after = new_storage && submap_at( view, veh.sm_pos ) == new_storage;
        if( shared_before || shared_after ) {
            const bool needs_cleanup = dirty_vehicle_list.count( &veh ) ||
                                       view.dirty_vehicle_list.count( &veh );
            view.forget_vehicle_projection( veh );
            if( shared_after ) {
                _add_vehicle_to_list( view.get_cache( veh.sm_pos.z() ), &veh );
                view.cache_vehicle_parts( veh );
                view.on_vehicle_moved( veh.sm_pos.z() );
                view.invalidate_max_populated_zlev( veh.sm_pos.z() );
                if( needs_cleanup ) {
                    view.dirty_vehicle_list.insert( &veh );
                }
            }
        }
    }
}

std::unique_ptr<vehicle> map::detach_vehicle( vehicle *veh )
{
    if( veh == nullptr ) {
        debugmsg( "map::detach_vehicle was passed nullptr" );
        return std::unique_ptr<vehicle>();
    }

    int z = veh->sm_pos.z();
    if( z < min_z() || z > max_z() ) {
        debugmsg( "detach_vehicle got a vehicle outside allowed z-level range!  name=%s, submap:%s",
                  veh->name, veh->sm_pos.to_string() );
        // Try to fix by moving the vehicle here
        z = veh->sm_pos.z() = abs_sub.z();
    }

    // Unboard all passengers before detaching
    for( const int idx : veh->boarded_parts() ) {
        const vpart_reference part( *veh, idx );
        Character *passenger = part.get_passenger();
        if( passenger ) {
            unboard_vehicle( part, passenger );
        }
    }
    veh->invalidate_towing( *this, true );
    submap *const current_submap = get_submap_at_grid( veh->sm_pos - abs_sub.xy() );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to detach vehicle at %s but the submap is not loaded",
                  veh->sm_pos.to_string() );
        return std::unique_ptr<vehicle>();
    }

    level_cache &ch = get_cache( z );
    for( size_t i = 0; i < current_submap->vehicles.size(); i++ ) {
        if( current_submap->vehicles[i].get() == veh ) {
            for( const tripoint_abs_ms &pt : veh->get_points() ) {
                if( inbounds( pt ) ) {
                    memory_cache_dec_set_dirty( get_bub( pt ), true );
                }
                get_avatar().memorize_clear_decoration( pt, "vp_" );
            }
            ch.vehicle_list.erase( veh );
            ch.zone_vehicles.erase( veh );
            std::unique_ptr<vehicle> result = std::move( current_submap->vehicles[i] );
            current_submap->vehicles.erase( current_submap->vehicles.begin() + i );
            refresh_vehicle_in_shared_views( *veh, veh->sm_pos, current_submap );
            if( veh->tracking_on ) {
                overmap_buffer.remove_vehicle( veh );
            }
            dirty_vehicle_list.erase( veh );
            rebuild_vehicle_level_caches();
            set_pathfinding_cache_dirty( z );
            return result;
        }
    }
    debugmsg( "detach_vehicle can't find it!  name=%s, submap:%s", veh->name,
              veh->sm_pos.to_string() );
    return std::unique_ptr<vehicle>();
}

void map::destroy_vehicle( vehicle *veh )
{
    detach_vehicle( veh );
}

void map::on_vehicle_moved( const int smz )
{
    set_outside_cache_dirty( smz );
    set_transparency_cache_dirty( smz );
    set_floor_cache_dirty( smz );
    set_floor_cache_dirty( smz + 1 );
    set_pathfinding_cache_dirty( smz );
}

void map::on_vehicle_opening_changed( vehicle &veh, const tripoint_abs_ms &part )
{
    for( const tripoint_abs_ms &position : veh.get_points() ) {
        if( inbounds( position ) ) {
            memory_cache_dec_set_dirty( get_bub( position ), true );
        }
    }
    set_transparency_cache_dirty( veh.sm_pos.z() );
    set_seen_cache_dirty( get_bub( part ) );
    refresh_vehicle_in_shared_views( veh, veh.sm_pos, nullptr );
}

void map::resolve_off_map_grid_generation( const map_simulation_regions *regions,
        std::unordered_set<vehicle *> &resolved )
{
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();

    // Build set of in-bubble vehicles for fast membership check
    std::unordered_set<vehicle *> in_bubble;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        in_bubble.insert( cache->vehicle_list.begin(), cache->vehicle_list.end() );
    }

    power_network_manager &pnm = g->power_networks();
    const auto is_loaded = [&]( vehicle * veh ) {
        return regions ? regions->owner_at( veh->sm_pos ) != nullptr : in_bubble.count( veh ) != 0;
    };

    std::vector<vehicle *> ordered_in_bubble( in_bubble.begin(), in_bubble.end() );
    std::sort( ordered_in_bubble.begin(), ordered_in_bubble.end(),
    []( const vehicle * a, const vehicle * b ) {
        return a->pos_abs() < b->pos_abs();
    } );
    for( vehicle *veh : ordered_in_bubble ) {
        if( resolved.count( veh ) ) {
            continue;
        }
        std::map<vehicle *, float> grid = veh->search_connected_vehicles( *this );
        bool has_off_map_renewables = false;
        for( const auto &[grid_veh, loss] : grid ) {
            resolved.insert( grid_veh );
            if( !is_loaded( grid_veh ) &&
                ( !grid_veh->solar_panels.empty() ||
                  !grid_veh->wind_turbines.empty() ||
                  !grid_veh->water_wheels.empty() ) ) {
                has_off_map_renewables = true;
            }
        }

        // Record every grid in the power network manager
        pnm.add_grid( veh, grid );

        if( !has_off_map_renewables ) {
            continue;
        }
        // Process each off-map source individually so charge_battery()
        // computes the correct cable loss path from that source.
        for( const auto &[grid_veh, loss] : grid ) {
            if( is_loaded( grid_veh ) ) {
                continue;
            }
            int energy = grid_veh->catchup_off_map_renewables( calendar::turn );
            if( energy > 0 ) {
                grid_veh->charge_battery( *this, energy );
            }
        }
    }
}

void map::resolve_appliance_grid_power( std::unordered_set<vehicle *> &resolved )
{
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();

    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( !veh->is_appliance() ) {
                continue;
            }
            if( resolved.count( veh ) ) {
                continue;
            }
            bool has_power_disabled = false;
            for( const vpart_reference &vp : veh->get_all_parts() ) {
                if( vp.part().power_disabled ) {
                    has_power_disabled = true;
                    break;
                }
            }
            if( !has_power_disabled ) {
                continue;
            }
            // found a candidate -- resolve its entire grid
            std::map<vehicle *, float> grid = veh->search_connected_vehicles( *this );
            int total_charge = 0;
            for( const auto &[grid_veh, loss] : grid ) {
                total_charge += grid_veh->battery_power_level().first;
            }
            if( total_charge > 0 ) {
                for( const auto &[grid_veh, loss] : grid ) {
                    if( !grid_veh->is_appliance() ) {
                        continue;
                    }
                    for( const vpart_reference &vp : grid_veh->get_all_parts() ) {
                        vehicle_part &pt = vp.part();
                        if( !pt.power_disabled ) {
                            continue;
                        }
                        if( pt.is_unavailable() ) {
                            pt.power_disabled = false;
                            continue;
                        }
                        if( pt.enabled ) {
                            // user re-enabled it manually, just clear the flag
                            pt.power_disabled = false;
                            continue;
                        }
                        pt.enabled = true;
                        pt.power_disabled = false;
                    }
                }
            }
            for( const auto &[grid_veh, loss] : grid ) {
                resolved.insert( grid_veh );
            }
        }
    }
}

void map::vehmove()
{
    CATA_PROFILE_SCOPE();
    move_vehicles( nullptr );
    idle_vehicles( nullptr, nullptr );
    std::unordered_set<vehicle *> resolved;
    power_network_manager &power = g->power_networks();
    power.begin_rebuild();
    resolve_off_map_grid_generation( nullptr, resolved );
    power.finish_rebuild();
    resolved.clear();
    resolve_appliance_grid_power( resolved );
    zone_manager::get_manager().cache_vzones( this );
}

void map::vehmove( const std::vector<std::reference_wrapper<map>> &views,
                   const map_simulation_regions &regions )
{
    CATA_PROFILE_SCOPE();
    std::unordered_set<int64_t> advanced;
    for( map &view : views ) {
        const swap_map context( view );
        view.move_vehicles( &advanced );
    }
    std::vector<safe_reference<vehicle>> dirty;
    for( map &view : views ) {
        for( vehicle *veh : view.dirty_vehicle_list ) {
            dirty.push_back( veh->get_safe_reference() );
        }
        view.dirty_vehicle_list.clear();
    }
    std::unordered_set<vehicle *> cleaned;
    const cata_mp::world_session &session = g->multiplayer_session();
    for( const auto &candidate : dirty ) {
        if( vehicle *const veh = candidate.get(); veh && cleaned.insert( veh ).second ) {
            if( map *const owner = session.loaded_map_at( *this, veh->sm_pos ) ) {
                const swap_map context( *owner );
                veh->part_removal_cleanup( *owner );
            }
        }
    }
    advanced.clear();
    for( map &view : views ) {
        const swap_map context( view );
        view.idle_vehicles( &advanced, &regions );
    }
    std::unordered_set<vehicle *> resolved;
    power_network_manager &power = g->power_networks();
    power.begin_rebuild();
    for( map &view : views ) {
        const swap_map context( view );
        view.resolve_off_map_grid_generation( &regions, resolved );
    }
    power.finish_rebuild();
    resolved.clear();
    for( map &view : views ) {
        const swap_map context( view );
        view.resolve_appliance_grid_power( resolved );
    }
    zone_manager::get_manager().cache_vzones( this );
}

void map::move_vehicles( std::unordered_set<int64_t> *advanced )
{
    // give vehicles movement points
    std::vector<safe_reference<vehicle>> vehicle_list;
    std::unordered_set<int64_t> assigned;
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();
    std::vector<safe_reference<vehicle>> candidates;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        level_cache *cache_lazy = get_cache_lazy( zlev );
        if( !cache_lazy ) {
            continue;
        }
        for( vehicle *veh : cache_lazy->vehicle_list ) {
            candidates.push_back( veh->get_safe_reference() );
        }
    }
    for( const safe_reference<vehicle> &candidate : candidates ) {
        vehicle *const veh = candidate.get();
        if( !veh ) {
            continue;
        }
        if( advanced ) {
            veh->ensure_uid();
            if( !advanced->insert( veh->uid().get_value() ).second ) {
                continue;
            }
            assigned.insert( veh->uid().get_value() );
        }
        if( veh->is_following ) {
            veh->autopilot_follow( *this );
        } else if( veh->is_patrolling ) {
            veh->autopilot_patrol( this );
        }
        if( candidate ) {
            veh->gain_moves( *this );
        }
        if( candidate ) {
            veh->slow_leak( *this );
        }
    }
    for( const safe_reference<vehicle> &candidate : candidates ) {
        if( vehicle *const veh = candidate.get();
            veh && ( !advanced || assigned.count( veh->uid().get_value() ) > 0 ) ) {
            vehicle_list.push_back( candidate );
        }
    }

    // 15 equals 3 >50mph vehicles, or up to 15 slow (1 square move) ones
    // But 15 is too low for V12 death-bikes, let's put 100 here
    for( int count = 0; count < 100; count++ ) {
        if( !vehproceed( vehicle_list, advanced ? &assigned : nullptr ) ) {
            break;
        }
#ifdef MP_ENABLED
        cata_mp::host_broadcast_vehicle_step();
#endif
    }
    if( !advanced ) {
        clean_vehicle_parts( vehicle_list );
    }
}

void map::clean_vehicle_parts( const std::vector<safe_reference<vehicle>> &vehicles )
{
    // Cleanup may destroy a vehicle and mutate the dirty set.
    auto temp = dirty_vehicle_list;
    for( vehicle * const &elem : temp ) {
        auto same_ptr = [ elem ]( const safe_reference<vehicle> &tgt ) {
            return elem == tgt.get();
        };
        if( dirty_vehicle_list.count( elem ) &&
            std::find_if( vehicles.begin(), vehicles.end(), same_ptr ) != vehicles.end() ) {
            dirty_vehicle_list.erase( elem );
            elem->part_removal_cleanup( *this );
        }
    }
    dirty_vehicle_list.clear();
}

void map::idle_vehicles( std::unordered_set<int64_t> *advanced,
                         const map_simulation_regions *regions )
{
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();
    std::map<vehicle *, bool> vehs; // value true means in on map
    std::unordered_set<vehicle *> connected_vehs;
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( regions && !regions->owns( *this, veh->sm_pos ) ) {
                continue;
            }
            vehs[veh] = true; // force on map vehicles to true
            veh->get_connected_vehicles( *this, connected_vehs );
        }
    }
    std::vector<vehicle *> ordered_connected( connected_vehs.begin(), connected_vehs.end() );
    std::sort( ordered_connected.begin(), ordered_connected.end(),
    []( const vehicle * a, const vehicle * b ) {
        return a->pos_abs() < b->pos_abs();
    } );
    for( vehicle *connected_veh : ordered_connected ) {
        if( !regions || !regions->owner_at( connected_veh->sm_pos ) ) {
            vehs.emplace( connected_veh, false ); // add with 'false' if does not exist (off map)
        }
    }
    for( const std::pair<vehicle *const, bool> &veh_pair : vehs ) {
        if( advanced ) {
            veh_pair.first->ensure_uid();
            if( !advanced->insert( veh_pair.first->uid().get_value() ).second ) {
                continue;
            }
        }
        veh_pair.first->process_effects();
        veh_pair.first->recalculate_enchantment_cache();
        veh_pair.first->idle( *this, /* on_map = */ veh_pair.second );
    }
}

bool map::vehproceed( std::vector<safe_reference<vehicle>> &vehicle_list,
                      const std::unordered_set<int64_t> *assigned )
{
    safe_reference<vehicle> *cur_veh = nullptr;
    float max_of_turn = 0.0f;
    // First horizontal movement
    for( auto &candidate : vehicle_list ) {
        if( candidate && candidate->of_turn > max_of_turn ) {
            cur_veh = &candidate;
            max_of_turn = candidate->of_turn;
        }
    }

    // Then vertical-only movement
    if( cur_veh == nullptr ) {
        for( auto &candidate : vehicle_list ) {
            if( candidate && ( candidate->is_falling ||
                               ( candidate->is_aircraft( *this ) && candidate->get_z_change() != 0 ) ) ) {
                cur_veh = &candidate;
                break;
            }
        }
    }

    if( cur_veh == nullptr ) {
        return false;
    }

    const bool flying = ( *cur_veh )->is_flying_in_air();
    if( ( flying || ( *cur_veh )->is_falling ) && north_america::elevation_active() ) {
        const tripoint_bub_ms current = ( *cur_veh )->pos_bub( *this );
        const int ahead = current.z() <= min_z() + 1 ? -2 :
                          flying && current.z() >= max_z() - 1 ? 2 : 0;
        if( ahead != 0 ) {
            ensure_z_in_window( current + tripoint( 0, 0, ahead ) );
            if( !*cur_veh ) {
                return true;
            }
        }
    }
    vehicle *const moved = ( *cur_veh )->act_on_map( *this );
    if( moved ) {
        *cur_veh = moved->get_safe_reference();
    } else {
        vehicle_list.clear();
        for( const wrapped_vehicle &entry : get_vehicles() ) {
            if( !assigned || assigned->count( entry.v->uid().get_value() ) > 0 ) {
                vehicle_list.push_back( entry.v->get_safe_reference() );
            }
        }
    }

    return true;
}

// TODO: Make reality bubble independent.
static bool sees_veh( const Creature &c, vehicle &veh, bool force_recalc )
{
    const map &here = get_map();

    const std::set<tripoint_abs_ms> &veh_points = veh.get_points( force_recalc );
    return std::any_of( veh_points.begin(), veh_points.end(), [&c,
    &here]( const tripoint_abs_ms & pt ) {
        return c.sees( here, here.get_bub( pt ) );
    } );
}

vehicle *map::move_vehicle( vehicle &veh, const tripoint_rel_ms &dp, const tileray &facing,
                            bool cleared_flight_path )
{
    if( dp == tripoint_rel_ms::zero ) {
        debugmsg( "Empty displacement vector" );
        return &veh;
    } else if( std::abs( dp.x() ) > 1 || std::abs( dp.y() ) > 1 || std::abs( dp.z() ) > 1 ) {
        debugmsg( "Invalid displacement vector: %d, %d, %d", dp.x(), dp.y(), dp.z() );
        return &veh;
    }
    // Split the movement into horizontal and vertical for easier processing
    if( !cleared_flight_path && dp.xy() != point_rel_ms::zero && dp.z() != 0 ) {
        vehicle *const new_pointer = move_vehicle( veh, tripoint_rel_ms( dp.xy(), 0 ), facing );
        if( !new_pointer ) {
            return nullptr;
        }

        const bool falling = dp.z() < 0 && new_pointer->vertical_velocity < 0;
        vehicle *const result = move_vehicle( *new_pointer, tripoint_rel_ms( 0, 0, dp.z() ), facing );
        if( !result ) {
            return nullptr;
        }

        if( !falling ) {
            result->is_falling = false;
        }
        return result;
    }
    const bool vertical = dp.z() != 0;
    // Ensured by the splitting above
    cata_assert( cleared_flight_path || vertical == ( dp.xy() == point_rel_ms::zero ) );

    const int target_z = dp.z() + veh.sm_pos.z();
    // limit vehicles to at most max_z() - 1; this mitigates getting to zlevel 10 easily
    // and causing `get_cache_ref( zlev + 1 );` call in map::build_sunlight_cache overflowing
    if( target_z < min_z() || target_z > max_z() - 1 ) {
        return &veh;
    }

    veh.precalc_mounts( 1, veh.skidding ? veh.turn_dir : facing.dir(), veh.pivot_point( *this ) );

    // cancel out any movement of the vehicle due only to a change in pivot
    tripoint_rel_ms dp1 = dp - veh.pivot_displacement();

    int impulse = 0;

    std::vector<veh_collision> collisions;

    // Find collisions
    // Velocity of car before collision
    // Split into vertical and horizontal movement
    const int &coll_velocity = vertical ? veh.vertical_velocity : veh.velocity;
    const int velocity_before = coll_velocity;
    if( velocity_before == 0 && !veh.is_aircraft( *this ) && !veh.is_flying_in_air() ) {
        debugmsg( "%s tried to move %s with no velocity",
                  veh.name, vertical ? "vertically" : "horizontally" );
        return &veh;
    }

    bool veh_veh_coll_flag = false;
    // Try to collide multiple times
    size_t collision_attempts = 10;
    do {
        collisions.clear();
        if( !cleared_flight_path ) {
            veh.collision( *this, collisions, dp1, false );
        }
#ifdef MP_ENABLED
        if( cata_mp::is_hosting() && !collisions.empty() ) {
            for( const veh_collision &c : collisions ) {
                cata_mp::mp_log( "[veh-coll] veh=" + veh.name +
                                 " type=" + std::to_string( static_cast<int>( c.type ) ) +
                                 " imp=" + std::to_string( c.imp ) +
                                 " target=" + c.target_name +
                                 " dp=" + std::to_string( dp1.x() ) + "," + std::to_string( dp1.y() ) );
            }
        }
#endif

        // Vehicle collisions
        std::map<vehicle *, std::vector<veh_collision> > veh_collisions;
        for( veh_collision &coll : collisions ) {
            if( coll.type != veh_coll_veh ) {
                continue;
            }
            vehicle *other_veh = static_cast<vehicle *>( coll.target );
            if( other_veh != nullptr && ( veh.is_subtile() || other_veh->is_subtile() ) &&
                !veh.subtile_overlaps_vehicle( *other_veh, dp1, *this ) ) {
                continue;
            }

            veh_veh_coll_flag = true;
            // Only collide with each vehicle once
            veh_collisions[other_veh].push_back( coll );
        }

        for( auto &pair : veh_collisions ) {
            impulse += vehicle_vehicle_collision( veh, *pair.first, pair.second );
        }

        // Non-vehicle collisions
        for( const veh_collision &coll : collisions ) {
            if( coll.type == veh_coll_veh ) {
                continue;
            }
            int part_num = veh.get_non_fake_part( coll.part );

            const point_rel_ms &collision_point = veh.part( coll.part ).mount;
            const int coll_dmg = coll.imp;

            // Shock damage, if the target part is a rotor treat as an aimed hit.
            // don't try to deal damage to invalid part (probably removed or destroyed)
            if( part_num != -1 ) {
                if( veh.part( part_num ).info().has_flag( VPFLAG_ROTOR ) ) {
                    veh.damage( *this, part_num, coll_dmg, damage_bash, true );
                } else {
                    impulse += coll_dmg;
                    veh.damage( *this, part_num, coll_dmg, damage_bash );
                    veh.damage_all( *this, coll_dmg / 2, coll_dmg, damage_bash, collision_point );
                }
            }
        }

        // prevent vehicle bouncing after the first collision
        if( vertical && velocity_before < 0 && coll_velocity > 0 ) {
            veh.vertical_velocity = 0; // also affects `coll_velocity` and thus exits the loop
        }

    } while( collision_attempts-- > 0 && coll_velocity != 0 &&
             sgn( coll_velocity ) == sgn( velocity_before ) &&
             !collisions.empty() && !veh_veh_coll_flag );

    const bool falling_step = dp.z() < 0 && velocity_before < 0 && !cleared_flight_path;
    const int velocity_after = coll_velocity;
    bool can_move = velocity_after != 0 && sgn( velocity_after ) == sgn( velocity_before );
    if( cleared_flight_path || ( vertical && !falling_step && veh.is_aircraft( *this ) ) ) {
        can_move = true;
    }
    if( falling_step && !collisions.empty() && !veh_veh_coll_flag ) {
        // Damage can remove the blocker. Only advance if the entire downwards
        // move is now clear, including the floor directly underneath the craft.
        std::vector<veh_collision> remaining;
        if( !can_move || veh.collision( *this, remaining, dp1, true ) ) {
            can_move = false;
            veh.vertical_velocity = 0;
        }
    }
    if( vertical ) {
        veh.check_falling_or_floating(); // fix for vehicle falling into floor
    }
    units::angle coll_turn = 0_degrees;
    if( impulse > 0 ) {
        coll_turn = shake_vehicle( veh, velocity_before, facing.dir() );
        veh.stop_autodriving();
        const int volume = std::min<int>( 100, std::sqrt( impulse ) );
        // TODO: Center the sound at weighted (by impulse) average of collisions
        sounds::sound( veh.pos_bub( *this ), volume, sounds::sound_t::combat, _( "crash!" ),
                       false, "smash_success", "hit_vehicle" );
    }

    if( veh_veh_coll_flag ) {
        // Break here to let the hit vehicle move away
        return nullptr;
    }

    // If not enough wheels, mess up the ground a bit.
    if( !vertical && !veh.valid_wheel_config( *this ) && !( veh.is_watercraft() &&
            veh.can_float( *this ) ) &&
        !veh.is_flying_in_air() && dp.z() == 0 ) {
        veh.velocity -= std::clamp( veh.velocity, -2000, 2000 ); // extra drag
        for( const tripoint_abs_ms &p : veh.get_points() ) {
            const tripoint_bub_ms pos = get_bub( p );
            const ter_id &pter = ter( pos );
            const ter_id base = north_america::canonical_soil( pter );
            if( base == ter_t_grass || base == ter_t_dirt ) {
                ter_set( pos, north_america::tilled_soil( pter ) );
            }
        }
    }

    const units::angle last_turn_dec = 1_degrees;
    if( veh.last_turn < 0_degrees ) {
        veh.last_turn += last_turn_dec;
        if( veh.last_turn > -last_turn_dec ) {
            veh.last_turn = 0_degrees;
        }
    } else if( veh.last_turn > 0_degrees ) {
        veh.last_turn -= last_turn_dec;
        if( veh.last_turn < last_turn_dec ) {
            veh.last_turn = 0_degrees;
        }
    }

    Character &player_character = get_player_character();
    const bool seen = sees_veh( player_character, veh, false );

    if( can_move || ( vertical && veh.is_falling && !falling_step ) ) {
        // Accept new direction
        if( veh.skidding ) {
            veh.face.init( veh.turn_dir );
        } else {
            veh.face = facing;
        }

        veh.move = facing;
        if( coll_turn != 0_degrees ) {
            veh.skidding = true;
            veh.turn( coll_turn );
        }
        const auto moving_vehicle = veh.get_safe_reference();
        const auto movement_context = get_context_reference();
        const tripoint_abs_ms movement_origin = veh.pos_abs();
        veh.on_move( *this );
        if( !movement_context || !moving_vehicle ) {
            return nullptr;
        }
        if( veh.pos_abs() != movement_origin ) {
            return &veh;
        }
        // Actually change position
        displace_vehicle( veh, dp1 );
        level_vehicle( veh );
    } else if( !vertical ) {
        veh.stop( *this );
    }
    veh.check_falling_or_floating();
    // If the PC is in the currently moved vehicle, adjust the
    //  view offset.
    if( player_character.controlling_vehicle &&
        veh_pointer_or_null( veh_at( player_character.pos_bub() ) ) == &veh ) {
        g->calc_driving_offset( &veh );
        if( veh.skidding && can_move ) {
            // TODO: Make skid recovery in air hard
            veh.possibly_recover_from_skid();
        }
    }
    // Now we're gonna handle traps we're standing on (if we're still moving).
    if( !vertical && can_move && !cleared_flight_path ) {
        const auto wheel_indices = veh.wheelcache; // Don't use a reference here, it causes a crash.

        // Values to deal with crushing items.
        // The math needs to be floating-point to work, so the values might as well be.
        const float vehicle_grounded_wheel_area = static_cast<int>( vehicle_wheel_traction( veh, true ) );
        const float weight_to_damage_factor = 0.05f; // Nobody likes a magic number.
        const float vehicle_mass_kg = to_kilogram( veh.total_mass( *this ) );
        const bool can_bump_on_rails = !veh.is_flying_in_air() && !veh.can_use_rails( *this );
        bool bumped_on_rails = false;

        for( const int vp_wheel_idx : wheel_indices ) {
            vehicle_part &vp_wheel = veh.part( vp_wheel_idx );
            const tripoint_bub_ms wheel_p = veh.bub_part_pos( *this, vp_wheel );
            const ter_t &wheel_terrain = ter( wheel_p ).obj();
            if( can_bump_on_rails && wheel_terrain.has_flag( ter_furn_flag::TFLAG_RAIL ) &&
                !wheel_terrain.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) &&
                !wheel_terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
                !wheel_terrain.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
                bumped_on_rails = true;
            }
            if( one_in( 2 ) && displace_water( wheel_p ) ) {
                sounds::sound( wheel_p, 4, sounds::sound_t::movement, _( "splash!" ), false,
                               "environment", "splash" );
            }

            veh.handle_trap( this, wheel_p, vp_wheel );
            // dont use vp_wheel or vp_wheel_idx below this - handle_trap might've removed it from parts

            if( has_items( wheel_p ) && !has_flag( ter_furn_flag::TFLAG_SEALED, wheel_p ) &&
                !has_flag( ter_furn_flag::TFLAG_DEEP_WATER, wheel_p ) ) {
                // Damage is calculated based on the weight of the vehicle,
                // The area of it's wheels, and the area of the wheel running over the items.
                // This number is multiplied by weight_to_damage_factor to get reasonable results, damage-wise.
                const int wheel_damage = vp_wheel.contact_area() / vehicle_grounded_wheel_area *
                                         vehicle_mass_kg * weight_to_damage_factor;

                //~ %1$s: vehicle name
                smash_items( wheel_p, wheel_damage, string_format( _( "weight of %1$s" ), veh.disp_name() ),
                             &vp_wheel, &veh );
            }
        }
        if( bumped_on_rails ) {
            sounds::sound( veh.pos_bub( *this ), std::clamp( std::abs( veh.velocity ) / 400, 2, 12 ),
                           sounds::sound_t::movement, _( "thump-thump!" ) );
        }
    }
    if( veh.is_towing() ) {
        veh.do_towing_move( *this );
        // veh.do_towing_move() may cancel towing, so we need to recheck is_towing here
        if( veh.is_towing() && veh.tow_data.get_towed()->tow_cable_too_far() ) {
            add_msg( m_info, _( "A towing cable snaps off of %s." ),
                     veh.tow_data.get_towed()->disp_name() );
            veh.tow_data.get_towed()->invalidate_towing( *this, true );
        }
    }
    // Redraw scene, but only if the player is not engaged in an activity and
    // the vehicle was seen before or after the move.
    if( !player_character.activity && ( seen || sees_veh( player_character, veh, true ) ) ) {
        g->invalidate_main_ui_adaptor();
        ui_manager::redraw_invalidated();
        handle_key_blocking_activity();
    }
    return &veh;
}

float map::vehicle_vehicle_collision( vehicle &veh, vehicle &veh2,
                                      const std::vector<veh_collision> &collisions )
{
    if( &veh == &veh2 ) {
        debugmsg( "Vehicle %s collided with itself", veh.name );
        return 0.0f;
    }

    // Effects of colliding with another vehicle:
    //  transfers of momentum, skidding,
    //  parts are damaged/broken on both sides,
    //  remaining times are normalized
    const veh_collision &c = collisions[0];
    const bool vertical = veh.sm_pos.z() != veh2.sm_pos.z();

    if( c.part < 0 || c.part >= static_cast<int>( veh.part_count() ) ) {
        debugmsg( "invalid c.part %d", c.part );
        return 0.0f;
    }

    if( c.target_part < 0 || c.target_part >= static_cast<int>( veh2.part_count() ) ) {
        debugmsg( "invalid c.target_part %d", c.target_part );
        return 0.0f;
    }
    vehicle_part &vp1 = veh.part( c.part );
    vehicle_part &vp2 = veh2.part( c.target_part );

    // Cancel automated driving before collision damage does so without braking.
    // Manual drivers must retain their requested cruise velocity after a crash.
    veh.stop_autodriving();
    veh2.stop_autodriving();

    // Check whether avatar sees the collision, and log a message if so
    const avatar &you = get_avatar();
    const tripoint_bub_ms part1_pos = veh.bub_part_pos( *this, vp1 );
    const tripoint_bub_ms part2_pos = veh2.bub_part_pos( *this, vp2 );
    if( you.sees( *this, part1_pos ) || you.sees( *this, part2_pos ) ) {
        //~ %1$s: first vehicle name (without "the")
        //~ %2$s: first part name
        //~ %3$s: second vehicle display name (with "the")
        //~ %4$s: second part name
        add_msg( m_bad, _( "The %1$s's %2$s collides with %3$s's %4$s." ),
                 veh.name,  vp1.info().name(),
                 veh2.disp_name(), vp2.info().name() );
    }

    // Used to calculate the epicenter of the collision.
    point_rel_ms epicenter1;
    point_rel_ms epicenter2;

    float dmg;
    // Vertical collisions will be simpler for a while (1D)
    if( !vertical ) {
        // For reference, a cargo truck weighs ~25300, a bicycle 690,
        //  and 38mph is 3800 'velocity'
        rl_vec2d velo_veh1 = veh.velo_vec();
        rl_vec2d velo_veh2 = veh2.velo_vec();
        const float m1 = to_kilogram( veh.total_mass( *this ) );
        const float m2 = to_kilogram( veh2.total_mass( *this ) );
        //Energy of vehicle1 and vehicle2 before collision
        float E = 0.5 * m1 * velo_veh1.magnitude() * velo_veh1.magnitude() +
                  0.5 * m2 * velo_veh2.magnitude() * velo_veh2.magnitude();

        // Collision_axis
        point_rel_ms cof1 = veh .rotated_center_of_mass( *this );
        point_rel_ms cof2 = veh2.rotated_center_of_mass( *this );
        int &x_cof1 = cof1.x();
        int &y_cof1 = cof1.y();
        int &x_cof2 = cof2.x();
        int &y_cof2 = cof2.y();
        rl_vec2d collision_axis_y;

        const tripoint_bub_ms veh_pos = veh.pos_bub( *this );
        const tripoint_bub_ms veh2_pos = veh2.pos_bub( *this );
        collision_axis_y.x = ( veh_pos.x() + x_cof1 ) - ( veh2_pos.x() + x_cof2 );
        collision_axis_y.y = ( veh_pos.y() + y_cof1 ) - ( veh2_pos.y() + y_cof2 );
        collision_axis_y = collision_axis_y.normalized();
        rl_vec2d collision_axis_x = collision_axis_y.rotated( M_PI / 2 );
        // imp? & delta? & final? reworked:
        // newvel1 =( vel1 * ( mass1 - mass2 ) + ( 2 * mass2 * vel2 ) ) / ( mass1 + mass2 )
        // as per http://en.wikipedia.org/wiki/Elastic_collision
        //velocity of veh1 before collision in the direction of collision_axis_y
        float vel1_y = collision_axis_y.dot_product( velo_veh1 );
        float vel1_x = collision_axis_x.dot_product( velo_veh1 );
        //velocity of veh2 before collision in the direction of collision_axis_y
        float vel2_y = collision_axis_y.dot_product( velo_veh2 );
        float vel2_x = collision_axis_x.dot_product( velo_veh2 );
        // e = 0 -> inelastic collision
        // e = 1 -> elastic collision
        float e = get_collision_factor( vel1_y / 100 - vel2_y / 100 );

        // Velocity after collision
        // vel1_x_a = vel1_x, because in x-direction we have no transmission of force
        float vel1_x_a = vel1_x;
        float vel2_x_a = vel2_x;
        // Transmission of force only in direction of collision_axix_y
        // Equation: partially elastic collision
        float vel1_y_a = ( m2 * vel2_y * ( 1 + e ) + vel1_y * ( m1 - m2 * e ) ) / ( m1 + m2 );
        float vel2_y_a = ( m1 * vel1_y * ( 1 + e ) + vel2_y * ( m2 - m1 * e ) ) / ( m1 + m2 );
        // Add both components; Note: collision_axis is normalized
        rl_vec2d final1 = collision_axis_y * vel1_y_a + collision_axis_x * vel1_x_a;
        rl_vec2d final2 = collision_axis_y * vel2_y_a + collision_axis_x * vel2_x_a;

        veh.move.init( point_rel_ms( final1.as_point() ) );
        if( final1.dot_product( veh.face_vec() ) < 0 ) {
            // Car is being pushed backwards. Make it move backwards
            veh.velocity = -final1.magnitude();
        } else {
            veh.velocity = final1.magnitude();
        }

        veh2.move.init( point_rel_ms( final2.as_point() ) );
        if( final2.dot_product( veh2.face_vec() ) < 0 ) {
            // Car is being pushed backwards. Make it move backwards
            veh2.velocity = -final2.magnitude();
        } else {
            veh2.velocity = final2.magnitude();
        }

        //give veh2 the initiative to proceed next before veh1
        float avg_of_turn = ( veh2.of_turn + veh.of_turn ) / 2.0f;
        if( avg_of_turn < 0.1f ) {
            avg_of_turn = 0.1f;
        }

        veh.of_turn = avg_of_turn * 0.9f;
        veh2.of_turn = avg_of_turn * 1.1f;

        //Energy after collision
        float E_a = 0.5 * m1 * final1.magnitude() * final1.magnitude() +
                    0.5 * m2 * final2.magnitude() * final2.magnitude();
        float d_E = E - E_a;  //Lost energy at collision -> deformation energy
        dmg = std::abs( d_E / 1000 / 2000 );  //adjust to balance damage
    } else {
        const float m1 = to_kilogram( veh.total_mass( *this ) );
        // Collision is perfectly inelastic for simplicity
        // Assume veh2 is standing still
        dmg = std::abs( veh.vertical_velocity / 100.0f ) * m1 / 10;
        veh.vertical_velocity = 0;
    }

    float dmg_veh1 = dmg * 0.5f;
    float dmg_veh2 = dmg * 0.5f;

    int coll_parts_cnt = 0; //quantity of colliding parts between veh1 and veh2
    for( const veh_collision &veh_veh_coll : collisions ) {
        if( &veh2 == static_cast<vehicle *>( veh_veh_coll.target ) ) {
            coll_parts_cnt++;
        }
    }

    // Prevent potential division by zero
    if( coll_parts_cnt == 0 ) {
        debugmsg( "Vehicle %s collided with bugs in the code", veh.name );
        return 0.0f;
    }

    const float dmg1_part = dmg_veh1 / coll_parts_cnt;
    const float dmg2_part = dmg_veh2 / coll_parts_cnt;

    //damage colliding parts (only veh1 and veh2 parts)
    for( const veh_collision &veh_veh_coll : collisions ) {
        if( &veh2 != static_cast<vehicle *>( veh_veh_coll.target ) ) {
            continue;
        }
        int coll_part = veh.get_non_fake_part( veh_veh_coll.part );
        int target_part = veh2.get_non_fake_part( veh_veh_coll.target_part );

        int coll_parm = veh.part_with_feature( coll_part, VPFLAG_ARMOR, true );
        if( coll_parm < 0 ) {
            coll_parm = veh.shell_covering_part( coll_part );
        }
        if( coll_parm < 0 ) {
            coll_parm = coll_part;
        }
        int target_parm = veh2.part_with_feature( target_part, VPFLAG_ARMOR, true );
        if( target_parm < 0 ) {
            target_parm = veh2.shell_covering_part( target_part );
        }
        if( target_parm < 0 ) {
            target_parm = target_part;
        }

        const int h1 = std::max( 1, veh.effective_part_hardness( coll_parm ) );
        const int h2 = std::max( 1, veh2.effective_part_hardness( target_parm ) );
        const float h_ratio_1 = std::clamp(
                                    static_cast<float>( h2 ) / static_cast<float>( h1 + h2 ) * 2.0f,
                                    0.35f, 1.65f );
        const float h_ratio_2 = 2.0f - h_ratio_1;

        epicenter1 += veh.part( coll_parm ).mount;
        veh.damage( *this, coll_parm, dmg1_part * h_ratio_1, damage_bash );

        epicenter2 += veh2.part( target_parm ).mount;
        veh2.damage( *this, target_parm, dmg2_part * h_ratio_2, damage_bash );
    }

    epicenter2.x() /= coll_parts_cnt;
    epicenter2.y() /= coll_parts_cnt;

    if( dmg2_part > 100 ) {
        // Shake vehicle because of collision
        veh2.damage_all( *this, dmg2_part / 2, dmg2_part, damage_bash, epicenter2 );
    }

    if( dmg_veh1 > 800 ) {
        veh.skidding = true;
    }

    if( dmg_veh2 > 800 ) {
        veh2.skidding = true;
    }

    // Return the impulse of the collision
    return dmg_veh1;
}

bool map::check_vehicle_zones( const int )
{
    // A moved or removed zone can leave the queried level.
    for( const auto &cache : caches ) {
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->zone_vehicles ) {
            if( veh->zones_dirty ) {
                return true;
            }
        }
    }
    return false;
}

std::vector<zone_data *> map::get_vehicle_zones( const int zlev )
{
    std::vector<zone_data *> veh_zones;
    bool rebuild = false;
    std::set<vehicle *> vehicles;
    for( const auto &cache : caches ) {
        if( cache ) {
            vehicles.insert( cache->zone_vehicles.begin(), cache->zone_vehicles.end() );
        }
    }
    for( vehicle *veh : vehicles ) {
        if( veh->refresh_zones() ) {
            rebuild = true;
        }
        for( auto &zone : veh->loot_zones ) {
            if( zone.second.get_start_point().z() == zlev ) {
                zone.second.set_vehicle_owner( *veh );
                veh_zones.emplace_back( &zone.second );
            }
        }
    }
    if( rebuild ) {
        zone_manager::get_manager().cache_vzones( this );
    }
    return veh_zones;
}

void map::register_vehicle_zone( vehicle *veh )
{
    level_cache &ch = get_cache( veh->sm_pos.z() );
    ch.zone_vehicles.insert( veh );
}

bool map::deregister_vehicle_zone( zone_data &zone ) const
{
    vehicle *owner = zone.get_vehicle_owner().get();
    for( const wrapped_vehicle &wrapped : const_cast<map *>( this )->get_vehicles() ) {
        if( wrapped.v == nullptr || ( owner != nullptr && wrapped.v != owner ) ) {
            continue;
        }
        for( auto it = wrapped.v->loot_zones.begin(); it != wrapped.v->loot_zones.end(); ++it ) {
            if( &zone == &it->second ) {
                wrapped.v->loot_zones.erase( it );
                return true;
            }
        }
        if( owner != nullptr ) {
            return false;
        }
    }

    const tripoint_bub_ms pos = get_bub( zone.get_start_point() );
    if( const std::optional<vpart_reference> vp = veh_at( pos ).cargo() ) {
        vehicle &veh = vp->vehicle();
        auto bounds = veh.loot_zones.equal_range( vp->mount_pos3() );
        for( auto it = bounds.first; it != bounds.second; it++ ) {
            if( &zone == &( it->second ) ) {
                veh.loot_zones.erase( it );
                return true;
            }
        }
    }
    return false;
}

std::set<tripoint_bub_ms> map::get_moving_vehicle_targets( const Creature &z, int max_range )
{
    const tripoint_bub_ms zpos( z.pos_bub() );
    std::set<tripoint_bub_ms> priority;
    std::set<tripoint_bub_ms> visible;
    // Iterate the per-z-level cached vehicle sets directly instead of calling
    // get_vehicles(), which rebuilds a full VehicleList by scanning every
    // submap and constructing a wrapped_vehicle (with pos_bub()) for every
    // vehicle. This function is called by monster AI for (potentially) every
    // monster every turn, and almost always finds no moving vehicles, so the
    // list construction was a major hotspot (map::get_vehicles topped a CPU
    // profile at ~15%). The cached vehicle_list gives the same set of vehicles
    // without the rebuild cost.
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *cache = get_cache_lazy( zlev );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            if( !veh->is_moving() ) {
                continue;
            }
            if( veh->get_driver( *this ) != nullptr &&
                z.attitude_to( *veh->get_driver( *this ) ) != Creature::Attitude::HOSTILE ) {
                continue;
            }
            const tripoint_bub_ms veh_pos = veh->pos_bub( *this );
            if( std::abs( veh_pos.z() - zpos.z() ) > fov_3d_z_range ) {
                continue;
            }
            if( rl_dist( zpos, veh_pos ) > max_range + 40 ) {
                continue; // coarse distance filter, 40 = ~24 * sqrt(2) - rough max diameter of a vehicle
            }
            for( const vpart_reference &vpr : veh->get_all_parts() ) {
                const tripoint_bub_ms vppos = vpr.pos_bub( *this );
                if( rl_dist( zpos, vppos ) > max_range ) {
                    continue;
                }
                if( !z.sees( *this, vppos ) ) {
                    continue;
                }
                if( vpr.has_feature( VPFLAG_CONTROLS ) ||
                    vpr.has_feature( VPFLAG_ENGINE ) ||
                    vpr.has_feature( VPFLAG_WHEEL ) ) {
                    priority.emplace( vppos );
                } else {
                    visible.emplace( vppos );
                }
            }
        }
    }
    return !priority.empty() ? priority : visible;
}

// 3D vehicle functions

VehicleList map::get_vehicles( const tripoint_bub_ms &start, const tripoint_bub_ms &end )
{
    const int chunk_sx = std::max( 0, ( start.x() / SEEX ) - 1 );
    const int chunk_ex = std::min( my_MAPSIZE - 1, ( end.x() / SEEX ) + 1 );
    const int chunk_sy = std::max( 0, ( start.y() / SEEY ) - 1 );
    const int chunk_ey = std::min( my_MAPSIZE - 1, ( end.y() / SEEY ) + 1 );
    const int chunk_sz = start.z();
    const int chunk_ez = end.z();
    VehicleList vehs;

    for( int cx = chunk_sx; cx <= chunk_ex; ++cx ) {
        for( int cy = chunk_sy; cy <= chunk_ey; ++cy ) {
            for( int cz = chunk_sz; cz <= chunk_ez; ++cz ) {
                submap *current_submap = get_submap_at_grid( tripoint_rel_sm{ cx, cy, cz } );
                if( current_submap == nullptr ) {
                    debugmsg( "Tried to process vehicle at (%d,%d,%d) but the submap is not loaded", cx, cy, cz );
                    continue;
                }
                for( const auto &elem : current_submap->vehicles ) {
                    // Ensure the vehicle z-position is correct
                    elem->sm_pos.z() = cz;
                    wrapped_vehicle w;
                    w.v = elem.get();
                    w.pos = w.v->pos_bub( *this );
                    vehs.push_back( w );
                }
            }
        }
    }

    return vehs;
}

optional_vpart_position map::veh_at( const tripoint_abs_ms &p ) const
{
    return veh_at( get_bub( p ) );
}

optional_vpart_position map::veh_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) || !const_cast<map *>( this )->get_cache( p.z() ).get_veh_in_active_range() ) {
        return optional_vpart_position( std::nullopt );
    }

    int part_num = 1;
    vehicle *const veh = const_cast<map *>( this )->veh_at_internal( p, part_num );
    if( !veh ) {
        return optional_vpart_position( std::nullopt );
    }
    return optional_vpart_position( vpart_position( *veh, part_num ) );
}

const vehicle *map::veh_at_internal( const tripoint_bub_ms &p, int &part_num ) const
{
    // This function is called A LOT. Move as much out of here as possible.
    const level_cache &ch = get_cache( p.z() );
    if( !ch.get_veh_in_active_range() || !ch.get_veh_exists_at( p ) ) {
        part_num = -1;
        return nullptr; // Clear cache indicates no vehicle. This should optimize a great deal.
    }

    std::pair<vehicle *, int> ret = ch.get_veh_cached_parts( p );
    if( ret.first ) {
        part_num = ret.second;
        return ret.first;
    }

    debugmsg( "vehicle part cache indicated vehicle not found: %d %d %d", p.x(), p.y(), p.z() );
    part_num = -1;
    return nullptr;
}


vehicle *map::veh_at_internal( const tripoint_bub_ms &p, int &part_num )
{
    return const_cast<vehicle *>( const_cast<const map *>( this )->veh_at_internal( p, part_num ) );
}

void map::board_vehicle_part( vehicle &veh, const int part_idx, Character *p )
{
    if( p == nullptr ) {
        debugmsg( "map::board_vehicle_part: null player" );
        return;
    }
    if( part_idx < 0 || part_idx >= veh.part_count() ) {
        debugmsg( "map::board_vehicle_part: invalid part index %d", part_idx );
        return;
    }
    vehicle_part &part = veh.part( part_idx );
    if( !veh.can_stand_on_part( part_idx ) ) {
        debugmsg( "map::board_vehicle_part: part %d is not an available standing support", part_idx );
        return;
    }
    const tripoint_bub_ms part_pos = veh.bub_part_pos( *this, part_idx );
    if( part.has_flag( vp_flag::passenger_flag ) ) {
        Character *psg = veh.get_passenger( part_idx );
        if( psg == p && p->pos_abs() == veh.abs_part_pos( part_idx ) ) {
            p->in_vehicle = true;
            return;
        }
        if( psg != nullptr ) {
            debugmsg( "map::board_vehicle_part: %s failed to board passenger (%s) is already there",
                      p->get_name(), psg->get_name() );
            unboard_vehicle( vpart_reference( veh, part_idx ), psg );
        } else {
            part.remove_flag( vp_flag::passenger_flag );
            part.passenger_id = character_id();
        }
    }
    for( int idx = 0; idx < veh.part_count(); ++idx ) {
        if( idx == part_idx ) {
            continue;
        }
        vehicle_part &other = veh.part( idx );
        if( !other.removed && other.has_flag( vp_flag::passenger_flag ) &&
            other.passenger_id == p->getID() ) {
            other.remove_flag( vp_flag::passenger_flag );
            other.passenger_id = character_id();
        }
    }
    part.set_flag( vp_flag::passenger_flag );
    part.passenger_id = p->getID();
    veh.invalidate_mass();

    p->in_vehicle = true;
    p->setpos( *this, part_pos );
    if( p->is_avatar() ) {
        g->update_map( *p->as_avatar() );
    }
}

void map::board_vehicle( const tripoint_bub_ms &pos, Character *p )
{
    if( p == nullptr ) {
        debugmsg( "map::board_vehicle: null player" );
        return;
    }

    const optional_vpart_position ovp = veh_at( pos );
    if( ovp && ovp->vehicle().is_subtile() ) {
        vehicle &veh = ovp->vehicle();
        const int existing = veh.find_passenger_part( *p );
        if( existing >= 0 && veh.bub_part_pos( *this, existing ) == pos ) {
            board_vehicle_part( veh, existing, p );
            return;
        }
        int best_idx = -1;
        int best_score = -1;
        for( const int idx : veh.parts_at_world_tile( veh.part( ovp->part_index() ).precalc[0] ) ) {
            const vehicle_part &cand = veh.part( idx );
            if( !veh.can_stand_on_part( idx ) ) {
                continue;
            }
            const int score = ( cand.info().has_flag( VPFLAG_BOARDABLE ) ? 1 : 0 ) +
                              ( cand.has_flag( vp_flag::passenger_flag ) ? 0 : 2 );
            if( score > best_score ) {
                best_idx = idx;
                best_score = score;
            }
        }
        if( best_idx >= 0 ) {
            board_vehicle_part( veh, best_idx, p );
            return;
        }
    }

    const std::optional<vpart_reference> vp = ovp.part_with_feature( VPFLAG_BOARDABLE, true );
    if( !vp ) {
        avatar *player_character = p->as_avatar();
        if( player_character != nullptr &&
            player_character->grab_point.x() == 0 && player_character->grab_point.y() == 0 ) {
            debugmsg( "map::board_vehicle: vehicle with unbroken and BOARDABLE part not found" );
        }
        return;
    }
    board_vehicle_part( vp->vehicle(), vp->part_index(), p );
}

void map::unboard_vehicle( const vpart_reference &vp, Character *passenger, bool dead_passenger )
{
    // Mark the part as un-occupied regardless of whether there's a live passenger here.
    vp.part().remove_flag( vp_flag::passenger_flag );
    vp.part().passenger_id = character_id();
    vp.vehicle().invalidate_mass();

    if( !passenger ) {
        if( !dead_passenger ) {
            debugmsg( "map::unboard_vehicle: passenger not found" );
        }
        return;
    }
    passenger->in_vehicle = false;
    if( passenger->controlling_vehicle ) {
        // If the driver left, stop autodriving.
        vp.vehicle().stop_autodriving( false );
        // Only make vehicle go out of control if the driver is the one unboarding.
        vp.vehicle().skidding = true;
    }
    passenger->controlling_vehicle = false;
}

void map::unboard_vehicle( const tripoint_bub_ms &p, bool dead_passenger )
{
    const optional_vpart_position ovp = veh_at( p );
    Character *occupant = get_creature_tracker().creature_at<Character>( p );
    if( ovp && occupant != nullptr ) {
        const int psg_part = ovp->vehicle().find_passenger_part( *occupant );
        if( psg_part >= 0 ) {
            unboard_vehicle( vpart_reference( ovp->vehicle(), psg_part ), occupant, dead_passenger );
            return;
        }
    }
    const std::optional<vpart_reference> vp = ovp.part_with_feature( VPFLAG_BOARDABLE, false );
    if( !vp ) {
        if( occupant && occupant->in_vehicle ) {
            DebugLog( D_WARNING, D_MAP ) << "Clearing stale passenger state without a vehicle at " << p;
            occupant->in_vehicle = false;
            occupant->controlling_vehicle = false;
        } else {
            debugmsg( "map::unboard_vehicle: vehicle not found" );
        }
        return;
    }
    Character *passenger = vp->get_passenger();
    if( !passenger && occupant && occupant->in_vehicle ) {
        passenger = occupant;
    }
    unboard_vehicle( *vp, passenger, dead_passenger );
}

bool map::displace_vehicle( vehicle &veh, const tripoint_rel_ms &dp, const bool adjust_pos,
                            const std::set<int> &parts_to_move )
{
    const tripoint_abs_sm old_submap = veh.sm_pos;
    const tripoint_bub_ms src = veh.pos_bub( *this );
    // handle vehicle ramps
    int ramp_offset = 0;
    const bool in_flight = veh.flight_altitude() && north_america::elevation_active();
    if( adjust_pos && !in_flight ) {
        if( has_flag( ter_furn_flag::TFLAG_RAMP_UP, src + dp ) ) {
            ramp_offset += 1;
            veh.is_on_ramp = true;
        } else if( has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, src + dp ) ) {
            ramp_offset -= 1;
            veh.is_on_ramp = true;
        }
    }

    const tripoint_bub_ms dst =
        src + ( adjust_pos ? ( dp + tripoint( 0, 0, ramp_offset ) ) : tripoint_rel_ms::zero );

    if( !inbounds( src ) ) {
        add_msg_debug( debugmode::DF_MAP,
                       "map::displace_vehicle: coordinates out of bounds %d,%d,%d->%d,%d,%d",
                       src.x(), src.y(), src.z(), dst.x(), dst.y(), dst.z() );
        return false;
    }

    point_sm_ms src_offset;
    point_sm_ms dst_offset;
    submap *src_submap = get_submap_at( src, src_offset );
    submap *const dst_submap = get_submap_at( dst, dst_offset );
    if( src_submap == nullptr || dst_submap == nullptr ) {
        debugmsg( "Tried to displace vehicle at (%d,%d) but the submap is not loaded", src_offset.x(),
                  src_offset.y() );
        return true;
    }
    std::set<int> smzs;

    // first, let's find our position in current vehicles vector
    size_t our_i = 0;
    bool found = false;
    for( submap *&smap : grid ) {
        if( !smap ) {
            continue;
        }
        for( size_t i = 0; i < smap->vehicles.size(); i++ ) {
            if( smap->vehicles[i].get() == &veh ) {
                our_i = i;
                src_submap = smap;
                found = true;
                break;
            }
        }
        if( found ) {
            break;
        }
    }

    if( !found ) {
        add_msg_debug( debugmode::DF_MAP, "displace_vehicle [%s] failed", veh.name );
        return false;
    }

    // move the vehicle
    // don't let it go off grid
    if( !inbounds( dst ) ) {
        veh.stop( *this );
        // Silent debug
        dbg( D_ERROR ) << "map:displace_vehicle: Stopping vehicle, displaced dp=("
                       << dp.x() << ", " << dp.y() << ", " << dp.z() << ")";
        return true;
    }

    memory_clear_vehicle_points( veh );

    Character &player_character = get_player_character();
    // Need old coordinates to check for remote control
    const bool remote = veh.remote_controlled( player_character );

    // record every passenger and pet inside
    std::vector<rider_data> riders = veh.get_riders();

    bool need_update = false;
    int z_change = 0;
    // Move passengers and pets
    bool complete = false;
    creature_tracker &creatures = get_creature_tracker();
    // loop until everyone has moved or for each passenger
    for( size_t i = 0; !complete && i < riders.size(); i++ ) {
        complete = true;
        for( rider_data &r : riders ) {
            if( r.moved ) {
                continue;
            }
            const int prt = r.prt;
            if( !parts_to_move.empty() && parts_to_move.find( prt ) == parts_to_move.end() ) {
                r.moved = true;
                continue;
            }
            Creature *psg = r.psg;
            const tripoint_bub_ms part_pos = veh.bub_part_pos( *this, prt );
            if( psg == nullptr ) {
                debugmsg( "Empty passenger for part #%d at %s player at %s?",
                          prt, part_pos.to_string_writable(),
                          player_character.pos_bub( *this ).to_string_writable() );
                veh.part( prt ).remove_flag( vp_flag::passenger_flag );
                r.moved = true;
                continue;
            }

            if( psg->pos_bub() != part_pos ) {
                add_msg_debug( debugmode::DF_MAP, "Part/passenger position mismatch: part #%d at %s "
                               "passenger at %s", prt, part_pos.to_string_writable(),
                               psg->pos_bub( *this ).to_string_writable() );
            }
            const vehicle_part &veh_part = veh.part( prt );

            // ramps make everything super tricky
            int psg_offset_z = -ramp_offset;
            tripoint_rel_ms next_pos; // defaults to 0,0,0
            if( parts_to_move.empty() ) {
                next_pos = veh_part.precalc[1];
            }
            const tripoint_bub_ms chassis_point = src + dp + next_pos -
                                                  tripoint( 0, 0, veh_part.mount_level );
            if( !in_flight && has_flag( ter_furn_flag::TFLAG_RAMP_UP, chassis_point ) ) {
                psg_offset_z += 1;
            } else if( !in_flight && has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, chassis_point ) ) {
                psg_offset_z -= 1;
            }

            // Place passenger on the new part location
            tripoint_bub_ms psgp( dst + next_pos + tripoint( 0, 0, psg_offset_z ) );
            // Someone is in the way so try again (unless this is our own unchanged world tile
            // or a final co-rider overlap on a 0.125-tile compact cabin)
            Creature *blocking = creatures.creature_at( psgp );
            if( blocking != nullptr && blocking != psg ) {
                const bool blocking_is_rider = std::any_of( riders.begin(), riders.end(),
                [blocking]( const rider_data & rd ) {
                    return rd.psg == blocking && !rd.moved;
                } );
                const bool allow_colocated_char = veh.is_subtile() &&
                                                  psg->as_character() != nullptr &&
                                                  blocking->as_character() != nullptr &&
                                                  ( !blocking_is_rider || i + 1 == riders.size() );
                if( !allow_colocated_char ) {
                    complete = false;
                    continue;
                }
            }
            if( psg->is_avatar() ) {
                // If passenger is you, we need to update the map
                need_update = true;
                z_change = psgp.z() - part_pos.z();
            }

            // Riders and their supporting vehicle move together.  The vehicle
            // cache still describes the old position here, so checking gravity
            // now would drop monsters through the not-yet-moved deck.
            psg->setpos( *this, psgp, false );
            r.moved = true;
        }
    }

    veh.shed_loose_parts( trinary::SOME, this, &dst );
    smzs = veh.advance_precalc_mounts( dst_offset, this, src, dp, ramp_offset,
                                       adjust_pos, parts_to_move );
    veh.update_active_fakes();

    if( src_submap != dst_submap ) {
        dst_submap->ensure_nonuniform();
        veh.set_submap_moved( this, { dst.x() / SEEX, dst.y() / SEEY, dst.z() } );
        auto src_submap_veh_it = src_submap->vehicles.begin() + our_i;
        dst_submap->vehicles.push_back( std::move( *src_submap_veh_it ) );
        src_submap->vehicles.erase( src_submap_veh_it );
        invalidate_max_populated_zlev( dst.z() );
    }
    cache_vehicle_parts( veh );
    if( need_update ) {
        if( z_change ) {
            // update_map uses the bubble's z when repositioning the avatar.
            // Set it to the new seat level before refreshing the map.
            g->vertical_shift( player_character.posz() );
        }
        g->update_map( player_character, z_change != 0 );
    }

    if( z_change || src.z() != dst.z() ) {
        update_vehicle_list( dst_submap, dst.z() );
        // delete the vehicle from the source z-level vehicle cache set if it is no longer on
        // that z-level
        if( src.z() != dst.z() ) {
            level_cache &ch2 = get_cache( src.z() );
            for( const vehicle *elem : ch2.vehicle_list ) {
                if( elem == &veh ) {
                    ch2.vehicle_list.erase( &veh );
                    ch2.zone_vehicles.erase( &veh );
                    break;
                }
            }
        }
        veh.check_is_heli_landed( *this );
    }

    if( remote ) {
        // Has to be after update_map or coordinates won't be valid
        g->setremoteveh( &veh );
    }

    veh.zones_dirty = true; // invalidate zone positions

    for( int vsmz : smzs ) {
        on_vehicle_moved( dst.z() + vsmz );
    }
    refresh_vehicle_in_shared_views( veh, old_submap, src_submap );
    return true;
}

void map::level_vehicle( vehicle &veh )
{
    int cnt = 0;
    while( !veh.level_vehicle( *this ) && cnt < ( 2 * OVERMAP_DEPTH ) ) {
        cnt++;
    }
}

bool map::displace_water( const tripoint_bub_ms &p )
{
    // Check for shallow water
    if( has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ) {
        int dis_places = 0;
        int sel_place = 0;
        for( int pass = 0; pass < 2; pass++ ) {
            // we do 2 passes.
            // first, count how many non-water places around
            // then choose one within count and fill it with water on second pass
            if( pass != 0 ) {
                sel_place = rng( 0, dis_places - 1 );
                dis_places = 0;
            }
            for( const tripoint_bub_ms &temp : points_in_radius( p, 1 ) ) {
                if( temp != p
                    || impassable_ter_furn( temp )
                    || has_flag( ter_furn_flag::TFLAG_DEEP_WATER, temp ) ) {
                    continue;
                }
                if( has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ||
                    has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
                    continue;
                }
                if( pass != 0 && dis_places == sel_place ) {
                    ter_set( temp, ter_t_water_sh );
                    ter_set( temp, ter_t_dirt );
                    return true;
                }

                dis_places++;
            }
        }
    }
    return false;
}

// End of 3D vehicle

void map::set( const tripoint_bub_ms &p, const ter_id &new_terrain, const furn_id &new_furniture )
{
    furn_set( p, new_furniture );
    ter_set( p, new_terrain );
}

std::string map::name( const tripoint_bub_ms &p )
{
    return has_furn( p ) ? furnname( p ) : tername( p );
}

std::string map::disp_name( const tripoint_bub_ms &p )
{
    return string_format( _( "the %s" ), name( p ) );
}

std::string map::obstacle_name( const tripoint_bub_ms &p )
{
    if( const std::optional<vpart_reference> vp = veh_at( p ).obstacle_at_part() ) {
        return vp->info().name();
    }
    return name( p );
}

bool map::has_furn( const tripoint_bub_ms &p ) const
{
    return furn( p ) != furn_str_id::NULL_ID();
}

furn_id map::furn( const tripoint_bub_ms p ) const
{
    if( !inbounds( p ) ) {
        return furn_str_id::NULL_ID();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried process furniture at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return furn_str_id::NULL_ID();
    }

    return current_submap->get_furn( l );
}

template<typename Visitor>
void map::visit_tile_views( const tripoint_bub_ms &p, const Visitor &visit )
{
    visit( *this, p );
    if( !g || !g->multiplayer_session().has_regions() || !has_loaded_submap( p ) ) {
        return;
    }
    const submap *const storage = unsafe_get_submap_at( p );
    const tripoint_abs_ms absolute = get_abs( p );
    g->multiplayer_session().visit_resident_maps( reality_bubble(), [&]( map & view ) {
        const tripoint_bub_ms local = view.get_bub( absolute );
        if( &view != this && view.has_loaded_submap( local ) &&
            view.unsafe_get_submap_at( local ) == storage ) {
            visit( view, local );
        }
    } );
}

// Keep the native insertion order. In particular, changing between two
// emitting types should not add a second chance to emit on the same tick.
static void update_tile_index( std::vector<tripoint_bub_ms> &locations,
                               const tripoint_bub_ms &p, bool present )
{
    if( !present ) {
        locations.erase( std::remove( locations.begin(), locations.end(), p ), locations.end() );
    } else if( std::find( locations.begin(), locations.end(), p ) == locations.end() ) {
        locations.push_back( p );
    }
}

bool map::furn_set( const tripoint_bub_ms &p, const furn_id &new_furniture, const bool furn_reset,
                    bool avoid_creatures, bool allow_on_open_air )
{
    if( !inbounds( p ) ) {
        debugmsg( "map::furn_set %s out of bounds", p.to_string() );
        return false;
    }
    if( avoid_creatures ) {
        Creature *c = get_creature_tracker().creature_at( get_abs( p ), true );
        if( c ) {
            return false;
        }
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set furniture at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    const furn_id &new_target_furniture = new_furniture == furn_f_clear ? furn_str_id::NULL_ID() :
                                          new_furniture;
    const furn_id old_id = current_submap->get_furn( l );
    if( old_id == new_target_furniture ) {
        // Nothing changed
        return true;
    }

    if( !mapgen_in_progress ) {
        // TODO: Consider evaluating whether this is a "meaningful" adjustment instead of just any edit.
        current_submap->player_adjusted_map = true;
    }
    current_submap->set_furn( l, new_target_furniture );
    current_submap->set_map_damage( point_sm_ms( l ), 0 );
    clear_original_terrain_at( p );

    // Set the dirty flags
    const furn_t &old_f = old_id.obj();
    const furn_t &new_f = new_target_furniture.obj();

    bool result = true;

    if( !allow_on_open_air && current_submap->is_open_air( l ) &&
        !new_f.has_flag( ter_furn_flag::TFLAG_ALLOW_ON_OPEN_AIR ) &&
        !new_f.has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) &&
        new_target_furniture != furn_str_id::NULL_ID() ) {
        const ter_id &current_ter = current_submap->get_ter( l );
        debugmsg( "Setting furniture %s at %s where terrain is %s (which is_open_air)\n"
                  "If this is intentional, set the ALLOW_ON_OPEN_AIR flag on the furniture",
                  new_target_furniture.id().str(), p.to_string(), current_ter.id().str() );
        result = false;
    }

    if( new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        const ter_id soil = current_submap->get_ter( l );
        if( north_america::canonical_soil( soil ) == ter_t_dirtmound ) {
            ter_set( p, north_america::planted_soil( soil ) );
        }
    }

    // A removed/replaced cell is no longer the held object, even if a later
    // operation puts the same furniture type back. Native dragging explicitly
    // transfers only its operator's hold to the destination after the move.
    if( !mapgen_in_progress && this == &get_map() ) {
        const auto invalidate = [&]( Character & who ) {
            if( who.get_grab_type() != object_type::FURNITURE ) {
                return;
            }
            who.invalidate_grabbed_furniture( get_abs( p ) );
            if( !furn_reset && who.pos_bub() + who.grab_point == p && !new_f.is_movable() ) {
                who.add_msg_if_player( _( "The %s you were grabbing is destroyed!" ), old_f.name() );
                who.grab( object_type::NONE );
            }
        };
        invalidate( get_avatar() );
        for( npc &who : g->all_npcs() ) {
            invalidate( who );
        }
    }
    // If a creature was crushed under a rubble -> free it
    if( old_id == furn_f_rubble && new_target_furniture == furn_str_id::NULL_ID() ) {
        Creature *c = get_creature_tracker().creature_at( p );
        if( c ) {
            c->remove_effect( effect_crushed );
        }
    }
    visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
        view.refresh_furniture_cache( local, old_f, new_f );
    } );
    avatar &player_character = get_avatar();
    if( player_character.sees( *this, p ) ) {
        player_character.memorize_clear_decoration( get_abs( p ), "f_" );
    }
    if( ( old_f.movecost < 0 ) != ( new_f.movecost < 0 ) ||
        old_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        new_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        get_creature_tracker().invalidate_reachability_cache();
    }
    support_dirty( p );
    support_dirty( p + tripoint::above );

    return result;
}

void map::refresh_furniture_cache( const tripoint_bub_ms &p, const furn_t &old_f,
                                   const furn_t &new_f )
{
    if( !old_f.emissions.empty() || !new_f.emissions.empty() ) {
        update_tile_index( field_furn_locs, p, !new_f.emissions.empty() );
    }
    if( old_f.has_flag( ter_furn_flag::TFLAG_PLANT ) != new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        if( new_f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
            crop_locs.insert( p );
        } else {
            crop_locs.erase( p );
        }
    }
    if( old_f.transparent != new_f.transparent ||
        old_f.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) != new_f.has_flag(
            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
        set_transparency_cache_dirty( p );
        set_seen_cache_dirty( p );
    }

    if( old_f.light_emitted != new_f.light_emitted ||
        old_f.light_color != new_f.light_color ) {
        set_lightmap_cache_dirty( p.z() );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_INDOORS ) != new_f.has_flag(
            ter_furn_flag::TFLAG_INDOORS ) ) {
        set_outside_cache_dirty( p.z() );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) != new_f.has_flag(
            ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        set_floor_cache_dirty( p.z() );
        set_seen_cache_dirty( p );
    }

    if( old_f.has_flag( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) != new_f.has_flag(
            ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) ) {
        set_floor_cache_dirty( p.z() + 1 );
    }

    invalidate_max_populated_zlev( p.z() );

    memory_cache_dec_set_dirty( p, true );
    set_pathfinding_cache_dirty( p );
    set_draw_points_cache_dirty();
}

bool map::can_move_furniture( const tripoint_bub_ms &pos, Character *you ) const
{
    if( !you ) {
        return false;
    }
    const furn_t &furniture_type = furn( pos ).obj();
    int required_str = furniture_type.move_str_req;

    // Object can not be moved (or nothing there)
    if( required_str < 0 ) {
        return false;
    }

    ///\EFFECT_STR determines what furniture the player can move
    int adjusted_str = you->get_str();
    if( you->is_mounted() ) {
        auto *mons = you->mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) && mons->mech_str_addition() != 0 ) {
            adjusted_str = mons->mech_str_addition();
        }
    }
    return adjusted_str >= required_str;
}

std::string map::furnname( const tripoint_bub_ms &p )
{
    const furn_t &f = furn( p ).obj();
    if( f.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        // Can't use item_stack::only_item() since there might be fertilizer
        map_stack items = i_at( p );
        const map_stack::iterator seed = std::find_if( items.begin(), items.end(), is_primary_crop_seed );
        if( seed == items.end() ) {
            debugmsg( "Missing seed for plant at (%d, %d, %d)", p.x(), p.y(), p.z() );
            return "null";
        }
        const std::string &plant = seed->get_plant_name();
        return string_format( "%s (%s)", f.name(), plant );
    } else {
        return f.name();
    }
}

/*
 * Get the terrain integer id. This is -not- a number guaranteed to remain
 * the same across revisions; it is a load order, and can change when mods
 * are loaded or removed. The old t_floor style constants will still work but
 * are -not- guaranteed; if a mod removes t_lava, t_lava will equal t_null;
 * New terrains added to the core game generally do not need this, it's
 * retained for high performance comparisons, save/load, and gradual transition
 * to string terrain.id
 */
ter_id map::ter( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return ter_str_id::NULL_ID().id();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) of submap of (%d,%d,%d) but the submap is not loaded.  my_MAPSIZE: %d",
                  l.x(), l.y(), p.x(), p.y(), p.z(), my_MAPSIZE );
        return ter_str_id::NULL_ID().id();
    }

    return current_submap->get_ter( l );
}

int map::get_map_damage( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_map_damage for unloaded submap" );
        return 0;
    }
    return current_submap->get_map_damage( l );
}

bool map::has_original_terrain_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called has_original_terrain_at for unloaded submap" );
        return false;
    }
    return current_submap->has_original_ter( l );
}

ter_id map::get_original_terrain_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return ter_id();
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_original_terrain_at for unloaded submap" );
        return ter_id();
    }
    return current_submap->get_original_ter( l );
}

void map::set_original_terrain_at( const tripoint_bub_ms &p, const ter_id &t )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->set_original_ter( l, t );
}

void map::clear_original_terrain_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called clear_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->clear_original_ter( l );
}

void map::set_map_damage( const tripoint_bub_ms &p, int dmg )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_map_damage for unloaded submap" );
        return;
    }
    current_submap->set_map_damage( l, dmg );
}

const graded_surface *map::get_surface_grade( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms offset;
    const submap *sm = unsafe_get_submap_at( p, offset );
    return sm ? sm->get_grade( offset ) : nullptr;
}

void map::set_surface_grade( const tripoint_bub_ms &p, graded_surface grade )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms offset;
    if( submap *sm = unsafe_get_submap_at( p, offset ) ) {
        sm->set_grade( offset, grade );
    }
}

const terrain_growth_state *map::get_terrain_growth( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    return current_submap == nullptr ? nullptr : current_submap->get_terrain_growth( l );
}

void map::set_terrain_growth( const tripoint_bub_ms &p, const terrain_growth_state &state )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->set_terrain_growth( l, state );
    }
}

void map::clear_terrain_growth( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->clear_terrain_growth( l );
    }
}

bool map::has_wall_surface( const tripoint_bub_ms &p ) const
{
    const ter_id id = ter( p );
    if( !id ) {
        return false;
    }
    const ter_t &t = id.obj();
    if( t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
        t.has_flag( "TREE" ) || t.has_flag( "SHRUB" ) ) {
        return false;
    }
    const auto door_or_window = [&t] {
        if( t.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
            t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || !t.open.is_null() ||
            t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR ) ||
            t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED ) ||
            t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED ) ||
            ( t.has_flag( ter_furn_flag::TFLAG_LOCKED ) &&
              !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) )
        {
            return true;
        }
        static const std::string broken_reinforced( "BARRICADABLE_DOOR_REINFORCED_DAMAGED" );
        return t.has_flag( broken_reinforced );
    };
    static const int wall_group = get_connect_group( "WALL" ).index;
    const bool joins_wall_line = t.connect_to_groups.test( wall_group );
    const auto wall_opening = [&] {
        if( t.has_flag( ter_furn_flag::TFLAG_WINDOW ) ||
            t.has_flag( ter_furn_flag::TFLAG_DOOR ) || t.movecost <= 0 ||
            t.has_flag( ter_furn_flag::TFLAG_WALL ) ||
            t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) || !joins_wall_line )
        {
            return false;
        }
        return !t.close.is_null() ||
        ( t.has_flag( ter_furn_flag::TFLAG_FLAT ) &&
          t.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) );
    };
    const bool panel = door_or_window() || wall_opening();
    if( panel ) {
        return true;
    }
    if( t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) {
        static constexpr std::array<std::string_view, 7> ground_ids = {{
                "t_sewage_pipe", "t_nl_sewage_pipe", "t_nl_sewage_pipe_border",
                "t_LIXA_tube", "t_LIXA_unfolded_tube", "t_LIXA_unfolded_tube_broken",
                "t_gutter"
            }
        };
        static constexpr std::array<std::string_view, 4> roof_ids = {{
                "t_gutter_drop", "t_gutter_downspout",
                "t_vitrified_gutter_drop", "t_vitrified_downspout"
            }
        };
        const std::string_view terrain_id( t.id.str() );
        const bool flat = std::find( ground_ids.begin(), ground_ids.end(),
                                     terrain_id ) != ground_ids.end() ||
                          ( p.z() > 0 && std::find( roof_ids.begin(), roof_ids.end(),
                                  terrain_id ) != roof_ids.end() );
        return !flat;
    }
    static constexpr std::array<std::string_view, 2> upright_equipment = {{
            "t_monkey_bars", "t_slide"
        }
    };
    const std::string_view terrain_id( t.id.str() );
    return std::find( upright_equipment.begin(), upright_equipment.end(),
                      terrain_id ) == upright_equipment.end() && t.movecost == 0;
}

uint8_t map::get_known_connections( const tripoint_bub_ms &p,
                                    const std::bitset<NUM_TERCONN> &connect_group,
                                    const std::map<tripoint_bub_ms, ter_id> &override,
                                    const bool include_wall_surfaces ) const
{
    if( connect_group.none() ) {
        return 0;
    }

    const level_cache &ch = access_cache( p.z() );
    uint8_t val = 0;
    std::function<bool( const tripoint_bub_ms & )> is_memorized;
    avatar &player_character = get_avatar();
#ifdef TILES
    if( use_tiles ) {
        is_memorized =
        [&]( const tripoint_bub_ms & q ) {
            return !player_character.get_memorized_tile( get_abs( q ) ).get_ter_id().empty();
        };
    } else {
#endif
        is_memorized =
        [&]( const tripoint_bub_ms & q ) {
            return player_character.get_memorized_tile( get_abs( q ) ).symbol != 0;
        };
#ifdef TILES
    }
#endif

    const bool overridden = override.find( p ) != override.end();
    const bool is_transparent = ch.transparency_cache[p.x()][p.y()] > LIGHT_TRANSPARENCY_SOLID;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms neighbour = p + offsets[i];
        if( !inbounds( neighbour ) ) {
            continue;
        }
        const auto neighbour_override = override.find( neighbour );
        const bool neighbour_overridden = neighbour_override != override.end();
        // if there's some non-memory terrain to show at the neighboring tile
        const bool may_connect = neighbour_overridden ||
                                 get_visibility( ch.visibility_cache[neighbour.x()][neighbour.y()],
                                         get_visibility_variables_cache() ) == visibility_type::CLEAR ||
                                 ( include_wall_surfaces &&
                                   ch.floor_blocked_seen_cache[neighbour.x()][neighbour.y()] > 0.0f &&
                                   has_wall_surface( neighbour ) ) ||
                                 // or if an actual center tile is transparent or next to a memorized tile
                                 ( !overridden && ( is_transparent || is_memorized( neighbour ) ) );
        if( may_connect ) {
            const ter_t &neighbour_terrain = neighbour_overridden ?
                                             neighbour_override->second.obj() : ter( neighbour ).obj();
            if( neighbour_terrain.in_connect_groups( connect_group ) ) {
                val += 1 << i;
            }
        }
    }

    return val;
}

uint8_t map::get_known_rotates_to( const tripoint_bub_ms &p,
                                   const std::bitset<NUM_TERCONN> &rotate_to_group,
                                   const std::map<tripoint_bub_ms, ter_id> &override ) const
{
    if( rotate_to_group.none() ) {
        return CHAR_MAX;
    }

    uint8_t val = 0;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms neighbour = p + offsets[i];
        if( !inbounds( neighbour ) ) {
            continue;
        }
        const auto neighbour_override = override.find( neighbour );
        const bool neighbour_overridden = neighbour_override != override.end();

        const ter_t &neighbour_terrain = neighbour_overridden ?
                                         neighbour_override->second.obj() : ter( neighbour ).obj();
        if( neighbour_terrain.in_connect_groups( rotate_to_group ) ) {
            val += 1 << i;
        }
    }

    return val;
}

uint8_t map::get_known_connections_f( const tripoint_bub_ms &p,
                                      const std::bitset<NUM_TERCONN> &connect_group,
                                      const std::map<tripoint_bub_ms, furn_id> &override ) const
{
    if( connect_group.none() ) {
        return 0;
    }

    const level_cache &ch = access_cache( p.z() );
    uint8_t val = 0;
    std::function<bool( const tripoint_bub_ms & )> is_memorized;
    avatar &player_character = get_avatar();
#ifdef TILES
    if( use_tiles ) {
        is_memorized = [&]( const tripoint_bub_ms & q ) {
            return !player_character.get_memorized_tile( get_abs( q ) ).get_dec_id().empty();
        };
    } else {
#endif
        is_memorized = [&]( const tripoint_bub_ms & q ) {
            return player_character.get_memorized_tile( get_abs( q ) ).symbol != 0;
        };
#ifdef TILES
    }
#endif

    const bool overridden = override.find( p ) != override.end();
    const bool is_transparent = ch.transparency_cache[p.x()][p.y()] > LIGHT_TRANSPARENCY_SOLID;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms pt = p + offsets[i];
        if( !inbounds( pt ) ) {
            continue;
        }
        const auto neighbour_override = override.find( pt );
        const bool neighbour_overridden = neighbour_override != override.end();
        // if there's some non-memory terrain to show at the neighboring tile
        const bool may_connect = neighbour_overridden ||
                                 get_visibility( ch.visibility_cache[pt.x()][pt.y()],
                                         get_visibility_variables_cache() ) ==
                                 visibility_type::CLEAR ||
                                 // or if an actual center tile is transparent or
                                 // next to a memorized tile
                                 ( !overridden && ( is_transparent || is_memorized( pt ) ) );
        if( may_connect ) {
            const furn_t &neighbour_furn = neighbour_overridden ?
                                           neighbour_override->second.obj() : furn( pt ).obj();
            if( neighbour_furn.in_connect_groups( connect_group ) ) {
                val += 1 << i;
            }
        }
    }

    return val;
}

uint8_t map::get_known_rotates_to_f( const tripoint_bub_ms &p,
                                     const std::bitset<NUM_TERCONN> &rotate_to_group,
                                     const std::map<tripoint_bub_ms, ter_id> &override,
                                     const std::map<tripoint_bub_ms, furn_id> &override_f ) const
{
    if( rotate_to_group.none() ) {
        return CHAR_MAX;
    }

    uint8_t val = 0;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms pt = p + offsets[i];
        if( !inbounds( pt ) ) {
            continue;
        }
        const auto neighbour_override = override.find( pt );
        const bool neighbour_overridden = neighbour_override != override.end();

        const auto neighbour_override_f = override_f.find( pt );
        const bool neighbour_overridden_f = neighbour_override_f != override_f.end();

        const ter_t &neighbour = neighbour_overridden ?
                                 neighbour_override->second.obj() : ter( pt ).obj();

        const furn_t &neighbour_f = neighbour_overridden_f ?
                                    neighbour_override_f->second.obj() : furn( pt ).obj();

        if( neighbour.in_connect_groups( rotate_to_group ) ||
            neighbour_f.in_connect_groups( rotate_to_group ) ) {
            val += 1 << i;
        }
    }

    return val;
}

// ---------------------------------------------------------------------------
// Sim-side tile orientation helpers — Stage 1 of sim/render decoupling.
// Verbatim logic extracted from cata_tiles.cpp.  The three map-querying
// functions (get_connect_values, get_furn_connect_values,
// get_terrain_orientation) call get_map() just as the cata_tiles originals
// did; static members have no implicit this, so get_map() is the right call.
// The four pure-math helpers (get_rotation_and_subtile + 3 rotation helpers)
// have no map dependency and could live anywhere — they are map:: members
// only to give them a natural home without a new header.
// ---------------------------------------------------------------------------

void map::get_rotation_and_subtile( const char val, const char rot_to, int &rotation,
                                    int &subtile )
{
    const bool no_rotation = rot_to == CHAR_MAX;
    switch( val ) {
        case 0:
            subtile = unconnected;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = get_rotation_unconnected( rot_to );
            break;
        case 15:
            subtile = center;
            rotation = 0;
            break;
        case 8:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 2;
                break;
            }
            rotation = 2 + 4 * get_rotation_edge_ns( rot_to );
            break;
        case 4:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 1;
                break;
            }
            rotation = 1 + 4 * get_rotation_edge_ew( rot_to );
            break;
        case 2:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 3;
                break;
            }
            rotation = 3 + 4 * get_rotation_edge_ew( rot_to );
            break;
        case 1:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = 4 * get_rotation_edge_ns( rot_to );
            break;
        case 9:
            subtile = edge;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = 2 * get_rotation_edge_ns( rot_to );
            break;
        case 6:
            subtile = edge;
            if( no_rotation ) {
                rotation = 1;
                break;
            }
            rotation = 1 + 2 * get_rotation_edge_ew( rot_to );
            break;
        case 12:
            subtile = corner;
            rotation = 2;
            break;
        case 10:
            subtile = corner;
            rotation = 3;
            break;
        case 3:
            subtile = corner;
            rotation = 0;
            break;
        case 5:
            subtile = corner;
            rotation = 1;
            break;
        case 14:
            subtile = t_connection;
            rotation = 2;
            break;
        case 11:
            subtile = t_connection;
            rotation = 3;
            break;
        case 7:
            subtile = t_connection;
            rotation = 0;
            break;
        case 13:
            subtile = t_connection;
            rotation = 1;
            break;
    }
}

int map::get_rotation_edge_ns( const char rot_to )
{
    if( ( rot_to & static_cast<int>( NEIGHBOUR::EAST ) ) == static_cast<int>( NEIGHBOUR::EAST ) ) {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::WEST ) ) == static_cast<int>( NEIGHBOUR::WEST ) ) {
            return 2;
        } else {
            return 1;
        }
    } else {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::WEST ) ) == static_cast<int>( NEIGHBOUR::WEST ) ) {
            return 0;
        } else {
            return 3;
        }
    }
}

int map::get_rotation_edge_ew( const char rot_to )
{
    if( ( rot_to & static_cast<int>( NEIGHBOUR::NORTH ) ) == static_cast<int>( NEIGHBOUR::NORTH ) ) {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::SOUTH ) ) == static_cast<int>( NEIGHBOUR::SOUTH ) ) {
            return 2;
        } else {
            return 1;
        }
    } else {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::SOUTH ) ) == static_cast<int>( NEIGHBOUR::SOUTH ) ) {
            return 0;
        } else {
            return 3;
        }
    }
}

int map::get_rotation_unconnected( const char rot_to )
{
    int rotation = 0;
    switch( rot_to ) {
        case 0:
            rotation = 15;
            break;
        case 15:
            rotation = 12;
            break;
        case static_cast<int>( NEIGHBOUR::NORTH ):
            rotation = 2;
            break;
        case static_cast<int>( NEIGHBOUR::EAST ):
            rotation = 1;
            break;
        case static_cast<int>( NEIGHBOUR::SOUTH ):
            rotation = 0;
            break;
        case static_cast<int>( NEIGHBOUR::WEST ):
            rotation = 3;
            break;
        case 10:
            rotation = 6;
            break;
        case 3:
            rotation = 5;
            break;
        case 5:
            rotation = 4;
            break;
        case 12:
            rotation = 7;
            break;
        case 14:
            rotation = 10;
            break;
        case 11:
            rotation = 9;
            break;
        case 7:
            rotation = 8;
            break;
        case 13:
            rotation = 11;
            break;
        case 9:
            rotation = 14;
            break;
        case 6:
            rotation = 13;
            break;
    }
    return rotation;
}

void map::get_connect_values( const tripoint_bub_ms &p, int &subtile, int &rotation,
                              const std::bitset<NUM_TERCONN> &connect_group,
                              const std::bitset<NUM_TERCONN> &rotate_to_group,
                              const std::map<tripoint_bub_ms, ter_id> &ter_override,
                              const bool include_wall_surfaces )
{
    map &here = get_map();
    uint8_t connections = here.get_known_connections( p, connect_group, ter_override,
                          include_wall_surfaces );
    uint8_t rotation_targets = here.get_known_rotates_to( p, rotate_to_group, ter_override );
    get_rotation_and_subtile( connections, rotation_targets, rotation, subtile );
}

void map::get_furn_connect_values( const tripoint_bub_ms &p, int &subtile, int &rotation,
                                   const std::bitset<NUM_TERCONN> &connect_group,
                                   const std::bitset<NUM_TERCONN> &rotate_to_group,
                                   const std::map<tripoint_bub_ms, furn_id> &furn_override )
{
    map &here = get_map();
    uint8_t connections = here.get_known_connections_f( p, connect_group, furn_override );
    uint8_t rotation_targets = here.get_known_rotates_to_f( p, rotate_to_group, {}, {} );
    get_rotation_and_subtile( connections, rotation_targets, rotation, subtile );
}

void map::get_terrain_orientation( const tripoint_bub_ms &p, int &rota, int &subtile,
                                   const std::map<tripoint_bub_ms, ter_id> &ter_override,
                                   const std::array<bool, 5> &invisible,
                                   const std::bitset<NUM_TERCONN> &rotate_group )
{
    map &here = get_map();
    const bool overridden = ter_override.find( p ) != ter_override.end();
    const auto ter = [&]( const tripoint_bub_ms & q, const bool invis ) -> ter_str_id {
        const auto override_it = ter_override.find( q );
        return override_it != ter_override.end() ? override_it->second.id() :
        ( !overridden || !invis ) ? here.ter( q ).id() : ter_str_id::NULL_ID();
    };

    const ter_id &tid = ter( p, invisible[0] );
    if( tid == ter_str_id::NULL_ID() ) {
        subtile = 0;
        rota = 0;
        return;
    }

    const std::array<ter_id, 4> neighborhood = {
        ter( p + point::south, invisible[1] ),
        ter( p + point::east,  invisible[2] ),
        ter( p + point::west,  invisible[3] ),
        ter( p + point::north, invisible[4] )
    };

    char val = 0;
    for( int i = 0; i < 4; ++i ) {
        if( neighborhood[i] == tid ) {
            val += 1 << i;
        }
    }

    uint8_t rotation_targets = here.get_known_rotates_to( p, rotate_group, {} );
    get_rotation_and_subtile( val, rotation_targets, rota, subtile );
}

void map::get_tile_values( const int t, const std::array<int, 4> &tn, int &subtile,
                           int &rotation, const char rotation_targets )
{
    std::array<bool, 4> connects;
    char val = 0;
    for( int i = 0; i < 4; ++i ) {
        connects[i] = ( tn[i] == t );
        if( connects[i] ) {
            val += 1 << i;
        }
    }
    get_rotation_and_subtile( val, rotation_targets, rotation, subtile );
}

void map::get_tile_values_with_ter(
    const tripoint_bub_ms &p, const int t, const std::array<int, 4> &tn, int &subtile, int &rotation,
    const std::bitset<NUM_TERCONN> &rotate_to_group )
{
    map &here = get_map();
    uint8_t rotation_targets = here.get_known_rotates_to_f( p, rotate_to_group, {} );
    //check if furniture should connect to itself
    if( here.has_flag( ter_furn_flag::TFLAG_NO_SELF_CONNECT, p ) ||
        here.has_flag( ter_furn_flag::TFLAG_ALIGN_WORKBENCH, p ) ) {
        //if we don't ever connect to ourself just return unconnected to be used further
        get_rotation_and_subtile( 0, rotation_targets, rotation, subtile );
    } else {
        //if we do connect to ourself (tables, counters etc.) calculate based on neighbours
        get_tile_values( t, tn, subtile, rotation, rotation_targets );
    }
    // calculate rotation for unconnected tiles based on surrounding walls
    // if not any rotates_to neighbours
    if( subtile == unconnected && ( rotation_targets == 0 || rotation_targets == CHAR_MAX ) ) {
        int val = 0;
        bool use_furniture = false;

        if( here.has_flag( ter_furn_flag::TFLAG_ALIGN_WORKBENCH, p ) ) {
            for( int i = 0; i < 4; ++i ) {
                // align to furniture that has the workbench quality
                const tripoint_bub_ms &pt = p + four_adjacent_offsets[i];
                if( here.has_furn( pt ) && here.furn( pt ).obj().workbench ) {
                    val += 1 << i;
                    use_furniture = true;
                }
            }
        }
        // if still unaligned, try aligning to walls
        if( val == 0 ) {
            for( int i = 0; i < 4; ++i ) {
                const tripoint_bub_ms &pt = p + four_adjacent_offsets[i];
                if( here.has_flag( ter_furn_flag::TFLAG_WALL, pt ) ||
                    here.has_flag( ter_furn_flag::TFLAG_WINDOW, pt ) ||
                    here.has_flag( ter_furn_flag::TFLAG_DOOR, pt ) ) {
                    val += 1 << i;
                }
            }
        }

        switch( val ) {
            case 4:    // south wall
            case 14:   // north opening T
                rotation = 2;
                break;
            case 2:    // east wall
            case 6:    // southeast corner
            case 5:    // E/W corridor
            case 7:    // east opening T
                rotation = 1;
                break;
            case 8:    // west wall
            case 12:   // southwest corner
            case 13:   // west opening T
                rotation = 3;
                break;
            case 0:    // no walls
            case 1:    // north wall
            case 3:    // northeast corner
            case 9:    // northwest corner
            case 10:   // N/S corridor
            case 11:   // south opening T
            case 15:   // surrounded
            default:   // just in case
                rotation = rotate_to_group.none() ? 0 : 15;
                break;
        }

        //
        if( use_furniture ) {
            rotation = ( rotation + 2 ) % 4;
        }
    }
}

/*
 * Get the results of harvesting this tile's furniture or terrain
 */
const harvest_id &map::get_harvest( const tripoint_bub_ms &pos ) const
{
    const harvest_id &furn_harvest = furn( pos )->get_harvest();
    if( !furn_harvest.is_null() ) {
        return furn_harvest;
    }
    const ter_t &ground = ter( pos ).obj();
    if( ground.fruit_climate && has_local_fruit_climate( get_abs( pos ) ) ) {
        if( !ground.has_flag( ter_furn_flag::TFLAG_HARVESTED ) &&
            local_fruit_is_ripe( *ground.fruit_climate, get_abs( pos ), calendar::turn ) ) {
            return ground.fruit_climate->harvest;
        }
        return harvest_id::NULL_ID();
    }
    return ground.get_harvest();
}

const std::set<std::string> &map::get_harvest_names( const tripoint_bub_ms &pos ) const
{
    const furn_id &furn_here = furn( pos );
    if( furn_here->can_examine( pos ) ) {
        return furn_here->get_harvest_names();
    }
    if( ter( pos )->fruit_climate ) {
        static const std::set<std::string> unripe;
        const harvest_id &fruit = get_harvest( pos );
        return fruit.is_null() ? unripe : fruit->names();
    }
    return ter( pos )->get_harvest_names();
}

/*
 * Get the terrain transforms_into id (what will the terrain transforms into)
 */
ter_id map::get_ter_transforms_into( const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().transforms_into.id();
}

/**
 * Examines the tile pos, with character as the "examinator"
 * Casts Character to player because player/NPC split isn't done yet
 */
void map::examine( Character &you, const tripoint_bub_ms &pos ) const
{
    const furn_t furn_here = furn( pos ).obj();
    if( furn_here.can_examine( pos ) ) {
        furn_here.examine( dynamic_cast<Character &>( you ), pos );
    } else {
        ter( pos ).obj().examine( dynamic_cast<Character &>( you ), pos );
    }
}

bool map::is_harvestable( const tripoint_bub_ms &pos ) const
{
    const harvest_id &harvest_here = get_harvest( pos );
    return !harvest_here.is_null() && !harvest_here->empty();
}

/*
 * set terrain via string; this works for -any- terrain id
 */
bool map::ter_set( const tripoint_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    if( !inbounds( p ) ) {
        return false;
    }
    if( avoid_creatures ) {
        Creature *c = get_creature_tracker().creature_at( get_abs( p ), true );
        if( c ) {
            return false;
        }
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( tripoint_bub_ms( p ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return true;
    }
    const ter_id &old_id = current_submap->get_ter( l );
    if( old_id == new_terrain ) {
        // Nothing changed
        return false;
    }
    if( !mapgen_in_progress ) {
        // TODO: Consider evaluating whether this is a "meaningful" adjustment instead of just any edit.
        current_submap->player_adjusted_map = true;
    }
    current_submap->set_ter( l, new_terrain );
    current_submap->clear_terrain_growth( l );
    current_submap->set_map_damage( point_sm_ms( l ), 0 );
    // Clear any recorded original terrain when terrain is explicitly set here.
    clear_original_terrain_at( p );

    // Set the dirty flags
    const ter_t &old_t = old_id.obj();
    const ter_t &new_t = new_terrain.obj();

    if( current_submap->is_open_air( l ) ) {
        const furn_id &current_furn = current_submap->get_furn( l );
        if( current_furn != furn_str_id::NULL_ID() &&
            !current_furn->has_flag( ter_furn_flag::TFLAG_ALLOW_ON_OPEN_AIR ) ) {
            debugmsg( "Setting terrain %s at %s where furniture is %s.  Terrain is_open_air\n"
                      "If this is intentional, set the ALLOW_ON_OPEN_AIR flag on the furniture",
                      new_terrain.id().str(), p.to_string(), current_furn.id().str() );
        }
    }

    const trap_id placed_trap = current_submap->get_trap( l );
    visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
        view.refresh_terrain_cache( local, old_t, new_t, placed_trap );
    } );
    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        support_dirty( p );
    }

    const bool hidden_finite_source = !new_t.liquid_source_item_id.is_null() &&
                                      new_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                      !new_t.dries_to.is_empty() && !new_t.dries_to.is_null();
    const bool old_hidden_finite_source = !old_t.liquid_source_item_id.is_null() &&
                                          old_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                          !old_t.dries_to.is_empty() && !old_t.dries_to.is_null();
    const bool phase_transition = std::find( old_t.phase_targets.begin(), old_t.phase_targets.end(),
                                  new_terrain.id() ) != old_t.phase_targets.end();
    if( old_hidden_finite_source && !hidden_finite_source && !phase_transition ) {
        // Covering or replacing a finite water surface must not leave hidden
        // water that can reappear later.  Freezing is the exception: ice
        // keeps the stored amount for the eventual thaw.
        current_submap->set_finite_liquid( l, 0 );
    }
    if( hidden_finite_source ) {
        // Finite water surfaces keep their amount as hidden map state.  A
        // normal ground item would be drawn over the terrain and could be
        // picked up independently of the connected body of water.
        cata::colony<item> &items = current_submap->get_items( l );
        int legacy_charges = 0;
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == new_t.liquid_source_item_id ) {
                legacy_charges += std::max( 0, it->charges );
                it = items.erase( it );
            } else {
                ++it;
            }
        }
        if( !current_submap->has_finite_liquid( l ) ) {
            const int initial = legacy_charges > 0 ?
                                std::min( legacy_charges, new_t.liquid_source_count.second ) :
                                rng( new_t.liquid_source_count.first, new_t.liquid_source_count.second );
            current_submap->set_finite_liquid( l, initial );
        }
    } else if( !new_t.liquid_source_item_id.is_null() &&
               new_t.liquid_source_count != std::make_pair( 0, 0 ) ) {
        // Only initialize the finite liquid when this tile actually becomes a
        // finite water surface.  Re-setting the same terrain (or thawing back
        // to it) must not refill the tile, otherwise partially drained water
        // would be topped up.  Leftover empty liquid items (charges == 0, e.g.
        // from a tile that dried out) are dropped here so that re-flooding
        // starts from a clean item stack.
        bool has_liquid = false;
        cata::colony<item> &items = current_submap->get_items( l );
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == new_t.liquid_source_item_id ) {
                if( it->charges > 0 ) {
                    has_liquid = true;
                    ++it;
                } else {
                    it = items.erase( it );
                }
            } else {
                ++it;
            }
        }
        if( !has_liquid ) {
            item water( new_t.liquid_source_item_id, calendar::start_of_cataclysm );
            water.charges = rng( new_t.liquid_source_count.first, new_t.liquid_source_count.second );
            // A terrain's own configured finite liquid must actually exist on the tile.
            // Bypass the generic rule that rejects liquid items on SWIMMABLE tiles,
            // otherwise finite water on water surfaces could never be generated.
            add_item_impl( p, std::move( water ), 1, true );
        }
    }

    avatar &player_character = get_avatar();
    if( player_character.sees( *this, p ) ) {
        player_character.memorize_clear_decoration( get_abs( p ), "t_" );
    }

    if( ( old_t.movecost == 0 ) != ( new_t.movecost == 0 ) ) {
        get_creature_tracker().invalidate_reachability_cache();
    }
    support_dirty( p + tripoint::above );

    return true;
}

void map::refresh_terrain_cache( const tripoint_bub_ms &p, const ter_t &old_t,
                                 const ter_t &new_t, const trap_id &placed_trap )
{
    const trap_id old_trap = old_t.trap == tr_null ? placed_trap : old_t.trap;
    const trap_id new_trap = new_t.trap == tr_null ? placed_trap : new_t.trap;
    if( old_trap != new_trap ) {
        refresh_trap_cache( p, old_trap, new_trap );
    }
    if( !old_t.emissions.empty() || !new_t.emissions.empty() ) {
        update_tile_index( field_ter_locs, p, !new_t.emissions.empty() );
    }
    if( old_t.transparent != new_t.transparent ||
        old_t.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) != new_t.has_flag(
            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
        set_transparency_cache_dirty( p );
        set_seen_cache_dirty( p );
    }

    if( old_t.light_emitted != new_t.light_emitted ||
        old_t.light_color != new_t.light_color ) {
        set_lightmap_cache_dirty( p.z() );
    }

    if( old_t.has_flag( ter_furn_flag::TFLAG_INDOORS ) != new_t.has_flag(
            ter_furn_flag::TFLAG_INDOORS ) ) {
        set_outside_cache_dirty( p.z() );
    }

    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) != old_t.has_flag(
            ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        set_floor_cache_dirty( p.z() );
        set_seen_cache_dirty( p );
    }

    invalidate_max_populated_zlev( p.z() );
    memory_cache_dec_set_dirty( p, true );
    memory_cache_ter_set_dirty( p, true );
    set_pathfinding_cache_dirty( p );
    set_draw_points_cache_dirty();
}

void map::kill_creature( const tripoint_bub_ms &p, bool remove_corpse )
{
    Creature *tmp_critter = get_creature_tracker().creature_at( get_abs( p ), true );
    if( tmp_critter && !tmp_critter->is_avatar() ) {
        if( remove_corpse ) {
            if( monster *mon = tmp_critter->as_monster(); mon != nullptr ) {
                mon->death_drops = false;
                mon->no_corpse_quiet = true;

            } else if( npc *npc = tmp_critter->as_npc(); npc != nullptr ) {
                npc->death_drops = false;
                npc->quiet_death = true;
            }
        }
        tmp_critter->die( this, nullptr );
    }
}

std::string map::tername( const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().name();
}

std::string map::features( const tripoint_bub_ms &p ) const
{
    std::string result;
    const auto add = [&]( const std::string & text ) {
        if( !result.empty() ) {
            result += " ";
        }
        result += text;
    };
    const auto add_if = [&]( const bool cond, const std::string & text ) {
        if( cond ) {
            add( text );
        }
    };
    // This is used in an info window that is 46 characters wide, and is expected
    // to take up one line.  So, make sure it does that.
    // FIXME: can't control length of localized text.
    add_if( is_bashable( p ), _( "Smashable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ), json_flag_DIGGABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PLOWABLE, p ), json_flag_PLOWABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PHASE_BACK, p ), json_flag_PHASE_BACK->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_ROUGH, p ), _( "Rough." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_UNSTABLE, p ), _( "Unstable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_SHARP, p ), _( "Sharp." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_FLAT, p ), json_flag_FLAT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_EASY_DECONSTRUCT, p ),
            json_flag_EASY_DECONSTRUCT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_MOUNTABLE, p ), _( "Mountable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
            has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ||
            has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD, p ), _( "Flammable." ) );
    return result;
}

int map::move_cost_internal( const furn_t &furniture, const ter_t &terrain, const field &field,
                             const vehicle *veh,
                             const int vpart ) const
{
    if( terrain.movecost == 0 || ( furniture.id && furniture.movecost < 0 ) ||
        field.total_move_cost() < 0 ) {
        return 0;
    }

    if( veh != nullptr ) {
        const vpart_position vp( const_cast<vehicle &>( *veh ), vpart );
        return vp.get_movecost();
    }
    int movecost = std::max( terrain.movecost + field.total_move_cost(), 0 );

    if( furniture.id ) {
        if( furniture.has_flag( "BRIDGE" ) ) {
            movecost = 2 + std::max( furniture.movecost, 0 );
        } else {
            movecost += std::max( furniture.movecost, 0 );
        }
    }

    return movecost;
}

bool map::is_wall_adjacent( const tripoint_bub_ms &center ) const
{
    for( const tripoint_bub_ms &p : points_in_radius( center, 1 ) ) {
        if( p != center && impassable( p ) ) {
            return true;
        }
    }
    return false;
}

bool map::is_open_air( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        return false;
    }
    return current_submap->is_open_air( l );
}

// Move cost: 3D

int map::move_cost( const tripoint_bub_ms &p, const vehicle *ignored_vehicle,
                    const bool ignore_fields ) const
{
    // To save all of the bound checks and submaps fetching, we extract it
    // here instead of using furn(), field_at() and ter().
    if( !inbounds( p ) ) {
        return 0;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        return 0;
    }

    field static nofield;

    const furn_t &furniture = current_submap->get_furn( l ).obj();
    const ter_t &terrain = current_submap->get_ter( l ).obj();
    const field &field = current_submap->get_field( l );
    const optional_vpart_position vp = veh_at( p );
    vehicle *const veh = ( !vp || &vp->vehicle() == ignored_vehicle ) ? nullptr : &vp->vehicle();
    const int part = veh ? vp->part_index() : -1;

    return move_cost_internal( furniture, terrain,
                               ( !ignore_fields ? field : nofield ), veh, part );
}

bool map::impassable( const tripoint_bub_ms &p ) const
{
    return !passable( p );
}

bool map::passable( const tripoint_bub_ms &p ) const
{
    return move_cost( p ) != 0;
}

bool map::passable_through( const tripoint_bub_ms &p ) const
{
    return passable( p ) && ( has_floor( p ) || has_floor_or_support( p ) );
}

bool map::passable_skip_fields( const tripoint_bub_ms &p ) const
{
    return move_cost( p, static_cast<const vehicle *>( nullptr ), true ) != 0;
}

int map::move_cost_ter_furn( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return 0;
    }

    const int tercost = current_submap->get_ter( l ).obj().movecost;
    if( tercost == 0 ) {
        return 0;
    }

    const int furncost = current_submap->get_furn( l ).obj().movecost;
    if( furncost < 0 ) {
        return 0;
    }

    const int cost = tercost + furncost;
    return cost > 0 ? cost : 0;
}

bool map::impassable_ter_furn( const tripoint_bub_ms &p ) const
{
    return !passable_ter_furn( p );
}

bool map::passable_ter_furn( const tripoint_bub_ms &p ) const
{
    return move_cost_ter_furn( p ) != 0;
}

int map::combined_movecost( const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                            const vehicle *ignored_vehicle,
                            const int modifier, const bool flying, const bool via_ramp, const bool ignore_fields ) const
{
    static constexpr std::array<int, 4> mults = { 0, 50, 71, 100 };
    const int cost1 = move_cost( from, ignored_vehicle, ignore_fields );
    const int cost2 = move_cost( to, ignored_vehicle, ignore_fields );
    // Multiply cost depending on the number of differing axes
    // 0 if all axes are equal, 100% if only 1 differs, 141% for 2, 200% for 3
    size_t match = trigdist ? ( from.x() != to.x() ) + ( from.y() != to.y() ) +
                   ( from.z() != to.z() ) : 1;
    if( flying || from.z() == to.z() ) {
        return ( cost1 + cost2 + modifier ) * mults[match] / 2;
    }

    // Inter-z-level movement by foot (not flying)
    if( !valid_move( from, to, false, via_ramp ) ) {
        return 0;
    }

    // TODO: Penalize for using stairs
    return ( cost1 + cost2 + modifier ) * mults[match] / 2;
}

bool map::valid_move( const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                      const bool bash, const bool flying, const bool via_ramp ) const
{
    // Used to account for the fact that older versions of GCC can trip on the if statement here.
    cata_assert( to.z() > std::numeric_limits<int>::min() );
    // Note: no need to check inbounds here, because maptile_at will do that
    // If oob tile is supplied, the maptile_at will be an unpassable "null" tile
    if( std::abs( from.x() - to.x() ) > 1 || std::abs( from.y() - to.y() ) > 1 ||
        std::abs( from.z() - to.z() ) > 1 ) {
        return false;
    }

    if( north_america::elevation_active() && inbounds( to ) &&
        !north_america::within_altitude_limits( north_america::altitude_at( *this, to ) ) ) {
        return false;
    }
    if( from.z() == to.z() ) {
        // But here we need to, to prevent bashing critters
        return passable( to ) || ( bash && inbounds( to ) );
    } else if( !zlevels ) {
        return false;
    }

    if( !bash && !flying && from.xy() == to.xy() ) {
        if( const optional_vpart_position source = veh_at( from ) ) {
            const auto dest = source->vehicle().deck_transition( *this, from, to.z() - from.z() );
            if( dest && *dest == to ) {
                return true;
            }
        }
    }

    const bool going_up = from.z() < to.z();

    const tripoint_bub_ms &up_p = going_up ? to : from;
    const tripoint_bub_ms &down_p = going_up ? from : to;

    const const_maptile up = maptile_at( up_p );
    const ter_t &up_ter = up.get_ter_t();
    if( up_ter.id.is_null() ) {
        return false;
    }
    // Checking for ledge is a workaround for the case when mapgen doesn't
    // actually make a valid ledge drop location with zlevels on, this forces
    // at least one zlevel drop and if down_ter is impassable it's probably
    // inside a wall, we could workaround that further but it's unnecessary.
    const bool up_is_ledge = is_open_air( up_p );

    if( up_ter.movecost == 0 ) {
        // Unpassable tile
        return false;
    }

    const const_maptile down = maptile_at( down_p );
    const ter_t &down_ter = down.get_ter_t();
    if( down_ter.id.is_null() ) {
        return false;
    }

    if( !up_is_ledge && down_ter.movecost == 0 ) {
        // Unpassable tile
        return false;
    }

    if( has_floor( up_p ) && !up_ter.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) &&
        !up_is_ledge && !via_ramp ) {
        // Can't move from up to down
        if( std::abs( from.x() - to.x() ) == 1 || std::abs( from.y() - to.y() ) == 1 ) {
            // Break the move into two - vertical then horizontal
            tripoint_bub_ms midpoint( down_p.xy(), up_p.z() );
            return valid_move( down_p, midpoint, bash, flying, via_ramp ) &&
                   valid_move( midpoint, up_p, bash, flying, via_ramp );
        }
        return false;
    }

    if( !flying && !down_ter.has_flag( ter_furn_flag::TFLAG_GOES_UP ) &&
        !down_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
        !down_ter.has_flag( ter_furn_flag::TFLAG_RAMP ) &&
        !up_is_ledge && !via_ramp ) {
        // Can't safely reach the lower tile
        return false;
    }

    if( bash ) {
        return true;
    }

    int part_up;
    const vehicle *veh_up = veh_at_internal( up_p, part_up );
    if( veh_up != nullptr ) {
        // TODO: Hatches below the vehicle, passable frames
        return false;
    }

    int part_down;
    const vehicle *veh_down = veh_at_internal( down_p, part_down );
    if( veh_down != nullptr && veh_down->roof_at_part( part_down ) >= 0 ) {
        // TODO: OPEN (and only open) hatches from above
        return false;
    }

    // Currently only furniture can block movement if everything else is OK
    // TODO: Vehicles with boards in the given spot
    return up.get_furn_t().movecost >= 0;
}

// End of move cost

double map::ranged_target_size( const tripoint_bub_ms &p ) const
{
    if( impassable( p ) ) {
        return 1.0;
    }

    if( !has_floor( p ) ) {
        return 0.0;
    }

    // 0.1 strikes the floor. All other cases are handled by cover.
    return 0.1;
}

int map::climb_difficulty( const tripoint_bub_ms &p ) const
{
    if( p.z() > max_z() || p.z() < min_z() ) {
        debugmsg( "climb_difficulty on out of bounds point: %d, %d, %d", p.x(), p.y(), p.z() );
        return INT_MAX;
    }

    int best_difficulty = INT_MAX;
    int blocks_movement = 0;
    if( has_flag( ter_furn_flag::TFLAG_LADDER, p ) ) {
        // Really easy, but you have to stand on the tile
        return 1;
    } else if( has_flag( ter_furn_flag::TFLAG_RAMP, p ) ||
               has_flag( ter_furn_flag::TFLAG_RAMP_UP, p ) ||
               has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, p ) ) {
        // We're on something stair-like, so halfway there already
        best_difficulty = 7;
    }

    for( const tripoint_bub_ms &pt : points_in_radius( p, 1 ) ) {
        if( impassable_ter_furn( pt ) ) {
            // TODO: Non-hardcoded climbability
            best_difficulty = std::min( best_difficulty, 10 );
            blocks_movement++;
        } else if( veh_at( pt ) ) {
            // Vehicle tiles are quite good for climbing
            // TODO: Penalize spiked parts?
            best_difficulty = std::min( best_difficulty, 7 );
        }

        if( best_difficulty > 5 && has_flag( ter_furn_flag::TFLAG_CLIMBABLE, pt ) ) {
            best_difficulty = 5;
        }
    }

    // TODO: Make this more sensible - check opposite sides, not just movement blocker count
    return std::max( 0, best_difficulty - blocks_movement );
}

std::optional<vpart_reference> map::vehicle_ladder_at( const tripoint_bub_ms &pt ) const
{
    if( const std::optional<vpart_reference> ladder =
            veh_at( pt ).avail_part_with_feature( VPFLAG_LADDER ) ) {
        return ladder;
    }

    const auto cached = cached_veh_ladders.find( pt );
    if( cached == cached_veh_ladders.end() ) {
        return std::nullopt;
    }

    vehicle *veh = cached->second.first;
    const int veh_part = cached->second.second;
    if( veh == nullptr || veh_part < 0 || veh_part >= veh->part_count() ) {
        return std::nullopt;
    }

    const int available_ladder_part = veh->avail_part_with_feature( veh_part, VPFLAG_LADDER );
    if( available_ladder_part < 0 ) {
        return std::nullopt;
    }

    vehicle_part &part = veh->part( available_ladder_part );
    const tripoint_bub_ms ladder_top = veh->bub_part_pos( *this, part );
    const int z_delta = ladder_top.z() - pt.z();
    if( ladder_top.xy() != pt.xy() || z_delta < 0 || z_delta > part.info().ladder_length() ) {
        return std::nullopt;
    }

    for( int z = ladder_top.z() - 1; z > pt.z(); --z ) {
        const tripoint_bub_ms midpoint( pt.xy(), z );
        if( !is_open_air( midpoint ) || veh_at( midpoint ) ) {
            return std::nullopt;
        }
    }

    return vpart_reference( *veh, available_ladder_part );
}

std::optional<tripoint_bub_ms> map::vehicle_ladder_destination( const tripoint_bub_ms &from,
        const int movez ) const
{
    const std::optional<vpart_reference> ladder = vehicle_ladder_at( from );
    if( !ladder || movez == 0 ) {
        return std::nullopt;
    }

    const tripoint_bub_ms ladder_top = ladder->pos_bub( *this );
    const int length = ladder->info().ladder_length();
    const int current_offset = ladder_top.z() - from.z();
    if( current_offset < 0 || current_offset > length ) {
        return std::nullopt;
    }

    if( movez > 0 ) {
        if( current_offset == 0 ) {
            return std::nullopt;
        }
        for( int z = from.z() + 1; z < ladder_top.z(); ++z ) {
            const tripoint_bub_ms midpoint( from.xy(), z );
            if( !is_open_air( midpoint ) && !veh_at( midpoint ) ) {
                return std::nullopt;
            }
        }
        return ladder_top;
    }

    const int max_descent = length - current_offset;
    if( max_descent <= 0 ) {
        return std::nullopt;
    }
    if( current_offset > 0 &&
        ( !is_open_air( from ) || veh_at( from ) ) ) {
        return std::nullopt;
    }

    tripoint_bub_ms dest = from;
    for( int dist = 1; dist <= max_descent; ++dist ) {
        const tripoint_bub_ms candidate( from.xy(), from.z() - dist );
        if( is_open_air( candidate ) && !veh_at( candidate ) ) {
            dest = candidate;
            continue;
        }
        if( passable( candidate ) ) {
            return candidate;
        }
        return std::nullopt;
    }

    return dest;
}

std::optional<furn_id> map::vehicle_ladder_furniture_at( const tripoint_bub_ms &pt ) const
{
    // The same occupancy bits used by veh_at are authoritative negatives.
    // With no projected ladders anywhere, an empty in-bounds vehicle square
    // cannot produce ladder furniture. Avoid the submap/furniture lookup here;
    // occupied squares, projected ladders and unknown bounds keep the full path.
    if( cached_veh_ladders.empty() && inbounds( pt ) ) {
        const level_cache &cache = get_cache( pt.z() );
        if( !cache.get_veh_in_active_range() || !cache.get_veh_exists_at( pt ) ) {
            return std::nullopt;
        }
    }

    if( has_furn( pt ) ) {
        return std::nullopt;
    }

    const std::optional<vpart_reference> ladder = vehicle_ladder_at( pt );
    if( !ladder || ladder->pos_bub( *this ) == pt ) {
        return std::nullopt;
    }

    const furn_str_id visual_furn( ladder->info().looks_like );
    if( visual_furn.is_valid() && !visual_furn.is_null() ) {
        return visual_furn.id();
    }

    return furn_f_rope_up.id();
}

bool map::has_vehicle_ladder_at( const tripoint_bub_ms &pt ) const
{
    return vehicle_ladder_at( pt ).has_value();
}

bool map::has_floor( const tripoint_bub_ms &p ) const
{
    if( !zlevels || p.z() < min_z() + 1 || p.z() > max_z() ) {
        return true;
    }
    if( !inbounds( p ) ) {
        return true;
    }
    return !has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) &&
           !has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, p );
}

bool map::has_floor_or_water( const tripoint_bub_ms &p ) const
{
    if( !zlevels || p.z() < min_z() + 1 || p.z() > max_z() ) {
        return true;
    }
    if( !inbounds( p ) ) {
        return true;
    }
    return !has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p );
}

bool map::supports_above( const tripoint_bub_ms &p ) const
{
    const const_maptile tile = maptile_at( p );
    const ter_t &ter = tile.get_ter_t();
    if( ter.movecost == 0 ) {
        return true;
    }

    const furn_id &frn_id = tile.get_furn();
    if( frn_id != furn_str_id::NULL_ID() ) {
        const furn_t &frn = frn_id.obj();
        if( frn.movecost < 0 ) {
            return true;
        }
    }

    return veh_at( p ).has_value();
}

bool map::has_floor_or_support( const tripoint_bub_ms &p ) const
{
    const tripoint_bub_ms below( p.xy(), p.z() - 1 );
    return !valid_move( p, below, false, true );
}

bool map::has_vehicle_floor( const tripoint_bub_ms &p ) const
{
    return veh_at( p ).standing_part() || veh_at( p ).part_with_feature( "BOARDABLE", false ) ||
           veh_at( p ).part_with_feature( "OBSTACLE", false );
}

void map::drop_everything( const tripoint_bub_ms &p )
{
    // Creature has their own gravity check
    drop_creature( p );

    // TODO: Should be more nuance here, only low density items/furniture should float on water etc
    if( !has_floor_or_water( p ) ) {
        drop_furniture( p );
        drop_items( p );
        drop_vehicle( p );
        drop_fields( p );
    }
}

void map::drop_furniture( const tripoint_bub_ms &p )
{
    const furn_id &frn = furn( p );
    if( frn == furn_str_id::NULL_ID() || frn->has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) ) {
        return;
    }

    enum support_state {
        SS_NO_SUPPORT = 0,
        SS_BAD_SUPPORT, // TODO: Implement bad, shaky support
        SS_GOOD_SUPPORT,
        SS_FLOOR, // Like good support, but bash floor instead of tile below
        SS_CREATURE
    };

    // Checks if the tile:
    // has floor (supports unconditionally)
    // has support below
    // has unsupporting furniture below (bad support, things should "slide" if possible)
    // has no support and thus allows things to fall through
    const auto check_tile = [this]( const tripoint_bub_ms & pt ) {
        if( has_floor_or_water( pt ) ) {
            return SS_FLOOR;
        }

        tripoint_bub_ms below_dest( pt.xy(), pt.z() - 1 );
        if( supports_above( below_dest ) ) {
            return SS_GOOD_SUPPORT;
        }

        const furn_id &frn_id = furn( below_dest );
        if( frn_id != furn_str_id::NULL_ID() ) {
            const furn_t &frn = frn_id.obj();
            // Allow crushing tiny/nocollide furniture
            if( !frn.has_flag( ter_furn_flag::TFLAG_TINY ) &&
                !frn.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
                return SS_BAD_SUPPORT;
            }
        }

        if( get_creature_tracker().creature_at( below_dest ) != nullptr ) {
            // Smash a critter
            return SS_CREATURE;
        }

        return SS_NO_SUPPORT;
    };

    tripoint_bub_ms current( point_bub_ms( p.xy() ), p.z() + 1 );
    support_state last_state = SS_NO_SUPPORT;
    while( last_state == SS_NO_SUPPORT ) {
        current.z()--;
        // Check current tile
        last_state = check_tile( current );
    }

    if( current == p ) {
        // Nothing happened
        if( last_state != SS_FLOOR ) {
            support_dirty( current );
        }

        return;
    }

    furn_set( p, furn_str_id::NULL_ID() );
    furn_set( current, frn );

    // If it's sealed, we need to drop items with it
    const furn_t &frn_obj = frn.obj();
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_SEALED ) && has_items( p ) ) {
        map_stack old_items = i_at( p );
        map_stack new_items = i_at( current );
        for( const item &it : old_items ) {
            new_items.insert( it );
        }

        i_clear( p );
    }

    // Approximate weight/"bulkiness" based on strength to drag
    int weight;
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_TINY ) ||
        frn_obj.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
        weight = 5;
    } else {
        weight = frn_obj.is_movable() ? frn_obj.move_str_req : 20;
    }

    if( frn_obj.has_flag( ter_furn_flag::TFLAG_ROUGH ) ||
        frn_obj.has_flag( ter_furn_flag::TFLAG_SHARP ) ) {
        weight += 5;
    }

    // TODO: Balance this.
    int dmg = weight * ( p.z() - current.z() );

    if( last_state == SS_FLOOR ) {
        // Bash the same tile twice - once for furniture, once for the floor
        bash( current, dmg, false, false, true );
        bash( current, dmg, false, false, true );
    } else if( last_state == SS_BAD_SUPPORT || last_state == SS_GOOD_SUPPORT ) {
        bash( current, dmg, false, false, false );
        tripoint_bub_ms below{ current + tripoint::below };
        bash( below, dmg, false, false, false );
    } else if( last_state == SS_CREATURE ) {
        const std::string &furn_name = frn_obj.name();
        bash( current, dmg, false, false, false );
        tripoint_bub_ms below{ current + tripoint::below };
        Creature *critter = get_creature_tracker().creature_at( below );
        if( critter == nullptr ) {
            debugmsg( "drop_furniture couldn't find creature at %d,%d,%d",
                      below.x(), below.y(), below.z() );
            return;
        }

        critter->add_msg_player_or_npc( m_bad, _( "Falling %s hits you!" ),
                                        _( "Falling %s hits <npcname>" ),
                                        furn_name );
        // TODO: A chance to dodge/uncanny dodge
        Character *pl = critter->as_character();
        monster *mon = critter->as_monster();
        if( pl != nullptr ) {
            // FIXME: Hardcoded damage types
            pl->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash, rng( dmg / 3, dmg ),
                             0, 0.5f ) );
            pl->deal_damage( nullptr, bodypart_id( "head" ),  damage_instance( damage_bash, rng( dmg / 3, dmg ),
                             0, 0.5f ) );
            pl->deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash, rng( dmg / 2, dmg ),
                             0, 0.4f ) );
            pl->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash, rng( dmg / 2, dmg ),
                             0, 0.4f ) );
            pl->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_bash, rng( dmg / 2, dmg ),
                             0, 0.4f ) );
            pl->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_bash, rng( dmg / 2, dmg ),
                             0, 0.4f ) );
        } else if( mon != nullptr ) {
            // TODO: Monster's armor and size - don't crush hulks with chairs
            mon->apply_damage( nullptr, bodypart_id( "torso" ), rng( dmg, dmg * 2 ) );
        }
    }

    // Re-queue for another check, in case bash destroyed something
    support_dirty( current );
}

void map::drop_items( const tripoint_bub_ms &p )
{
    if( !has_items( p ) ) {
        return;
    }

    map_stack items = i_at( p );
    // TODO: Make items check the volume tile below can accept
    // rather than disappearing if it would be overloaded

    tripoint_bub_ms below( p );
    int max_height_fallen = 0;
    while( !has_floor_or_water( below ) ) {
        below.z()--;
        max_height_fallen++;
    }

    if( below == p ) {
        return;
    }

    float damage_total = 0.0f;
    for( item &i : items ) {
        units::mass wt_dropped = i.weight();

        if( max_height_fallen <= 0 ) {
            debugmsg( "Tried to calculate damage for falling item, but item somehow fell less than one z-level!" );
            max_height_fallen = 1;
        }
        Creature *creature_below = get_creature_tracker().creature_at( below );
        double height_fallen = max_height_fallen;
        if( creature_below ) {
            // Discount most of the first z-level's falling distance, depending on how big the creature is
            // Characters (player/NPC) are normally medium, which is 0.5 or standing about 1.2m tall.
            // This is shorter than the average adult, but it's an *okay* approximation.
            height_fallen -= occupied_tile_fraction( creature_below->get_size() );
        }
        // in meters, assuming one z-level is ~2.5m.
        const double distance_to_fall = height_fallen * 2.5;

        // in meters per second (squared).
        const double gravity_acceleration_constant = 9.8;

        // in seconds.
        double falling_time = sqrt( 2 * distance_to_fall / gravity_acceleration_constant );

        // in meters per second.
        double velocity_at_impact = gravity_acceleration_constant * falling_time;

        // in joules.
        double impact_energy = to_kilogram( wt_dropped ) * std::pow( velocity_at_impact, 2.0 ) / 2.0;

        // in faces smashed (parts per hundred).
        double damage = sqrt( impact_energy );
        damage_total += damage;

        add_item_or_charges( below, i );

        // Bash creature standing below
        if( creature_below ) {
            // creature's dodge modifier
            float dodge_mod = creature_below->dodge_roll();

            // Most of the threat comes from the projectile going very fast before it enters a creature's vertical FOV
            // or e.g. it fell from so high up that there was no indication of something coming down before it (possibly) hits
            float hit_mod = velocity_at_impact / ( dodge_mod + 5 );

            int creature_hit_chance = rng( 0, 100 );
            double avoid_chance = hit_mod * occupied_tile_fraction( creature_below->get_size() );
            // We use sqrt here because it trends back towards 1. Spectacularly low hit_mod will still have SOME chance to hit while
            // hits of >1 avoid_chance are not always going to strike the head
            creature_hit_chance /= sqrt( avoid_chance );
            bodypart_id hit_part;
            if( creature_hit_chance < 15 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::head );
            } else if( creature_hit_chance < 30 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::torso );
            } else if( creature_hit_chance < 90 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::arm );
            } else if( creature_hit_chance < 100 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::leg );
            } else {
                add_msg_if_player_sees( creature_below->pos_bub(), _( "Falling %1$s misses %2$s!" ), i.tname(),
                                        creature_below->disp_name() );
            }
            // Did we hit at all? Then run the message.
            if( creature_hit_chance < 100 ) {
                if( hit_part.is_valid() && !creature_below->is_monster() ) {
                    //~First positional argument: Item name. Second: Name of a person (e.g. "Jane") or player (e.g. "you"). Third: Body part name, accusative.
                    const std::string msg = _( "Falling %1$s hits %2$s on the %3$s for %4$i damage!" );
                    add_msg_if_player_sees( creature_below->pos_bub(), msg,
                                            i.tname(), creature_below->disp_name(), hit_part->accusative, static_cast<int>( damage ) );
                } else {
                    add_msg_if_player_sees( creature_below->pos_bub(), _( "Falling %1$s hits %2$s for %3$i damage!" ),
                                            i.tname(), creature_below->disp_name(), static_cast<int>( damage ) );
                }
                // FIXME: Hardcoded damage type!
                creature_below->deal_damage( nullptr, hit_part, damage_instance( damage_bash, damage ) );
            }
        }

        // Bash items at bottom since currently bash_items only bash glass items
        // FIXME: Hardcoded damage type!
        int chance = static_cast<int>( 200 * i.resist( damage_bash, true ) / damage + 1 );
        if( one_in( chance ) ) {
            i.inc_damage();
        }
    }

    // Bash terain, furniture and vehicles on tile below
    bash( below, damage_total / 2 );
    i_clear( p );
}

void map::drop_vehicle( const tripoint_bub_ms &p )
{
    const optional_vpart_position vp = veh_at( p );
    if( !vp ) {
        return;
    }
    vp->vehicle().is_falling = true;
    set_seen_cache_dirty( p );
}

void map::drop_fields( const tripoint_bub_ms &p )
{
    field &fld = field_at( p );
    if( fld.field_count() == 0 ) {
        return;
    }

    const tripoint_bub_ms below = p + tripoint::below;
    for( const auto &iter : fld ) {
        const field_entry &entry = iter.second;
        // For now only drop cosmetic fields, which don't warrant per-turn check
        // Active fields "drop themselves"
        if( entry.get_field_type()->accelerated_decay ) {
            add_field( below, entry.get_field_type(), entry.get_field_intensity(), entry.get_field_age() );
            remove_field( p, entry.get_field_type() );
        }
    }
}

void map::drop_creature( const tripoint_bub_ms &p )
{
    monster *mon_at_p = get_creature_tracker().creature_at<monster>( p );
    if( mon_at_p ) {
        mon_at_p->gravity_check( this );
        // Handle character potentially standing on monster ("zed walking")
        drop_creature( p + tripoint_rel_ms::above );
        return;
    }
    Character *char_at_p = get_creature_tracker().creature_at<Character>( p );
    if( char_at_p ) {
        char_at_p->gravity_check( this );
    }
}

void map::support_dirty( const tripoint_bub_ms &p )
{
    if( !zlevels || !inbounds( p ) ) {
        return;
    }
    if( g && g->multiplayer_session().has_regions() && has_loaded_submap( p ) ) {
        cata_mp::world_session &session = g->multiplayer_session();
        const tripoint_abs_ms absolute = get_abs( p );
        const map *const owner = session.loaded_map_at( reality_bubble(), project_to<coords::sm>(
                                     absolute ) );
        if( owner && owner->unsafe_get_submap_at( owner->get_bub( absolute ) ) ==
            unsafe_get_submap_at( p ) ) {
            session.pending_support.insert( absolute );
            return;
        }
    }
    support_cache_dirty.insert( p );
}

void map::process_falling()
{
    CATA_PROFILE_SCOPE();
    if( !zlevels ) {
        support_cache_dirty.clear();
        return;
    }

    if( g && this == &reality_bubble() && g->multiplayer_session().has_regions() ) {
        cata_mp::world_session &session = g->multiplayer_session();
        // Local queues can contain work scheduled just before a view joined.
        // Collect all due cells before dropping anything. A drop can enqueue
        // another cell for the next pass.
        auto due = std::exchange( session.pending_support, {} );
        session.visit_resident_maps( *this, [&]( map & view ) {
            for( const tripoint_bub_ms &p : view.support_cache_dirty ) {
                due.insert( view.get_abs( p ) );
            }
            view.support_cache_dirty.clear();
        } );
        for( const tripoint_abs_ms &absolute : due ) {
            map *const owner = session.loaded_map_at( *this, project_to<coords::sm>( absolute ) );
            if( !owner ) {
                continue;
            }
            std::optional<swap_map> context;
            if( owner != this ) {
                context.emplace( *owner );
            }
            const tripoint_bub_ms p = owner->get_bub( absolute );
            owner->build_floor_cache( p.z() );
            owner->drop_everything( p );
        }
        return;
    }

    if( !support_cache_dirty.empty() ) {
        add_msg_debug( debugmode::DF_MAP, "Checking %d tiles for falling objects",
                       support_cache_dirty.size() );
        // We want the cache to stay constant, but falling can change it
        std::set<tripoint_bub_ms> last_cache = std::move( support_cache_dirty );
        support_cache_dirty.clear();
        for( const tripoint_bub_ms &p : last_cache ) {
            if( inbounds( p ) ) {
                drop_everything( p );
            }
        }
    }
}

bool map::has_flag( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return has_flag_ter_or_furn( flag, p ); // Does bound checking
}

bool map::can_put_items( const tripoint_bub_ms &p ) const
{
    return can_put_items_ter_furn( p ) || veh_at( p ).cargo().has_value();
}

bool map::can_put_items_ter_furn( const tripoint_bub_ms &p ) const
{
    return !has_flag( ter_furn_flag::TFLAG_NOITEM, p ) && !has_flag( ter_furn_flag::TFLAG_SEALED, p );
}

bool map::has_flag_ter( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().has_flag( flag );
}

bool map::has_flag_furn( const std::string &flag, const tripoint_bub_ms &p ) const
{
    return furn( p ).obj().has_flag( flag );
}

bool map::has_flag_ter_or_furn( const std::string &flag, const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return current_submap->get_ter( l ).obj().has_flag( flag ) ||
           current_submap->get_furn( l ).obj().has_flag( flag );
}

bool map::has_flag( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return has_flag_ter_or_furn( flag, p ); // Does bound checking
}

bool map::has_flag_ter( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().has_flag( flag );
}

bool map::has_flag_furn( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    return furn( p ).obj().has_flag( flag );
}

bool map::has_flag_ter_or_furn( const ter_furn_flag flag, const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return current_submap->get_ter( l ).obj().has_flag( flag ) ||
           current_submap->get_furn( l ).obj().has_flag( flag );
}

bool map::on_matching_stairs( const tripoint_bub_ms &a, const tripoint_bub_ms &b ) const
{
    if( a.xy() != b.xy() ) {
        return false;
    }
    const int dz = b.z() - a.z();
    if( std::abs( dz ) != 1 ) {
        return false;
    }
    const tripoint_bub_ms &lower = dz > 0 ? a : b;
    const tripoint_bub_ms &upper = dz > 0 ? b : a;
    if( has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, lower ) ||
        has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, upper ) ) {
        return false;
    }
    return has_flag( ter_furn_flag::TFLAG_GOES_UP, lower ) &&
           has_flag( ter_furn_flag::TFLAG_GOES_DOWN, upper );
}

// End of 3D flags

// returns 0 if not damageable
int map_common_bash_info::damage_to( const std::map<damage_type_id, int> &str,
                                     bool supported, bool blocked ) const
{
    int min = str_min;
    if( supported && str_min_supported != -1 ) {
        min = str_min_supported;
    }
    if( blocked && str_min_blocked != -1 ) {
        min = str_min_blocked;
    }
    return damage_profile->damage_from( str, min );
}

int map_common_bash_info::hp( bool supported, bool blocked ) const
{
    if( supported  && str_max_supported != -1 ) {
        return str_max_supported;
    }
    if( blocked && str_max_blocked != -1 ) {
        return str_max_blocked;
    }
    return str_max;
}

// Bashable - common function

int map::bash_rating_internal( const std::map<damage_type_id, int> &str,
                               const furn_t &furniture, const ter_t &terrain,
                               const bool allow_floor, const vehicle *veh, const int part ) const
{
    bool furn_smash = false;
    bool ter_smash = false;
    ///\EFFECT_STR determines what furniture can be smashed
    if( furniture.id && furniture.bash ) {
        furn_smash = true;
        ///\EFFECT_STR determines what terrain can be smashed
    } else if( terrain.bash && ( !terrain.bash->bash_below || allow_floor ) ) {
        ter_smash = true;
    }

    if( veh != nullptr && vpart_position( const_cast<vehicle &>( *veh ), part ).obstacle_at_part() ) {
        // Monsters only care about rating > 0, NPCs should want to path around cars instead
        return 2; // Should probably be a function of part hp (+armor on tile)
    }

    int damage = 0;
    int hp = 0;
    if( furn_smash ) {
        damage = furniture.bash->damage_to( str );
        hp = furniture.bash->hp();
    } else if( ter_smash ) {
        damage = terrain.bash->damage_to( str );
        hp = terrain.bash->hp();
    } else {
        return -1;
    }

    ///\EFFECT_STR increases smashing damage
    if( damage <= 0 ) {
        return 0;
    } else if( damage > hp ) {
        return 10;
    }

    int ret = ( 10 * damage ) / hp;
    // Round up to 1, so that desperate NPCs can try to bash down walls
    return std::max( ret, 1 );
}

// 3D bashable

bool map::is_bashable( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    if( !inbounds( p ) ) {
        DebugLog( D_WARNING, D_MAP ) << "Looking for out-of-bounds is_bashable at "
                                     << p.x() << ", " << p.y() << ", " << p.z();
        return false;
    }

    if( veh_at( p ).obstacle_at_part() ) {
        return true;
    }

    return is_bashable_ter_furn( p, allow_floor );
}

bool map::is_bashable_ter( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    const std::optional<map_ter_bash_info> &ter_bash = ter( p ).obj().bash;
    return ter_bash && ( !ter_bash->bash_below || allow_floor );
}

bool map::is_bashable_furn( const tripoint_bub_ms &p ) const
{
    return has_furn( p ) && furn( p ).obj().bash;
}

bool map::is_bashable_ter_furn( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    return is_bashable_furn( p ) || is_bashable_ter( p, allow_floor );
}

int map::bash_strength( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    if( is_bashable_furn( p ) ) {
        return furn( p ).obj().bash->str_max;
    }

    if( is_bashable_ter( p, allow_floor ) ) {
        return ter( p ).obj().bash->str_max;
    }

    return -1;
}

int map::bash_resistance( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    if( is_bashable_furn( p ) ) {
        return furn( p ).obj().bash->str_min;
    }

    if( is_bashable_ter( p, allow_floor ) ) {
        return ter( p ).obj().bash->str_min;
    }

    return -1;
}

int map::bash_rating( const std::map<damage_type_id, int> &str, const tripoint_bub_ms &p,
                      const bool allow_floor ) const
{
    if( !inbounds( p ) ) {
        DebugLog( D_WARNING, D_MAP ) << "Looking for out-of-bounds is_bashable at "
                                     << p.x() << ", " << p.y() << ", " << p.z();
        return -1;
    }

    if( str.empty() ) {
        return -1;
    }

    const furn_t &furniture = furn( p ).obj();
    const ter_t &terrain = ter( p ).obj();
    const optional_vpart_position vp = veh_at( p );
    vehicle *const veh = vp ? &vp->vehicle() : nullptr;
    const int part = vp ? vp->part_index() : -1;
    return bash_rating_internal( str, furniture, terrain, allow_floor, veh, part );
}

// End of 3D bashable

void map::make_rubble( const tripoint_bub_ms &p, const furn_id &rubble_type, const bool items,
                       const ter_id &floor_type, bool overwrite )
{
    if( overwrite ) {
        ter_set( p, floor_type );
        furn_set( p, rubble_type );
    } else {
        // First see if there is existing furniture to destroy
        if( is_bashable_furn( p ) ) {
            destroy_furn( p, true );
        }
        // Leave the terrain alone unless it interferes with furniture placement
        if( impassable( p ) && is_bashable_ter( p ) ) {
            destroy( p, true );
        }
        // Check again for new terrain after potential destruction
        if( impassable( p ) ) {
            ter_set( p, floor_type );
        }

        if( !is_open_air( p ) ) {
            furn_set( p, rubble_type );
        }
    }

    if( !items || is_open_air( p ) ) {
        return;
    }

    //Still hardcoded, but a step up from the old stuff due to being in only one place
    if( rubble_type == furn_f_wreckage ) {
        item chunk( itype_steel_chunk, calendar::turn );
        item scrap( itype_scrap, calendar::turn );
        add_item_or_charges( p, chunk );
        add_item_or_charges( p, scrap );
        if( one_in( 5 ) ) {
            item pipe( itype_pipe, calendar::turn );
            item wire( itype_wire, calendar::turn );
            add_item_or_charges( p, pipe );
            add_item_or_charges( p, wire );
        }
    } else if( rubble_type == furn_f_rubble_rock ) {
        item rock( itype_rock, calendar::turn );
        int rock_count = rng( 1, 3 );
        for( int i = 0; i < rock_count; i++ ) {
            add_item_or_charges( p, rock );
        }
    } else if( rubble_type == furn_f_rubble ) {
        item splinter( itype_splinter, calendar::turn );
        int splinter_count = rng( 2, 8 );
        for( int i = 0; i < splinter_count; i++ ) {
            add_item_or_charges( p, splinter );
        }
        spawn_item( p, itype_nail, 1, rng( 20, 50 ) );
    }
}

bool map::is_water_shallow_current( const tripoint_bub_ms &p ) const
{
    return has_flag( ter_furn_flag::TFLAG_CURRENT, p ) &&
           !has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p );
}

bool map::is_divable( const tripoint_bub_ms &p ) const
{
    return has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
           has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p );
}

bool map::is_outside( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return true;
    }

    const auto &outside_cache = get_cache_ref( p.z() ).outside_cache;
    return outside_cache[p.x()][p.y()];
}

bool map::is_roofed( const tripoint_bub_ms &p, bool include_vehicles ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    // Walk upward through z-levels looking for any surface that blocks
    // precipitation. The first blocking surface found means this tile is roofed.
    for( int z = p.z() + 1; z <= max_z(); ++z ) {
        const tripoint_bub_ms check_pos( p.x(), p.y(), z );
        const level_cache *cache = get_cache_lazy( z );

        // Legacy vehicle surfaces also set floor_cache, so inspect those cells
        // directly when excluding vehicles. Empty cache cells keep the fast path.
        if( cache && !cache->floor_cache_dirty &&
            ( include_vehicles || !cache->floor_cache[p.x()][p.y()] ) ) {
            if( include_vehicles && ( cache->floor_cache[p.x()][p.y()] ||
                                      cache->vehicle_roof_cache[p.x()][p.y()] ) ) {
                return true;
            }
            // Transparent floors (glass, ramps, grates) are marked as "no floor"
            // in floor_cache but are physical surfaces that block precipitation
            if( has_flag_ter( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR, check_pos ) ) {
                return true;
            }
            // Water surfaces absorb precipitation before it reaches tiles below
            if( has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR_WATER, check_pos ) ) {
                return true;
            }
            continue;
        }

        // Fallback: direct checks when the cache is unavailable or cannot
        // distinguish stationary cover. Mirrors build_floor_cache semantics.

        // TRANSPARENT_FLOOR checked first: blocks precipitation even when
        // combined with vertical-transition flags like GOES_DOWN
        if( has_flag_ter( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR, check_pos ) ) {
            return true;
        }

        const bool no_floor = has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, check_pos );
        const bool goes_down = has_flag_ter( ter_furn_flag::TFLAG_GOES_DOWN, check_pos );

        if( !no_floor && !goes_down ) {
            return true;
        }

        if( has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR_WATER, check_pos ) ) {
            return true;
        }

        // SUN_ROOF_ABOVE on furniture at z-1 overrides no-floor at z
        // (matching build_floor_cache which checks below_submap furniture)
        const tripoint_bub_ms below_pos( p.x(), p.y(), z - 1 );
        if( inbounds( below_pos ) &&
            has_flag_furn( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE, below_pos ) ) {
            return true;
        }

        // Check for vehicle roof/opaque parts at this level
        if( include_vehicles ) {
            const optional_vpart_position vp = veh_at( check_pos );
            if( vp && ( vp->part_with_feature( VPFLAG_ROOF, false ) ||
                        vp->part_with_feature( VPFLAG_OPAQUE, false ) ) ) {
                return true;
            }
        }
    }

    return false;
}

bool map::is_last_ter_wall( const bool no_furn, const point_bub_ms &p,
                            const point_bub_ms &max, const direction dir ) const
{
    point mov;
    switch( dir ) {
        case direction::NORTH:
            mov.y = -1;
            break;
        case direction::SOUTH:
            mov.y = 1;
            break;
        case direction::WEST:
            mov.x = -1;
            break;
        case direction::EAST:
            mov.x = 1;
            break;
        default:
            break;
    }
    point_bub_ms p2( p );
    bool result = true;
    bool loop = true;
    while( loop && ( ( dir == direction::NORTH && p2.y() >= 0 ) ||
                     ( dir == direction::SOUTH && p2.y() < max.y() ) ||
                     ( dir == direction::WEST  && p2.x() >= 0 ) ||
                     ( dir == direction::EAST  && p2.x() < max.x() ) ) ) {
        if( no_furn && has_furn( p2 ) ) {
            loop = false;
            result = false;
        } else if( !has_flag_ter( ter_furn_flag::TFLAG_FLAT, p2 ) ) {
            loop = false;
            if( !has_flag_ter( ter_furn_flag::TFLAG_WALL, p2 ) ) {
                result = false;
            }
        }
        p2.x() += mov.x;
        p2.y() += mov.y;
    }
    return result;
}

bool map::tinder_at( const tripoint_bub_ms &p )
{
    for( const item &i : i_at( p ) ) {
        if( i.has_flag( flag_TINDER ) ) {
            return true;
        }
    }
    return false;
}

bool map::flammable_items_at( const tripoint_bub_ms &p, int threshold )
{
    if( !has_items( p ) ||
        ( has_flag( ter_furn_flag::TFLAG_SEALED, p ) &&
          !has_flag( ter_furn_flag::TFLAG_ALLOW_FIELD_EFFECT, p ) ) ) {
        // Sealed containers don't allow fire, so shouldn't allow setting the fire either
        return false;
    }

    for( const item &i : i_at( p ) ) {
        if( i.flammable( threshold ) ) {
            return true;
        }
    }

    return false;
}

bool map::is_flammable( const tripoint_bub_ms &p )
{
    // No fires on water tiles regardless of other factors
    if( has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) ||
        has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p ) ) {
        return false;
    }

    if( has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ) {
        return true;
    }

    if( has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ) {
        return true;
    }

    if( get_field_intensity( p, fd_web ) > 0 ) {
        return true;
    }

    if( flammable_items_at( p ) ) {
        return true;
    }

    return false;
}

void map::decay_fields_and_scent( const time_duration &amount,
                                  const map_simulation_regions *regions )
{
    // TODO: Make this happen on all z-levels

    // Decay scent separately, so that later we can use field count to skip empty submaps
    get_scent().decay();

    // Coordinate code copied from lightmap calculations
    // TODO: Z
    const int smz = abs_sub.z();
    const auto &outside_cache = get_cache_ref( smz ).outside_cache;
    for( int smx = 0; smx < my_MAPSIZE; ++smx ) {
        for( int smy = 0; smy < my_MAPSIZE; ++smy ) {
            if( regions && !regions->owns( *this, abs_sub.xy() + tripoint_rel_sm( smx, smy, smz ) ) ) {
                continue;
            }
            submap *cur_submap = get_submap_at_grid( tripoint_rel_sm{ smx, smy, smz } );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to process field at (%d,%d,%d) but the submap is not loaded", smx, smy, smz );
                continue;
            }
            int to_proc = cur_submap->field_count;
            if( to_proc < 1 ) {
                if( to_proc < 0 ) {
                    cur_submap->field_count = 0;
                    dbg( D_ERROR ) << "map::decay_fields_and_scent: submap at "
                                   << ( abs_sub + point( smx, smy ) ).to_string()
                                   << "has " << to_proc << " field_count";
                }
                // This submap has no fields
                continue;
            }

            for( int sx = 0; sx < SEEX; ++sx ) {
                if( to_proc < 1 ) {
                    // This submap had some fields, but all got proc'd already
                    break;
                }

                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point p( sx + smx * SEEX, sy + smy * SEEY );

                    const field &fields = cur_submap->get_field( { sx, sy} );
                    if( !outside_cache[p.x][p.y] ) {
                        to_proc -= fields.field_count();
                        continue;
                    }

                    for( const auto &fp : fields ) {
                        to_proc--;
                        field_entry cur = fp.second;
                        const field_type_id type = cur.get_field_type();
                        const int decay_amount_factor =  type.obj().decay_amount_factor;
                        if( decay_amount_factor != 0 ) {
                            const time_duration decay_amount = amount / decay_amount_factor;
                            cur.set_field_age( cur.get_field_age() + decay_amount );
                        }
                    }
                }
            }

            if( to_proc > 0 ) {
                cur_submap->field_count = cur_submap->field_count - to_proc;
                dbg( D_ERROR ) << "map::decay_fields_and_scent: submap at "
                               << abs_sub.to_string()
                               << "has " << cur_submap->field_count - to_proc << "fields, but "
                               << cur_submap->field_count << " field_count";
            }
        }
    }
}

point_bub_ms map::random_outdoor_tile() const
{
    std::vector<point_bub_ms> options;
    for( const tripoint_bub_ms &p : points_on_zlevel() ) {
        if( is_outside( { p.xy(), abs_sub.z() } ) ) {
            const point_bub_ms temp{ p.xy() };
            options.emplace_back( temp );
        }
    }
    return random_entry( options, point_bub_ms::zero );
}

bool map::has_adjacent_furniture_with( const tripoint_bub_ms &p,
                                       const std::function<bool( const furn_t & )> &filter ) const
{
    for( const tripoint_bub_ms &adj : points_in_radius( p, 1 ) ) {
        if( has_furn( adj ) && filter( furn( adj ).obj() ) ) {
            return true;
        }
    }

    return false;
}

bool map::has_nearby_fire( const tripoint_bub_ms &p, int radius ) const
{
    for( const tripoint_bub_ms &pt : points_in_radius( p, radius ) ) {
        if( has_field_at( pt, fd_fire ) ) {
            return true;
        }
        if( has_flag_ter_or_furn( ter_furn_flag::TFLAG_USABLE_FIRE, pt ) ) {
            return true;
        }
    }
    return false;
}

bool map::has_nearby_table( const tripoint_bub_ms &p, int radius ) const
{
    for( const tripoint_bub_ms &pt : points_in_radius( p, radius ) ) {
        if( has_flag( ter_furn_flag::TFLAG_FLAT_SURF, pt ) ) {
            return true;
        }
        const optional_vpart_position vp = veh_at( pt );
        if( vp && vp->part_with_feature( "FLAT_SURF", true ) ) {
            return true;
        }
    }
    return false;
}

bool map::has_nearby_chair( const tripoint_bub_ms &p, int radius ) const
{
    for( const tripoint_bub_ms &pt : points_in_radius( p, radius ) ) {
        const optional_vpart_position vp = veh_at( pt );
        if( has_flag( ter_furn_flag::TFLAG_CAN_SIT, pt ) ) {
            return true;
        }
        if( vp && vp->vehicle().has_part( "SEAT" ) ) {
            return true;
        }
    }
    return false;
}

bool map::has_nearby_ter( const tripoint_bub_ms &p, const ter_id &type, int radius ) const
{
    for( const tripoint_bub_ms &pt : points_in_radius( p, radius ) ) {
        if( ter( pt ) == type ) {
            return true;
        }
    }
    return false;
}

bool map::terrain_moppable( const tripoint_bub_ms &p )
{
    // Moppable items ( spills )
    if( !has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack items = i_at( p );
        auto found = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.made_of( phase_id::LIQUID );
        } );

        if( found != items.end() ) {
            return true;
        }
    }

    // Moppable fields ( blood )
    for( const std::pair<const field_type_id, field_entry> &pr : field_at( p ) ) {
        if( pr.first->phase == phase_id::LIQUID || pr.first->moppable ) {
            return true;
        }
    }

    // Moppable vehicles ( blood splatter )
    if( const optional_vpart_position ovp = veh_at( p ) ) {
        vehicle *const veh = &ovp->vehicle();
        const std::vector<int> candidates = veh->is_subtile()
                                            ? veh->parts_at_world_tile( veh->part( ovp->part_index() ).precalc[0] )
                                            : veh->parts_at_relative( ovp->mount_pos3(), true );
        for( const int elem : candidates ) {
            const vehicle_part &vp = veh->part( elem );
            if( vp.blood > 0 ) {
                return true;
            }

            const vehicle_stack items = veh->get_items( vp );
            auto found = std::find_if( items.begin(), items.end(), []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
            } );

            if( found != items.end() ) {
                return true;
            }
        }
    }

    return false;
}

bool map::mop_spills( const tripoint_bub_ms &p )
{
    bool retval = false;

    if( !has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack items = i_at( p );
        auto new_end = std::remove_if( items.begin(), items.end(), []( const item & it ) {
            return it.made_of( phase_id::LIQUID );
        } );
        retval = new_end != items.end();
        while( new_end != items.end() ) {
            new_end = items.erase( new_end );
        }
    }

    field &fld = field_at( p );
    for( const auto &it : fld ) {
        if( it.first->phase == phase_id::LIQUID || it.first->moppable ) {
            remove_field( p, it.first );
            retval = true;
        }
    }

    if( const optional_vpart_position ovp = veh_at( p ) ) {
        vehicle *const veh = &ovp->vehicle();
        const std::vector<int> candidates = veh->is_subtile()
                                            ? veh->parts_at_world_tile( veh->part( ovp->part_index() ).precalc[0] )
                                            : veh->parts_at_relative( ovp->mount_pos3(), true );
        for( const int elem : candidates ) {
            vehicle_part &vp = veh->part( elem );
            if( vp.blood > 0 ) {
                vp.blood = 0;
                retval = true;
            }
            //remove any liquids that somehow didn't fall through to the ground
            vehicle_stack here = veh->get_items( vp );
            auto new_end = std::remove_if( here.begin(), here.end(), []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
            } );
            retval |= ( new_end != here.end() );
            while( new_end != here.end() ) {
                new_end = here.erase( new_end );
            }
        }
    } // if veh != 0
    return retval;
}

int map::collapse_check( const tripoint_bub_ms &p ) const
{
    const bool collapses = has_flag( ter_furn_flag::TFLAG_COLLAPSES, p );
    const bool supports_roof = has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );

    if( has_flag( ter_furn_flag::TFLAG_SINGLE_SUPPORT, p ) ) {
        // We should definitely collapse if there's no support below, and
        // given that a single wall as a support below isn't sufficient, a tree
        // is deemed not to be sufficient either.
        return 0;
    }

    int num_supports = p.z() == max_z() ? 0 : -5;
    // if there's support below, things are less likely to collapse
    if( p.z() > min_z() ) {
        const tripoint_bub_ms &pbelow = p + tripoint::below;
        for( const tripoint_bub_ms &tbelow : points_in_radius( pbelow, 1 ) ) {
            if( has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, tbelow ) ) {
                num_supports += 1;
                if( has_flag( ter_furn_flag::TFLAG_WALL, tbelow ) ) {
                    num_supports += 2;
                }
                if( tbelow == pbelow ) {
                    num_supports += 2;
                }
            }
        }
    }

    for( const tripoint_bub_ms &t : points_in_radius( p, 1 ) ) {
        if( p == t ) {
            continue;
        }

        if( collapses ) {
            if( has_flag( ter_furn_flag::TFLAG_COLLAPSES, t ) ) {
                num_supports++;
            } else if( has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, t ) ) {
                num_supports += 2;
            }
        } else if( supports_roof ) {
            if( has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, t ) ) {
                if( has_flag( ter_furn_flag::TFLAG_WALL, t ) ) {
                    num_supports += 4;
                } else if( !has_flag( ter_furn_flag::TFLAG_COLLAPSES, t ) ) {
                    num_supports += 3;
                }
            }
        }
    }

    return 1.7 * num_supports;
}

// there is still some odd behavior here and there and you can get floating chunks of
// unsupported floor, but this is much better than it used to be
void map::collapse_at( const tripoint_bub_ms &p, const bool silent, const bool was_supporting,
                       const bool destroy_pos )
{
    const bool supports = was_supporting || has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );
    const bool wall_tree = was_supporting || has_flag( ter_furn_flag::TFLAG_WALL, p ) ||
                           has_flag( ter_furn_flag::TFLAG_TREE, p );
    // don't bash again if the caller already bashed here
    if( destroy_pos ) {
        destroy( p, silent );
        crush( p );
        make_rubble( p );
    }
    const bool still_supports = has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );

    // If something supporting the roof collapsed, see what else collapses
    if( supports && !still_supports ) {
        for( const tripoint_bub_ms &t : points_in_radius( p, 1 ) ) {
            // If z-levels are off, tz == t, so we end up skipping a lot of stuff to avoid bugs.
            const tripoint_bub_ms &tz = t + tripoint::above;
            const bool collapse_above = one_in( collapse_check( tz ) );

            if( zlevels && wall_tree && collapse_above ) {
                collapse_at( tz, silent );

                // this tile used to support a roof, now it doesn't, which means there is only
                // open air above us
                furn_set( tz, furn_str_id::NULL_ID() );
                ter_set( tz, ter_t_open_air );
                Creature *critter = get_creature_tracker().creature_at( tz );
                if( critter != nullptr ) {
                    creature_on_trap( *critter );
                }
            }
        }
    }
    // it would be great to check if collapsing ceilings smashed through the floor, but
    // that's not handled for now
}

void map::smash_items( const tripoint_bub_ms &p, int power, const std::string &cause_message,
                       vehicle_part *vp_wheel, vehicle *veh )
{
    if( !has_items( p ) || has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        return;
    }

    // Keep track of how many items have been damaged, and what the first one is
    bool item_was_damaged = false;
    int items_damaged = 0;
    int items_destroyed = 0;
    std::string damaged_item_name;

    std::vector<item> contents;
    map_stack items = i_at( p );
    std::vector<std::string> wheel_damage_messages;

    for( auto i = items.begin(); i != items.end() && power > 0; ) {
        if( i->made_of( phase_id::LIQUID ) ) {
            i++;
            continue;
        }

        if( vp_wheel != nullptr && vehicle::hit_probability( *i, vp_wheel ) < rng_float( 0.0, 1.0 ) ) {
            // The wheel missed the item.
            continue;
        }

        if( vp_wheel != nullptr ) {
            veh->damage_wheel_on_item( vp_wheel, *i, &wheel_damage_messages );
        }

        if( i->active ) {
            // Get the explosion item actor
            if( i->type->get_use( "explosion" ) != nullptr ) {
                const explosion_iuse *actor = dynamic_cast<const explosion_iuse *>(
                                                  i->type->get_use( "explosion" )->get_actor_ptr() );
                if( actor != nullptr ) {
                    // If we're looking at another bomb, don't blow it up early for now.
                    // i++ here because we aren't iterating in the loop header.
                    i++;
                    continue;
                }
            }
        }

        const float material_factor = i->chip_resistance( true );
        if( power < material_factor ) {
            i++;
            continue;
        }

        if( veh && vp_wheel ) {
            const double relative_mass = static_cast<double>( i->weight().value() ) / static_cast<double>
                                         ( veh->total_mass( *this ).value() );
            // Make sure our velocity doesn't flip signs. i.e. we don't "bounce" off an object, even one that's more than 2.0x as heavy as our vehicle.
            const double remaining_velocity_factor = std::clamp( ( 1.0 - ( relative_mass / 2.0 ) ), 0.0, 1.0 );
            // Wheel runs over object --> Vehicle loses some speed
            veh->velocity = veh->velocity * remaining_velocity_factor;

            // Always reduce power of remaining wheel damage.
            power -= material_factor;

            // Wheels running over items can do one of three things to the item:
            // For non-pulped corpses, they can gib the corpse.
            // For salvageable items, they salvage them, at extreme loss. e.g. a pile of sticks can be turned into scattered "splintered wood"
            // For all other items they are either ejected (rarely) or the wheels roll over them (do nothing).
            if( i->is_corpse() && i->can_revive() ) {
                damaged_item_name = i->tname();
                items_damaged++;
                items_destroyed++;
                const mtype_id corpse_type = i->get_corpse_mon()->id;
                // Remove the corpse first, to make sure we have space for the resulting gibs.
                i = i_rem( p, i );
                // Extremely funny implementation: Making a fake monster and splattering it.
                monster mon( corpse_type );
                mon.set_hp( mon.get_hp_max() * -2 );
                mon.setpos( get_abs( p ) );
                mdeath::splatter( this, mon );
                continue;
            } else if( i->is_salvageable() ) {
                item_location there( map_cursor( p ), &*i );
                std::map<itype_id, int> salvage = salvage_actor::salvage_results( there, /*efficiency =*/ 0.1 );
                i = i_rem( p, i ); // Remove item we just fake "cut up" and preserve our iterator
                for( std::pair<const itype_id, int> pair : salvage ) {
                    add_item_or_charges( p, item( pair.first ), pair.second );
                }
            } else {
                // Small chance: Eject item away from wheel
                if( one_in( 5 ) ) {
                    point_rel_ms move_to( rng( 0, 1 ), rng( 0, 1 ) );
                    if( move_to != point_rel_ms() ) {  // Don't "move" to the same tile, always an adjacent one
                        add_item( p + move_to, *i );
                        i = i_rem( p, i );
                        continue;
                    }
                }
                // Nothing happens! Item stays where it is, vehicle keeps rolling with its remaining velocity.
                i++;
            }
            continue;
        }

        // The volume check here pretty much only influences corpses and very large items
        const float volume_factor = std::max<float>( 40, i->volume() / 250_ml );
        float damage_chance = 10.0f * power / volume_factor;
        // Example:
        // Power 40 (just below C4 epicenter) vs plank
        // damage_chance = 10 * 40 / 40 = 10, material_factor = 8
        // Will deal 1 damage, then 20% chance for another point
        // Power 20 (grenade minus shrapnel) vs glass bottle
        // 10 * 20 / 40 = 5 vs 1
        // 5 damage (destruction)

        const bool by_charges = i->count_by_charges();
        // See if they were damaged
        if( by_charges ) {
            damage_chance *= i->charges_per_volume( 250_ml );
            while( ( damage_chance > material_factor ||
                     x_in_y( damage_chance, material_factor ) ) &&
                   i->charges > 0 ) {
                i->charges--;
                damage_chance -= material_factor;
                // We can't increment items_damaged directly because a single item can be damaged more than once
                item_was_damaged = true;
            }
        } else {
            const field_type_id type_blood = i->is_corpse() ? i->get_mtype()->bloodType() : fd_null;
            while( damage_chance > material_factor || x_in_y( damage_chance, material_factor ) ) {
                add_splash( type_blood, p, 1, damage_chance );
                damage_chance -= material_factor;
                item_was_damaged = true;
                if( i->damage() < i->max_damage() ) {
                    i->inc_damage();
                } else {
                    break;
                }
            }
        }
        power -= material_factor;

        // If an item was damaged, increment the counter and set it as most recently damaged.
        if( item_was_damaged ) {
            // If this is the first item to be damaged, store its name in damaged_item_name.
            if( items_damaged == 0 ) {
                damaged_item_name = i->tname();
            }
            // Increment the counter, and reset the flag.
            items_damaged++;
            item_was_damaged = false;
            // Remove them if they were damaged too much
            // Only call this if we actually damaged something, so a corpse that
            // was already at max_damage level can be removed correctly.
            if( i->damage() == i->max_damage() || ( by_charges && i->charges == 0 ) ) {
                // But save the contents, except for irremovable gunmods
                for( item *elem : i->all_items_top() ) {
                    if( !elem->is_irremovable() ) {
                        contents.emplace_back( *elem );
                    }
                }

                i = i_rem( p, i );
                items_destroyed++;
            } else {
                i++;
            }
        } else {
            i++;
        }
    }

    // Let the player know that the item was damaged if they can see it.
    map &bubble_map = reality_bubble();

    if( items_destroyed > 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( get_abs( p ) ), m_bad,
                                _( "The %s destroys several items!" ), cause_message );
    } else if( items_destroyed == 1 && items_damaged == 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( get_abs( p ) ), m_bad,
                                //~ %1$s: the cause of destruction, %2$s: destroyed item name
                                _( "The %1$s destroys the %2$s!" ), cause_message,
                                damaged_item_name );
    } else if( items_damaged > 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( get_abs( p ) ), m_bad,
                                _( "The %s damages several items." ), cause_message );
    } else if( items_damaged == 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( get_abs( p ) ), m_bad,
                                //~ %1$s: the cause of damage, %2$s: damaged item name
                                _( "The %1$s damages the %2$s." ),
                                cause_message,
                                damaged_item_name );
    }

    const bool player_is_driver = veh != nullptr && &get_player_character() == veh->get_driver( *this );
    const bool player_sees_damage = get_player_character().sees( *this, p );

    if( !wheel_damage_messages.empty() && ( player_is_driver || player_sees_damage ) ) {
        for( const std::string &msg : wheel_damage_messages ) {
            add_msg( m_bad, msg );
        }
    }

    for( const item &it : contents ) {
        add_item_or_charges( p, it );
    }
}

ter_str_id map::get_roof( const tripoint_bub_ms &p, const bool allow_air ) const
{
    // This function should not be called from the 2D mode
    // Just use t_dirt instead
    cata_assert( zlevels );

    if( p.z() <= min_z() && z_origin() == 0 ) {
        // Could be magma/"void" instead
        return ter_t_rock_floor;
    }
    if( p.z() < min_z() ) {
        return ter_t_open_air;
    }

    const ter_t &ter_there = ter( p ).obj();
    const ter_str_id &roof = ter_there.roof;
    if( !roof ) {
        // No roof
        // Not acceptable if the tile is not passable
        if( !allow_air ) {
            return ter_t_dirt;
        }

        return ter_t_open_air;
    }
    if( roof == ter_str_id::NULL_ID() ) {
        debugmsg( "map::get_new_floor: %d,%d,%d has invalid roof type %s",
                  p.x(), p.y(), p.z(), roof.c_str() );
        return ter_t_dirt;
    }

    if( p.z() == -1 && roof == ter_t_rock_floor ) {
        // HACK: A hack to work around not having a "solid earth" tile
        return ter_t_dirt;
    }

    return roof;
}

// Check if there is supporting furniture cardinally adjacent to the bashed furniture
// For example, a washing machine behind the bashed door
static bool furn_is_supported( const map &m, const tripoint_bub_ms &p )
{
    static constexpr std::array<int8_t, 4> cx = { 0, -1, 0, 1 };
    static constexpr std::array<int8_t, 4> cy = { -1,  0, 1, 0 };

    for( int i = 0; i < 4; i++ ) {
        const point_bub_ms adj( p.xy() + point( cx[i], cy[i] ) );
        if( m.has_furn( tripoint_bub_ms( adj, p.z() ) ) &&
            m.furn( tripoint_bub_ms( adj, p.z() ) ).obj().has_flag( ter_furn_flag::TFLAG_BLOCKSDOOR ) ) {
            return true;
        }
    }

    return false;
}

void map::bash_ter_furn( const tripoint_bub_ms &p, bash_params &params, bool repair_missing_ground )
{
    int sound_volume = 0;
    std::string soundfxid;
    std::string soundfxvariant;
    const ter_t &terid = ter( p ).obj();
    const furn_t &furnid = furn( p ).obj();
    bool smash_furn = false;
    bool smash_ter = false;
    std::optional<map_common_bash_info> bash;
    map_ter_bash_info ter_bash;
    map_furn_bash_info furn_bash;

    tripoint_bub_ms below = p + tripoint_rel_ms::below;
    ter_str_id below_tile_roof = ter_t_dirt;
    bool roof_of_below_tile = false;

    if( zlevels ) {
        below_tile_roof = get_roof( below, false );
        roof_of_below_tile = ( terid.id.id() == below_tile_roof.id() );
    }

    bool success = false;

    if( has_furn( p ) && furnid.bash ) {
        furn_bash = *furnid.bash;
        bash = static_cast<map_common_bash_info &>( furn_bash );
        smash_furn = true;
    } else if( ter( p ).obj().bash ) {
        ter_bash = *ter( p ).obj().bash;
        bash = static_cast<map_common_bash_info &>( ter_bash );
        smash_ter = true;
    }

    // Floor bashing check
    // Only allow bashing floors when we want to bash floors and we're in z-level mode
    // Unless we're destroying, then it gets a little weird
    if( smash_ter && bash->bash_below && ( !zlevels || !params.bash_floor ) ) {
        if( !params.destroy ) { // NOLINT(bugprone-branch-clone)
            smash_ter = false;
            bash.reset();
        } else if( !ter_bash.ter_set && zlevels ) {
            // HACK: A hack for destroy && !bash_floor
            // We have to check what would we create and cancel if it is what we have now
            if( roof_of_below_tile ) {
                smash_ter = false;
                bash.reset();
            }
        } else if( !ter_bash.ter_set && north_america::canonical_soil( ter( p ) ) == ter_t_dirt ) {
            // As above, except for no-z-levels case
            smash_ter = false;
            bash.reset();
        }
    }

    if( has_flag( ter_furn_flag::TFLAG_ALARMED, p ) ) {
        sounds::sound( p, 40, sounds::sound_t::alarm, _( "an alarm go off!" ),
                       false, "environment", "alarm" );
    }

    if( !bash || ( bash->destroy_only && !params.destroy ) ) {
        // Nothing bashable here
        if( impassable( p ) ) {
            if( !params.silent ) {
                sounds::sound( p, 18, sounds::sound_t::combat, _( "thump!" ),
                               false, "smash_fail", "default" );
            }

            params.did_bash = true;
            params.bashed_solid = true;
        }

        return;
    }

    bool blocked = false;
    bool supported = false;
    int sound_vol = bash->sound_vol;
    int sound_fail_vol = bash->sound_fail_vol;
    if( !params.destroy ) {
        blocked = ( bash->str_min_blocked != -1 || bash->str_max_blocked != -1 ) &&
                  furn_is_supported( *this, p );

        if( bash->str_min_supported != -1 || bash->str_max_supported != -1 ) {
            tripoint_bub_ms below = p + tripoint_rel_ms::below;
            if( !zlevels || has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, below ) ) {
                supported = true;
            }
        }
        // Semi-persistant map damage. Increment by one for each bash over smin
        // Gradually makes hard bashes easier
        int damage = get_map_damage( tripoint_bub_ms( p ) );
        int damage_dealt = bash->damage_to( params.strength, supported, blocked );
        add_msg_debug( debugmode::DF_MAP,
                       "Smash: damage is %d + %d, hp: %d)",
                       damage_dealt, damage, bash->hp( supported, blocked ) );
        if( damage_dealt + damage >= bash->hp( supported, blocked ) ) {
            damage = 0;
            success = true;
        } else if( damage_dealt > 0 ) {
            damage += damage_dealt;
            params.can_bash = true;
        }
        set_map_damage( p, damage );
    }

    if( smash_furn ) {
        soundfxvariant = furnid.id.str();
    } else {
        soundfxvariant = terid.id.str();
    }

    if( !params.destroy && !success ) {
        if( sound_fail_vol == -1 ) {
            sound_volume = 12;
        } else {
            sound_volume = sound_fail_vol;
        }

        params.did_bash = true;
        if( !params.silent ) {
            sounds::sound( p, sound_volume, sounds::sound_t::combat, bash->sound_fail, false,
                           "smash_fail", soundfxvariant );
        }

        // add here because early return, otherwise they're added at the end
        if( !bash->hit_field.first.is_null() ) {
            add_field( p, bash->hit_field.first, bash->hit_field.second );
        }

        return;
    }

    // Clear out any partially grown seeds
    if( has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        i_clear( p );
    }

    if( ( ( smash_furn && has_flag_furn( ter_furn_flag::TFLAG_FUNGUS, p ) ) ||
          ( smash_ter && has_flag_ter( ter_furn_flag::TFLAG_FUNGUS, p ) ) ) &&
        field_at( p ).find_field( fd_fire ) == nullptr ) {
        fungal_effects().create_spores( p );
    }

    if( params.destroy ) {
        sound_volume = bash->str_min * 2;
    } else {
        if( sound_vol == -1 ) {
            sound_volume = std::min<int>( bash->str_min * 1.5, bash->str_max );
        } else {
            sound_volume = sound_vol;
        }
    }

    soundfxid = "smash_success";
    const translation &sound = bash->sound;
    // Set this now in case the ter_set below changes this
    const bool will_collapse = smash_ter &&
                               has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p ) && !has_flag( ter_furn_flag::TFLAG_INDOORS, p );
    const bool tent = smash_furn && !bash->tent_centers.empty();
    bool set_to_air = false;
    bool phased = false;

    // Special code to collapse the tent if destroyed
    if( tent ) {
        // Get ids of possible centers
        std::set<furn_id> centers;
        for( const auto &cur_id : bash->tent_centers ) {
            if( cur_id.is_valid() ) {
                centers.insert( cur_id );
            }
        }

        std::optional<std::pair<tripoint_bub_ms, furn_id>> tentp;

        // Find the center of the tent
        // First check if we're not currently bashing the center
        if( centers.count( furn( p ) ) > 0 ) {
            tentp.emplace( p, furn( p ) );
        } else {
            for( const tripoint_bub_ms &pt : points_in_radius( p, bash->collapse_radius ) ) {
                const furn_id &f_at = furn( pt );
                // Check if we found the center of the current tent
                if( centers.count( f_at ) > 0 ) {
                    tentp.emplace( pt, f_at );
                    break;
                }
            }
        }
        // Didn't find any tent center, wreck the current tile
        if( !tentp ) {
            if( bash ) {
                if( smash_ter ) {
                    drop_bash_results( terid, p );
                } else {
                    drop_bash_results( furnid, p );
                }
                spawn_items( p, item_group::items_from( bash->drop_group, calendar::turn ) );
                furn_set( p, furn_bash.furn_set );
            }
        } else {
            // Take the tent down
            const std::optional<map_furn_bash_info> &tent_bash = tentp->second.obj().bash;
            const int rad = tent_bash ? tent_bash->collapse_radius : 0;
            for( const tripoint_bub_ms &pt : points_in_radius( tentp->first, rad ) ) {
                const furn_id &frn = furn( pt );
                if( frn == furn_str_id::NULL_ID() ) {
                    continue;
                }
                const std::optional<map_furn_bash_info> &tent_recur_bash = frn.obj().bash;
                // Check if we share a center type and thus a "tent type"
                if( tent_recur_bash ) {
                    for( const auto &cur_id : tent_recur_bash->tent_centers ) {
                        if( centers.count( cur_id.id() ) > 0 ) {
                            // Found same center, wreck current tile
                            spawn_items( p, item_group::items_from( tent_recur_bash->drop_group, calendar::turn ) );
                            furn_set( pt, tent_recur_bash->furn_set );
                            break;
                        }
                    }
                }
            }
        }
        soundfxvariant = "smash_cloth";
    } else if( smash_furn ) {
        furn_set( p, furn_bash.furn_set );
        for( item &it : i_at( p ) ) {
            it.on_drop( p, *this );
        }
        // HACK: Hack alert.
        // Signs have cosmetics associated with them on the submap since
        // furniture can't store dynamic data to disk. To prevent writing
        // mysteriously appearing for a sign later built here, remove the
        // writing from the submap.
        delete_signage( p );
    } else if( !smash_ter ) {
        // Handle error earlier so that we can assume smash_ter is true below
        debugmsg( "terrain %s does not have bash.ter_set set!",
                  ter( p ).obj().id.c_str() );
    } else if( has_original_terrain_at( p ) && ter( p )->has_flag( "PHASE_BACK" ) ) {
        const ter_id orig = get_original_terrain_at( p );
        ter_set( p, orig );
        phased = true;
    } else if( params.bashing_from_above && ter_bash.ter_set_bashed_from_above ) {
        // If this terrain is being bashed from above and this terrain
        // has a valid post-destroy bashed-from-above terrain, set it
        ter_set( p, ter_bash.ter_set_bashed_from_above );
    } else if( ter_bash.ter_set && !roof_of_below_tile ) {
        // If the terrain has a valid post-destroy terrain, set it
        ter_set( p, ter_bash.ter_set );
    } else {
        const ter_t &ter_below = ter( below ).obj();
        if( bash->bash_below && ter_below.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) ) {
            // When bashing the tile below, don't allow bashing the floor
            bash_params params_below = params; // Make a copy
            params_below.bashing_from_above = true;
            //the roof tile will be destroyed, so the below tile should also be destroyed
            params_below.destroy = true;
            bash_ter_furn( below, params_below );
        }

        set_to_air = roof_of_below_tile; //do not add the roof for the tile below if it was already removed
        furn_set( p, furn_str_id::NULL_ID() );
        if( repair_missing_ground && ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
            ter_set( p, ter_below.roof );
        } else {
            ter_set( p, ter_t_open_air );
        }
    }

    if( !tent ) {
        if( smash_ter ) {
            drop_bash_results( terid, p );
        } else {
            drop_bash_results( furnid, p );
        }
    }
    //regenerates roofs for tiles that should be walkable from above
    if( zlevels && smash_ter && !set_to_air && ter( p )->has_flag( "EMPTY_SPACE" ) &&
        ter( below )->has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) && !phased ) {
        const ter_str_id roof = get_roof( below, params.bash_floor && ter( below ).obj().movecost != 0 );
        ter_set( p, roof );
    }

    if( bash->explosive > 0 ) {
        explosion_handler::explosion( nullptr, p, bash->explosive, 0.8, false );
    }

    if( will_collapse && !has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p ) ) {
        collapse_at( tripoint_bub_ms( p ), params.silent, true, bash->explosive > 0 );
    }

    if( !bash->hit_field.first.is_null() ) {
        add_field( p, bash->hit_field.first, bash->hit_field.second );
    }
    if( !bash->destroyed_field.first.is_null() ) {
        add_field( p, bash->destroyed_field.first, bash->destroyed_field.second );
    }

    params.did_bash = true;
    params.success |= success; // Not always true, so that we can tell when to stop destroying
    params.bashed_solid = true;
    if( !sound.empty() && !params.silent ) {
        sounds::sound( p, sound_volume, sounds::sound_t::combat, sound, false,
                       soundfxid, soundfxvariant );
    }
}

bash_params map::bash( const tripoint_bub_ms &p, const int str,
                       bool silent, bool destroy, bool bash_floor,
                       const vehicle *bashing_vehicle, bool repair_missing_ground )
{
    // Temporary map is bound to a const reference for the call duration; bash returns by value.
    // NOLINTNEXTLINE(clang-analyzer-core.StackAddressEscape)
    return bash( p, {{{damage_bash, str}}}, silent, destroy, bash_floor, bashing_vehicle,
    repair_missing_ground );
}
bash_params map::bash( const tripoint_bub_ms &p, const std::map<damage_type_id, int> &str,
                       bool silent, bool destroy, bool bash_floor,
                       const vehicle *bashing_vehicle, bool repair_missing_ground )
{
    bash_params bsh{
        str, silent, destroy, bash_floor, static_cast<float>( rng_float( 0, 1.0f ) ), false, false, false, false
    };
    if( !inbounds( p ) ) {
        return bsh;
    }

    const ter_id old_terrain = ter( p );
    const furn_id old_furniture = furn( p );
    const int old_damage = get_map_damage( p );
    bool bashed_sealed = false;
    if( has_flag( ter_furn_flag::TFLAG_SEALED, p ) ) {
        bash_ter_furn( p, bsh, repair_missing_ground );
        bashed_sealed = true;
    }

    bash_field( p, bsh );

    // Don't bash items inside terrain/furniture with SEALED flag
    if( !bashed_sealed ) {
        bash_items( p, bsh );
    }
    // Don't bash the vehicle doing the bashing
    const vehicle *veh = veh_pointer_or_null( veh_at( p ) );
    if( veh != nullptr && veh != bashing_vehicle ) {
        bash_vehicle( p, bsh );
    }

    // If we still didn't bash anything solid (a vehicle) or a tile with SEALED flag, bash ter/furn
    if( !bsh.bashed_solid && !bashed_sealed ) {
        bash_ter_furn( p, bsh, repair_missing_ground );
    }

    // If the bash operation modified the tile (solid) then treat it as a
    // deliberate map modification and clear any recorded original terrain
    // to avoid incorrect phase-change reversion.
    if( bsh.did_bash && bsh.bashed_solid ) {
        clear_original_terrain_at( p );
    }

    bsh.did_damage |= ter( p ) != old_terrain || furn( p ) != old_furniture ||
                      get_map_damage( p ) != old_damage;
    return bsh;
}

void map::bash_items( const tripoint_bub_ms &p, bash_params &params )
{
    if( !has_items( p ) || has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        return;
    }

    std::vector<item> smashed_contents;
    map_stack bashed_items = i_at( p );
    bool smashed_glass = false;
    for( auto bashed_item = bashed_items.begin(); bashed_item != bashed_items.end(); ) {
        // the check for active suppresses Molotovs smashing themselves with their own explosion
        int glass_portion = bashed_item->made_of( material_glass );
        float glass_fraction = glass_portion / static_cast<float>( bashed_item->type->mat_portion_total );
        if( glass_portion && !bashed_item->active && rng_float( 0.0f, 1.0f ) < glass_fraction * 0.5f ) {
            params.did_bash = true;
            params.did_damage = true;
            smashed_glass = true;
            for( const item *bashed_content : bashed_item->all_items_top() ) {
                smashed_contents.emplace_back( *bashed_content );
            }
            bashed_item = bashed_items.erase( bashed_item );
        } else {
            ++bashed_item;
        }
    }
    // Now plunk in the contents of the smashed items.
    spawn_items( p, smashed_contents );

    // Add a glass sound even when something else also breaks
    if( smashed_glass && !params.silent ) {
        sounds::sound( p, 12, sounds::sound_t::combat, _( "glass shattering." ), false,
                       "smash_success", "smash_glass_contents" );
    }
}

void map::bash_vehicle( const tripoint_bub_ms &p, bash_params &params )
{
    // Smash vehicle if present
    if( const optional_vpart_position vp = veh_at( p ) ) {
        int hp_before = 0;
        int parts_before = 0;
        for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
            hp_before += part.part().hp();
            ++parts_before;
        }
        for( const std::pair<const damage_type_id, int> &dam : params.strength ) {
            vp->vehicle().damage( *this, vp->part_index(), dam.second, dam.first );
        }
        int hp_after = 0;
        int parts_after = 0;
        for( const vpart_reference &part : vp->vehicle().get_all_parts() ) {
            hp_after += part.part().hp();
            ++parts_after;
        }
        params.did_damage |= hp_after < hp_before || parts_after < parts_before;
        if( !params.silent ) {
            sounds::sound( p, 18, sounds::sound_t::combat, _( "crash!" ), false,
                           "smash_success", "hit_vehicle" );
        }

        params.did_bash = true;
        params.success = true;
        params.bashed_solid = true;
    }
}

void map::bash_field( const tripoint_bub_ms &p, bash_params &params )
{
    std::vector<field_type_id> to_remove;
    for( const std::pair<const field_type_id, field_entry> &fd : field_at( p ) ) {
        if( fd.first->bash_info && !fd.first->indestructible ) {
            params.did_bash = true;
            params.bashed_solid = true; // To prevent bashing furniture/vehicles
            to_remove.push_back( fd.first );
        }
    }
    for( field_type_id fd : to_remove ) {
        params.did_damage = true;
        remove_field( p, fd );
        // A zero-intensity entry remains in the field container until field
        // processing runs.  That stale entry would intercept an immediate
        // follow-up bash (for example, cutting a no-stump tree through webs),
        // so erase a successfully bashed field synchronously.
        delete_field( p, fd );
    }
}

void map::drop_bash_results( const map_data_common_t &ter_furn, const tripoint_bub_ms &p )
{
    auto spawn_items_or_charges = []( map & here, const tripoint_bub_ms & p, const itype_id it,
    const int qty ) {
        // there seems to be some way to replace it with add_item_or_charges()
        // but it results in charges spawned in dumb ways, so i dropped it
        if( it->count_by_charges() ) {
            here.spawn_item( p, it, 1, qty );
        } else {
            here.spawn_item( p, it, qty );
        }
    };

    auto drop_components_or_subcomponents = [spawn_items_or_charges](
    const std::vector<std::pair<itype_id, int>> &it_qty_v, const tripoint_bub_ms & p )->void {

        map &here = get_map();

        if( it_qty_v.empty() )
        {
            return;
        }

        add_msg_debug( debugmode::DF_MAP, "drop_bash_results():" );

        for( const std::pair<itype_id, int> &it_qty : it_qty_v )
        {
            const std::vector<item_comp> sub_uncraft_components = item( it_qty.first ).get_uncraft_components();

            if( sub_uncraft_components.empty() ) {
                // if no subcomponents, just straight drop 100% of item count
                spawn_items_or_charges( here, p, it_qty.first->id, it_qty.second );
                add_msg_debug( debugmode::DF_MAP, "type 1, plain item: %s, %s pcs.",
                               it_qty.first->id.c_str(), it_qty.second );
            } else {
                // if subcomponents, drop a bit of subcomponents and a bit of components
                const float broken_qty = rng_float( 0.1f, 0.4f );
                for( const item_comp &sub_comp : sub_uncraft_components ) {
                    const int qty_or_charges_comp =  sub_comp.count * std::round( it_qty.second * broken_qty );
                    spawn_items_or_charges( here, p, sub_comp.type, qty_or_charges_comp );
                    add_msg_debug( debugmode::DF_MAP, "type 2, subcomponent: %s, %s pcs.",
                                   sub_comp.type->id.c_str(), qty_or_charges_comp );
                }
                const int qty_or_charges = std::round( it_qty.second * ( 1 - broken_qty ) );
                spawn_items_or_charges( here, p, it_qty.first->id, qty_or_charges );
                add_msg_debug( debugmode::DF_MAP, "type 3, component: %s, %s pcs.",
                               it_qty.first->id.c_str(), qty_or_charges ) ;
            }
        }
    };

    // todo: do the same component recursive loop for generic salvaging
    if( !ter_furn.base_item.is_null() ) {
        // if has underlying item, take it's uncraft components as bash result

        std::vector<std::pair<itype_id, int>> it_qty_v;
        it_qty_v.reserve( ter_furn.get_uncraft_components().size() );
        for( const item_comp &comp : ter_furn.get_uncraft_components() ) {
            it_qty_v.emplace_back( comp.type, comp.count );
        }
        drop_components_or_subcomponents( it_qty_v, p );
    } else {
        if( ter_furn.bash_info().has_value() ) {
            if( ter_furn.bash_info().value().drop_group == Item_spawn_data_EMPTY_GROUP
                && ter_furn.deconstruct_info().has_value()
                && ter_furn.deconstruct_info().value().drop_group != Item_spawn_data_EMPTY_GROUP ) {
                // if drop_group is not defined manually, and we have deconstruct group
                // then pick deconstruct group as a base, break it a bit, and then drop it.

                const std::map<const itype *, std::pair<int, int>> every_item = item_group::spawn_data_from_group(
                            ter_furn.deconstruct_info().value().drop_group )->every_item_min_max();
                std::vector<std::pair<itype_id, int>> it_qty_v;

                it_qty_v.reserve( every_item.size() );
                for( const std::pair<const itype *, std::pair<int, int>> item_instance : every_item ) {
                    it_qty_v.emplace_back( item_instance.first->id, rng( item_instance.second.first,
                                           item_instance.second.second ) );
                }
                drop_components_or_subcomponents( it_qty_v, p );
            } else {
                map &here = get_map();
                here.spawn_items( p, item_group::items_from( ter_furn.bash_info().value().drop_group,
                                  calendar::turn ) );
            }
        }
    }
}

void map::destroy( const tripoint_bub_ms &p, const bool silent )
{
    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    while( count <= 25 && bash( p, 999, silent, true ).success ) {
        count++;
    }
    clear_original_terrain_at( p );
}

void map::destroy_furn( const tripoint_bub_ms &p, const bool silent )
{
    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    while( count <= 25 && furn( p ) != furn_str_id::NULL_ID() &&
           bash( p, 999, silent, true ).success ) {
        count++;
    }

    clear_original_terrain_at( p );
}

void map::destroy_vehicle( const tripoint_bub_ms &p, const bool silent )
{
    if( !veh_at( p ) ) {
        return;
    }

    // Break if it takes more than 25 destructions to remove to prevent infinite loops
    // Example: A bashes to B, B bashes to A leads to A->B->A->...
    int count = 0;
    bash_params bsh{
        {{{damage_bash, 999}}}, silent, true, false, static_cast<float>( rng_float( 0, 1.0f ) ), false, false, false, false
    };
    while( count <= 25 && veh_at( p ) ) {
        bash_vehicle( p, bsh );
        count++;
    }
}

void map::batter( const tripoint_bub_ms &p, int power, int tries, const bool silent )
{
    int count = 0;
    while( count < tries && bash( p, power, silent ).success ) {
        count++;
    }
}

void map::crush( const tripoint_bub_ms &p )
{
    creature_tracker &creatures = get_creature_tracker();
    Character *crushed_player = creatures.creature_at<Character>( this->get_abs( p ) );

    if( crushed_player != nullptr ) {
        bool player_inside = false;
        if( crushed_player->in_vehicle ) {
            const optional_vpart_position vp = veh_at( p );
            player_inside = vp && vp->is_inside();
        }
        // FIXME: Hardcoded damage types
        if( !player_inside ) { //If there's a player at p and he's not in a covered vehicle...
            //This is the roof coming down on top of us, no chance to dodge
            crushed_player->add_msg_player_or_npc( m_bad, _( "You are crushed by the falling debris!" ),
                                                   _( "<npcname> is crushed by the falling debris!" ) );
            // TODO: Make this depend on the ceiling material
            const int dam = rng( 0, 40 );
            // Torso and head take the brunt of the blow
            crushed_player->deal_damage( nullptr, bodypart_id( "head" ), damage_instance( damage_bash,
                                         dam * .25 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash,
                                         dam * .45 ) );
            // Legs take the next most through transferred force
            crushed_player->deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash,
                                         dam * .10 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash,
                                         dam * .10 ) );
            // Arms take the least
            crushed_player->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_bash,
                                         dam * .05 ) );
            crushed_player->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_bash,
                                         dam * .05 ) );

            // Pin whoever got hit
            crushed_player->add_effect( effect_crushed, 1_turns, true );
            crushed_player->check_dead_state( this );
        }
    }

    if( monster *const monhit = creatures.creature_at<monster>( p ) ) {
        // 25 ~= 60 * .45 (torso)
        monhit->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash, rng( 0,
                             25 ) ) );

        // Pin whoever got hit
        monhit->add_effect( effect_crushed, 1_turns, true );
        monhit->check_dead_state( this );
    }

    if( const optional_vpart_position vp = veh_at( p ) ) {
        // Arbitrary number is better than collapsing house roof crushing APCs
        vp->vehicle().damage( *this, vp->part_index(), rng( 100, 1000 ), damage_bash, false );
    }
}

double map::shoot( const tripoint_bub_ms &p, projectile &proj, const bool hit_items )
{
    if( !inbounds( p ) ) {
        debugmsg( "Called map::shoot on out-of-bounds tile %s", p.to_string() );
        return 0;
    }
    // TODO: make bashing better at destroying, worse at penetrating
    std::map<damage_type_id, float> dmg_by_type {};
    damage_instance &impact = proj.multishot ? proj.shot_impact : proj.impact;
    for( const damage_unit &dam : impact ) {
        dmg_by_type[dam.type] +=
            dam.amount * dam.damage_multiplier * dam.unconditional_damage_mult +
            dam.res_pen * dam.res_mult * dam.unconditional_res_mult;
    }
    const float initial_damage = std::accumulate( dmg_by_type.begin(), dmg_by_type.end(), 0.0f,
    []( float acc, const std::pair<const damage_type_id, float> &dmg ) {
        return acc + dmg.second;
    } );
    if( initial_damage < 0 ) {
        return 0;
    }
    // TODO: use this for more than just vehicle parts
    const damage_type_id &main_damage_type = std::max_element( dmg_by_type.begin(), dmg_by_type.end(),
            []( const std::pair<const damage_type_id, float> &a,
    const std::pair<const damage_type_id, float> &b ) {
        return a.second < b.second;
    } )->first;

    // damage value that may be reduced by vehicles, furniture, terrain or fields
    float dam = initial_damage;

    const auto &ammo_effects = proj.proj_effects;
    const bool incendiary = ammo_effects.count( ammo_effect_INCENDIARY );
    const bool ignite = ammo_effects.count( ammo_effect_IGNITE );
    const bool laser = ammo_effects.count( ammo_effect_LASER );
    bool hit_something = false;

    if( const optional_vpart_position vp = veh_at( p ) ) {
        dam = vp->vehicle().damage( *this, vp->part_index(), dam, main_damage_type, hit_items );
    } else {
        // This lambda is only called if the furniture/terrain has shoot data!
        const auto shoot_furn_ter = [&]( const map_data_common_t &data ) {
            const map_shoot_info &shoot = *data.shoot;
            bool destroyed = false;

            // if you are aiming at this tile, you can never miss
            if( hit_items || x_in_y( shoot.chance_to_hit, 100 ) ) {
                if( laser ) {
                    dam -= rng( shoot.reduce_dmg_min_laser, shoot.reduce_dmg_max_laser );
                } else {
                    dam -= rng( shoot.reduce_dmg_min, shoot.reduce_dmg_max );
                }
                // lasers can't destroy some types of furn/ter you can shoot through
                if( !laser || !shoot.no_laser_destroy ) {
                    // important to use initial damage, energy from reduction has gone into the furn/ter
                    const int min_damage = int( initial_damage ) - shoot.destroy_dmg_min;
                    const int max_damage = shoot.destroy_dmg_max - shoot.destroy_dmg_min;
                    if( x_in_y( min_damage, max_damage ) ) {
                        // don't need to duplicate all the destruction logic here
                        bash_params bsh{ {}, false, true, false, 0.0, false, false, false, false };
                        bash_ter_furn( p, bsh );
                        destroyed = true;
                    }
                }
                if( dam <= 0 && get_player_view().sees( *this,  p ) ) {
                    add_msg( _( "The shot is stopped by the %s!" ), data.name() );
                }
                // only very flammable furn/ter can be set alight with incendiary rounds
                if( data.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
                    if( incendiary && x_in_y( initial_damage, 100 ) ) {
                        // 1% chance for 1 damage
                        add_field( p, fd_fire, 1 );
                    }
                    if( ignite ) {
                        add_field( p, fd_fire, 1 );
                    }
                }
                // bash_ter_furn already triggers the alarm
                // TODO: fix alarm event weirdness (not just here, also in bash, hack, etc)
                if( !destroyed && data.has_flag( ter_furn_flag::TFLAG_ALARMED ) ) {
                    sounds::sound( p, 40, sounds::sound_t::alarm, _( "an alarm go off!" ),
                                   false, "environment", "alarm" );
                }
                return true;
            }
            return false;
        };

        const furn_id &furniture = furn( p );
        const ter_id &terrain = ter( p );

        // shoot through furniture or terrain and see if we hit something
        if( furniture->shoot ) { // Shoot data is optional, most furniture will never trigger this
            hit_something |= shoot_furn_ter( furniture.obj() );
        } else if( terrain->shoot ) { // Shoot data is optional, most terrain will never trigger this
            hit_something |= shoot_furn_ter( terrain.obj() );
            // fall back to just bashing when shoot data is not defined
        } else if( impassable( p ) && !is_transparent( p ) ) {
            bash( p, dam, false );
            dam = 0;
        }
    }
    dam = std::max( 0.0f, dam );

    // apply trail from ammo effect
    for( const ammo_effect_str_id &ae_str : proj.proj_effects ) {
        for( const trail_field_effect &trail : ae_str.obj().trail_field_types ) {
            if( !trail.field_type.is_null() && x_in_y( trail.chance, 100 ) ) {
                add_field( p, trail.field_type, rng( trail.intensity_min, trail.intensity_max ) );
            }
        }
    }

    // Check fields?
    field &fields_there = field_at( p );
    if( fields_there.field_count() > 0 ) {
        // Need to make a copy since 'remove_field' modifies the value
        field fields_copy = fields_there;
        for( const std::pair<const field_type_id, field_entry> &fd : fields_copy ) {
            const std::optional<map_fd_bash_info> &bash_info = fd.first->bash_info;
            if( bash_info && bash_info->str_min > 0 && !fd.first->indestructible ) {
                if( incendiary ) {
                    add_field( p, fd_fire, fd.second.get_field_intensity() - 1 );
                } else if( dam > 5 + fd.second.get_field_intensity() * 5 &&
                           one_in( 5 - fd.second.get_field_intensity() ) ) {
                    dam -= rng( 1, 2 + fd.second.get_field_intensity() * 2 );
                    remove_field( p, fd.first );
                }
            }
        }
    }

    // Rescale the damage
    double multiplier = 1.0;
    if( dam <= 0 ) {
        impact.clear();
        return 0;
    } else if( dam < initial_damage ) {
        multiplier = dam / static_cast<double>( initial_damage );
    }

    // for now, shooting furniture or terrain protects any items
    if( hit_items && !hit_something ) {
        // Make sure the message is sensible for the ammo effects. Lasers aren't projectiles.
        std::string damage_message;
        if( ammo_effects.count( ammo_effect_LASER ) ) {
            damage_message = _( "laser beam" );
        } else if( ammo_effects.count( ammo_effect_LIGHTNING ) ) {
            damage_message = _( "bolt of electricity" );
        } else if( ammo_effects.count( ammo_effect_PLASMA ) ) {
            damage_message = _( "bolt of plasma" );
        } else {
            damage_message = _( "flying projectile" );
        }

        // Now, smash items on that tile.
        // dam / 3, because bullets aren't all that good at destroying items...
        smash_items( p, dam / 3, damage_message );
    }
    return multiplier;
}

bool map::hit_with_acid( const tripoint_bub_ms &p )
{
    if( passable( p ) ) {
        return false;    // Didn't hit the tile!
    }
    const ter_id &t = ter( p );
    if( t == ter_t_wall_glass || t == ter_t_wall_glass_alarm ||
        t == ter_t_vat ) {
        ter_set( p, ter_t_floor );
    } else if( t == ter_t_door_c || t == ter_t_door_locked || t == ter_t_door_locked_peep ||
               t == ter_t_door_locked_alarm ) {
        if( one_in( 3 ) ) {
            ter_set( p, ter_t_door_b );
        }
    } else if( t == ter_t_door_bar_c || t == ter_t_door_bar_o || t == ter_t_door_bar_locked ||
               t == ter_t_bars ||
               t == ter_t_reb_cage ) {
        ter_set( p, ter_t_floor );
        add_msg_if_player_sees( p, m_warning, _( "The metal bars melt!" ) );
    } else if( t == ter_t_door_b ) {
        if( one_in( 4 ) ) {
            ter_set( p, ter_t_door_frame );
        } else {
            return false;
        }
    } else if( t == ter_t_window || t == ter_t_window_alarm || t == ter_t_window_no_curtains ) {
        ter_set( p, ter_t_window_empty );
    } else if( t == ter_t_wax ) {
        ter_set( p, ter_t_floor_wax );
    } else if( t == ter_t_gas_pump || t == ter_t_gas_pump_smashed ) {
        return false;
    } else if( t == ter_t_card_science || t == ter_t_card_military || t == ter_t_card_industrial ) {
        ter_set( p, ter_t_card_reader_broken );
    }
    return true;
}

// returns true if terrain stops fire
bool map::hit_with_fire( const tripoint_bub_ms &p )
{
    if( passable( p ) ) {
        return false;    // Didn't hit the tile!
    }

    // non passable but flammable terrain, set it on fire
    if( has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
        has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ) {
        add_field( p, fd_fire, 3 );
    }
    return true;
}

bool map::open_door( Creature const &u, const tripoint_bub_ms &p, const bool inside,
                     const bool check_only )
{
    if( u.has_effect( effect_incorporeal ) || impassable_field_at( p ) ||
        u.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        return false;
    }

    const ter_t &ter = this->ter( p ).obj();
    const furn_t &furn = this->furn( p ).obj();
    if( ter.open ) {
        if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
            return false;
        }

        if( !check_only ) {
            sounds::sound( p, 6, sounds::sound_t::movement, _( "swish" ), true,
                           "open_door", ter.id.str() );
            ter_set( p, ter.open );

            if( u.is_avatar() && u.as_avatar()->schizo_symptoms( 50 ) &&
                !ter.has_flag( ter_furn_flag::TFLAG_TRANSPARENT ) ) {
                tripoint_bub_ms mp = p + point_rel_ms( -2 * u.pos_bub().xy().raw() ) + tripoint_rel_ms{ 2 * p.x(), 2 * p.y(), p.z() };
                g->spawn_hallucination( mp );
            }
        }

        return true;
    } else if( furn.open ) {
        if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
            return false;
        }

        if( !check_only ) {
            sounds::sound( p, 6, sounds::sound_t::movement, _( "swish" ), true,
                           "open_door", furn.id.str() );
            furn_set( p, furn.open );
        }

        return true;
    } else if( const optional_vpart_position vp = veh_at( p ) ) {
        const optional_vpart_position creature_veh = veh_at( u.pos_bub() );
        const bool creature_outside = !creature_veh.has_value() ||
                                      &creature_veh->vehicle() != &veh_at( p )->vehicle();

        const int openable = vp->vehicle().next_part_to_open( vp->part_index(), creature_outside, false );
        if( openable >= 0 ) {
            if( !check_only ) {
                if( ( u.is_npc() || u.is_avatar() ) &&
                    !vp->vehicle().handle_potential_theft( *u.as_character() ) ) {
                    return false;
                }
                vp->vehicle().open_all_at( *this, openable );
            }

            return true;
        }

        return false;
    }

    return false;
}

void map::translate( const ter_id &from, const ter_id &to )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s",
                  from.obj().name(),
                  from.obj().name() );
        return;
    }
    for( const tripoint_bub_ms &p : points_on_zlevel() ) {
        if( ter( p ) == from ) {
            ter_set( p, to );
        }
    }
}

//This function performs the translate function within a given radius of the player.
void map::translate_radius( const ter_id &from, const ter_id &to, float radi,
                            const tripoint_bub_ms &p,
                            const bool same_submap, const bool toggle_between )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s", from.obj().name(), to.obj().name() );
        return;
    }

    const tripoint_abs_omt abs_omt_p = coords::project_to<coords::omt>( get_abs( p ) );
    for( const tripoint_bub_ms &t : points_on_zlevel() ) {
        const tripoint_abs_omt abs_omt_t = coords::project_to<coords::omt>( get_abs( t ) );
        const float radiX = trig_dist( p, t );
        if( ter( t ) == from ) {
            // within distance, and either no submap limitation or same overmap coords.
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                ter_set( t, to );
            }
        } else if( toggle_between && ter( t ) == to ) {
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                ter_set( t, from );
            }
        }
    }
}

// NOLINTNEXTLINE(readability-make-member-function-const)
void map::transform_radius( const ter_furn_transform_id &transform, int radi,
                            const tripoint_abs_ms &p )
{
    if( !inbounds( p - point( radi, radi ) ) || !inbounds( p + point( radi, radi ) ) ) {
        debugmsg( "transform_radius called for area out of bounds" );
    }
    tripoint_bub_ms const loc = get_bub( p );
    for( tripoint_bub_ms const &t : points_in_radius( loc, radi, 0 ) ) {
        if( trig_dist( loc, t ) <= radi ) {
            transform->transform( *this, t );
        }
    }
}

void map::transform_line( const ter_furn_transform_id &transform, const tripoint_abs_ms &first,
                          const tripoint_abs_ms &second )
{
    if( !inbounds( first ) || !inbounds( second ) ) {
        debugmsg( "transform_line called for line out of bounds" );
    }
    for( const tripoint_abs_ms &t : line_to( first, second ) ) {
        transform->transform( *this, get_bub( t ) );
    }
}

bool map::close_door( const tripoint_bub_ms &p, const bool inside, const bool check_only )
{
    if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
        return false;
    }

    const ter_t &ter = this->ter( p ).obj();
    const furn_t &furn = this->furn( p ).obj();
    if( ter.close && !furn.id ) {
        if( !check_only ) {
            sounds::sound( p, 10, sounds::sound_t::movement, _( "swish" ), true,
                           "close_door", ter.id.str() );
            ter_set( p, ter.close );
        }
        return true;
    } else if( furn.close ) {
        if( !check_only ) {
            sounds::sound( p, 10, sounds::sound_t::movement, _( "swish" ), true,
                           "close_door", furn.id.str() );
            furn_set( p, furn.close );
        }
        return true;
    }
    return false;
}

std::string map::get_signage( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return "";
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return std::string();
    }

    return current_submap->get_signage( l );
}

void map::set_signage( const tripoint_bub_ms &p, const std::string &message )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried set signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->set_signage( l, message );
}

void map::delete_signage( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to delete signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->delete_signage( l );
}

int map::get_radiation( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get radiation at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return 0;
    }

    return current_submap->get_radiation( l );
}

void map::set_radiation( const tripoint_bub_ms &p, const int value )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set radiation at (%d,%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->set_radiation( l, value );
}

void map::adjust_radiation( const tripoint_bub_ms &p, const int delta )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to adjust radiation at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    int current_radiation = current_submap->get_radiation( l );
    current_submap->set_radiation( l, current_radiation + delta );
}

units::temperature_delta map::get_temperature_mod( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return units::from_kelvin_delta( 0 );
    }

    const submap *const current_submap = unsafe_get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get temperature at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(),
                  p.z() );
        return units::from_kelvin_delta( 0 );
    }

    return current_submap->get_temperature_mod();
}

void map::set_temperature_mod( const tripoint_bub_ms &p,
                               units::temperature_delta new_temperature_mod )
{
    if( !inbounds( p ) ) {
        return;
    }
    submap *const current_submap = unsafe_get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set temperature at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(),
                  p.z() );
        return;
    }

    current_submap->set_temperature_mod( new_temperature_mod );
}

std::unordered_set<item_location> map::all_items( Character &who, accessor_flags flags )
{
    // Includes dummy filter that all items pass, only accessor_flags determines what gets returned.
    return all_items( return_true<item>, who, flags );
}

std::unordered_set<item_location> map::all_items( const std::function<bool( const item & )> &filter,
        Character &who, accessor_flags flags )
{
    std::unordered_set<item_location> ret;

    auto recursive_add_contained_items = [&]( const std::function<bool( const item & )> &filter,
    item_location & it ) {
        it->visit_items( [&]( item * content_item, item * parent ) {
            if( !parent ) {
                // This is itself the top-level item.
                // E.g. Calling visit_items() on a backpack > 2 soaps would first visit the backpack, which has no parent (it is not contained in itself)
                // So just skip to the actual contents, rather than trying to say the backpack is in itself.
                return VisitResponse::NEXT;
            }
            if( filter( *content_item ) ) {
                item_location content_loc = form_loc_recursive( it, *content_item );
                ret.emplace( content_loc );
            }
            return VisitResponse::NEXT;
        } );
    };


    if( flags & Access_Inventory )  {
        for( item_location &it : who.all_items_loc() ) {
            if( filter( *it ) ) {
                // NOTE: No need to recursively check here, all_items_loc() already did that.
                ret.emplace( it );
            }
        }
    }


    if( flags & Access_Map_All )  {
        for( int i = min_z(); i <= max_z(); i++ ) {
            for( const tripoint_bub_ms &pt : points_on_zlevel( i ) ) {
                for( item &it : i_at( pt ) ) {
                    // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                    item_location there( map_cursor( pt ), &it );
                    recursive_add_contained_items( filter, there );
                    if( filter( it ) ) {
                        ret.emplace( there );
                    }
                }
            }
        }
    } else if( flags & Access_Map_Current_Z )  {
        for( const tripoint_bub_ms &pt : points_on_zlevel( who.posz() ) ) {
            for( item &it : i_at( pt ) ) {
                // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                item_location there( map_cursor( pt ), &it );
                recursive_add_contained_items( filter, there );
                if( filter( it ) ) {
                    ret.emplace( there );
                }
            }
        }
    } else if( flags & Access_Map_Around )  {
        for( const tripoint_bub_ms &pt : points_in_radius( who.pos_bub(), pickup_range ) ) {
            for( item &it : i_at( pt ) ) {
                // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                item_location there( map_cursor( pt ), &it );
                recursive_add_contained_items( filter, there );
                if( filter( it ) ) {
                    ret.emplace( there );
                }
            }
        }
    }

    if( flags & Access_Vehicle )  {
        for( wrapped_vehicle &v : get_vehicles() ) {
            vehicle *veh = v.v;
            if( veh ) {
                for( vpart_reference vp : veh->get_all_parts() ) {
                    for( item &it : veh->get_items( vp.part() ) ) {
                        // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                        item_location there( vehicle_cursor( *veh, vp.part_index() ), &it );
                        recursive_add_contained_items( filter, there );
                        if( filter( it ) ) {
                            ret.emplace( there );
                        }
                    }
                }
            }
        }
    }

    return ret;
}

// Items: 3D

map_stack map::i_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        nulitems.clear();
        return map_stack{ &nulitems, p, this};
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        nulitems.clear();
        return map_stack{ &nulitems, p, this};
    }

    return map_stack{ &current_submap->get_items( l ), p, this};
}

map_stack::iterator map::i_rem( const tripoint_bub_ms &p, const map_stack::const_iterator &it )
{
    point_sm_ms l;
    submap *const current_submap = get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        nulitems.clear();
        return map_stack{ &nulitems, p, this} .begin();
    }

    current_submap->update_lum_rem( l, *it );
    if( it->is_emissive() ) {
        set_lightmap_cache_dirty( p.z() );
    }

    return current_submap->get_items( l ).erase( it );
}

void map::i_rem( const tripoint_bub_ms &p, item *it )
{
    map_stack map_items = i_at( p );
    map_stack::const_iterator iter = map_items.get_iterator_from_pointer( it );
    if( iter != map_items.end() ) {
        i_rem( p, iter );
    }
}

void map::i_clear( const tripoint_bub_ms &p )
{
    point_sm_ms l;
    submap *const current_submap = get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to clear items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    if( current_submap->get_lum( l ) > 0 ) {
        set_lightmap_cache_dirty( p.z() );
    }
    current_submap->set_lum( l, 0 );
    current_submap->get_items( l ).reset();
}

std::vector<item *> map::spawn_items( const tripoint_bub_ms &p, const std::vector<item> &new_items )
{
    std::vector<item *> ret;
    if( !inbounds( p ) || has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return ret;
    }
    const bool swimmable = has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p );
    for( const item &new_item : new_items ) {

        if( new_item.made_of( phase_id::LIQUID ) && swimmable ) {
            continue;
        }
        item &it = add_item_or_charges( p, new_item );
        if( !it.is_null() ) {
            ret.push_back( &it );
        }
    }

    return ret;
}

void map::spawn_artifact( const tripoint_bub_ms &p, const relic_procgen_id &id,
                          const int max_attributes,
                          const int power_level, const int max_negative_power, const bool is_resonant )
{
    relic_procgen_data::generation_rules rules;
    rules.max_attributes = max_attributes;
    rules.power_level = power_level;
    rules.max_negative_power = max_negative_power;
    rules.resonant = is_resonant;

    add_item_or_charges( p, id->create_item( rules ) );
}

void map::spawn_item( const tripoint_bub_ms &p, const itype_id &type_id, const unsigned quantity,
                      const int charges, const time_point &birthday, const int damlevel, const std::set<flag_id> &flags,
                      const std::string &variant, const std::string &faction )
{
    if( type_id.is_null() ) {
        return;
    }

    if( item_is_blacklisted( type_id ) ) {
        return;
    }
    // recurse to spawn (quantity - 1) items
    for( size_t i = 1; i < quantity; i++ ) {
        spawn_item( p, type_id, 1, charges, birthday, damlevel, flags, variant, faction );
    }
    if( auto prepared = prepare_spawn_item( p, type_id, charges, birthday, damlevel, flags, variant,
                                            faction ) ) {
        add_item_or_charges( p, *prepared );
    }
}

std::optional<item> map::prepare_spawn_item( const tripoint_bub_ms &p, const itype_id &type_id,
        const int charges, const time_point &birthday, const int damlevel, const std::set<flag_id> &flags,
        const std::string &variant, const std::string &faction ) const
{
    if( type_id.is_null() || item_is_blacklisted( type_id ) ) {
        return std::nullopt;
    }
    // migrate and spawn the item
    itype_id mig_type_id = item_controller->migrate_id( type_id );
    item new_item( mig_type_id, birthday );
    new_item.set_itype_variant( variant );
    new_item.set_owner( faction_id( faction ) );
    if( one_in( 3 ) && new_item.has_flag( flag_VARSIZE ) ) {
        new_item.set_flag( flag_FIT );
    }

    if( charges && new_item.charges > 0 ) {
        //let's fail silently if we specify charges for an item that doesn't support it
        new_item.charges = charges;
    }
    new_item = new_item.in_its_container();
    new_item.set_owner( faction_id( faction ) ); // Set faction to the container as well
    if( ( new_item.made_of( phase_id::LIQUID ) && has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) ||
        has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return std::nullopt;
    }

    new_item.set_damage( damlevel );
    new_item.rand_degradation();
    for( const flag_id &flag : flags ) {
        new_item.set_flag( flag );
    }

    return new_item;
}

units::volume map::max_volume( const tripoint_bub_ms &p )
{
    return i_at( p ).max_volume();
}

// total volume of all the things
units::volume map::stored_volume( const tripoint_bub_ms &p )
{
    return i_at( p ).stored_volume();
}

// free space
units::volume map::free_volume( const tripoint_bub_ms &p )
{
    return i_at( p ).free_volume();
}

item_location map::add_item_or_charges_ret_loc( const tripoint_bub_ms &pos, item obj,
        bool overflow, Character *dropper )
{
    int copies = 1;
    std::pair<item *, tripoint_bub_ms> ret = _add_item_or_charges( pos, std::move( obj ), copies,
            overflow, dropper );
    if( ret.first != nullptr && !ret.first->is_null() ) {
        return item_location{ map_cursor{ get_abs( ret.second ) }, ret.first };
    }

    return {};
}

int map::transfer_item_or_charges( const tripoint_bub_ms &pos, item_location source,
                                   item prepared, Character &dropper, int source_range, bool overflow, item_location *placed )
{
    return transfer_item_or_charges_impl( pos, std::move( source ), std::move( prepared ), &dropper,
                                          source_range, overflow, placed, false );
}

int map::unload_furniture_item( item_location source, Character &who, item_location *placed )
{
    return source ? unload_furniture_item( who.pos_bub( *this ), source, item( *source ), who,
                                           placed ) : 0;
}

int map::unload_furniture_item( const tripoint_bub_ms &destination, const item_location &source,
                                item portion, Character &who, item_location *placed )
{
    if( !source || source.where() != item_location::type::map || source.has_parent() ||
        !has_loaded_submap( destination ) || !inbounds( source.pos_abs() ) ) {
        return 0;
    }
    const tripoint_bub_ms origin = who.pos_bub( *this );
    const tripoint_bub_ms pos = get_bub( source.pos_abs() );
    if( origin.z() != pos.z() || rl_dist( origin, pos ) > 1 ||
        origin.z() != destination.z() || rl_dist( origin, destination ) > 1 || !has_loaded_submap( pos ) ||
        !furn( pos )->has_flag( ter_furn_flag::TFLAG_SEALED ) ) {
        return 0;
    }
    return transfer_item_or_charges_impl( destination, source, std::move( portion ), &who,
                                          1, true, placed, true );
}

int map::settle_item_on_ground( const tripoint_bub_ms &pos, item_location source,
                                Character *dropper, item_location *placed )
{
    if( placed ) {
        *placed = item_location::nowhere;
    }
    if( !inbounds( pos ) || !source || source.where() != item_location::type::map ||
        source.has_parent() || source.pos_abs() != get_abs( pos ) ) {
        return 0;
    }
    if( !dropper && source->type->drop_action ) {
        if( placed ) {
            *placed = source;
        }
        return 0;
    }
    return transfer_item_or_charges_impl( pos, source, item( *source ), dropper,
                                          0, true, placed, true );
}

int map::transfer_item_or_charges_impl( const tripoint_bub_ms &pos, item_location source,
                                        item prepared, Character *dropper, int source_range, bool overflow,
                                        item_location *placed, bool direct_map_source )
{
    if( placed ) {
        *placed = item_location::nowhere;
    }
    if( !source || prepared.count() <= 0 || prepared.typeId() != source->typeId() ||
        prepared.count() > source->count() ||
        ( !source->count_by_charges() && prepared.count() != source->count() ) ) {
        return 0;
    }
    const auto context = get_context_reference();
    std::optional<character_action_guard> lifetime;
    if( dropper ) {
        lifetime.emplace( *dropper );
    }
    const item_source origin = direct_map_source ? item_source{} :
                               capture_item_source( *dropper, source );
    const tripoint_abs_ms direct_position = direct_map_source ? source.pos_abs() :
                                            tripoint_abs_ms::invalid;
    const tripoint_abs_ms target = get_abs( pos );
    const itype_id type = source->typeId();
    const int original_count = source->count();
    // Only actual drop actions need a snapshot to reject changes to the stack
    // or its contents before publishing the prepared payload.
    const std::optional<item> expected = prepared.type->drop_action ?
                                         std::make_optional( *source ) : std::nullopt;
    int handled = 0;
    const auto take_source = [&]( int quantity ) {
        if( !context || ( lifetime && !*lifetime ) || quantity <= 0 ) {
            return false;
        }
        item_location current;
        if( direct_map_source ) {
            if( source && source.where() == item_location::type::map && !source.has_parent() &&
                source.pos_abs() == direct_position && inbounds( direct_position ) ) {
                const map_stack items = i_at( get_bub( direct_position ) );
                if( direct_position == target || std::any_of( items.begin(), items.end(), [&]( const item & it ) {
                return &it == source.get_item();
                } ) ) {
                    current = source;
                }
            }
        } else {
            current = resolve_item_source( *dropper, *this, origin, source_range );
        }
        if( !current || current != source || source->typeId() != type ||
            source->count() != original_count - handled ||
            source->count() < quantity ) {
            return false;
        }
        if( expected ) {
            // Canceling the activity releases its claim, but does not change
            // the item being placed by the already dispatched operation.
            item observed( *source );
            if( !observed.has_var( "activity_var" ) ) {
                for( const char *key : {
                         "activity_var", "activity_owner_id"
                     } ) {
                    if( expected->has_var( key ) ) {
                        observed.set_var( key, expected->get_var( key, "" ) );
                    }
                }
            }
            if( !observed.stacks_with( *expected, true, false, false, 0, 999, true ) ) {
                return false;
            }
        }
        if( source->count_by_charges() && source->charges > quantity ) {
            source->charges -= quantity;
            current.on_contents_changed();
        } else {
            current.remove_item();
        }
        handled += quantity;
        return true;
    };
    int copies = 1;
    const auto result = _add_item_or_charges( pos, std::move( prepared ), copies, overflow, dropper,
                        take_source );
    if( placed && context && result.first && !result.first->is_null() ) {
        *placed = item_location( map_cursor( get_abs( result.second ) ), result.first );
    }
    return handled;
}

item &map::add_item_or_charges( const tripoint_bub_ms &pos, item obj, bool overflow,
                                Character *dropper )
{
    int copies = 1;
    return *_add_item_or_charges( pos, std::move( obj ), copies, overflow, dropper ).first;
}

// clang-tidy is confused and thinks obj can be made into a const reference, but it can't
// on_drop is not a const function
// NOLINTNEXTLINE(performance-unnecessary-value-param)
std::pair<item *, tripoint_bub_ms> map::_add_item_or_charges( const tripoint_bub_ms &pos, item obj,
        int &copies_remaining, bool overflow, Character *dropper,
        const std::function<bool( int )> &take_source )
{
    const auto context = get_context_reference();
    std::optional<character_action_guard> dropper_lifetime;
    if( dropper ) {
        dropper_lifetime.emplace( *dropper );
    }
    const auto on_drop = [&]( item & value, const tripoint_bub_ms & tile ) {
        if( dropper_lifetime && !*dropper_lifetime ) {
            return true;
        }
        const int quantity = value.count();
        const bool consumed = value.on_drop( tile, *this, dropper );
        if( consumed && take_source ) {
            take_source( quantity );
        }
        return consumed || !context ||
               ( dropper_lifetime && !*dropper_lifetime );
    };

    // Checks if item would not be destroyed if added to this tile
    auto valid_tile = [&]( const tripoint_bub_ms & e ) {
        if( !inbounds( e ) ) {
            dbg( D_INFO ) << e; // should never happen
            return false;
        }

        // Some tiles destroy items (e.g. lava)
        if( has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, e ) ) {
            return false;
        }

        // Cannot drop liquids into tiles that are comprised of liquid
        if( obj.made_of_from_type( phase_id::LIQUID ) && has_flag( ter_furn_flag::TFLAG_SWIMMABLE, e ) ) {
            return false;
        }

        return true;
    };

    // Get how many copies of the item can fit in a tile. Only used for items
    // that are not count_by_charges; charge-counted stacks are split by charges
    // in a dedicated branch further down.
    auto how_many_copies_fit = [&]( const tripoint_bub_ms & e ) {
        return std::min( { copies_remaining,
                           obj.volume() == 0_ml ? INT_MAX : free_volume( e ) / obj.volume(),
                           static_cast<int>( max_item_in_square - i_at( e ).size() ) } );
    };

    // Performs the actual insertion of the object onto the map
    auto place_item = [&]( const tripoint_bub_ms & tile, int &copies ) -> item& {
        support_dirty( tile );
        // After the final placement no overflow path needs the original.
        // Transfer its identity; only additional copies get fresh IDs.
        if( copies_remaining == 0 )
        {
            return add_item( tile, std::move( obj ), copies );
        }
        return add_item( tile, obj, copies );
    };

    if( item_is_blacklisted( obj.typeId() ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // Some items never exist on map as a discrete item (must be contained by another item)
    if( obj.has_flag( flag_NO_DROP ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // If intended drop tile destroys the item then we don't attempt to overflow
    if( !valid_tile( pos ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // count_by_charges items are a single divisible stack. Treating the whole
    // stack as one indivisible "copy" makes a stack larger than a tile's volume
    // vanish, and dumping it all onto one tile overfills the tile past its limit.
    // Instead split it across the target tile and, if needed, adjacent tiles by
    // each tile's free volume, so a huge stack spreads into several normal
    // stacks. Only when no reachable tile can hold the remainder do we overfill,
    // as a last resort, so items are never silently destroyed.
    if( obj.count_by_charges() ) {
        // For charge-counted items, copies collapse into a single stack's charge
        // count (N identical stacks on a tile would merge into one anyway).
        const std::int64_t total_charges = static_cast<std::int64_t>( obj.charges ) *
                                           std::max( copies_remaining, 1 );
        obj.charges = static_cast<int>( std::min<std::int64_t>( total_charges, INT_MAX ) );

        std::optional<std::pair<item *, tripoint_bub_ms>> charge_first_added;

        auto drop_action_applies = []( const item & it ) {
            return it.made_of( phase_id::LIQUID ) || !it.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID );
        };

        // Whether placing item it on tile e needs no new item slot (there is
        // already a stack to merge into) or there is still room for a new stack.
        auto room_for_stack = [&]( const tripoint_bub_ms & e, const item & stack_item ) {
            for( item &it : i_at( e ) ) {
                if( it.stacks_with( stack_item ) ) {
                    return true;
                }
            }
            return static_cast<int>( i_at( e ).size() ) < max_item_in_square;
        };

        // Place up to qty charges of obj on tile e, merging into an existing
        // identical stack when possible. Runs drop actions on the per-tile slice
        // so quantity-scaled effects and item mutations match what is inserted.
        // Decrements obj.charges by the amount handled and records the first
        // stack we touched.
        auto place_charges = [&]( const tripoint_bub_ms & e, int qty ) {
            if( qty < 1 ) {
                return false;
            }
            item slice = obj;
            slice.charges = qty;
            if( drop_action_applies( slice ) && on_drop( slice, e ) ) {
                obj.charges -= qty;
                return true;
            }
            if( !room_for_stack( e, slice ) ) {
                return false;
            }
            // Drop actions may replace the destination or remove the original
            // source. Commit its debit only after those callbacks have returned.
            if( take_source && ( !valid_tile( e ) ||
                                 ( has_flag( ter_furn_flag::TFLAG_NOITEM, e ) &&
                                   !( has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, e ) && slice.made_of( phase_id::LIQUID ) ) ) ||
                                 i_at( e ).amount_can_fit( slice ) < slice.count() || !take_source( qty ) ) ) {
                return true;
            }
            item *placed = nullptr;
            for( item &it : i_at( e ) ) {
                if( it.merge_charges( slice ) ) {
                    placed = &it;
                    break;
                }
            }
            if( placed == nullptr ) {
                support_dirty( e );
                int one = 1;
                placed = &add_item( e, slice, one );
            }
            if( placed != nullptr && !placed->is_null() ) {
                obj.charges -= qty;
                if( !charge_first_added ) {
                    charge_first_added = std::make_pair( placed, e );
                }
            }
            return false;
        };

        // How many charges of obj fit in tile e's current free volume.
        auto charges_that_fit = [&]( const tripoint_bub_ms & e ) {
            const units::volume avail = std::max( free_volume( e ), 0_ml );
            return std::min( obj.charges, obj.charges_per_volume( avail, true ) );
        };

        auto tile_accepts_items = [&]( const tripoint_bub_ms & e ) {
            return !has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
                   ( has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, e ) && obj.made_of( phase_id::LIQUID ) );
        };

        // Target tile first.
        if( tile_accepts_items( pos ) ) {
            if( room_for_stack( pos, obj ) ) {
                if( place_charges( pos, charges_that_fit( pos ) ) ) {
                    return { &null_item_reference(), tripoint_bub_ms::invalid };
                }
            }
        }

        // Spill the remainder across nearby tiles, each up to its free volume.
        if( overflow && obj.charges > 0 ) {
            const int max_dist = 2;
            std::vector<tripoint_bub_ms> tiles = closest_points_first( pos, 1, max_dist );
            const int max_path_length = 4 * max_dist;
            const pathfinding_settings setting( {}, max_dist, max_path_length, 0, false, false, true, false,
                                                false, false );
            for( const tripoint_bub_ms &e : tiles ) {
                if( obj.charges <= 0 ) {
                    break;
                }
                if( !inbounds( e ) || !valid_tile( e ) ) {
                    continue;
                }
                if( has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
                    has_flag( ter_furn_flag::TFLAG_SEALED, e ) ) {
                    continue;
                }
                // must be a path to the target tile
                if( route( pos, pathfinding_target::point( e ), setting ).empty() ) {
                    continue;
                }
                if( room_for_stack( e, obj ) ) {
                    if( place_charges( e, charges_that_fit( e ) ) ) {
                        return charge_first_added ? charge_first_added.value() :
                               std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
                    }
                }
            }
        }

        // If no reachable tile can hold the rest by volume, the leftover charges
        // are intentionally dropped: every placed stack stays within its tile's
        // volume limit (no overfilling), so the stack is effectively reduced to
        // what the available tiles can legitimately hold.
        copies_remaining = obj.charges > 0 ? std::max( copies_remaining, 1 ) : 0;
        return charge_first_added ? charge_first_added.value() :
               std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
    }

    std::optional<std::pair<item *, tripoint_bub_ms>> first_added;
    int copies_to_add_here = how_many_copies_fit( pos );

    if( ( !has_flag( ter_furn_flag::TFLAG_NOITEM, pos ) ||
          ( has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) && obj.made_of( phase_id::LIQUID ) ) ) &&
        copies_to_add_here > 0 ) {
        // Pass map into on_drop, because this map may not be the global map object (in mapgen, for instance).
        if( obj.made_of( phase_id::LIQUID ) || !obj.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID ) ) {
            if( on_drop( obj, pos ) ) {
                return { &null_item_reference(), tripoint_bub_ms::invalid };
            }
        }
        // If tile can contain items place here...
        if( take_source && ( !valid_tile( pos ) || how_many_copies_fit( pos ) < copies_to_add_here ||
                             ( has_flag( ter_furn_flag::TFLAG_NOITEM, pos ) &&
                               !( has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) && obj.made_of( phase_id::LIQUID ) ) ) ||
                             !take_source( copies_to_add_here ) ) ) {
            return { &null_item_reference(), tripoint_bub_ms::invalid };
        }
        copies_remaining -= copies_to_add_here;
        first_added = first_added ? first_added : std::make_pair( &place_item( pos, copies_to_add_here ),
                      pos );
    }
    if( overflow && copies_remaining > 0 ) {
        // ...otherwise try to overflow to adjacent tiles (if permitted)
        const int max_dist = 2;
        std::vector<tripoint_bub_ms> tiles = closest_points_first( pos, 1, max_dist );
        const int max_path_length = 4 * max_dist;
        const pathfinding_settings setting( {}, max_dist, max_path_length, 0, false, false, true, false,
                                            false, false );
        const auto overflow_capacity = [&]( const tripoint_bub_ms & tile ) {
            if( !valid_tile( tile ) || has_flag( ter_furn_flag::TFLAG_NOITEM, tile ) ||
                has_flag( ter_furn_flag::TFLAG_SEALED, tile ) ) {
                return 0;
            }
            return how_many_copies_fit( tile );
        };
        for( const tripoint_bub_ms &e : tiles ) {
            if( copies_remaining <= 0 ) {
                break;
            }
            if( overflow_capacity( e ) <= 0 ||
                route( pos, pathfinding_target::point( e ), setting ).empty() ) {
                continue;
            }
            if( obj.made_of( phase_id::LIQUID ) || !obj.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID ) ) {
                if( on_drop( obj, e ) ) {
                    return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
                            tripoint_bub_ms::invalid );
                }
            }

            copies_to_add_here = overflow_capacity( e );
            if( take_source && ( copies_to_add_here <= 0 || !take_source( copies_to_add_here ) ) ) {
                return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
                        tripoint_bub_ms::invalid );
            }
            if( copies_to_add_here <= 0 ) {
                continue;
            }
            copies_remaining -= copies_to_add_here;
            std::pair<item *, tripoint_bub_ms> new_item = { &place_item( e, copies_to_add_here ), e };
            first_added = first_added ? first_added : new_item;
        }
    }

    // If first_added has no value, no items were added due to lack of space at target tile (+/- overflow tiles)
    return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
            tripoint_bub_ms::invalid );
}

item &map::add_item_or_charges( const tripoint_bub_ms &pos, item obj, int &copies_remaining,
                                bool overflow )
{
    return *_add_item_or_charges( pos, std::move( obj ), copies_remaining, overflow ).first;
}

float map::item_category_spawn_rate( const item &itm )
{
    const item_category_id &cat = itm.get_category_of_contents().id;
    const float spawn_rate = cat.obj().get_spawn_rate();

    return spawn_rate > 1.0f ? roll_remainder( spawn_rate ) : spawn_rate;
}

item &map::add_item( const tripoint_bub_ms &p, item new_item )
{
    int copies = 1;
    return add_item( p, std::move( new_item ), copies );
}

item &map::add_item( const tripoint_bub_ms &p, item new_item, int copies )
{
    return add_item_impl( p, std::move( new_item ), copies, false );
}

item &map::add_item_unprocessed( const tripoint_bub_ms &p, item new_item, bool retain_liquid )
{
    return add_item_impl( p, std::move( new_item ), 1, retain_liquid, false );
}

item &map::add_item_impl( const tripoint_bub_ms &p, item new_item, int copies,
                          bool allow_liquid_on_swimmable, bool process_item )
{
    if( item_is_blacklisted( new_item.typeId() ) ) {
        return null_item_reference();
    }

    if( copies <= 0 ) {
        return null_item_reference();
    }

    if( !inbounds( p ) ) {
        return null_item_reference();
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to add items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return null_item_reference();
    }

    // Process foods and temperature tracked items when they are added to the map, here instead of add_item_at()
    // to avoid double processing food during active item processing.
    if( process_item && new_item.has_temperature() && !new_item.is_corpse() ) {
        const auto context = get_context_reference();
        new_item.process( *this, nullptr, p );
        if( !context ) {
            return null_item_reference();
        }
    }

    if( !allow_liquid_on_swimmable &&
        new_item.made_of( phase_id::LIQUID ) && has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) {
        return null_item_reference();
    }

    if( has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return null_item_reference();
    }

    if( process_item && new_item.has_flag( flag_ACT_IN_FIRE ) && get_field( p, fd_fire ) != nullptr ) {
        if( new_item.has_flag( flag_BOMB ) && new_item.is_transformable() ) {
            //Convert a bomb item into its transformable version, e.g. incendiary grenade -> active incendiary grenade
            new_item.convert( dynamic_cast<const iuse_transform *>
                              ( new_item.type->get_use( "transform" )->get_actor_ptr() )->transform.target );
        }
        new_item.active = true;
    }

    new_item.preserve_location( get_abs( p ) );

    if( process_item && new_item.has_flag( flag_ACTIVATE_ON_PLACE ) ) {
        new_item.activate();
    }

    current_submap->ensure_nonuniform();
    invalidate_max_populated_zlev( p.z() );

    current_submap->update_lum_add( l, new_item );
    if( new_item.is_emissive() ) {
        set_lightmap_cache_dirty( p.z() );
    }

    // Transfer the original identity into the map; only additional copies are new items.
    const map_stack::iterator new_pos = current_submap->get_items( l ).insert( std::move( new_item ) );
    while( --copies > 0 ) {
        current_submap->get_items( l ).insert( *new_pos );
    }

    if( current_submap->active_items.add( *new_pos, l ) ) {
        // TODO: fix point types
        tripoint_abs_sm const loc( abs_sub.x() + p.x() / SEEX, abs_sub.y() + p.y() / SEEY, p.z() );
        submaps_with_active_items_dirty.insert( loc );

        map &bubble_map = reality_bubble();

        if( this != &bubble_map && bubble_map.inbounds( loc ) ) {
            bubble_map.make_active( loc );
        }
    }

    return *new_pos;
}

// NOLINTNEXTLINE(readability-make-member-function-const)
item map::liquid_from( const tripoint_bub_ms &p ) const
{
    weather_manager &weather = get_weather();
    const tripoint_abs_ms abs_p = get_abs( p );
    const bool managed_source = finite_water::manages_liquid_source( abs_p );
    ter_t source_terrain = ter( p ).obj();

    bool infinite = !source_terrain.liquid_source_item_id.is_null() &&
                    source_terrain.liquid_source_count == std::make_pair( 0, 0 );
    if( managed_source ) {
        const water_source_kind connection = finite_water::check_connection( abs_p, false );
        infinite = ( connection == water_source_kind::fresh_infinite &&
                     ( source_terrain.liquid_source_item_id == itype_water ||
                       source_terrain.liquid_source_item_id == itype_water_clean ) ) ||
                   ( connection == water_source_kind::salt_infinite &&
                     source_terrain.liquid_source_item_id == itype_salt_water );
    }
    if( infinite ) {
        item ret( source_terrain.liquid_source_item_id, calendar::turn, item::INFINITE_CHARGES );
        ret.set_item_temperature( std::max( weather.get_temperature( p ),
                                            units::from_celsius( source_terrain.liquid_source_min_temp ) ) );
        return ret;
    }
    return item();
}

void map::make_active( item_location &loc )
{
    item *target = loc.get_item();

    point_sm_ms l;
    submap *const current_submap = get_submap_at( loc.pos_bub( *this ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to make active at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    cata::colony<item> &item_stack = current_submap->get_items( l );
    cata::colony<item>::iterator iter = item_stack.get_iterator( target );

    if( current_submap->active_items.add( *iter, l ) ) {
        tripoint_abs_sm const smloc( abs_sub.x() + loc.pos_bub( *this ).x() / SEEX,
                                     abs_sub.y() + loc.pos_bub( *this ).y() / SEEY, loc.pos_abs().z() );
        submaps_with_active_items_dirty.insert( smloc );

        map &bubble_map = reality_bubble();

        if( this != &bubble_map && bubble_map.inbounds( smloc ) ) {
            bubble_map.make_active( smloc );
        }
    }
}

void map::make_active( tripoint_abs_sm const &loc )
{
    submaps_with_active_items_dirty.insert( loc );
}

void map::update_lum( item_location &loc, bool add )
{
    item *target = loc.get_item();

    // if the item is not emissive, do nothing
    if( !target->is_emissive() ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = get_submap_at( loc.pos_bub( *this ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to update lum at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    if( add ) {
        current_submap->update_lum_add( l, *target );
    } else {
        current_submap->update_lum_rem( l, *target );
    }
    set_lightmap_cache_dirty( loc.pos_bub( *this ).z() );
}

static bool process_map_items( map &here, item_stack &items, safe_reference<item> &item_ref,
                               item *parent, const tripoint_bub_ms &location, float insulation,
                               temperature_flag flag, float spoil_multiplier, bool watertight_container )
{
    if( item_ref->process( here, nullptr, location, insulation, flag, spoil_multiplier,
                           watertight_container, false ) ) {
        // Item is to be destroyed so erase it from the map stack
        // unless it was already destroyed by processing.
        if( item_ref ) {
            item_ref->spill_contents( &here, location );
            if( parent != nullptr ) {
                parent->remove_item( *item_ref );
            } else {
                items.erase( items.get_iterator_from_pointer( item_ref.get() ) );
            }
        }
        if( parent != nullptr ) {
            parent->on_contents_changed();
        }
        return true;
    }
    // Item not destroyed
    return false;
}

static void process_auto_cooker( vehicle &cur_veh, int part, map &here )
{
    cur_veh.process_auto_cooker_part( here, part );
}

static void process_vehicle_items( vehicle &cur_veh, int part, map &here )
{
    vehicle_part &vp = cur_veh.part( part );
    const vpart_info &vpi = vp.info();

    const bool auto_cooker_here = vpi.has_flag( VPFLAG_AUTO_COOKER ) && vp.enabled;
    if( auto_cooker_here ) {
        process_auto_cooker( cur_veh, part, here );
    }

    const bool washer_here = vp.enabled &&
                             ( vpi.has_flag( VPFLAG_WASHING_MACHINE ) ||
                               vpi.has_flag( VPFLAG_DISHWASHER ) );

    if( washer_here ) {
        bool washing_machine_finished = false;
        for( item &n : cur_veh.get_items( vp ) ) {
            const time_duration washing_time = 90_minutes;
            const time_duration time_left = washing_time - n.age();
            if( time_left <= 0_turns ) {
                n.unset_flag( flag_FILTHY );
                washing_machine_finished = true;
                vp.enabled = false;
            } else if( calendar::once_every( 15_minutes ) ) {
                //~ %1$d: Number of minutes remaining, %2$s: Name of the vehicle
                add_msg( _( "It should take %1$d minutes to finish washing items in the %2$s." ),
                         to_minutes<int>( time_left ) + 1, cur_veh.name );
                break;
            }
        }
        if( washing_machine_finished && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            //~ %1$s: Cleaner, %2$s: Name of the vehicle
            add_msg( _( "The %1$s in the %2$s has finished washing." ), vp.name( false ), cur_veh.name );
        } else if( washing_machine_finished ) {
            add_msg( _( "The %1$s has finished washing." ), vp.name( false ) );
        }
    }

    const bool autoclave_here = vpi.has_flag( VPFLAG_AUTOCLAVE ) && vp.enabled;
    if( autoclave_here ) {
        bool autoclave_finished = false;
        for( item &n : cur_veh.get_items( vp ) ) {
            const time_duration cycle_time = 90_minutes;
            const time_duration time_left = cycle_time - n.age();
            if( time_left <= 0_turns ) {
                if( !n.has_flag( flag_NO_PACKED ) ) {
                    n.unset_flag( flag_NO_STERILE );
                }
                autoclave_finished = true;
                vp.enabled = false;
            } else if( calendar::once_every( 15_minutes ) ) {
                const int minutes = to_minutes<int>( time_left ) + 1;
                //~ %1$d: Number of minutes remaining, %2$s: Name of the vehicle
                add_msg( n_gettext( "It should take %1$d minute to finish sterilizing items in the %2$s.",
                                    "It should take %1$d minutes to finish sterilizing items in the %2$s.", minutes ),
                         minutes, cur_veh.name );
                break;
            }
        }
        if( autoclave_finished && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            add_msg( _( "The autoclave in the %s has finished its cycle." ), cur_veh.name );
        } else if( autoclave_finished ) {
            add_msg( _( "The autoclave has finished its cycle." ) );
        }
    }

    const bool mws_here = vpi.has_flag( VPFLAG_MWS ) && vp.enabled;
    if( mws_here ) {
        bool mws_finished = false;
        vehicle_stack icheck = cur_veh.get_items( vp );
        if( icheck.empty() ) {
            add_msg( _( "The mobile weather station malfunctions and aborts the scan!" ) );
            vp.enabled = false;
        }
        for( item &n : cur_veh.get_items( vp ) ) {
            const time_duration cycle_time = 60_minutes;
            const time_duration time_left = cycle_time - n.age();
            if( ( n.typeId() == itype_mws_weather_data_incomplete ) &&
                ( ( current_weather( cur_veh.pos_abs() ).str() == "portal_storm" ) ||
                  ( current_weather( cur_veh.pos_abs() ).str() == "early_portal_storm" ) ||
                  ( current_weather( cur_veh.pos_abs() ).str() == "distant_portal_storm" ) ||
                  ( current_weather( cur_veh.pos_abs() ).str() == "close_portal_storm" ) ) ) {
                n.set_flag( flag_MWS_PORTAL_STORM_DATA );
            }
            if( time_left <= 0_turns ) {
                mws_finished = true;
                vp.enabled = false;
                if( n.typeId() == itype_mws_weather_data_incomplete ) {
                    if( n.has_flag( flag_MWS_PORTAL_STORM_DATA ) ) {
                        if( vpi.has_flag( VPFLAG_ADVANCED_MWS ) ) {
                            cur_veh.add_item( here, vp, item( itype_HEW_printout_data_portal_storm, calendar::turn_zero ) );
                        } else {
                            cur_veh.add_item( here, vp, item( itype_mws_portal_storm_weather_data, calendar::turn_zero ) );
                        }
                    }
                    cur_veh.remove_item( vp, &n );
                }
            } else if( calendar::once_every( 15_minutes ) ) {
                add_msg( _( "The instruments on the mobile weather station silently rotate." ) );
                break;
            }
        }
        if( mws_finished ) {
            add_msg( _( "The mobile weather station has finished its recording.  The printer whirs and the report sits ready to be torn away." ) );
            cur_veh.add_item( here, vp, item( itype_mws_weather_data, calendar::turn_zero ) );
            if( vpi.has_flag( VPFLAG_ADVANCED_MWS ) ) {
                const tripoint_abs_omt veh_position = cur_veh.pos_abs_omt();
                const tripoint_bub_ms veh_position_bub = cur_veh.pos_bub( here );
                bool portal_nearby = false;
                for( const tripoint_bub_ms &p : points_in_radius( veh_position_bub, 50 ) ) {
                    if( here.tr_at( p ).id == tr_portal ) {
                        portal_nearby = true;
                        break;
                    }
                }
                const tripoint_abs_omt closest_vitrified_farm = overmap_buffer.find_closest( veh_position,
                        "unvitrified_orchard", 10, false );
                const tripoint_abs_omt closest_lixa = overmap_buffer.find_closest( veh_position, "LIXA_surface_1a",
                                                      10, false );
                const tripoint_abs_omt closest_temple = overmap_buffer.find_closest( veh_position, "temple_stairs",
                                                        10, false );
                const tripoint_abs_omt closest_highlands = overmap_buffer.find_closest( veh_position,
                        "highlands", 10, false );
                const tripoint_abs_omt closest_exodii = overmap_buffer.find_closest( veh_position,
                                                        "exodii_base_x0y0z0", 10, false );
                const tripoint_abs_omt closest_labyrinth = overmap_buffer.find_closest( veh_position,
                        "labyrinth_entrance", 10, false );
                const tripoint_abs_omt closest_physics_lab = overmap_buffer.find_closest( veh_position,
                        "microlab_portal_security1", 10, false );
                const tripoint_abs_omt closest_amigara = overmap_buffer.find_closest( veh_position,
                        "mine_amigara_finale_central", 10, false );
                const tripoint_abs_omt closest_radiosphere = overmap_buffer.find_closest( veh_position,
                        "radiosphere_radio_tower_top", 10, false );
                const tripoint_abs_omt closest_barricaded_church = overmap_buffer.find_closest( veh_position,
                        "xedra_rural_church", 10, false );
                const tripoint_abs_omt closest_morgantown = overmap_buffer.find_closest( veh_position,
                        "morgantown_2b", 10, false );
                const tripoint_abs_omt closest_cabin_reverb = overmap_buffer.find_closest( veh_position,
                        "cabin_3_reverberation", 10, false );
                const tripoint_abs_omt closest_cabin_reverb_hint = overmap_buffer.find_closest( veh_position,
                        "cabin_3_reverberation_hint", 10, false );
                const tripoint_abs_omt closest_monster_corpse = overmap_buffer.find_closest( veh_position,
                        "corpse_bowels_mid", 10, false );
                const tripoint_abs_omt closest_spiral_mine = overmap_buffer.find_closest( veh_position,
                        "mine_spiral_finale_s", 10, false );
                const tripoint_abs_omt closest_string_dimension = overmap_buffer.find_closest( veh_position,
                        "string_dimension_crossroads", 10, false );
                const tripoint_abs_omt closest_void_spider_lair = overmap_buffer.find_closest( veh_position,
                        "void_spider_lair", 10, false );
                const tripoint_abs_omt closest_inner_cabins_open_land = overmap_buffer.find_closest( veh_position,
                        "inner_cabins", 10, false );
                const tripoint_abs_omt closest_inner_cabins_warped_cabin = overmap_buffer.find_closest(
                            veh_position,
                            "inner_cabins_warped_cabin_10", 10, false );
                const tripoint_abs_omt closest_inner_cabins_home_cabin = overmap_buffer.find_closest( veh_position,
                        "inner_cabins_cabin", 10, false );
                const tripoint_abs_omt closest_portal_storm_dungeon = overmap_buffer.find_closest( veh_position,
                        "default_portal_storm_dungeon_overmap", 10, false );
                if( portal_nearby ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_portal, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_vitrified_farm ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_vitrified, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_lixa ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_lixa, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_temple ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_strange_temple, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_highlands ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_highlands, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_exodii ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_exodii, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_labyrinth ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_labyrinth, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_physics_lab ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_physics_lab, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_amigara ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_amigara, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_barricaded_church ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_barricaded_church,
                                                      calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_morgantown ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_morgantown, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_cabin_reverb ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_cabin_reverb_dimension,
                                                      calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_cabin_reverb_hint ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_cabin_reverb, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_radiosphere ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_radiosphere, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_spiral_mine ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_spiral_mine, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_string_dimension ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_string_dimension, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_void_spider_lair ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_void_spider_lair, calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_portal_storm_dungeon ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_portal_storm_dungeon,
                                                      calendar::turn_zero ) );
                }
                if( trig_dist( veh_position, closest_inner_cabins_open_land ) <= 10 ) {
                    if( trig_dist( veh_position, closest_inner_cabins_home_cabin ) <= 10 ) {
                        cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_home_cabin,
                                                          calendar::turn_zero ) );
                    } else if( trig_dist( veh_position, closest_inner_cabins_warped_cabin ) <= 10 ) {
                        cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_warped_cabin,
                                                          calendar::turn_zero ) );
                    } else {
                        cur_veh.add_item( here, vp, item( itype_HEW_printout_data_inner_cabins_open_field,
                                                          calendar::turn_zero ) );
                    }
                }
                if( trig_dist( veh_position, closest_monster_corpse ) < 1 ) {
                    cur_veh.add_item( here, vp, item( itype_mws_monster_corpse_weather_data, calendar::turn_zero ) );
                } else if( trig_dist( veh_position, closest_monster_corpse ) <= 10 ) {
                    cur_veh.add_item( here, vp, item( itype_HEW_printout_data_monster_corpse, calendar::turn_zero ) );
                }
            }
        }
    }

    const int recharge_part_idx = cur_veh.part_with_feature( part, VPFLAG_RECHARGE, true );
    if( recharge_part_idx >= 0 ) {

        vehicle_part &recharge_part = cur_veh.part( recharge_part_idx );

        int turns_elapsed = to_turns<int>( calendar::turn - recharge_part.last_charged );
        recharge_part.last_charged = calendar::turn;

        if( !recharge_part.removed && recharge_part.enabled  && ( turns_elapsed > 0 ) &&
            cur_veh.is_battery_available( here ) ) {

            int dischargeable = turns_elapsed * recharge_part.info().bonus;
            // Convert to kilojoule
            dischargeable = ( dischargeable / 1000 ) + x_in_y( dischargeable % 1000, 1000 );

            bool is_running = false;

            for( item &n : cur_veh.get_items( vp ) ) {

                // "dischargeable" could be 0 even if the battery charger is actually running,
                // because of the rounding when the power is below a kilojoule. Before breaking,
                // I need to know if there is at least a non-full battery, for the purpose of
                // displaying the correct power draw.
                if( is_running && dischargeable <= 0 ) {
                    break;
                }

                if( !n.has_flag( flag_RECHARGE ) && !n.has_flag( flag_USE_UPS ) ) {
                    continue;
                }

                // TODO: BATTERIES this should be rewritten when vehicle power and items both use energy quantities
                int chargeable = {};
                if( n.is_vehicle_battery() ) {
                    chargeable = std::ceil( units::to_kilojoule<double>( n.type->battery->max_capacity -
                                            n.energy_remaining( nullptr ) ) );
                } else if( n.ammo_capacity( ammo_battery ) ) {
                    chargeable = n.ammo_capacity( ammo_battery ) - n.ammo_remaining( );
                }

                if( !is_running && chargeable > 0 ) {
                    is_running = true;
                    if( dischargeable <= 0 ) {
                        break;
                    }
                }

                if( chargeable > 0 ) {

                    // Around 85% efficient; a few of the discharges don't actually recharge
                    const int needed_for_full_charge = ( chargeable * 7 / 6 ) + x_in_y( chargeable * 7 % 6, 6 );
                    const int to_discharge = std::min( needed_for_full_charge, dischargeable );
                    const int discharged = to_discharge - cur_veh.discharge_battery( here, to_discharge );

                    int charged = {};
                    if( discharged < to_discharge  || needed_for_full_charge >= dischargeable ) {
                        charged = ( discharged * 6 / 7 ) + x_in_y( discharged * 6 % 7, 7 );
                        dischargeable = 0;
                    } else {
                        charged = chargeable;
                        dischargeable -= needed_for_full_charge;
                    }

                    if( n.is_vehicle_battery() ) {
                        n.mod_energy( units::from_kilojoule( static_cast<std::int64_t>( charged ) ) );
                    } else {
                        n.ammo_set( itype_battery, n.ammo_remaining( ) + charged );
                    }

                }

            }

            if( is_running ) {
                cur_veh.recharge_epower_this_turn -= units::from_watt( static_cast<std::int64_t>
                                                     ( recharge_part.info().bonus ) );
            }

        }
    }
}

void map::process_items( const map_simulation_regions *regions )
{
    CATA_PROFILE_SCOPE();
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();
    for( int gz = minz; gz <= maxz; ++gz ) {
        level_cache &cache = access_cache( gz );
        std::set<tripoint> submaps_with_vehicles;
        for( vehicle *this_vehicle : cache.vehicle_list ) {
            tripoint_bub_ms pos = this_vehicle->pos_bub( *this );
            submaps_with_vehicles.emplace( pos.x() / SEEX, pos.y() / SEEY, pos.z() );
        }
        for( const tripoint &pos : submaps_with_vehicles ) {
            const tripoint_rel_sm local( pos );
            if( regions && !regions->owns( *this, abs_sub.xy() + local ) ) {
                continue;
            }
            submap *const current_submap = get_submap_at_grid( local );
            if( current_submap == nullptr ) {
                debugmsg( "Tried to process items at (%d,%d,%d) but the submap is not loaded", pos.x, pos.y,
                          pos.z );
                continue;
            }
            // Vehicles first in case they get blown up and drop active items on the map.
            process_items_in_vehicles( *current_submap );
        }
    }
    if( regions ) {
        // The usual active-submap index belongs to one view. A neighboring
        // view can activate items in shared storage without touching it.
        // Read the actual submaps in the same x, y, z order as that index.
        for( int x = 0; x < my_MAPSIZE; ++x ) {
            for( int y = 0; y < my_MAPSIZE; ++y ) {
                for( int z = minz; z <= maxz; ++z ) {
                    const tripoint_rel_sm local( x, y, z );
                    submap *const sm = get_submap_at_grid( local );
                    if( sm && !sm->active_items.empty() && regions->owns( *this, abs_sub.xy() + local ) ) {
                        process_items_in_submap( *sm, local );
                    }
                }
            }
        }
        return;
    }
    update_submaps_with_active_items();
    for( auto iter = submaps_with_active_items.begin(); iter != submaps_with_active_items.end(); ) {
        tripoint_abs_sm const abs_pos = *iter;
        if( !inbounds( project_to<coords::ms>( abs_pos ) ) ) {
            iter = submaps_with_active_items.erase( iter );
            continue;
        }
        const tripoint_rel_sm local_pos = abs_pos - abs_sub.xy();
        submap *const current_submap = get_submap_at_grid( local_pos );
        if( current_submap == nullptr ) {
            debugmsg( "Tried to process items at %s but the submap is not loaded",
                      local_pos.to_string() );
            ++iter;
            continue;
        }
        // TODO: fix point types
        process_items_in_submap( *current_submap, local_pos );
        if( current_submap->active_items.empty() ) {
            iter = submaps_with_active_items.erase( iter );
        } else {
            ++iter;
        }
    }
}

void map::process_items_in_submap( submap &current_submap, const tripoint_rel_sm &gridp )
{
    // Get a COPY of the active item list for this submap.
    // If more are added as a side effect of processing, they are ignored this turn.
    // If they are destroyed before processing, they don't get processed.
    std::vector<item_reference> active_items = current_submap.active_items.get_for_processing();
    const point_bub_ms grid_offset( gridp.x() * SEEX, gridp.y() * SEEY );
    for( item_reference &active_item_ref : active_items ) {
        if( !active_item_ref.item_ref ) {
            // The item was destroyed, so skip it.
            continue;
        }

        const tripoint_bub_ms map_location = tripoint_bub_ms( grid_offset + active_item_ref.location,
                                             gridp.z() );
        const furn_t &furn = this->furn( map_location ).obj();

        if( furn.has_flag( ter_furn_flag::TFLAG_DONT_REMOVE_ROTTEN ) ) {
            // plants contain a seed item which must not be removed under any circumstances.
            // Lets not process it at all.
            continue;
        }
        // root cellars are special
        temperature_flag flag = temperature_flag::NORMAL;
        if( ter( map_location ) == ter_t_rootcellar ) {
            flag = temperature_flag::ROOT_CELLAR;
        }

        float spoil_multiplier = 1.0f;

        if( has_flag( ter_furn_flag::TFLAG_NO_SPOIL, map_location ) ) {
            spoil_multiplier = 0.0f;
        }

        bool furniture_is_sealed = has_flag( ter_furn_flag::TFLAG_SEALED, map_location );

        map_stack items = i_at( map_location );
        process_map_items( *this, items, active_item_ref.item_ref, active_item_ref.parent,
                           map_location, active_item_ref.insulation(), flag,
                           spoil_multiplier * active_item_ref.spoil_multiplier(),
                           furniture_is_sealed || active_item_ref.has_watertight_container() );
    }
}

std::vector<item_reference> map::item_network_connections( vehicle *power_grid )
{
    std::vector<item_reference> result;
    update_submaps_with_active_items();
    for( const auto &iter : submaps_with_active_items ) {
        tripoint_abs_sm const abs_pos = iter;
        // Shifting the bubble leaves old entries until process_items prunes
        // them. Appliance merging can run before that next processing pass.
        if( !inbounds( project_to<coords::ms>( abs_pos ) ) ) {
            continue;
        }
        const tripoint_rel_sm local_pos = abs_pos - abs_sub.xy();
        submap *const current_submap = get_submap_at_grid( local_pos );
        if( current_submap == nullptr ) {
            continue;
        }
        std::vector<item_reference> active_items = current_submap->active_items.get();
        for( item_reference &active_item_ref : active_items ) {
            if( !active_item_ref.item_ref ) {
                continue;
            }

            if( active_item_ref.item_ref->has_link_data() &&
                active_item_ref.item_ref->link().t_veh.get() == power_grid ) {
                result.emplace_back( active_item_ref );
            }
        }
    }

    return result;
}

void map::process_items_in_vehicles( submap &current_submap )
{
    // a copy, important if the vehicle list changes because a
    // vehicle got destroyed by a bomb (an active item!), this list
    // won't change, but veh_in_nonant will change.
    std::vector<vehicle *> vehicles;
    vehicles.reserve( current_submap.vehicles.size() );
    for( const auto &veh : current_submap.vehicles ) {
        vehicles.push_back( veh.get() );
    }
    for( vehicle *&cur_veh : vehicles ) {
        if( !current_submap.contains_vehicle( cur_veh ) ) {
            // vehicle not in the vehicle list of the nonant, has been
            // destroyed (or moved to another nonant?)
            // Can't be sure that it still exists, so skip it
            continue;
        }

        process_items_in_vehicle( *cur_veh, current_submap );
    }
}

void map::process_items_in_vehicle( vehicle &cur_veh, submap &current_submap )
{
    const bool engine_heater_is_on = cur_veh.has_part( "E_HEATER", true ) && cur_veh.engine_on;
    for( const vpart_reference &vp : cur_veh.get_any_parts( VPFLAG_FLUIDTANK ) ) {
        vp.part().process_contents( *this, vp.pos_bub( *this ), engine_heater_is_on );
    }

    auto cargo_parts = cur_veh.get_parts_including_carried( VPFLAG_CARGO );
    for( const vpart_reference &vp : cargo_parts ) {
        process_vehicle_items( cur_veh, vp.part_index(), *this );
    }

    for( item_reference &active_item_ref : cur_veh.active_items.get_for_processing() ) {
        if( empty( cargo_parts ) ) {
            return;
        } else if( !active_item_ref.item_ref ) {
            // The item was destroyed, so skip it.
            continue;
        }
        const auto it = std::find_if( begin( cargo_parts ),
        end( cargo_parts ), [&]( const vpart_reference & part ) {
            return active_item_ref.location == part.mount_pos() &&
                   active_item_ref.mount_level == part.part().mount_level;
        } );

        if( it == end( cargo_parts ) ) {
            continue; // Can't find a cargo part matching the active item.
        }
        const item &target = *active_item_ref.item_ref;
        // Find the cargo part and coordinates corresponding to the current active item.
        const vehicle_part &pt = it->part();
        const tripoint_bub_ms item_loc = it->pos_bub( *this );
        vehicle_stack items = cur_veh.get_items( pt );
        float it_insulation = 1.0f;
        temperature_flag flag = temperature_flag::NORMAL;
        if( target.has_temperature() || target.is_food_container() ) {
            const vpart_info &pti = pt.info();
            if( engine_heater_is_on ) {
                flag = temperature_flag::HEATER;
            }
            // some vehicle parts provide insulation, default is 1
            it_insulation = item::find_type( pti.base_item )->insulation_factor;

            if( pt.enabled && pti.has_flag( VPFLAG_FRIDGE ) ) {
                it_insulation = 1; // ignore fridge insulation if on
                flag = temperature_flag::FRIDGE;
            } else if( pt.enabled && pti.has_flag( VPFLAG_FREEZER ) ) {
                it_insulation = 1; // ignore freezer insulation if on
                flag = temperature_flag::FREEZER;
            } else if( pt.enabled && pti.has_flag( VPFLAG_HEATED_TANK ) ) {
                it_insulation = 1; // ignore tank insulation if on
                flag = temperature_flag::HEATER;
            }
        }
        bool in_tank = pt.info().has_flag( VPFLAG_FLUIDTANK );
        if( !process_map_items( *this, items, active_item_ref.item_ref, active_item_ref.parent,
                                item_loc, it_insulation, flag,
                                active_item_ref.spoil_multiplier() *
                                pt.info().cargo_spoil_multiplier / 100.0f,
                                in_tank || active_item_ref.has_watertight_container() ) ) {
            // If the item was NOT destroyed, we can skip the remainder,
            // which handles fallout from the vehicle being damaged.
            continue;
        }

        // item does not exist anymore, might have been an exploding bomb,
        // check if the vehicle is still valid (does exist)
        if( !current_submap.contains_vehicle( &cur_veh ) ) {
            // Nope, vehicle is not in the vehicle list of the submap,
            // it might have moved to another submap (unlikely)
            // or be destroyed, anyway it does not need to be processed here
            return;
        }

        // Vehicle still valid, reload the list of cargo parts,
        // the list of cargo parts might have changed (imagine a part with
        // a low index has been removed by an explosion, all the other
        // parts would move up to fill the gap).
        cargo_parts = cur_veh.get_any_parts( VPFLAG_CARGO );
    }
}

// Crafting/item finding functions

// Note: this is called quite a lot when drawing tiles
// Console build has the most expensive parts optimized out
bool map::sees_some_items( const tripoint_bub_ms &p, const Creature &who ) const
{
    // Can only see items if there are any items.
    return has_items( p ) && could_see_items( p, observer_position( who ) );
}

bool map::sees_some_items( const tripoint_bub_ms &p, const tripoint_bub_ms &from ) const
{
    return has_items( p ) && could_see_items( p, from );
}

bool map::could_see_items( const tripoint_bub_ms &p, const Creature &who ) const
{
    return could_see_items( p, observer_position( who ) );
}

bool map::could_see_items( const tripoint_bub_ms &p, const tripoint_bub_ms &from ) const
{
    static const std::string container_string( "CONTAINER" );
    const bool container = has_flag_ter_or_furn( container_string, p );
    const bool sealed = has_flag_ter_or_furn( ter_furn_flag::TFLAG_SEALED, p );
    if( sealed && container ) {
        // never see inside of sealed containers
        return false;
    }
    if( container ) {
        // can see inside of containers if adjacent or
        // on top of the container
        return std::abs( p.x() - from.x() ) <= 1 &&
               std::abs( p.y() - from.y() ) <= 1 &&
               std::abs( p.z() - from.z() ) <= 1;
    }
    return true;
}

bool map::has_items( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to check items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }

    return !current_submap->get_items( l ).empty();
}

bool map::only_liquid_in_liquidcont( const tripoint_bub_ms &p )
{
    if( has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        for( const item &it : i_at( p ) ) {
            if( it.made_of( phase_id::SOLID ) ) {
                return false;
            }
        }
        return true;
    }
    return false;
}

template <typename Stack>
static std::list<item> use_amount_stack( Stack stack, const itype_id &type, int &quantity,
        const std::function<bool( const item & )> &filter )
{
    std::list<item> ret;
    for( auto a = stack.begin(); a != stack.end() && quantity > 0; ) {
        // item::use_amount flattens contents before the filter sees anything, so a
        // reserved provider has to be pruned here, where the root is still one thing.
        if( craft_reservation::contains_reserved( *a ) ) {
            ++a;
            continue;
        }
        if( a->use_amount( type, quantity, ret, filter ) ) {
            a = stack.erase( a );
        } else {
            ++a;
        }
    }
    return ret;
}

std::list<item> map::use_amount_square( const tripoint_bub_ms &p, const itype_id &type,
                                        int &quantity, const std::function<bool( const item & )> &filter )
{
    std::list<item> ret;
    // Handle infinite map sources.
    item water = liquid_from( p );
    if( water.typeId() == type && water.charges == item::INFINITE_CHARGES ) {
        ret.push_back( water );
        quantity = 0;
        return ret;
    }

    if( const optional_vpart_position vpos = veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( *this, p ) ) {
        for( const vpart_reference &ovp : vpos.cargo_parts( true, false ) ) {
            std::list<item> tmp = use_amount_stack( ovp.items(), type, quantity, filter );
            ret.splice( ret.end(), tmp );
        }
    }
    std::list<item> tmp = use_amount_stack( i_at( p ), type, quantity, filter );
    ret.splice( ret.end(), tmp );
    return ret;
}

std::list<item_location> map::items_with( const tripoint_bub_ms &p,
        const std::function<bool( const item & )> &filter )
{
    std::list<item_location> ret;
    if( const optional_vpart_position vpos = veh_at( p );
        vpos && !vpos->vehicle().is_tile_cargo_locked_from( *this, p ) ) {
        for( const vpart_reference &vp : vpos.cargo_parts( true, false ) ) {
            for( item &it : vp.items() ) {
                if( filter( it ) ) {
                    ret.emplace_back( vehicle_cursor( vp.vehicle(), vp.part_index() ), &it );
                }
            }
        }
    }
    for( item &it : i_at( p ) ) {
        if( filter( it ) ) {
            ret.emplace_back( map_cursor( p ), &it );
        }
    }
    return ret;
}

std::list<item> map::use_amount( const std::vector<tripoint_bub_ms> &reachable_pts,
                                 const itype_id &type,
                                 int &quantity, const std::function<bool( const item & )> &filter, bool select_ind )
{
    std::list<item> ret;
    if( select_ind && !type->count_by_charges() ) {
        std::vector<item_location> locs;
        for( const tripoint_bub_ms &p : reachable_pts ) {
            std::list<item_location> tmp = items_with( p, [&filter, &type]( const item & it ) -> bool {
                return filter( it ) && it.typeId() == type;
            } );
            locs.insert( locs.end(), tmp.begin(), tmp.end() );
        }
        while( quantity != static_cast<int>( locs.size() ) && quantity > 0 && !locs.empty() ) {
            uilist imenu;
            //~ Select components from the map to consume. %d = number of components left to consume.
            imenu.title = string_format( _( "Select which component to use (%d left)" ), quantity );
            for( const item_location &loc : locs ) {
                imenu.addentry( loc->display_name() + " (" + loc.describe() + ")" );
            }
            imenu.query();
            if( imenu.ret < 0 || static_cast<size_t>( imenu.ret ) >= locs.size() ) {
                break;
            }
            locs[imenu.ret]->use_amount( type, quantity, ret, filter );
            locs[imenu.ret].remove_item();
            locs.erase( locs.begin() + imenu.ret );
        }
    }
    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( accessible_items( p ) ) {
            std::list<item> tmp = use_amount_square( p, type, quantity, filter );
            ret.splice( ret.end(), tmp );
        }
    }
    return ret;
}

std::list<item> map::use_amount( const tripoint_bub_ms &origin, const int range,
                                 const itype_id &type,
                                 int &quantity, const std::function<bool( const item & )> &filter, bool select_ind )
{
    const std::vector<tripoint_bub_ms> &reachable_pts = reachable_item_points( origin, range, 1, 100 );
    return use_amount( reachable_pts, type, quantity, filter, select_ind );
}

static void use_charges_from_furn( const furn_t &f, const itype_id &type, int &quantity,
                                   map *m, const tripoint_bub_ms &p, std::list<item> &ret,
                                   const std::function<bool( const item & )> &filter, bool in_tools )
{
    if( m->has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        map_stack item_list = m->i_at( p );
        auto current_item = item_list.begin();
        for( ; current_item != item_list.end(); ++current_item ) {
            // looking for a liquid that matches
            if( filter( *current_item ) && current_item->made_of( phase_id::LIQUID ) &&
                type == current_item->typeId() ) {
                ret.push_back( *current_item );
                if( current_item->charges - quantity > 0 ) {
                    // Update the returned liquid amount to match the requested amount
                    ret.back().charges = quantity;
                    // Update the liquid item in the world to contain the leftover liquid
                    current_item->charges -= quantity;
                    // All the liquid needed was found, no other sources will be needed
                    quantity = 0;
                } else {
                    // The liquid copy in ret already contains how much was available
                    // The leftover quantity returned will check other sources
                    quantity -= current_item->charges;
                    // Remove liquid item from the world
                    item_list.erase( current_item );
                }
                return;
            }
        }
    }

    // TODO(multimag): furniture pseudo-tool is built here with a single
    // ammo_set; multimag furniture-tools need every MAGAZINE_WELL populated.
    // Workbench/forge-class items can't be converted to multimag yet.
    const itype *itt = f.crafting_pseudo_item_type();
    if( itt != nullptr && itt->tool && !itt->tool->ammo_id.empty() ) {
        const bool using_ammotype = f.has_flag( ter_furn_flag::TFLAG_AMMOTYPE_RELOAD );
        map_stack stack = m->i_at( p );
        for( const itype *ammo_itype : f.crafting_ammo_item_types() ) {
            for( auto iter = stack.begin(); iter != stack.end() && quantity > 0; ) {
                const bool matches = using_ammotype && iter->type->ammo && ammo_itype->ammo ?
                                     iter->type->ammo->type == ammo_itype->ammo->type :
                                     iter->type == ammo_itype;
                if( !matches ) {
                    ++iter;
                    continue;
                }
                // pseudo tools are per-call and have no uid, so an item filter can
                // never reject them.  guard on the tile they come from instead.
                if( get_craft_reservations().provider_tile_reserved( m->get_abs( p ) ) ) {
                    return;
                }
                item furn_item( itt, calendar::turn_zero );
                furn_item.ammo_set( iter->typeId(), std::max( iter->charges, 0 ) );

                if( !filter( furn_item ) ) {
                    return;
                }
                // Old saves can contain a depleted fuel item. It must not hide later stacks.
                if( iter->charges <= 0 ) {
                    iter = stack.erase( iter );
                    continue;
                }
                const int loaded = furn_item.ammo_remaining();
                furn_item.use_charges( type, quantity, ret, p, return_true<item>, nullptr, in_tools );
                const int consumed = loaded - furn_item.ammo_remaining();
                // The return value of use_charges refers to destroying the pseudo-tool,
                // not its fuel. Debit only actual consumption: ammo_set can cap a legacy
                // overfilled stack at the tool's capacity, and must not discard the excess.
                iter->charges -= consumed;
                if( iter->charges == 0 ) {
                    iter = stack.erase( iter );
                } else if( consumed == 0 ) {
                    ++iter;
                }
            }
        }
    }
}

std::list<item> map::use_charges( const std::vector<tripoint_bub_ms> &reachable_pts,
                                  const itype_id &type, int &quantity,
                                  const std::function<bool( const item & )> &filter,
                                  basecamp *bcp, bool in_tools )
{
    std::list<item> ret;

    // We prefer infinite map sources where available, so search for those
    // first
    for( const tripoint_bub_ms &p : reachable_pts ) {
        // Handle infinite map sources.
        item water = liquid_from( p );
        if( water.typeId() == type && water.charges == item::INFINITE_CHARGES ) {
            water.charges = quantity;
            ret.push_back( water );
            quantity = 0;
            return ret;
        }
    }

    if( bcp ) {
        ret = bcp->use_charges( type, quantity );
        if( quantity <= 0 ) {
            return ret;
        }
    }

    for( const tripoint_bub_ms &p : reachable_pts ) {
        item water = finite_water::finite_liquid_from( get_abs( p ) );
        if( water.typeId() != type || water.charges <= 0 || !filter( water ) ) {
            continue;
        }
        const int requested = std::min( quantity, water.charges );
        const int withdrawn = finite_water::withdraw_finite_liquid( get_abs( p ), requested );
        if( withdrawn <= 0 ) {
            continue;
        }
        water.charges = withdrawn;
        ret.push_back( std::move( water ) );
        quantity -= withdrawn;
        if( quantity <= 0 ) {
            return ret;
        }
    }

    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( accessible_items( p ) ) {
            std::list<item> tmp = i_at( p ).use_charges( type, quantity, p, filter, in_tools );
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }

        if( has_furn( p ) ) {
            use_charges_from_furn( furn( p ).obj(), type, quantity, this, p, ret, filter, in_tools );
            if( quantity <= 0 ) {
                return ret;
            }
        }

        const optional_vpart_position vp = veh_at( p );
        if( vp ) {
            std::list<item> tmp = vp->vehicle().use_charges( *this, *vp, type, quantity, filter, in_tools );
            ret.splice( ret.end(), tmp );
            if( quantity <= 0 ) {
                return ret;
            }
        }
    }

    return ret;
}

std::list<item> map::use_charges( const tripoint_bub_ms &origin, const int range,
                                  const itype_id &type, int &quantity,
                                  const std::function<bool( const item & )> &filter,
                                  basecamp *bcp, bool in_tools )
{
    // populate a grid of spots that can be reached
    const std::vector<tripoint_bub_ms> &reachable_pts = reachable_item_points( origin, range, 1, 100 );
    return use_charges( reachable_pts, type, quantity, filter, bcp, in_tools );
}

units::energy map::consume_ups( const std::vector<tripoint_bub_ms> &reachable_pts,
                                units::energy qty )
{
    const units::energy wanted_qty = qty;

    // populate a grid of spots that can be reached

    for( const tripoint_bub_ms &p : reachable_pts ) {
        if( accessible_items( p ) ) {

            map_stack items = i_at( p );
            for( item &elem : items ) {
                if( elem.has_flag( flag_IS_UPS ) ) {
                    qty -= elem.energy_consume( qty, p, nullptr );
                    if( qty <= 0_J ) {
                        break;
                    }
                }
            }
        }
    }

    return wanted_qty - qty;
}

units::energy map::consume_ups( const tripoint_bub_ms &origin, const int range, units::energy qty )
{
    // populate a grid of spots that can be reached
    const std::vector<tripoint_bub_ms> &reachable_pts = reachable_item_points( origin, range, 1, 100 );
    return consume_ups( reachable_pts, qty );
}

std::list<std::pair<tripoint_bub_ms, item *> > map::get_rc_items( const tripoint_bub_ms &p )
{
    std::list<std::pair<tripoint_bub_ms, item *> > rc_pairs;
    tripoint_bub_ms pos;
    pos.z() = abs_sub.z();
    for( pos.x() = 0; pos.x() < MAPSIZE_X; pos.x()++ ) {
        if( p.x() != -1 && p.x() != pos.x() ) {
            continue;
        }
        for( pos.y() = 0; pos.y() < MAPSIZE_Y; pos.y()++ ) {
            if( p.y() != -1 && p.y() != pos.y() ) {
                continue;
            }
            map_stack items = i_at( pos );
            for( item &elem : items ) {
                if( elem.has_flag( flag_RADIO_ACTIVATION ) || elem.has_flag( flag_RADIO_CONTAINER ) ) {
                    rc_pairs.emplace_back( pos, &elem );
                }
            }
        }
    }

    return rc_pairs;
}

bool map::can_see_trap_at( const tripoint_bub_ms &p, const Character &c ) const
{
    return tr_at( p ).can_see( p, c );
}

const trap &map::tr_at( const tripoint_abs_ms &p ) const
{
    return tr_at( get_bub( p ) );
}

const trap &map::tr_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return tr_null.obj();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get trap at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return tr_null.obj();
    }

    const trap_id &builtin_trap = current_submap->get_ter( l )->trap;
    if( builtin_trap != tr_null ) {
        return *builtin_trap;
    }

    return current_submap->get_trap( l ).obj();
}

partial_con *map::partial_con_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get construction at %s but the submap is not loaded", l.to_string() );
        return nullptr;
    }
    auto it = current_submap->partial_constructions.find( tripoint_sm_ms( l, p.z() ) );
    if( it != current_submap->partial_constructions.end() ) {
        return &it->second;
    }
    return nullptr;
}

void map::partial_con_remove( const tripoint_bub_ms &p )
{
    partial_con_remove_impl( p );
    memory_cache_dec_set_dirty( p, true );
    set_draw_points_cache_dirty();
    avatar &player_character = get_avatar();
    if( player_character.sees( *this, p ) ) {
        player_character.memorize_clear_decoration( get_abs( p ), "tr_" );
    }
}

void map::partial_con_remove_no_vision_for_testing( const tripoint_bub_ms &p )
{
    partial_con_remove_impl( p );
}

void map::partial_con_remove_impl( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove construction at %s but the submap is not loaded", l.to_string() );
        return;
    }
    current_submap->partial_constructions.erase( tripoint_sm_ms( l, p.z() ) );
}

void map::partial_con_set( const tripoint_bub_ms &p, const partial_con &con )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set construction at %s but the submap is not loaded", l.to_string() );
        return;
    }
    const auto inserted = current_submap->partial_constructions.emplace( tripoint_sm_ms( l, p.z() ),
                          con );
    if( !inserted.second ) {
        debugmsg( "set partial con on top of terrain which already has a partial con" );
    } else if( inserted.first->second.uid <= 0 ) {
        inserted.first->second.uid = g->assign_construction_uid();
    } else {
        g->observe_construction_uid( inserted.first->second.uid );
    }
    set_draw_points_cache_dirty();
}

void map::trap_set( const tripoint_bub_ms &p, const trap_id &type )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set trap at %s but the submap is not loaded", l.to_string() );
        return;
    }
    const ter_t &ter = current_submap->get_ter( l ).obj();
    if( ter.trap != tr_null ) {
        debugmsg( "set trap %s (%s) at %s on top of terrain %s (%s) which already has a "
                  "built-in trap", type.id().str(), type->name(), p.to_string(),
                  ter.id.str(), ter.name() );
        return;
    }

    memory_cache_dec_set_dirty( p, true );
    set_draw_points_cache_dirty();
    avatar &player_character = get_avatar();
    if( player_character.sees( *this, p ) ) {
        player_character.memorize_clear_decoration( get_abs( p ), "tr_" );
    }
    // If there was already a trap here, remove it.
    if( current_submap->get_trap( l ) != tr_null ) {
        remove_trap( p );
    }

    current_submap->set_trap( l, type );
    visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
        view.refresh_trap_cache( local, tr_null, type );
    } );
}

void map::remove_trap( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove trap at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    trap_id tid = current_submap->get_trap( l );
    if( tid != tr_null ) {
        if( g != nullptr && this == &reality_bubble() ) {
            memory_cache_dec_set_dirty( p, true );
            set_draw_points_cache_dirty();
            avatar &player_character = get_avatar();
            if( player_character.sees( *this,  p ) ) {
                player_character.memorize_clear_decoration( get_abs( p ), "tr_" );
            }
            player_character.add_known_trap( p, tr_null.obj() );
        }

        current_submap->set_trap( l, tr_null );
        const trap_id builtin = current_submap->get_ter( l )->trap;
        visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
            view.refresh_trap_cache( local, tid, builtin );
        } );
        // If this tile is a phased terrain placeholder (PHASE_BACK), restore
        // the original terrain stored for this tile when removing the trap.
        if( ter( p )->has_flag( "PHASE_BACK" ) ) {
            if( has_original_terrain_at( p ) ) {
                const ter_id orig = get_original_terrain_at( p );
                ter_set( p, orig );
            } else {
                ter_set( p, ter( p ).obj().bash->ter_set );
            }
        }
    }
}

void map::refresh_trap_cache( const tripoint_bub_ms &p, const trap_id &old_trap,
                              const trap_id &new_trap )
{
    if( old_trap != tr_null && old_trap != new_trap ) {
        update_tile_index( traplocs[old_trap.to_i()], p, false );
    }
    if( new_trap != tr_null ) {
        update_tile_index( traplocs[new_trap.to_i()], p, true );
    }
    set_pathfinding_cache_dirty( p );
    memory_cache_dec_set_dirty( p, true );
    set_draw_points_cache_dirty();
}

/*
 * Get wrapper for all fields at xyz
 */
const field &map::field_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        nulfield = field();
        return nulfield;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get field at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        nulfield = field();
        return nulfield;
    }

    return current_submap->get_field( l );
}

/*
 * As above, except not const
 */
field &map::field_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        nulfield = field();
        return nulfield;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get field at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        nulfield = field();
        return nulfield;
    }

    return current_submap->get_field( l );
}

time_duration map::mod_field_age( const tripoint_bub_ms &p, const field_type_id &type,
                                  const time_duration &offset )
{
    return set_field_age( p, type, offset, true );
}

int map::mod_field_intensity( const tripoint_bub_ms &p, const field_type_id &type,
                              const int offset )
{
    return set_field_intensity( p, type, offset, true );
}

time_duration map::set_field_age( const tripoint_bub_ms &p, const field_type_id &type,
                                  const time_duration &age, const bool isoffset )
{
    if( field_entry *const field_ptr = get_field( p, type ) ) {
        return field_ptr->set_field_age( ( isoffset ? field_ptr->get_field_age() : 0_turns ) + age );
    }
    return -1_turns;
}

/*
 * set intensity of field type at point, creating if not present, removing if intensity is 0
 * returns resulting intensity, or 0 for not present
 */
int map::set_field_intensity( const tripoint_bub_ms &p, const field_type_id &type,
                              const int new_intensity,
                              bool isoffset )
{
    field_entry *field_ptr = get_field( p, type );
    if( field_ptr != nullptr ) {
        int adj = ( isoffset && field_ptr->is_field_alive() ?
                    field_ptr->get_field_intensity() : 0 ) + new_intensity;
        on_field_modified( p, *type );
        field_ptr->set_field_intensity( adj );
        return adj;
    } else if( new_intensity > 0 ) {
        return add_field( p, type, new_intensity ) ? new_intensity : 0;
    }

    return 0;
}

time_duration map::get_field_age( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    const field_entry *field_ptr = field_at( p ).find_field( type );
    return field_ptr == nullptr ? -1_turns : field_ptr->get_field_age();
}

int map::get_field_intensity( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    const field_entry *field_ptr = get_field( p, type );
    return field_ptr == nullptr ? 0 : field_ptr->get_field_intensity();
}

bool map::has_field_at( const tripoint_bub_ms &p, bool check_bounds ) const
{
    if( ( check_bounds && !inbounds( p ) ) || ( !zlevels && p.z() != abs_sub.z() ) ) {
        return false;
    }
    const submap *const sm = unsafe_get_submap_at( p );
    return sm && sm->field_count > 0;
}

bool map::has_field_at( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    return get_field( p, type ) != nullptr;
}

template<typename Map>
cata::copy_const<Map, field_entry> *map::get_field_helper(
    Map &m, const tripoint_bub_ms &p, const field_type_id &type )
{
    if( !m.inbounds( p ) || ( !m.zlevels && p.z() != m.abs_sub.z() ) ) {
        return nullptr;
    }

    point_sm_ms l;
    auto *const current_submap = m.unsafe_get_submap_at( tripoint_bub_ms( p ), l );
    if( !current_submap || current_submap->field_count <= 0 ) {
        return nullptr;
    }

    return current_submap->get_field( l ).find_field( type );
}

field_entry *map::get_field( const tripoint_bub_ms &p, const field_type_id &type )
{
    return get_field_helper( *this, p, type );
}

const field_entry *map::get_field( const tripoint_bub_ms &p, const field_type_id &type ) const
{
    return get_field_helper( *this, p, type );
}

std::optional<field_entry> map::get_impassable_field_at( const tripoint_bub_ms &p )
{
    std::optional<field_entry> potential_field;
    for( auto &pr : field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.get_intensity_level().move_cost < 0 ) {
            return fd;
        }
    }
    return potential_field;
}

bool map::impassable_field_at( const tripoint_bub_ms &p )
{
    for( auto &pr : field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.get_intensity_level().move_cost < 0 ) {
            return true;
        }
    }
    return false;
}

std::vector<field_type_id> map::get_impassable_field_type_ids_at( const tripoint_bub_ms &p )
{
    std::vector<field_type_id> fields;
    for( auto &fa : field_at( p ) ) {
        if( fa.second.get_intensity_level().move_cost < 0 ) {
            fields.emplace_back( fa.first );
        }
    }
    return fields;
}

bool map::dangerous_field_at( const tripoint_bub_ms &p )
{
    for( auto &pr : field_at( p ) ) {
        field_entry &fd = pr.second;
        if( fd.is_dangerous() ) {
            return true;
        }
    }
    return false;
}

bool map::mopsafe_field_at( const tripoint_bub_ms &p )
{
    for( const std::pair<const int_id<field_type>, field_entry> &pr : field_at( p ) ) {
        const field_entry &fd = pr.second;
        if( !fd.is_mopsafe() ) {
            return false;
        }
    }
    return true;
}

bool map::add_field( const tripoint_bub_ms &p, const field_type_id &type_id, int intensity,
                     const time_duration &age, bool hit_player, effect_source source )
{
    if( !inbounds( p ) ) {
        return false;
    }

    if( !type_id ) {
        return false;
    }

    // Don't spawn non-gaseous fields on open air
    if( has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) && type_id.obj().phase != phase_id::GAS ) {
        return false;
    }

    // Don't spawn liquid fields on water tiles
    if( has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) && type_id.obj().phase == phase_id::LIQUID ) {
        return false;
    }

    // Hacky way to force electricity fields to become unlit electricity fields
    const field_type_id &converted_type_id = ( type_id == fd_electricity ||
            type_id == fd_electricity_unlit ) ? get_applicable_electricity_field( p ) : type_id;
    const field_type &fd_type = *converted_type_id;

    intensity = std::min( intensity, fd_type.get_max_intensity() );
    if( intensity <= 0 ) {
        return false;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to add field at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    current_submap->ensure_nonuniform();
    invalidate_max_populated_zlev( p.z() );

    if( current_submap->get_field( l ).add_field( converted_type_id, intensity, age, source ) ) {
        ++current_submap->field_count;
    }

    if( hit_player ) {
        Character &player_character = get_player_character();
        if( g != nullptr && this == &reality_bubble() && p == player_character.pos_bub() ) {
            //Hit the player with the field if it spawned on top of them.
            creature_in_field( player_character );
        }
    }

    on_field_modified( p, fd_type );

    return true;
}

void map::remove_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove )
{
    set_field_intensity( p, field_to_remove, 0 );
}

void map::delete_field( const tripoint_bub_ms &p, const field_type_id &field_to_remove )
{
    if( !has_loaded_submap( p ) ) {
        return;
    }
    submap *current_submap = this->unsafe_get_submap_at( p );
    field &curfield = this->get_field( p );

    // when displayed_field_type == fd_null it means that `curfield` has no fields inside
    // avoids instantiating (relatively) expensive map iterator
    if( !curfield.displayed_field_type() ) {
        return;
    }

    for( auto it = curfield.begin(); it != curfield.end(); it++ ) {
        if( it->second.get_field_type() == field_to_remove ) {
            --current_submap->field_count;
            curfield.remove_field( it );
            on_field_modified( p, *field_to_remove );
            break;
        }
    }
}

void map::clear_fields( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( !current_submap ) {
        return;
    }
    for( const auto &entry : current_submap->get_field( l ) ) {
        on_field_modified( p, *entry.second.get_field_type() );
    }
    current_submap->clear_fields( l );
}

void map::on_field_modified( const tripoint_bub_ms &p, const field_type &fd_type )
{
    visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
        view.invalidate_max_populated_zlev( local.z() );
        view.set_lightmap_cache_dirty( local.z() );

        if( fd_type.dirty_transparency_cache || !fd_type.is_transparent() ) {
            view.set_transparency_cache_dirty( local, true );
            view.set_seen_cache_dirty( local );
        }

        if( fd_type.is_dangerous() ) {
            view.set_pathfinding_cache_dirty( local );
        }
    } );

    // Ensure blood type fields don't hang in the air
    if( zlevels && fd_type.accelerated_decay ) {
        support_dirty( p );
    }
}

void map::add_splatter( const field_type_id &type, const tripoint_bub_ms &where, int intensity )
{
    if( intensity <= 0 ) {
        return;
    }
    if( type.obj().is_splattering ) {
        if( const optional_vpart_position vp = veh_at( where ) ) {
            vehicle *const veh = &vp->vehicle();
            // Might be -1 if all the vehicle's parts at where are marked for removal
            const int part = veh->is_subtile()
                             ? veh->part_displayed_at_world_tile( veh->part( vp->part_index() ).precalc[0], true )
                             : veh->part_displayed_at( vp->mount_pos3(), true );
            if( part != -1 ) {
                veh->part( part ).blood += 200 * std::min( intensity, 3 ) / 3;
                return;
            }
        }
    }
    mod_field_intensity( where, type, intensity );
}

void map::add_splatter_trail( const field_type_id &type, const tripoint_bub_ms &from,
                              const tripoint_bub_ms &to )
{
    if( !type.id() ) {
        return;
    }
    const auto trail = line_to( from, to );
    int remainder = trail.size();
    for( const tripoint_bub_ms &elem : trail ) {
        add_splatter( type, elem );
        remainder--;
        if( impassable( elem ) ) { // Blood splatters stop at walls.
            add_splatter( type, elem, remainder );
            return;
        }
    }
}

void map::add_splash( const field_type_id &type, const tripoint_bub_ms &center, int radius,
                      int intensity )
{
    if( !type.id() ) {
        return;
    }
    // TODO: use Bresenham here and take obstacles into account
    for( const tripoint_bub_ms &pnt : points_in_radius( center, radius ) ) {
        if( trig_dist( pnt, center ) <= radius && !one_in( intensity ) ) {
            add_splatter( type, pnt );
        }
    }
}

computer *map::computer_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return nullptr;
    }

    point_sm_ms l;
    submap *const sm = unsafe_get_submap_at( p, l );
    if( sm == nullptr ) {
        debugmsg( "Tried to get computer at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return nullptr;
    }
    return sm->get_computer( l );
}

void map::remove_submap_camp( const tripoint_bub_ms &p )
{
    submap *const current_submap = get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove camp at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        return;
    }
    current_submap->camp.reset();
}

basecamp map::hoist_submap_camp( const tripoint_bub_ms &p )
{
    submap *const current_submap = get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to hoist camp at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        return basecamp();
    }
    basecamp *pcamp = current_submap->camp.get();
    return pcamp ? *pcamp : basecamp();
}

void map::add_camp( const tripoint_abs_omt &omt_pos, const std::string &name, bool need_validate )
{
    basecamp temp_camp = basecamp( name, omt_pos );
    overmap_buffer.add_camp( temp_camp );
    get_player_character().camps.insert( omt_pos );
    // Mapgen-spawned camps never need or want to validate, since they'll always be on newly generated OMTs
    if( need_validate ) {
        g->validate_camps();
    }
}

void map::update_submaps_with_active_items()
{
    std::move( submaps_with_active_items_dirty.begin(), submaps_with_active_items_dirty.end(),
               std::inserter( submaps_with_active_items, submaps_with_active_items.begin() ) );
    submaps_with_active_items_dirty.clear();
}

void map::update_visibility_cache( const int zlev )
{
    CATA_PROFILE_SCOPE();
    Character &player_character = get_player_character();
    const tripoint_bub_ms pos = observer_position( player_character );

    const float vision_threshold = player_character.get_vision_threshold(
                                       get_cache_ref( pos.z() ).lm[pos.x()][pos.y()].max() );
    const int clairvoyance = player_character.clairvoyance();
    const int unimpaired_range = player_character.unimpaired_range();
    const int light_level = static_cast<int>( g->light_level( zlev ) );
    const bool sight_impaired = player_character.sight_impaired();
    const bool boomered = player_character.has_effect( effect_boomered );
    // Perception can change before a render-driven map-cache rebuild.
    const bool perception_changed = vision_threshold != visibility_variables_cache.vision_threshold ||
                                    clairvoyance != visibility_variables_cache.u_clairvoyance ||
                                    sight_impaired != visibility_variables_cache.u_sight_impaired ||
                                    boomered != visibility_variables_cache.u_is_boomered ||
                                    unimpaired_range != visibility_variables_cache.u_unimpaired_range ||
                                    ( zlev == visibility_variables_cache.last_zlev &&
                                      light_level != visibility_variables_cache.g_light_level );
    if( !visibility_variables_cache.visibility_cache_dirty && !perception_changed &&
        pos == visibility_variables_cache.last_pos &&
        zlev == visibility_variables_cache.last_zlev ) {
        return;
    }

    if( visibility_variables_cache.visibility_cache_dirty ||
        pos != visibility_variables_cache.last_pos || perception_changed ) {
        visibility_variables_cache.cached_levels.reset();
    }
    const bool rebuild_level = !visibility_variables_cache.cached_levels[layer_for_z( zlev )];
    if( rebuild_level && pos.z() - zlev < observer_z_range( player_character ) &&
        zlev > min_z() ) {
        update_visibility_cache( zlev - 1 );
    }
    // Common variables describe the requested level even when its grid is reused.
    visibility_variables_cache.variables_set = true; // Not used yet
    visibility_variables_cache.g_light_level = light_level;
    visibility_variables_cache.vision_threshold = vision_threshold;
    visibility_variables_cache.u_clairvoyance = clairvoyance;
    visibility_variables_cache.u_unimpaired_range = unimpaired_range;
    visibility_variables_cache.u_sight_impaired = sight_impaired;
    visibility_variables_cache.u_is_boomered = boomered;
    visibility_variables_cache.clairvoyance_field.reset();
    if( field_fd_clairvoyant.is_valid() ) {
        visibility_variables_cache.clairvoyance_field = field_fd_clairvoyant;
    }

    if( rebuild_level ) {
        get_cache( zlev ).visibility_generation = next_cache_generation();
        cata::mdarray<int, point_bub_sm> sm_squares_seen = {};
        // Resolve field storage once per submap while map owns the loaded grid.
        // This read-only view ends with this synchronous rebuild; field contents
        // and the evaluator's tile traversal order remain unchanged.
        cata::mdarray<const submap *, point_bub_sm> field_submaps = {};
        if( visibility_variables_cache.clairvoyance_field ) {
            for( int x = 0; x < std::min( my_MAPSIZE, MAPSIZE ); ++x ) {
                for( int y = 0; y < std::min( my_MAPSIZE, MAPSIZE ); ++y ) {
                    if( inbounds( tripoint_bub_ms( x * SEEX, y * SEEY, zlev ) ) ) {
                        const size_t index = get_nonant( tripoint_rel_sm( x, y, zlev ) );
                        // Leave invalid/unloaded cells to the usual field_at fallback.
                        if( index < grid.size() ) {
                            field_submaps[x][y] = grid[index];
                        }
                    }
                }
            }
        }

        rebuild_visibility_cache_grid( *this, get_cache( zlev ), zlev,
                                       visibility_variables_cache, field_submaps, sm_squares_seen );

        for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
            for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
                if( sm_squares_seen[gridx][gridy] > 36 ) { // 25% of the submap is visible
                    const tripoint sm( gridx, gridy, 0 );
                    const tripoint_abs_sm abs_sm = map::abs_sub + sm;
                    const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_sm );
                    overmap_buffer.set_seen( abs_omt, om_vision_level::full );
                }
            }
        }
        visibility_variables_cache.cached_levels.set( layer_for_z( zlev ) );
    }

    set_draw_points_cache_dirty();

    visibility_variables_cache.last_pos = pos;
    visibility_variables_cache.last_zlev = zlev;
    visibility_variables_cache.visibility_cache_dirty = false;
}

void map::invalidate_visibility_cache()
{
    visibility_variables_cache.visibility_cache_dirty = true;
}

const visibility_variables &map::get_visibility_variables_cache() const
{
    return visibility_variables_cache;
}

visibility_type map::get_visibility( const lit_level ll,
                                     const visibility_variables &cache ) const
{
    switch( ll ) {
        case lit_level::DARK:
            // can't see this square at all
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER_DARK;
            } else {
                return visibility_type::DARK;
            }
        case lit_level::BRIGHT_ONLY:
            // can only tell that this square is bright
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER;
            } else {
                return visibility_type::LIT;
            }

        case lit_level::LOW:
        // low light, square visible in monochrome
        case lit_level::LIT:
        // normal light
        case lit_level::BRIGHT:
            // bright light
            return visibility_type::CLEAR;
        case lit_level::BLANK:
        case lit_level::MEMORIZED:
            if( cache.u_is_boomered ) {
                return visibility_type::BOOMER_DARK;
            } else {
                return visibility_type::HIDDEN;
            }
    }
    return visibility_type::HIDDEN;
}

static std::optional<char32_t> get_memory_at( const tripoint_bub_ms &p )
{
    const memorized_tile &mt = get_avatar().get_memorized_tile( get_map().get_abs( p ) );
    if( mt.symbol != 0 ) {
        return mt.symbol;
    }
    return std::nullopt;
}

void map::draw( const catacurses::window &w, const tripoint_bub_ms &center )
{
    // We only need to draw anything if we're not in tiles mode.
    if( is_draw_tiles_mode() ) {
        return;
    }

    g->reset_light_level();

    update_visibility_cache( center.z() );
    const visibility_variables &cache = get_visibility_variables_cache();

    const auto &visibility_cache = get_cache_ref( center.z() ).visibility_cache;

    int wnd_h = getmaxy( w );
    int wnd_w = getmaxx( w );
    const tripoint_bub_ms offs = center - tripoint_rel_ms( wnd_w / 2, wnd_h / 2, 0 );

    // Map memory should be at least the size of the view range
    // so that new tiles can be memorized, and at least the size of the terminal
    // since displayed area may be bigger than view range.
    const point_bub_ms min_mm_reg{
        std::min( 0, offs.x() ),
        std::min( 0, offs.y() )
    };
    const point_bub_ms max_mm_reg{
        std::max( MAPSIZE_X, offs.x() + wnd_w ),
        std::max( MAPSIZE_Y, offs.y() + wnd_h )
    };
    avatar &player_character = get_avatar();
    player_character.prepare_map_memory_region(
        get_abs( { min_mm_reg, center.z() } ),
        get_abs( { max_mm_reg, center.z() } ) );

    const auto draw_background = [&]( const tripoint_bub_ms & p ) {
        int sym = ' ';
        nc_color col = c_black;
        if( const std::optional<char32_t> memorized_symbol = get_memory_at( p ) ) {
            sym = *memorized_symbol;
            col = c_brown;
        }
        wputch( w, col, sym );
    };

    const auto draw_vision_effect = [&]( const visibility_type vis ) -> bool {
        int sym = '#';
        nc_color col;
        switch( vis )
        {
            case visibility_type::LIT:
                // can only tell that this square is bright
                col = c_light_gray;
                break;
            case visibility_type::BOOMER:
                col = c_pink;
                break;
            case visibility_type::BOOMER_DARK:
                col = c_magenta;
                break;
            default:
                return false;
        }
        wputch( w, col, sym );
        return true;
    };

    drawsq_params params = drawsq_params().memorize( true );
    for( int wy = 0; wy < wnd_h; wy++ ) {
        for( int wx = 0; wx < wnd_w; wx++ ) {
            wmove( w, point( wx, wy ) );
            const tripoint_bub_ms p = offs + tripoint_rel_ms( wx, wy, 0 );
            if( !inbounds( p ) ) {
                draw_background( p );
                continue;
            }

            const lit_level lighting = visibility_cache[p.x()][p.y()];
            const visibility_type vis = get_visibility( lighting, cache );

            if( draw_vision_effect( vis ) ) {
                continue;
            }

            if( vis == visibility_type::HIDDEN || vis == visibility_type::DARK ) {
                draw_background( p );
                continue;
            }

            const const_maptile curr_maptile = maptile_at_internal( p );
            params
            .low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );
            if( draw_maptile( w, p, curr_maptile, params ) ) {
                continue;
            }
            const maptile tile_below = maptile_at_internal( p + tripoint::below );
            draw_from_above( w, p + tripoint::below, tile_below, params );
        }
    }

    // Memorize off-screen tiles
    half_open_rectangle<point_bub_ms> display( offs.xy(), offs.xy() + point( wnd_w, wnd_h ) );
    drawsq_params mm_params = drawsq_params().memorize( true ).output( false );
    for( int y = 0; y < MAPSIZE_Y; y++ ) {
        for( int x = 0; x < MAPSIZE_X; x++ ) {
            const tripoint_bub_ms p( x, y, center.z() );
            if( display.contains( p.xy() ) ) {
                // Have been memorized during display loop
                continue;
            }

            const lit_level lighting = visibility_cache[p.x()][p.y()];
            const visibility_type vis = get_visibility( lighting, cache );

            if( vis != visibility_type::CLEAR ) {
                continue;
            }

            const maptile curr_maptile = maptile_at_internal( p );
            mm_params
            .low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );

            draw_maptile( w, p, curr_maptile, mm_params );
        }
    }
}

void map::drawsq( const catacurses::window &w, const tripoint_bub_ms &p,
                  const drawsq_params &params ) const
{
    // If we are in tiles mode, the only thing we want to potentially draw is a highlight
    if( is_draw_tiles_mode() ) {
        if( params.highlight() ) {
            g->draw_highlight( p );
        }
        return;
    }

    if( !inbounds( p ) ) {
        return;
    }

    const tripoint_bub_ms view_center = params.center();
    const int k = p.x() + getmaxx( w ) / 2 - view_center.x();
    const int j = p.y() + getmaxy( w ) / 2 - view_center.y();
    if( k < 0 || k >= getmaxx( w ) || j < 0 || j >= getmaxy( w ) ) {
        return;
    }
    wmove( w, point( k, j ) );

    const const_maptile tile = maptile_at( p );
    if( draw_maptile( w, p, tile, params ) ) {
        return;
    }

    tripoint_bub_ms below( p + tripoint::below );
    const const_maptile tile_below = maptile_at( below );
    draw_from_above( w, below, tile_below, params );
}

// a check to see if the lower floor needs to be rendered in tiles
bool map::dont_draw_lower_floor( const tripoint_bub_ms &p ) const
{
    if( !zlevels || p.z() <= min_z() ) {
        return true;
    } else if( !inbounds( p ) ) {
        return false;
    } else {
        return get_cache( p.z() ).floor_cache[p.x()][p.y()];
    }
}

bool map::draw_maptile( const catacurses::window &w, const tripoint_bub_ms &p,
                        const const_maptile &curr_maptile, const drawsq_params &params ) const
{
    drawsq_params param = params;
    nc_color tercol;
    const ter_t &curr_ter = params.terrain_override().is_null()
                            ? curr_maptile.get_ter_t() : params.terrain_override().obj();
    const furn_id actual_furn = curr_maptile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn =
        params.furniture_override().is_null() && !actual_furn ?
        vehicle_ladder_furniture_at( p ) : std::nullopt;
    const furn_t *curr_furn = &curr_maptile.get_furn_t();
    if( !params.furniture_override().is_null() ) {
        curr_furn = &params.furniture_override().obj();
    } else if( vehicle_ladder_furn ) {
        curr_furn = &vehicle_ladder_furn->obj();
    }
    const trap &curr_trap = curr_maptile.get_trap().obj();
    const field &curr_field = curr_maptile.get_field();
    int sym;
    int memory_sym;
    bool hi = false;
    bool graf = false;
    bool draw_item_sym = false;

    if( curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ) {
        memory_sym = sym = determine_wall_corner( p );
        tercol = curr_ter.color();
    } else {
        memory_sym = sym = curr_ter.symbol();
        tercol = curr_ter.color();
    }

    if( sym == '.' && north_america::elevation_active() ) {
        const point slope = north_america::surface_slope( *this, p );
        if( std::hypot( slope.x, slope.y ) >= 12 ) {
            const int east = std::abs( slope.x );
            const int south = std::abs( slope.y );
            if( east > 2 * south ) {
                sym = slope.x > 0 ? 0x2192 : 0x2190;
            } else if( south > 2 * east ) {
                sym = slope.y > 0 ? 0x2193 : 0x2191;
            } else if( slope.y > 0 ) {
                sym = slope.x > 0 ? 0x2198 : 0x2199;
            } else {
                sym = slope.x > 0 ? 0x2197 : 0x2196;
            }
        }
    }

    avatar &player_character = get_avatar();
    if( curr_furn->id ) {
        sym = curr_furn->symbol();
        tercol = curr_furn->color();
        if( !vehicle_ladder_furn && !( player_character.get_grab_type() == object_type::FURNITURE
                                       && p == player_character.pos_bub() + player_character.grab_point ) ) {
            memory_sym = sym;
        }
    }
    if( curr_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
        curr_ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
        !player_character.is_underwater() ) {
        param.show_items( false ); // Can only see underwater items if WE are underwater
    }
    // If there's a trap here, and we have sufficient perception, draw that instead
    if( curr_trap.can_see( p, player_character ) ) {
        tercol = curr_trap.color;
        if( curr_trap.sym == '%' ) {
            switch( rng( 1, 5 ) ) {
                case 1:
                    memory_sym = sym = '*';
                    break;
                case 2:
                    memory_sym = sym = '0';
                    break;
                case 3:
                    memory_sym = sym = '8';
                    break;
                case 4:
                    memory_sym = sym = '&';
                    break;
                case 5:
                    memory_sym = sym = '+';
                    break;
            }
        } else {
            memory_sym = sym = curr_trap.sym;
        }
    }
    if( const_cast<map *>( this )->partial_con_at( p ) != nullptr ) {
        tercol = tr_unfinished_construction->color;
        memory_sym = sym = tr_unfinished_construction->sym;
    }
    if( curr_field.field_count() > 0 ) {
        const field_type_id &fid = curr_field.displayed_field_type();
        const field_entry *fe = curr_field.find_field( fid );
        const std::string field_symbol = fid->get_symbol();
        if( field_symbol == "&" || fe == nullptr ) {
            // Do nothing, a '&' indicates invisible fields.
        } else if( field_symbol == "*" ) {
            // A random symbol.
            switch( rng( 1, 5 ) ) {
                case 1:
                    memory_sym = sym = '*';
                    break;
                case 2:
                    memory_sym = sym = '0';
                    break;
                case 3:
                    memory_sym = sym = '8';
                    break;
                case 4:
                    memory_sym = sym = '&';
                    break;
                case 5:
                    memory_sym = sym = '+';
                    break;
            }
        } else {
            // A field symbol '%' indicates the field should not hide
            // items/terrain. When the symbol is not '%' it will
            // hide items (the color is still inverted if there are items,
            // but the tile symbol is not changed).
            // draw_item_sym indicates that the item symbol should be used
            // even if sym is not '.'.
            // As we don't know at this stage if there are any items
            // (that are visible to the player!), we always set the symbol.
            // If there are items and the field does not hide them,
            // the code handling items will override it.
            draw_item_sym = ( field_symbol == "%" );
            // If field display_priority is > 1, and the field is set to hide items,
            //draw the field as it obscures what's under it.
            if( ( field_symbol != "%" && fid.obj().priority > 1 ) || ( field_symbol != "%" &&
                    sym == '.' ) )  {
                // default terrain '.' and
                // non-default field symbol -> field symbol overrides terrain
                memory_sym = sym = static_cast<uint8_t>( field_symbol[0] );
            }
            tercol = fe->color();
        }
    }

    // TODO: change the local variable sym to std::string and use it instead of this hack.
    // Currently this are different variables because terrain/... uses int as symbol type and
    // item now use string. Ideally they should all be strings.
    std::string item_sym;

    // If there are items here, draw those instead
    if( param.show_items() && curr_maptile.get_item_count() > 0 &&
        sees_some_items( p, player_character ) ) {
        // if there's furniture/terrain/trap/fields (sym!='.')
        // and we should not override it, then only highlight the square
        if( sym != '.' && sym != '%' && !draw_item_sym ) {
            hi = true;
        } else {
            // otherwise override with the symbol of the last item
            item_sym = curr_maptile.get_uppermost_item().symbol();
            if( !draw_item_sym ) {
                tercol = curr_maptile.get_uppermost_item().color();
            }
            if( curr_maptile.get_item_count() > 1 ) {
                param.highlight( !param.highlight() );
            }
        }
    }

    int veh_part = 0;
    const vehicle *veh = veh_at_internal( p, veh_part );
    if( veh != nullptr ) {
        const vpart_display vd = veh->is_subtile()
                                 ? veh->get_display_of_world_tile( veh->part( veh_part ).precalc[0] )
                                 : veh->get_display_of_tile( veh->part( veh_part ).mount_pos3() );
        sym = vd.symbol_curses;
        tercol = vd.color;
        item_sym.clear(); // clear the item symbol so `sym` is used instead.

        if( !veh->forward_velocity() && !veh->player_in_control( *this, player_character )
            && !( player_character.get_grab_type() == object_type::VEHICLE
                  && veh->get_points().count( ( player_character.pos_abs() +
                                                player_character.grab_point ) ) ) ) {
            memory_sym = sym;
        }
        if( !vd.carried_furn.empty() ) {
            furn_str_id furn( vd.carried_furn );
            sym = furn->symbol();
            tercol = furn->color();
        }
    }

    if( param.memorize() && memory_cache_ter_is_dirty( p ) ) {
        player_character.memorize_symbol( get_abs( p ), memory_sym );
        memory_cache_ter_set_dirty( p, false );
    }

    // If there's graffiti here, change background color
    if( curr_maptile.has_graffiti() ) {
        graf = true;
    }

    const auto u_vision = player_character.get_vision_modes();
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = param.bright_light() ? c_white : c_light_green;
    } else if( param.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( param.highlight() ) {
        tercol = invert_color( tercol );
    } else if( hi ) {
        tercol = hilite( tercol );
    } else if( graf ) {
        tercol = red_background( tercol );
    }

    if( item_sym.empty() && sym == ' ' ) {
        if( !zlevels || p.z() <= min_z() || !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            // Print filler symbol
            tercol = c_black;
        } else {
            // Draw tile underneath this one instead
            return false;
        }
    }

    if( params.output() ) {
        if( item_sym.empty() ) {
            wputch( w, tercol, sym );
        } else {
            wprintz( w, tercol, item_sym );
        }
    }
    return true;
}

void map::draw_from_above( const catacurses::window &w, const tripoint_bub_ms &p,
                           const const_maptile &curr_tile, const drawsq_params &params ) const
{
    static const int AUTO_WALL_PLACEHOLDER = 2; // this should never appear as a real symbol!

    nc_color tercol = c_dark_gray;
    int sym = ' ';

    const ter_t &curr_ter = curr_tile.get_ter_t();
    const furn_id actual_furn = curr_tile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn = !actual_furn ?
            vehicle_ladder_furniture_at( p ) : std::nullopt;
    const furn_t *curr_furn = vehicle_ladder_furn ? &vehicle_ladder_furn->obj() :
                              &curr_tile.get_furn_t();
    int part_below;
    const vehicle *veh;
    if( curr_furn->has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        sym = curr_furn->symbol();
        tercol = curr_furn->color();
    } else if( curr_furn->movecost < 0 ) {
        sym = '.';
        tercol = curr_furn->color();
    } else if( ( veh = veh_at_internal( p, part_below ) ) != nullptr ) {
        const vpart_position vpp( const_cast<vehicle &>( *veh ), part_below );
        const vpart_display vd = veh->is_subtile()
                                 ? veh->get_display_of_world_tile( veh->part( part_below ).precalc[0], true, true, true )
                                 : veh->get_display_of_tile( vpp.mount_pos3(), true, true, true );
        const int roof = veh->roof_at_part( part_below );
        sym = vd.symbol_curses;
        tercol = roof >= 0 || vpp.obstacle_at_part() ? c_light_gray : c_light_gray_cyan;
    } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        if( curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ) {
            sym = AUTO_WALL_PLACEHOLDER;
        } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_RAMP ) ) {
            sym = '>';
        } else {
            sym = curr_ter.symbol();
        }
        tercol = curr_ter.color();
    } else if( curr_ter.movecost == 0 ) {
        sym = '.';
        tercol = curr_ter.color();
    } else if( !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        sym = '.';
        if( curr_ter.color() != c_cyan ) {
            // Need a special case here, it doesn't cyanize well
            tercol = cyan_background( curr_ter.color() );
        } else {
            tercol = c_black_cyan;
        }
    } else {
        sym = curr_ter.symbol();
        tercol = curr_ter.color();
    }

    if( sym == AUTO_WALL_PLACEHOLDER ) {
        sym = determine_wall_corner( p );
    }

    const std::bitset<NUM_VISION_MODES> &u_vision = get_player_character().get_vision_modes();
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = params.bright_light() ? c_white : c_light_green;
    } else if( params.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( params.highlight() ) {
        tercol = invert_color( tercol );
    }

    if( params.output() ) {
        wputch( w, tercol, sym );
    }
}

bool map::sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, const int range,
                bool with_fields ) const
{
    int dummy = 0;
    return sees( F, T, range, dummy, with_fields );
}

// TODO: Change this to a hash function on the map implementation. This will also allow us to
// account for the complete lack of entropy in the top 16 bits.
point map::sees_cache_key( const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const
{
    // Canonicalize the order of the tripoints so the cache is reflexive.
    const tripoint_bub_ms &min = from < to ? from : to;
    const tripoint_bub_ms &max = !( from < to ) ? from : to;

    // A little gross, just pack the values into an integer.
    return point(
               min.x() << 20 | min.y() << 10 | layer_for_z( min.z() ),
               max.x() << 20 | max.y() << 10 | layer_for_z( max.z() )
           );
}

/**
 * This one is internal-only, we don't want to expose the slope tweaking ickiness outside the map class.
 **/
bool map::sees( const tripoint_bub_ms &F, const tripoint_bub_ms &T, const int range,
                int &bresenham_slope, bool with_fields, bool allow_cached ) const
{
    bool ( map:: * f_transparent )( const tripoint_bub_ms & p ) const =
        with_fields ? &map::is_transparent : &map::is_transparent_wo_fields;
    lru_cache_t &skew_cache = with_fields ? skew_vision_cache : skew_vision_wo_fields_cache;
    if( std::abs( F.z() - T.z() ) > z_range() ||
        ( range >= 0 && range < rl_dist( F, T ) ) ||
        !inbounds( T ) ) {
        bresenham_slope = 0;
        return false; // Out of range!
    }
    const point key = sees_cache_key( F, T );
    if( allow_cached ) {
        char cached = skew_cache.get( key, -1 );
        if( cached != -1 ) {
            return cached > 0;
        }
    }
    bool visible = true;

    // Ugly `if` for now
    if( F.z() == T.z() ) {
        bresenham_2d( F.xy(), T.xy(), bresenham_slope,
        [this, f_transparent, &visible, &T]( const point_bub_ms & new_point ) {
            // Exit before checking the last square, it's still visible even if opaque.
            if( new_point.x() == T.x() && new_point.y() == T.y() ) {
                return false;
            }
            if( !( this->*f_transparent )( { new_point.x(), new_point.y(), T.z()} ) ) {
                visible = false;
                return false;
            }
            return true;
        } );
        skew_cache.insert( 100000, key, visible ? 1 : 0 );
        return visible;
    }

    tripoint_bub_ms last_point = F;
    bresenham( F, T, bresenham_slope, 0,
    [this, f_transparent, &visible, &T, &last_point]( const tripoint_bub_ms & new_point ) {
        // Exit before checking the last square if it's not a vertical transition,
        // it's still visible even if opaque.
        if( new_point == T && last_point.z() == T.z() ) {
            return false;
        }

        // TODO: Allow transparent floors (and cache them!)
        if( new_point.z() == last_point.z() ) {
            if( !( this->*f_transparent )( new_point ) ) {
                visible = false;
                return false;
            }
        } else {
            const int max_z = std::max( new_point.z(), last_point.z() );
            if( ( has_floor_or_support( { point_bub_ms( new_point.xy() ), max_z } ) ||
                  !( this->*f_transparent )( { point_bub_ms( new_point.xy() ), last_point.z()} ) ) &&
                ( has_floor_or_support( { point_bub_ms( last_point.xy() ), max_z } ) ||
                  !( this->*f_transparent )( { point_bub_ms( last_point.xy() ), new_point.z()} ) ) ) {
                visible = false;
                return false;
            }
        }

        last_point = new_point;
        return true;
    } );
    skew_cache.insert( 100000, key, visible ? 1 : 0 );
    return visible;
}

int map::obstacle_coverage( const tripoint_bub_ms &loc1, const tripoint_bub_ms &loc2 ) const
{
    // Can't hide if you are standing on furniture, or non-flat slowing-down terrain tile.
    if( furn( loc2 ).obj().id || ( move_cost( loc2 ) > 2 &&
                                   !has_flag_ter( ter_furn_flag::TFLAG_FLAT, loc2 ) ) ) {
        return 0;
    }
    const point a( std::abs( loc1.x() - loc2.x() ) * 2, std::abs( loc1.y() - loc2.y() ) * 2 );
    int offset = std::min( a.x, a.y ) - ( std::max( a.x, a.y ) / 2 );
    tripoint_bub_ms obstaclepos;
    bresenham( loc2, loc1, offset, 0, [&obstaclepos]( const tripoint_bub_ms & new_point ) {
        // Only adjacent tile between you and enemy is checked for cover.
        obstaclepos = new_point;
        return false;
    } );
    if( const furn_id &obstacle_f = furn( tripoint_bub_ms( obstaclepos ) ) ) {
        return obstacle_f->coverage;
    }
    if( const optional_vpart_position vp = veh_at( tripoint_bub_ms( obstaclepos ) ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        } else if( !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    return ter( obstaclepos )->coverage;
}

int map::ledge_coverage( const Creature &viewer, const tripoint_bub_ms &target_p ) const
{
    tripoint_bub_ms viewer_p = observer_position( viewer );
    creature_size viewer_size = viewer.get_size();

    // Viewer eye level from ground in grids
    float eye_level = 1.0f;
    switch( viewer_size ) {
        case creature_size::medium:
            break;
        case creature_size::tiny:
            eye_level = 0.4f;
            break;
        case creature_size::small:
            eye_level = 0.7f;
            break;
        case creature_size::large:
            eye_level = 1.3f;
            break;
        case creature_size::huge:
            eye_level = 1.6f;
            break;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Creature has invalid size class." );
            break;
    }
    // Viewer eye level crouch / prone multipliers
    const Character *viewer_ch = viewer.as_character();
    if( viewer_ch && !observer_standing( *viewer_ch ) ) {
        if( viewer_ch->is_crouching() ) {
            eye_level *= 0.5;
        } else if( viewer_ch->is_prone() ) {
            eye_level *= 0.275;
        }
    }
    // Viewer eye level is higher when standing on furniture
    const furn_id &viewer_furn = furn( viewer_p );
    if( viewer_furn.obj().id ) {
        eye_level += viewer_furn->coverage * 0.01f;
    }

    return ledge_coverage( viewer_p, target_p, eye_level );
}

int map::ledge_coverage( const tripoint_bub_ms &viewer_p, const tripoint_bub_ms &target_p,
                         const float &eye_level ) const
{
    if( viewer_p.z() == target_p.z() ) {
        return 0;
    }

    // Find ledge between viewer and target
    // Only the first ledge found is calculated for performance reasons
    tripoint_bub_ms high_p;
    tripoint_bub_ms low_p;
    if( viewer_p.z() > target_p.z() ) {
        high_p = viewer_p;
        low_p = target_p;
    } else {
        high_p = target_p;
        low_p = viewer_p;
    }
    tripoint_bub_ms ledge_p = high_p;
    bresenham( tripoint_bub_ms( low_p.xy(), high_p.z() ), high_p, 0, 0, [this,
    &ledge_p]( const tripoint_bub_ms & new_point ) {
        if( dont_draw_lower_floor( new_point ) ) {
            ledge_p = new_point;
            return false;
        }
        return true;
    } );

    // Height of each z-level in grids
    const float zlevel_to_grid_ratio = 2.0f;
    float dist_to_ledge_base = trig_dist( viewer_p, tripoint_bub_ms( ledge_p.x(), ledge_p.y(),
                                          viewer_p.z() ) );
    // Adjustment to ledge distance because ledge is assumed to be between two grids
    dist_to_ledge_base += ( viewer_p.z() < target_p.z() ) ? -0.5f : 0.5f;
    const float flat_dist = trig_dist( viewer_p, tripoint_bub_ms( target_p.xy(), viewer_p.z() ) );
    // Absolute level of viewer's eye
    const float abs_eye_z = viewer_p.z() * zlevel_to_grid_ratio + eye_level;
    // "Opposite" of the angle between the eye level and ledge
    const float eye_ledge_z_delta = ( ledge_p.z() * zlevel_to_grid_ratio ) - abs_eye_z;
    const float tangent = eye_ledge_z_delta / dist_to_ledge_base;
    // Absolute level concealed by ledge, anything below this point is invisible
    const float covered_z = abs_eye_z + ( tangent * flat_dist );
    // Ledge coverage given by comparing covered_z and the absolute z of the target space
    float ledge_coverage = ( covered_z - target_p.z() * zlevel_to_grid_ratio ) * 100;

    // Early exit if the tile is definitely not covered
    if( ledge_coverage < 0 ) {
        return 0;
    }
    // Target has a coverage penalty when standing on furniture
    const furn_id &target_furn = furn( target_p );
    if( target_furn ) {
        ledge_coverage -= target_furn->coverage;
    }

    return std::max( ledge_coverage, 0.0f );
}

int map::coverage( const tripoint_bub_ms &p ) const
{
    if( const optional_vpart_position vp = veh_at( p ) ) {
        if( vp->obstacle_at_part() ) {
            return 60;
        }
        std::optional<vpart_reference> part = vp->part_with_feature( VPFLAG_OBSTACLE, true, true );
        if( !( part && part->has_feature( VPFLAG_OPENABLE ) && part->part().open ) &&
            !vp->part_with_feature( VPFLAG_AISLE, true ) ) {
            return 45;
        }
    }
    if( const furn_id &obstacle_f = furn( p ) ) {
        return obstacle_f->coverage;
    }
    return ter( p )->coverage;
}

// This method tries a bunch of initial offsets for the line to try and find a clear one.
// Basically it does, "Find a line from any point in the source that ends up in the target square".
std::vector<tripoint_bub_ms> map::find_clear_path( const tripoint_bub_ms &source,
        const tripoint_bub_ms &destination, bool empty_on_fail ) const
{
    // TODO: Push this junk down into the Bresenham method, it's already doing it.
    const point d( destination.xy().raw() - source.xy().raw() );
    const point a( std::abs( d.x ) * 2, std::abs( d.y ) * 2 );
    const int dominant = std::max( a.x, a.y );
    const int minor = std::min( a.x, a.y );
    // This seems to be the method for finding the ideal start value for the error value.
    const int ideal_start_offset = minor - dominant / 2;
    const int start_sign = ( ideal_start_offset > 0 ) - ( ideal_start_offset < 0 );
    // Not totally sure of the derivation.
    const int max_start_offset = std::abs( ideal_start_offset ) * 2 + 1;
    for( int horizontal_offset = -1; horizontal_offset <= max_start_offset; ++horizontal_offset ) {
        int candidate_offset = horizontal_offset * ( start_sign == 0 ? 1 : start_sign );
        if( sees( source, destination, rl_dist( source, destination ),
                  candidate_offset, /*with_fields=*/true, /*allow_cached=*/false ) ) {
            return line_to( source, destination, candidate_offset, 0 );
        }
    }
    // If we couldn't find a clear LoS, depending on empty_on_fail
    // return either the ideal one or an empty vector.
    if( empty_on_fail ) {
        return std::vector<tripoint_bub_ms>();
    } else {
        return line_to( source, destination, ideal_start_offset, 0 );
    }
}

std::vector<tripoint_bub_ms> map::reachable_flood_steps( const tripoint_bub_ms &f, int range,
        const int cost_min, const int cost_max ) const
{
    struct pq_item {
        int dist;
        int ndx;
    };
    struct pq_item_comp {
        bool operator()( const pq_item &left, const pq_item &right ) {
            return left.dist > right.dist;
        }
    };
    using PQ_type = std::priority_queue< pq_item, std::vector<pq_item>, pq_item_comp>;

    // temp buffer for grid
    const int grid_dim = range * 2 + 1;
    const size_t grid_area = static_cast<size_t>( grid_dim ) * grid_dim;
    // init to -1 as "not visited yet"
    std::vector<int> t_grid( grid_area, -1 );
    const tripoint_rel_ms origin_offset = { range, range, 0 };
    // A zero-radius query can still reach its origin.
    const int initial_visit_distance = std::max( 1, range * range );

    // Fill positions that are visitable with initial_visit_distance
    for( const tripoint_bub_ms &p : points_in_radius( f, range ) ) {
        const tripoint_bub_ms tp = { p.xy(), f.z()};
        const int tp_cost = move_cost( tp );
        // rejection conditions
        if( tp_cost < cost_min || tp_cost > cost_max || is_open_air( tp ) ) {
            continue;
        }
        // set initial cost for grid point
        tripoint_rel_ms origin_relative = tp - f;
        origin_relative += origin_offset;
        int ndx = origin_relative.x() + origin_relative.y() * grid_dim;
        t_grid[ndx] = initial_visit_distance;
    }

    auto gen_neighbors = []( const pq_item & elem, int grid_dim, std::array<pq_item, 8> &neighbors ) {
        // Up to 8 neighbors
        int new_cost = elem.dist + 1;
        // *INDENT-OFF*
        const std::array<int, 8> ox = {
            -1, 0, 1,
            -1,    1,
            -1, 0, 1
        };
        const std::array<int, 8> oy = {
            -1, -1, -1,
            0,      0,
            1,  1,  1
        };
        // *INDENT-ON*

        point e( elem.ndx % grid_dim, elem.ndx / grid_dim );
        for( int i = 0; i < 8; ++i ) {
            point n( e + point( ox[i], oy[i] ) );

            int ndx = n.x + n.y * grid_dim;
            neighbors[i] = { new_cost, ndx };
        }
    };

    PQ_type pq( pq_item_comp{} );
    pq_item first_item{ 0, range + range * grid_dim };
    pq.push( first_item );
    std::array<pq_item, 8> neighbor_elems;

    while( !pq.empty() ) {
        const pq_item item = pq.top();
        pq.pop();

        if( t_grid[item.ndx] == initial_visit_distance ) {
            t_grid[item.ndx] = item.dist;
            if( item.dist + 1 < range ) {
                gen_neighbors( item, grid_dim, neighbor_elems );
                for( pq_item neighbor_elem : neighbor_elems ) {
                    pq.push( neighbor_elem );
                }
            }
        }
    }
    std::vector<bool> o_grid( grid_area );
    int count = 0;
    for( int y = 0, ndx = 0; y < grid_dim; ++y ) {
        for( int x = 0; x < grid_dim; ++x, ++ndx ) {
            if( t_grid[ndx] != -1 && t_grid[ndx] < initial_visit_distance ) {
                // set self and neighbors to 1
                for( int y2 = y - 1; y2 <= y + 1; ++y2 ) {
                    for( int x2 = x - 1; x2 <= x + 1; ++x2 ) {
                        if( x2 >= 0 && x2 < grid_dim && y2 >= 0 && y2 < grid_dim ) {
                            const int index = x2 + ( y2 * grid_dim );
                            if( !o_grid[ index ] ) {
                                count++;
                                o_grid[ index ] = true;
                            }
                        }
                    }
                }
            }
        }
    }


    std::vector<tripoint_bub_ms> reachable_pts;
    if( count != 0 ) {
        reachable_pts.reserve( count );
        // Now go over again to pull out all of the reachable points
        for( int y = 0, ndx = 0; y < grid_dim; ++y ) {
            for( int x = 0; x < grid_dim; ++x, ++ndx ) {
                if( o_grid[ndx] ) {
                    tripoint_bub_ms t = f - origin_offset + tripoint{ x, y, 0 };
                    reachable_pts.push_back( t );
                }
            }
        }
    }
    return reachable_pts;
}

std::vector<tripoint_bub_ms> map::reachable_item_points( const tripoint_bub_ms &f, int range,
        const int cost_min, const int cost_max ) const
{
    std::vector<tripoint_bub_ms> reachable_pts = reachable_flood_steps( f, range, cost_min,
            cost_max );

    const optional_vpart_position origin_vp = veh_at( f );
    if( !origin_vp || !origin_vp->vehicle().is_flying_in_air() ) {
        return reachable_pts;
    }

    const vehicle &veh = origin_vp->vehicle();
    for( const tripoint_abs_ms &abs_pt : veh.get_points() ) {
        const tripoint_bub_ms p = get_bub( abs_pt );
        if( !inbounds( p ) || p.z() != f.z() || rl_dist( f, p ) > range ) {
            continue;
        }
        if( std::find( reachable_pts.begin(), reachable_pts.end(), p ) == reachable_pts.end() ) {
            reachable_pts.push_back( p );
        }
    }

    return reachable_pts;
}

bool map::clear_path( const tripoint_bub_ms &f, const tripoint_bub_ms &t, const int range,
                      const int cost_min, const int cost_max ) const
{
    if( std::abs( f.z() - t.z() ) > z_range() ) {
        return false;
    }

    // Ugly `if` for now
    if( f.z() == t.z() ) {
        if( ( range >= 0 && range < rl_dist( f.xy(), t.xy() ) ) ||
            !inbounds( t ) ) {
            return false; // Out of range!
        }
        bool is_clear = true;
        bresenham_2d( f.xy(), t.xy(), 0,
        [this, &is_clear, cost_min, cost_max, &t]( const point_bub_ms & new_point ) {
            // Exit before checking the last square, it's still reachable even if it is an obstacle.
            if( new_point.x() == t.x() && new_point.y() == t.y() ) {
                return false;
            }

            const int cost = this->move_cost( new_point );
            if( cost < cost_min || cost > cost_max ) {
                is_clear = false;
                return false;
            }
            return true;
        } );
        return is_clear;
    }

    if( ( range >= 0 && range < rl_dist( f, t ) ) ||
        !inbounds( t ) ) {
        return false; // Out of range!
    }
    bool is_clear = true;
    tripoint_bub_ms last_point = f;
    bresenham( f, t, 0, 0,
    [this, &is_clear, cost_min, cost_max, t, &last_point]( const tripoint_bub_ms & new_point ) {
        // Exit before checking the last square, it's still reachable even if it is an obstacle.
        if( new_point == t ) {
            return false;
        }

        // We have to check a weird case where the move is both vertical and horizontal
        if( new_point.z() == last_point.z() ) {
            const int cost = move_cost( new_point );
            if( cost < cost_min || cost > cost_max ) {
                is_clear = false;
                return false;
            }
        } else {
            bool this_clear = false;
            const int max_z = std::max( new_point.z(), last_point.z() );
            if( !has_floor_or_support( { point_bub_ms( new_point.xy() ), max_z } ) ) {
                const int cost = move_cost( tripoint_bub_ms{ new_point.xy(), last_point.z()} );
                if( cost > cost_min && cost < cost_max ) {
                    this_clear = true;
                }
            }

            if( !this_clear && has_floor_or_support( { point_bub_ms( last_point.xy() ), max_z } ) ) {
                const int cost = move_cost( tripoint_bub_ms{ last_point.xy(), new_point.z()} );
                if( cost > cost_min && cost < cost_max ) {
                    this_clear = true;
                }
            }

            if( !this_clear ) {
                is_clear = false;
                return false;
            }
        }

        last_point = new_point;
        return true;
    } );
    return is_clear;
}

bool map::accessible_items( const tripoint_bub_ms &t ) const
{
    return !has_flag( ter_furn_flag::TFLAG_SEALED, t ) ||
           has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, t );
}

void map::for_each_reachable_item( const tripoint_bub_ms &center, int radius,
                                   const Character *ch,
                                   const std::function<void( const item & )> &fn )
{
    // Keep reachable_item_points so cargo on the same airborne vehicle remains accessible.
    for( const tripoint_bub_ms &p : reachable_item_points( center, radius, 1, 100 ) ) {
        for_each_item_at( *this, p, ch, false, true, fn );
    }
}

void map::for_each_visible_item( const tripoint_bub_ms &center, int radius,
                                 const Character *ch,
                                 const std::function<void( const item & )> &fn )
{
    for( const tripoint_bub_ms &p : points_in_radius( center, radius ) ) {
        if( ch == nullptr || ch->sees( *this, p ) ) {
            for_each_item_at( *this, p, ch, true, false, fn );
        }
    }
}

std::vector<tripoint_bub_ms> map::get_dir_circle( const tripoint_bub_ms &f,
        const tripoint_bub_ms &t ) const
{
    std::vector<tripoint_bub_ms> circle;
    circle.resize( 8 );

    // The line below can be crazy expensive - we only take the FIRST point of it
    const std::vector<tripoint_bub_ms> line = line_to( f, t, 0, 0 );
    const std::vector<tripoint_bub_ms> spiral = closest_points_first( f, 1 );
    const std::vector<int> pos_index{ 1, 2, 4, 6, 8, 7, 5, 3 };

    //  All possible constellations (closest_points_first goes clockwise)
    //  753  531  312  124  246  468  687  875
    //  8 1  7 2  5 4  3 6  1 8  2 7  4 5  6 3
    //  642  864  786  578  357  135  213  421

    size_t pos_offset = 0;
    for( size_t i = 1; i < spiral.size(); i++ ) {
        if( spiral[i] == line[0] ) {
            pos_offset = i - 1;
            break;
        }
    }

    for( size_t i = 1; i < spiral.size(); i++ ) {
        if( pos_offset >= pos_index.size() ) {
            pos_offset = 0;
        }

        circle[pos_index[pos_offset++] - 1] = spiral[i];
    }

    return circle;
}

void map::save( const map_simulation_regions *regions )
{
    const int bottom = zlevels ? min_z() : abs_sub.z();
    const int top = zlevels ? max_z() : abs_sub.z();
    for( int gridx = 0; gridx < my_MAPSIZE; ++gridx ) {
        for( int gridy = 0; gridy < my_MAPSIZE; ++gridy ) {
            for( int gridz = bottom; gridz <= top; ++gridz ) {
                const tripoint_abs_sm absolute = abs_sub.xy() + tripoint_rel_sm( gridx, gridy, gridz );
                if( !regions || regions->owns( *this, absolute ) ) {
                    saven( { gridx, gridy, gridz } );
                }
            }
        }
    }
}

static bool is_replica_window( const map &terrain )
{
    return cata_mp::is_client_mode() && &terrain == &reality_bubble();
}

void map::load( const tripoint_abs_sm &w, const bool update_vehicle,
                const bool pump_events, const map_simulation_regions *regions,
                std::optional<int> z_origin_override )
{
    context_lifetime_.reset();
    viewpoint_.reset();
    previous_visibility_observer.reset();
    invalidate_visibility_cache();
    map &main_map = get_map();
    // It used to be unsafe to load a map that overlaps with the primary map;
    // Show an info line in tests to help track new errors
    if( test_mode && this != &main_map && main_map.inbounds( project_to<coords::ms>( w ) ) ) {
        DebugLog( D_INFO, DC_ALL )
                << "loading non-main map at " << w.to_string()
                << " which overlaps with main map (abs_sub = " << main_map.abs_sub.to_string() << ")";
    }
    for( auto &traps : traplocs ) {
        traps.clear();
    }
    field_furn_locs.clear();
    field_ter_locs.clear();
    crop_locs.clear();
    support_cache_dirty.clear();
    submaps_with_active_items.clear();
    submaps_with_active_items_dirty.clear();
    const int next_origin = z_origin_override.value_or( north_america::elevation_active() &&
                            ( w.z() < -OVERMAP_DEPTH || w.z() > OVERMAP_HEIGHT ) ? w.z() : 0 );
    if( vertical_origin != next_origin ) {
        skew_vision_cache.clear();
        skew_vision_wo_fields_cache.clear();
        for( auto &cache : caches ) {
            cache.reset();
        }
        for( auto &cache : pathfinding_caches ) {
            cache->dirty = true;
        }
        max_populated_zlev.reset();
        vertical_origin = next_origin;
    }
    set_abs_sub( w );
    std::fill( grid.begin(), grid.end(), nullptr );
    clear_vehicle_level_caches();
    for( int z = min_z(); z <= max_z(); ++z ) {
        clear_vehicle_list( z );
    }
    for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
        for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
            loadn( { gridx, gridy }, update_vehicle, regions );
            if( pump_events ) {
                inp_mngr.pump_events();
            }
        }
    }
    rebuild_vehicle_level_caches();

    if( !explosion_handler::explosion_processing_active() ) {
        // actualize after loading all submaps to prevent errors
        // with entities at the edges
        for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
            for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
                const int zmin = zlevels ? min_z() : abs_sub.z();
                const int zmax = zlevels ? max_z() : abs_sub.z();
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    actualize( { gridx, gridy, gridz }, regions );
                    if( pump_events ) {
                        inp_mngr.pump_events();
                    }
                }
            }
        }
    }

    // A view load cannot clear claims made in other active maps.
    if( !is_replica_window( *this ) ) {
        reconcile_loaded_items( !regions && this == &get_map()
                                ? reconcile_scope::full_rebuild
                                : reconcile_scope::additive );
    }
}

void map::reconcile_loaded_items( const reconcile_scope scope )
{
    item_wakeup_manager &wakeups = get_item_wakeups();
    craft_reservation_index &index = get_craft_reservations();
    if( scope == reconcile_scope::full_rebuild ) {
        index.clear();
    }

    std::vector<int64_t> seen;
    auto reconcile_one = [&wakeups, &index, &seen]( item_location loc ) {
        item *it = loc.get_item();
        if( it == nullptr ) {
            return;
        }
        if( it->is_craft() ) {
            // On the token as well as the live step: the stale branch keeps the token and
            // clears passive_started_at, and that record still needs cleaning.
            const bool live = it->get_passive_started_at() != calendar::before_time_starts;
            const int64_t token = it->peek_reservation_owner_token();
            if( live || token != 0 ) {
                // A pre-feature save was stamped before reservations existed, so nothing
                // would ever call acquisition and the step would run unreserved to
                // completion.  The wakeup rebuild below picks up the cursor set here.
                if( live && token == 0 &&
                    it->get_env_check_at() == calendar::before_time_starts ) {
                    it->set_env_check_at( calendar::turn );
                }
                index.rebuild_for_craft( loc );
                if( it->peek_reservation_owner_token() != 0 ) {
                    seen.push_back( it->peek_reservation_owner_token() );
                }
            }
        }
        wakeups.rebuild_for_item( loc );
    };

    auto walk_recursive = [&reconcile_one]( auto & self, item_location loc ) -> void {
        if( !loc || loc.get_item() == nullptr )
        {
            return;
        }
        reconcile_one( loc );
        for( item *child : loc.get_item()->all_items_top() )
        {
            self( self, item_location( loc, child ) );
        }
    };

    // Submaps rather than tiles, and the z range guarded by zlevels: get_nonant drops the z
    // index on a map that does not support z levels, so every level would alias the one the
    // map holds and the walk would repeat itself once per level.
    for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
        for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
            const int zmin = zlevels ? min_z() : abs_sub.z();
            const int zmax = zlevels ? max_z() : abs_sub.z();
            for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                const tripoint_rel_sm grid( gridx, gridy, gridz );
                submap *const sm = get_submap_at_grid( grid );
                if( sm == nullptr ) {
                    continue;
                }
                for( int sx = 0; sx < SEEX; ++sx ) {
                    for( int sy = 0; sy < SEEY; ++sy ) {
                        for( item &it : sm->get_items( { sx, sy } ) ) {
                            const tripoint_bub_ms p( sx + gridx * SEEX,
                                                     sy + gridy * SEEY, gridz );
                            item_location loc( map_cursor( get_abs( p ) ), &it );
                            walk_recursive( walk_recursive, loc );
                        }
                    }
                }
            }
        }
    }

    // Every part that holds items, not only the cargo part a tile resolves to, or a second
    // cargo part at the same mount is never walked.
    for( wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr ) {
            continue;
        }
        for( const vpart_reference &vpr : wv.v->get_all_parts() ) {
            vehicle_part &vp = wv.v->part( vpr.part_index() );
            for( item &it : wv.v->get_items( vp ) ) {
                item_location loc( vehicle_cursor( *wv.v, vpr.part_index() ), &it );
                walk_recursive( walk_recursive, loc );
            }
        }
    }

    auto walk_character = [&reconcile_one]( Character & c ) {
        // all_items_loc() is already recursive; reconcile per location directly.
        for( item_location &loc : c.all_items_loc() ) {
            if( loc && loc.get_item() != nullptr ) {
                reconcile_one( loc );
            }
        }
    };
    walk_character( get_avatar() );
    for( npc &n : g->all_npcs() ) {
        walk_character( n );
    }

    // Crafts this pass did not walk are left alone: the index retains earlier entries.
    for( const int64_t token : seen ) {
        const craft_reservation_index::record *rec = index.find( token );
        if( rec != nullptr && rec->empty() ) {
            index.erase( token );
        }
    }
}

void map::shift_traps( const point_rel_sm &shift )
{
    // Offset needs to have sign opposite to shift direction
    const tripoint_rel_ms offset( -shift.x() * SEEX, -shift.y() * SEEY, 0 );
    std::set<tripoint_bub_ms> shifted_crops;
    for( const tripoint_bub_ms &p : crop_locs ) {
        if( inbounds( p + offset ) ) {
            shifted_crops.insert( p + offset );
        }
    }
    crop_locs.swap( shifted_crops );
    for( auto iter = field_furn_locs.begin(); iter != field_furn_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( inbounds( pos ) ) {
            ++iter;
        } else {
            iter = field_furn_locs.erase( iter );
        }
    }
    for( auto iter = field_ter_locs.begin(); iter != field_ter_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( inbounds( pos ) ) {
            ++iter;
        } else {
            iter = field_ter_locs.erase( iter );
        }
    }
    for( auto &traps : traplocs ) {
        for( auto iter = traps.begin(); iter != traps.end(); ) {
            tripoint_bub_ms &pos = *iter;
            pos += offset;
            if( inbounds( pos ) ) {
                ++iter;
            } else {
                // Theoretical enhancement: if this is not the last entry of the vector,
                // move the last entry into pos and remove the last entry instead of iter.
                // This would avoid moving all the remaining entries.
                iter = traps.erase( iter );
            }
        }
    }
}

template<int SIZE, int MULTIPLIER>
void shift_bitset_cache( std::bitset<SIZE *SIZE> &cache, const point_rel_sm &s )
{
    // sx shifts by MULTIPLIER rows, sy shifts by MULTIPLIER columns.
    int shift_amount = s.x() * MULTIPLIER + s.y() * SIZE * MULTIPLIER;
    if( shift_amount > 0 ) {
        cache >>= static_cast<size_t>( shift_amount );
    } else if( shift_amount < 0 ) {
        cache <<= static_cast<size_t>( -shift_amount );
    }
    // Shifting in the y direction shifted in 0 values, no no additional clearing is necessary, but
    // a shift in the x direction makes values "wrap" to the next row, and they need to be zeroed.
    if( s.x() == 0 ) {
        return;
    }
    const size_t x_offset = s.x() > 0 ? SIZE - MULTIPLIER : 0;
    for( size_t y = 0; y < SIZE; ++y ) {
        size_t y_offset = y * SIZE;
        for( size_t x = 0; x < MULTIPLIER; ++x ) {
            cache.reset( y_offset + x_offset + x );
        }
    }
}

template void
shift_bitset_cache<MAPSIZE_X, SEEX>( std::bitset<MAPSIZE_X *MAPSIZE_X> &cache,
                                     const point_rel_sm &s );

void map::shift( const point_rel_sm &sp, const map_simulation_regions *regions )
{
    if( !zlevels ) {
        debugmsg( "map::shift called from map that doesn't support Z levels" );
        return;
    }

    // Special case of 0-shift; refresh the map
    if( sp == point_rel_sm::zero ) {
        return; // Skip this?
    }

    if( std::abs( sp.x() ) > 1 || std::abs( sp.y() ) > 1 ) {
        debugmsg( "map::shift called with a shift of more than one submap" );
        return;
    }

    const tripoint_abs_sm abs = get_abs_sub();
    std::vector<tripoint_rel_sm> loaded_grids;

    const int zmin = min_z();
    const int zmax = max_z();

    const int x_start = sp.x() >= 0 ? 0 : my_MAPSIZE - 1;
    const int x_stop = sp.x() >= 0 ? my_MAPSIZE : -1;
    const int x_step = sp.x() >= 0 ? 1 : -1;
    const int y_start = sp.y() >= 0 ? 0 : my_MAPSIZE - 1;
    const int y_stop = sp.y() >= 0 ? my_MAPSIZE : -1;
    const int y_step = sp.y() >= 0 ? 1 : -1;

    // Have to run on_unload before changing the abs_sub for the map.
    // Replica scrolling only changes the visible window.
    const bool replica = is_replica_window( *this );
    // TODO: can probably skip a bunch of iteration here.
    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            // The sp.x() and sp.y() check here establishes that we are moving
            // in the x or y direction respectively. If we are not moving in the x direction,
            // we don't want to call on_unload on grid points where gridx == x_start.
            if( !replica && ( ( sp.x() && gridx == x_start ) || ( sp.y() && gridy == y_start ) ) ) {
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    const tripoint_rel_sm grid( gridx, gridy, gridz );
                    if( !regions || !regions->loaded_elsewhere( *this, abs.xy() + grid ) ) {
                        if( regions && get_submap_at_grid( grid ) ) {
                            saven( rebase_bub( grid ) );
                        } else {
                            on_unload( grid );
                        }
                    }
                }
            }
        }
    }
    set_abs_sub( abs + sp );

    if( !regions || this == &reality_bubble() ) {
        g->shift_destination_preview( { -sp.x() * SEEX, -sp.y() * SEEY } );
    }

    shift_traps( sp );

    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *cache = get_cache_lazy( gridz );
        if( !cache ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            veh->zones_dirty = true;
        }
    }

    // Shift the map sx submaps to the right and sy submaps down.
    // sx and sy should never be bigger than +/-1.
    // absx and absy are our position in the world, for saving/loading purposes.
    clear_vehicle_level_caches();

    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        // Clear vehicle list and rebuild after shift
        // mlangsdorf 2020 - this is kind of insane, building the cache is not free, why are
        // we doing this?
        clear_vehicle_list( gridz );
        level_cache *cache = get_cache_lazy( gridz );
        if( cache ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_dec, sp );
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_ter, sp );
        }
    }

    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            if( gridx + sp.x() != x_stop && gridy + sp.y() != y_stop ) {
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    const tripoint_rel_sm grid( gridx, gridy, gridz );

                    copy_grid( grid, grid + sp );
                    submap *const cur_submap = get_submap_at_grid( grid );
                    if( cur_submap == nullptr ) {
                        debugmsg( "Tried to update vehicle list at %s but the submap is not loaded", grid.to_string() );
                        continue;
                    }
                    update_vehicle_list( cur_submap, gridz );
                }
            } else {
                loadn( { gridx, gridy }, true, regions );

                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    loaded_grids.emplace_back( gridx, gridy, gridz );
                }
            }
        }
    }

    rebuild_vehicle_level_caches();

    if( !support_cache_dirty.empty() ) {
        std::set<tripoint_bub_ms> old_cache = std::move( support_cache_dirty );
        support_cache_dirty.clear();
        for( const tripoint_bub_ms &pt : old_cache ) {
            support_cache_dirty.insert( pt + point( -sp.x() * SEEX, -sp.y() * SEEY ) );
        }
    }
    // actualize after loading all submaps to prevent errors
    // with entities at the edges
    for( tripoint_rel_sm loaded_grid : loaded_grids ) {
        actualize( loaded_grid, regions );
    }
    if( !replica && !loaded_grids.empty() ) {
        // A shift walks the bubble it now has, so the crafts it scrolled away from are
        // not seen and must keep the claims their leases still cover.
        reconcile_loaded_items( reconcile_scope::additive );
    }
}

bool map::ensure_z_in_window( const tripoint_bub_ms &destination )
{
    if( inbounds_z( destination.z() ) ) {
        return true;
    }
    if( !zlevels || !north_america::elevation_active() || cata_mp::is_session_active() ||
        !north_america::within_altitude_limits( north_america::altitude_at( *this, destination ) ) ) {
        return false;
    }
    const tripoint_abs_sm previous = abs_sub;
    if( std::abs( previous.z() - destination.z() ) > z_range() ) {
        return false;
    }
    // Keep the player in the window and leave room for a few more scroll steps.
    constexpr int prefetch = 3;
    const int origin = destination.z() > max_z() ?
                       std::min( destination.z() - OVERMAP_HEIGHT + prefetch, previous.z() + OVERMAP_DEPTH ) :
                       std::max( destination.z() + OVERMAP_DEPTH - prefetch, previous.z() - OVERMAP_HEIGHT );
    const auto previous_viewpoint = viewpoint_;
    save();
    load( previous, true, false, nullptr, origin );
    if( previous_viewpoint && inbounds( previous_viewpoint->position ) ) {
        viewpoint_ = previous_viewpoint;
    }
    return true;
}

int map::z_range() const
{
    return zlevels && north_america::elevation_active() && !cata_mp::is_session_active() ?
           OVERMAP_LAYERS - 1 : fov_3d_z_range;
}

void map::vertical_shift( const int newz )
{
    if( !zlevels ) {
        debugmsg( "Called map::vertical_shift in a non-z-level world" );
        return;
    }

    if( newz < min_z() || newz > max_z() ) {
        debugmsg( "Tried to get z-level %d outside allowed range of %d-%d",
                  newz, min_z(), max_z() );
        return;
    }

    tripoint_abs_sm trp = get_abs_sub();
    set_abs_sub( tripoint_abs_sm( trp.xy(), newz ) );

    // TODO: Remove the function when it's safe
}

// saven saves a single nonant.  worldx and worldy are used for the file
// name and specifies where in the world this nonant is.  gridx and gridy are
// the offset from the top left nonant:
// 0,0 1,0 2,0
// 0,1 1,1 2,1
// 0,2 1,2 2,2
// (worldx,worldy,worldz) denotes the absolute coordinate of the submap
// in grid[0].
void map::saven( const tripoint_bub_sm &grid )
{
    dbg( D_INFO ) << "map::saven(worldx[" << abs_sub.x() << "], worldy[" << abs_sub.y()
                  << "], worldz[" << abs_sub.z()
                  << "], gridx[" << grid.x() << "], gridy[" << grid.y() << "], gridz[" << grid.z() << "])";
    const int gridn = get_nonant( rebase_rel( grid ) );
    submap *submap_to_save = getsubmap( gridn );
    if( submap_to_save == nullptr ) {
        debugmsg( "Tried to save submap node (%d) but it's not loaded", gridn );
        return;
    }

    tripoint_rel_sm relative_origin = rebase_rel( grid );
    on_unload( relative_origin );
    const tripoint_abs_sm abs = abs_sub.xy() + relative_origin;

    if( !zlevels && grid.z() != abs_sub.z() ) {
        debugmsg( "Tried to save submap (%d,%d,%d) as (%d,%d,%d), which isn't supported in non-z-level builds",
                  abs.x(), abs.y(), abs_sub.z(), abs.x(), abs.y(), grid.z() );
    }

    dbg( D_INFO ) << "map::saven abs: " << abs
                  << "  gridn: " << gridn;
    submap_to_save->last_touched = calendar::turn;
    MAPBUFFER.add_submap( abs, submap_to_save );
}

// Legacy active-world entry points. Explicit map owners use their buffer directly.
bool generate_uniform( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    return MAPBUFFER.generate_uniform( p, ter );
}

bool generate_uniform_omt( const tripoint_abs_sm &p, const oter_id &terrain_type )
{
    return MAPBUFFER.generate_uniform_omt( p, terrain_type );
}

void map::loadn( const point_bub_sm &grid, bool update_vehicles,
                 const map_simulation_regions *regions )
{
    dbg( D_INFO ) << "map::loadn(game[" << g.get() << "], worldx[" << abs_sub.x()
                  << "], worldy[" << abs_sub.y() << "], grid " << grid << ")";

    const tripoint_abs_sm grid_abs_sub = abs_sub + rebase_rel( grid );
    const tripoint_abs_omt grid_abs_omt = project_to<coords::omt>( grid_abs_sub );
    // Get the base submap "grid" is an offset from.
    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    bool map_incomplete = false;
    const int start_z = zlevels ? min_z() : abs_sub.z();
    const int stop_z = zlevels ? max_z() : abs_sub.z();

    // A leading-edge slot can still point into the old window. Clear it
    // before storage access, including when map generation fails.
    for( int z = start_z; z <= stop_z; ++z ) {
        this->grid[get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) )] = nullptr;
    }

    map &bubble_map = reality_bubble();

    bool const main_inbounds =
        this != &bubble_map && bubble_map.inbounds( project_to<coords::ms>( grid_abs_sub ) );

    // It might be possible to just check the (0, 0) submap as we should never have
    // a case where only one submap is missing from an OMT level.
    const bool intersects_original_levels = start_z <= OVERMAP_HEIGHT && stop_z >= -OVERMAP_DEPTH;
    for( int gridx = 0; intersects_original_levels && !map_incomplete && gridx <= 1; gridx++ ) {
        for( int gridy = 0; !map_incomplete && gridy <= 1; gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                const tripoint grid_pos( gridx, gridy, gridz );
                if( !MAPBUFFER.submap_exists( grid_sm_base.xy() + grid_pos ) ) {
                    map_incomplete = true;
                    break;
                }
            }
        }
    }

    const bool replica = is_replica_window( *this );
    if( map_incomplete ) {
        smallmap tmp_map;
        swap_map swap( *tmp_map.cast_to_map() );
        tmp_map.main_cleanup_override( false );
        const tripoint_abs_omt generation_point( grid_abs_omt.xy(),
                std::clamp( grid_abs_omt.z(), -OVERMAP_DEPTH, OVERMAP_HEIGHT ) );
        tmp_map.generate( generation_point, calendar::turn, true );
        _main_requires_cleanup |= main_inbounds && tmp_map.is_main_cleanup_queued();

        for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
            const tripoint_abs_sm pos = {grid_sm_base.xy(), gridz };
            if( !MAPBUFFER.submap_exists( pos ) ) {
                dbg( D_ERROR ) << "failed to generate a submap at " << pos;
                debugmsg( "failed to generate a submap at %s", pos.to_string() );
                return;
            }
        }
    }

    for( int z = start_z; z <= stop_z; z++ ) {
        const tripoint_abs_sm pos = { grid_abs_sub.xy(), z };
        // New submap changes the content of the map and all caches must be recalculated
        set_transparency_cache_dirty( z );
        set_seen_cache_dirty( z );
        set_outside_cache_dirty( z );
        set_floor_cache_dirty( z );
        set_pathfinding_cache_dirty( z );
        if( ( z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT ) && !MAPBUFFER.submap_exists( pos ) ) {
            const tripoint_abs_omt omt( grid_abs_omt.xy(), z );
            const oter_id terrain = overmap_buffer.ter_existing( omt );
            if( z > OVERMAP_HEIGHT && terrain && !terrain->has_uniform_terrain() &&
                north_america::elevation_active() ) {
                tinymap tower;
                swap_map swap( *tower.cast_to_map() );
                tower.cast_to_map()->generate_atlas_tower_floor( omt );
            } else {
                MAPBUFFER.generate_uniform( pos, z < 0 ? ter_t_rock : ter_t_open_air );
            }
        }
        submap *const tmpsub = MAPBUFFER.lookup_submap( pos );
        const size_t index = get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) );
        if( !tmpsub ) {
            debugmsg( "Failed to load submap at %s", pos.to_string() );
            continue;
        }
        setsubmap( index, tmpsub );
        if( !tmpsub->active_items.empty() ) {
            submaps_with_active_items_dirty.emplace( pos );
        }
        const bool already_active = regions && regions->loaded_elsewhere( *this, pos );

        // Destroy bugged no-part vehicles
        auto &veh_vec = tmpsub->vehicles;
        for( auto iter = veh_vec.begin(); !already_active && iter != veh_vec.end(); ) {
            vehicle *veh = iter->get();
            if( veh->part_count() > 0 ) {
                // Always fix submap coordinates for easier Z-level-related operations
                veh->sm_pos = abs_sub.xy() + tripoint_rel_sm{ rebase_rel( grid ), z};
                iter++;
                if( main_inbounds ) {
                    _main_requires_cleanup = true;
                }
            } else {
                if( veh->tracking_on ) {
                    overmap_buffer.remove_vehicle( veh );
                }
                dirty_vehicle_list.erase( veh );
                iter = veh_vec.erase( iter );
            }
        }

        // Update vehicle data
        if( update_vehicles ) {
            level_cache &map_cache = get_cache( z );
            for( const auto &veh : tmpsub->vehicles ) {
                if( veh->part_count() > 0 ) {
                    _add_vehicle_to_list( map_cache, veh.get() );
                }
            }
        }

        if( already_active || replica ) {
            continue;
        }
        if( zlevels ) {
            add_tree_tops( { grid.x(), grid.y(), z } );
        }
        // When a submap is loaded into the reality bubble, apply
        // temperature-based phase changes
        const weather_generator &wgen = get_weather().get_cur_weather_gen();
        const tripoint_abs_sm pos_sm = { grid_abs_sub.xy(), z };
        const tripoint_abs_ms sm_abs_ms = project_to<coords::ms>( pos_sm );
        const tripoint_bub_ms sm_origin = get_bub( sm_abs_ms );
        for( int sx = 0; sx < SEEX; ++sx ) {
            for( int sy = 0; sy < SEEX; ++sy ) {
                temp_based_phase_change_at( sm_origin + point( sx, sy ), wgen );
            }
        }
    }
}

void map::handle_decayed_corpse( const item &it, const tripoint_abs_ms &pnt )
{
    if( !it.is_corpse() ) {
        debugmsg( "Tried to decay a non-corpse item %s. Aborted", it.tname() );
        return;
    }
    const mtype *dead_monster = it.get_corpse_mon();
    if( !dead_monster ) {
        debugmsg( "Corpse at abs_ms %s has no associated monster?!", pnt.to_string() );
        return;
    }

    //FIXME: Get this working using is_null(). harvest_list and harvest_id resolving is bizarre
    if( dead_monster->decay.is_empty() ) {
        return;
    }
    int decayed_weight_grams = to_gram( dead_monster->weight ); // corpse might have stuff in it!
    decayed_weight_grams += std::round( decayed_weight_grams * rng_float( -0.1, 0.1 ) );
    bool notify_player = false;
    if( calendar::once_every( 30_minutes ) ) {
        //one corpse max in 30 minutes will notify if seen, for *all* the items it left
        notify_player = true;
    }

    bool anything_left = false;
    for( const harvest_entry &entry : *dead_monster->decay ) {
        item harvest = item( itype_id( entry.drop ) );
        const float random_decay_modifier = rng_float( 0.0f, static_cast<float>( MAX_SKILL ) );
        const float min_num = entry.scale_num.first * random_decay_modifier + entry.base_num.first;
        const float max_num = entry.scale_num.second * random_decay_modifier + entry.base_num.second;
        int roll = 0;
        if( entry.mass_ratio != 0.00f ) {
            roll = static_cast<int>( std::round( entry.mass_ratio * decayed_weight_grams ) );
            roll = std::ceil( static_cast<double>( roll ) / to_gram( harvest.type->weight ) );
        } else {
            roll = std::min<int>( entry.max, std::round( rng_float( min_num, max_num ) ) );
        }
        anything_left = roll > 0;
        for( int i = 0; i < roll; i++ ) {
            if( harvest.has_temperature() ) {
                harvest.set_item_temperature( get_weather().get_area_temperature( project_to<coords::omt>
                                              ( pnt ) ) );
            }
            add_item_or_charges( get_bub( pnt ), harvest, false );
            if( anything_left && notify_player ) {
                add_msg_if_player_sees( get_bub( pnt ),
                                        _( "You notice a %1$s has rotted away, leaving a %2$s." ),
                                        it.tname(), harvest.tname() );
            }
        }
    }
}

void map::rotten_item_spawn( const item &item, const tripoint_bub_ms &pnt )
{
    if( get_creature_tracker().creature_at( pnt ) != nullptr ) {
        return;
    }
    const auto &comest = item.get_comestible();
    mongroup_id mgroup = comest->rot_spawn.rot_spawn_group;
    mtype_id monster = comest->rot_spawn.rot_spawn_monster;
    if( mgroup.is_null() && monster.is_null() ) {
        return;
    }

    if( rng( 0, 100 ) < comest->rot_spawn.rot_spawn_chance ) {
        if( !mgroup.is_null() ) {
            std::vector<MonsterGroupResult> spawn_details = MonsterGroupManager::GetResultFromGroup( mgroup );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                add_spawn( mgr, tripoint_bub_ms( pnt ) );
            }
        }
        if( !monster.is_null() ) {
            add_spawn( monster, rng( comest->rot_spawn.rot_spawn_monster_amount.first,
                                     comest->rot_spawn.rot_spawn_monster_amount.second ), tripoint_bub_ms( pnt ) );
        }
        if( get_player_view().sees( *this,  pnt ) ) {
            if( item.is_seed() ) {
                add_msg( m_warning, _( "Something has crawled out of the %s plants!" ), item.get_plant_name() );
            } else {
                add_msg( m_warning, _( "Something has crawled out of the %s!" ), item.tname() );
            }
        }
    }
}

void map::fill_funnels( const tripoint_bub_ms &p, const time_point &since )
{
    const trap &tr = tr_at( p );
    if( !tr.is_funnel() ) {
        return;
    }
    // Note: the inside/outside cache might not be correct at this time
    if( has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, p ) ) {
        return;
    }
    map_stack items = i_at( p );
    units::volume maxvolume = 0_ml;
    auto biggest_container = items.end();
    for( auto candidate = items.begin(); candidate != items.end(); ++candidate ) {
        if( candidate->is_funnel_container( maxvolume ) ) {
            biggest_container = candidate;
        }
    }
    if( biggest_container != items.end() ) {
        retroactively_fill_from_funnel( *biggest_container, tr, since, calendar::turn, get_abs( p ) );
    }
}

void map::grow_terrain_plant( const tripoint_bub_ms &p )
{
    const ter_t &terrain = ter( p ).obj();
    const terrain_growth_state *const state = get_terrain_growth( p );
    if( !terrain.terrain_growth || state == nullptr ) {
        return;
    }

    const float crop_growth_speed = ::get_option<float>( "CROP_GROWTH_SPEED" );
    const time_duration elapsed = calendar::turn - state->fertilized_at;
    const time_duration effective_elapsed = elapsed * terrain.terrain_growth->growth_multiplier *
                                            crop_growth_speed;
    if( effective_elapsed >= terrain.terrain_growth->growth_time ) {
        ter_set( p, terrain.terrain_growth->transform );
    }
}

static constexpr time_duration indoor_crop_light_interval = 10_minutes;

bool map::crop_is_sheltered( const tripoint_bub_ms &p ) const
{
    return is_crop_sheltered( *this, p );
}

void map::process_indoor_crops( const map_simulation_regions *regions )
{
    if( crop_locs.empty() || !calendar::once_every( indoor_crop_light_interval ) ) {
        return;
    }
    std::map<int, std::vector<tripoint_bub_ms>> crops_by_level;
    for( const tripoint_bub_ms &p : crop_locs ) {
        if( ( !regions || regions->owns( *this, project_to<coords::sm>( get_abs( p ) ) ) ) &&
            crop_is_sheltered( p ) ) {
            crops_by_level[p.z()].push_back( p );
        }
    }
    const auto context = get_context_reference();
    for( const auto &[z, crops] : crops_by_level ) {
        // Each level needs its complete lightmap, including powered lamps and window light.
        set_lightmap_cache_dirty( z );
        build_map_cache( z );
        for( const tripoint_bub_ms &p : crops ) {
            grow_plant( p, nullptr, true, ambient_light_at( p ) >= LIGHT_AMBIENT_DIM );
            if( !context ) {
                return;
            }
        }
    }
}

void map::grow_plant( const tripoint_bub_ms &p )
{
    grow_plant( p, &get_avatar() );
}

void map::grow_plant( const tripoint_bub_ms &p, Character *grower, bool finish_crop_interval )
{
    grow_plant( p, grower, finish_crop_interval, std::nullopt );
}

void map::grow_plant( const tripoint_bub_ms &p, Character *grower, bool finish_crop_interval,
                      std::optional<bool> indoor_light )
{
    const furn_t &original_furn = this->furn( p ).obj();
    if( !original_furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        return;
    }
    // Can't use item_stack::only_item() since there might be fertilizer
    map_stack items = i_at( p );
    map_stack::iterator seed = std::find_if( items.begin(), items.end(), is_primary_crop_seed );

    if( seed == items.end() ) {
        // No seed there anymore, we don't know what kind of plant it was.
        // TODO: Fix point types
        const tripoint_abs_ms ms_pos( get_abs( p ) );
        const tripoint_abs_sm sm_pos = project_to<coords::sm>( ms_pos );
        const oter_id ot = overmap_buffer.ter( project_to<coords::omt>( ms_pos ) );
        dbg( D_ERROR ) << "plant furniture has no seed item.  "
                       << "furniture: " << original_furn.id.str()
                       << ", submap absolute: " << sm_pos
                       << ", map square absolute: " << ms_pos
                       << ", class map map square relative: " << p
                       << ", overmap terrain: " << ot.id().str()
        << ", other items: " << enumerate_as_string( items, []( const item & it ) {
            return it.display_name();
        } );
        i_clear( p );
        // Preserve the base (usually tilled earth) instead of reverting to bare
        // ground, so old saves or corrupted tiles remain farmable rather than
        // instantly requiring new tilling and triggering a planting fetch loop.
        if( original_furn.plant ) {
            furn_set( p, original_furn.plant->base );
        } else {
            furn_set( p, furn_str_id::NULL_ID() );
        }
        return;
    }

    repair_regional_field_crop( *this, p, *seed );
    const furn_t &initial_furn = this->furn( p ).obj();
    const islot_seed &seed_data = *seed->type->seed;
    const auto &growth_stages = seed_data.get_growth_stages();
    std::optional<time_duration> light_exposure;
    const bool sheltered = indoor_light.has_value() || crop_is_sheltered( p );
    const itype *fruit = sheltered && !seed_data.fruit_id.is_null() ?
                         item::find_type( seed_data.fruit_id ) : nullptr;
    if( sheltered && !( fruit && fruit->materials.count( material_mushroom ) > 0 ) ) {
        if( !seed->has_var( "seed_effective_growth_turns" ) ) {
            const int stage = iexamine::get_plant_current_stage_idx( *this, p, growth_stages );
            const time_duration visible_growth = iexamine::get_plant_stage_threshold( seed_data, stage );
            iexamine::set_plant_effective_growth_turns( *seed, to_turns<int>( visible_growth ) );
        }
        iexamine::set_plant_last_water_check( *seed, calendar::turn );
        if( !indoor_light ) {
            return;
        }
        if( !*indoor_light ) {
            seed->erase_var( "crop_last_lit_turn" );
            return;
        }
        const int now = to_turn<int>( calendar::turn );
        const int last_lit_turn = static_cast<int>( seed->get_var( "crop_last_lit_turn", now ) );
        const time_point last_lit = time_point::from_turn( last_lit_turn );
        const time_duration elapsed = calendar::turn - last_lit;
        seed->set_var( "crop_last_lit_turn", now );
        // Only credit time between consecutive lit samples. Reloading a map or turning
        // the light on cannot make up for an interval with no confirmed light.
        if( elapsed <= 0_seconds || elapsed > indoor_crop_light_interval ) {
            return;
        }
        light_exposure = elapsed;
        iexamine::set_plant_last_water_check( *seed, last_lit );
    } else {
        seed->erase_var( "crop_last_lit_turn" );
    }

    // Cache world options once per call; they are read repeatedly below.
    const float crop_growth_speed = ::get_option<float>( "CROP_GROWTH_SPEED" );
    const float crop_water_consumption = ::get_option<float>( "CROP_WATER_CONSUMPTION" );
    const bool crop_overgrown_enabled = ::get_option<bool>( "CROP_OVERGROWN_ENABLED" );

    // Water / irrigation handling.  Irrigable furniture/plants consume water daily to grow faster.
    // We simulate day-by-day and switch furniture/growth_multiplier when the plant advances stages.
    time_duration effective_growth_time = 0_seconds;
    const int initial_max_water = iexamine::get_plant_max_water( initial_furn );
    if( seed->type->seed->climate && seed->type->seed->get_harvest_stage_idx() > 0 ) {
        effective_growth_time = update_crop_climate( *this, p, *seed, initial_furn, crop_growth_speed,
                                crop_water_consumption, finish_crop_interval );
    } else if( initial_max_water > 0 ) {
        const time_point last_check = iexamine::get_plant_last_water_check( *seed );
        if( !seed->has_var( "seed_effective_growth_turns" ) ||
            ( !light_exposure && last_check == time_point::from_turn( 0 ) ) ) {
            // Old saves / first actualization: estimate effective growth time (base growth
            // units) from current age, applying both the furniture multiplier and the world
            // crop-growth-speed option so mapgen plants catch up consistently with player-grown
            // crops.  Clamp to at least the threshold of the current stage so we never regress
            // a plant that already visually advanced.
            effective_growth_time = seed->age() * initial_furn.plant->growth_multiplier *
                                    crop_growth_speed;
            const int current_stage_idx = iexamine::get_plant_current_stage_idx( *this, p,
                                          growth_stages );
            const time_duration min_effective_for_stage =
                iexamine::get_plant_stage_threshold( *seed->type->seed, current_stage_idx );
            if( effective_growth_time < min_effective_for_stage ) {
                // Never let effective time fall below the current furniture stage,
                // even when CROP_GROWTH_SPEED < 1.0.  Future growth still respects
                // the world speed option; this just preserves already-visible progress.
                effective_growth_time = min_effective_for_stage;
            }
            iexamine::set_plant_water( *seed, 0 );
            iexamine::set_plant_last_water_check( *seed, calendar::turn );
            iexamine::set_plant_effective_growth_turns( *seed,
                    to_turns<int>( effective_growth_time ) );
        } else {
            time_duration elapsed = calendar::turn - last_check;
            if( light_exposure ) {
                // Legacy irrigation runs in whole simulated days, which can span several lit periods.
                elapsed += time_duration::from_turns( seed->get_var( "crop_pending_lit_turns", 0.0 ) );
                seed->set_var( "crop_pending_lit_turns", to_turns<int>( elapsed % 1_days ) );
                iexamine::set_plant_last_water_check( *seed, calendar::turn );
            }
            const int elapsed_days = to_days<int>( elapsed );
            int effective_growth_turns = iexamine::get_plant_effective_growth_turns( *seed );
            effective_growth_time = time_duration::from_turns( effective_growth_turns );

            if( elapsed_days > 0 ) {
                const int base_daily_consumption = iexamine::get_seed_water_consumption( *seed );
                int current_water = iexamine::get_plant_water( *seed );

                // Determine starting stage index from current furniture flag.
                int current_stage_idx = iexamine::get_plant_current_stage_idx( *this, p,
                                        growth_stages );

                // Cumulative stage thresholds are precomputed during item finalize.
                const std::vector<time_duration> &stage_thresholds =
                    seed->type->seed->get_cumulative_stage_thresholds();

                furn_id current_furn_id = furn( p );

                for( int day = 0; day < elapsed_days; ++day ) {
                    const furn_t &current_furn = current_furn_id.obj();
                    const int max_water = iexamine::get_plant_max_water( current_furn );
                    const float base_mult = current_furn.plant ?
                                            current_furn.plant->growth_multiplier : 1.0f;
                    const float consumption_mult = iexamine::get_plant_water_consumption_multiplier(
                                                       current_furn );
                    const int daily_consumption = std::max( 1,
                                                            static_cast<int>( base_daily_consumption * consumption_mult *
                                                                    crop_water_consumption ) );

                    // Rainwater collection for outdoor irrigable planters.
                    if( !sheltered ) {
                        const weather_type_id w = current_weather( this->get_abs( p ),
                                                  last_check + day * 1_days );
                        const int rain_water = iexamine::rain_water_for_weather( w );
                        if( rain_water > 0 ) {
                            current_water = std::min( max_water, current_water + rain_water );
                        }
                    }

                    // Proportional irrigation bonus: partial water gives partial bonus.
                    const float water_ratio = std::min( 1.0f,
                                                        static_cast<float>( current_water ) /
                                                        daily_consumption );
                    const float water_bonus = 1.0f +
                                              irrigation::MAX_IRRIGATION_GROWTH_BONUS * water_ratio;
                    const int consumed = std::min( current_water, daily_consumption );
                    current_water -= consumed;
                    effective_growth_time += 1_days * base_mult * crop_growth_speed *
                                             water_bonus;

                    // Advance through as many stages as today's effective growth allows.
                    while( current_stage_idx + 1 < static_cast<int>( growth_stages.size() ) &&
                           effective_growth_time >= stage_thresholds[current_stage_idx] ) {
                        const furn_t &cf = current_furn_id.obj();
                        current_stage_idx++;
                        if( cf.plant && !cf.plant->transform.is_null() ) {
                            current_furn_id = furn_id( cf.plant->transform );
                        }
                    }
                }

                iexamine::set_plant_water( *seed, current_water );
                if( !light_exposure ) {
                    iexamine::set_plant_last_water_check( *seed, last_check + elapsed_days * 1_days );
                }
                iexamine::set_plant_effective_growth_turns( *seed,
                        to_turns<int>( effective_growth_time ) );
            }
        }
    } else {
        // Non-irrigated plants accumulate effective growth time scaled by the
        // furniture multiplier and the world crop-growth-speed option.  Keep the
        // authoritative effective-growth-time variable in sync so helpers that
        // rely on it agree with the stage computed here.
        const time_point last_check = iexamine::get_plant_last_water_check( *seed );
        const time_duration elapsed = light_exposure.value_or( last_check == time_point::from_turn( 0 )
                                      ? seed->age() : calendar::turn - last_check );
        if( seed->has_var( "seed_effective_growth_turns" ) ) {
            effective_growth_time = time_duration::from_turns(
                                        iexamine::get_plant_effective_growth_turns( *seed ) );
            effective_growth_time += elapsed * initial_furn.plant->growth_multiplier *
                                     crop_growth_speed;
        } else {
            // Old saves: estimate effective growth time (base growth units) from age,
            // applying both the furniture multiplier and the world crop-growth-speed option
            // so mapgen plants catch up consistently with player-grown crops.  Clamp to the
            // current furniture stage threshold so we never regress a plant that already
            // visually advanced before this variable existed.
            effective_growth_time = seed->age() * initial_furn.plant->growth_multiplier *
                                    crop_growth_speed;
            const int current_stage_idx = iexamine::get_plant_current_stage_idx( *this, p,
                                          growth_stages );
            const time_duration min_effective_for_stage =
                iexamine::get_plant_stage_threshold( *seed->type->seed, current_stage_idx );
            if( effective_growth_time < min_effective_for_stage ) {
                // Never let effective time fall below the current furniture stage,
                // even when CROP_GROWTH_SPEED < 1.0.  Future growth still respects
                // the world speed option; this just preserves already-visible progress.
                effective_growth_time = min_effective_for_stage;
            }
        }
        iexamine::set_plant_last_water_check( *seed, calendar::turn );
        iexamine::set_plant_effective_growth_turns( *seed, to_turns<int>( effective_growth_time ) );
    }

    flag_id current_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                     ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    flag_id target_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                    ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    time_duration time_to_grow_to_this_stage = 0_seconds;

    for( const auto &pair : growth_stages ) {
        if( has_flag_furn( pair.first.str(), p ) ) {
            current_stage = pair.first;
        }
        if( effective_growth_time >= time_to_grow_to_this_stage ) {
            target_stage = pair.first;
        } // Don't break the loop for the case where time has been rewound.
        // Advance to the time of the next stage for the next iteration.
        time_to_grow_to_this_stage += pair.second;
    }

    const auto check_flag = []( const std::string & to_check ) {
        return [&to_check]( const auto & pair_flag_and_dur ) {
            return pair_flag_and_dur.first.str() == to_check;
        };
    };

    const int start_stage_idx = static_cast<int>( std::distance(
                                    growth_stages.begin(),
                                    std::find_if( growth_stages.begin(), growth_stages.end(),
                                            check_flag( current_stage.str() ) ) ) );

    const int target_stage_idx = static_cast<int>( std::distance(
                                     growth_stages.begin(),
                                     std::find_if( growth_stages.begin(), growth_stages.end(),
                                             check_flag( target_stage.str() ) ) ) );

    const int mature_stage_idx = iexamine::get_plant_mature_stage_idx( *seed->type->seed );
    const int overgrown_stage_idx = iexamine::get_plant_overgrown_stage_idx( *seed->type->seed );

    const bool overgrown_enabled = crop_overgrown_enabled &&
                                   !initial_furn.has_flag( "NO_CROP_OVERGROWTH" );
    // When overgrowth is disabled, clamp growth at the stage just before
    // overgrown (usually harvest), not at mature.  Mature is too early and
    // would prevent harvesting entirely.
    const int max_allowed_stage_idx = overgrown_enabled || overgrown_stage_idx < 0
                                      ? static_cast<int>( growth_stages.size() ) - 1
                                      : overgrown_stage_idx - 1;
    const int clamped_target_stage_idx = std::min( target_stage_idx, max_allowed_stage_idx );

    const int stages_to_advance = clamped_target_stage_idx - start_stage_idx;

    add_msg_debug( debugmode::DF_MAP,
                   "Checking growth on a %s, aged %s. Current stage: %s. Target stage: %s. Advancing %d stages.",
                   // Human readable time please. '7863287 s' from to_string_writable() is not a reasonable output.
                   //NOLINTNEXTLINE(cata-translations-in-debug-messages)
                   seed->tname(), to_string( seed->age() ), current_stage.c_str(), target_stage.c_str(),
                   stages_to_advance );

    if( stages_to_advance <= 0 ) {
        // We don't have the logic to reverse growth transforms, so leave the stage as is on a time rewind.
        return;
    }

    std::optional<character_action_guard> lifetime;
    if( grower ) {
        lifetime.emplace( *grower );
    }
    const auto context = get_context_reference();
    const int64_t original_seed = seed->uid().get_value();
    const itype_id original_type = seed->typeId();
    const auto current_original_seed = [&]() -> item * {
        if( ( lifetime && !*lifetime ) || !context )
        {
            return nullptr;
        }
        item *current = iexamine::get_seed_at( *this, p );
        return current && current->uid().get_value() == original_seed &&
        current->typeId() == original_type ? current : nullptr;
    };

    for( int i = 0; i < stages_to_advance; i++ ) {
        const int old_stage_idx = start_stage_idx + i;
        const int new_stage_idx = start_stage_idx + i + 1;
        if( new_stage_idx > max_allowed_stage_idx ) {
            break;
        }

        // EOCs from the previous iteration may have modified the tile; refresh the seed.
        item *current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }

        // Refresh the item stack each iteration in case EOCs changed it.
        items = i_at( p );

        // Remove fertilizer if any
        map_stack::iterator fertilizer = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.has_flag( flag_FERTILIZER );
        } );
        if( fertilizer != items.end() ) {
            items.erase( fertilizer );
        }
        // spawn appropriate amount of rot_spawn, equivalent to number of times we iterate this loop
        rotten_item_spawn( *current_seed, tripoint_bub_ms( p ) );
        current_seed = current_original_seed();
        if( !current_seed || !furn( p )->plant ) {
            break;
        }
        // Get an updated reference to the furniture each time we go through this loop, to make sure we transform each step in turn
        const furn_t &current_furn = this->furn( p ).obj();
        furn_set( p, furn_str_id( current_furn.plant->transform ) );

        // EOCs may move or remove the seed; refresh it after the furniture transform.
        current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }

        const std::string old_stage = growth_stages[old_stage_idx].first.str();
        const std::string new_stage = growth_stages[new_stage_idx].first.str();

        const furn_id advanced_furniture = furn( p );
        if( grower ) {
            iexamine::run_plant_lifecycle_event(
                "grow", *grower, *this, p, *current_seed, old_stage, new_stage );
        }
        current_seed = current_original_seed();
        if( !current_seed || furn( p ) != advanced_furniture ) {
            break;
        }

        if( grower && mature_stage_idx >= 0 && old_stage_idx < mature_stage_idx &&
            new_stage_idx >= mature_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "mature", *grower, *this, p, *current_seed, old_stage, new_stage );
            current_seed = current_original_seed();
            if( !current_seed || furn( p ) != advanced_furniture ) {
                break;
            }
        }

        if( grower && overgrown_stage_idx >= 0 && old_stage_idx < overgrown_stage_idx &&
            new_stage_idx >= overgrown_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "overgrow", *grower, *this, p, *current_seed, old_stage, new_stage );
        }
    }
}

void map::restock_fruits( const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    const ter_t &ter = this->ter( p ).obj();
    if( !ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
        return; // Already harvestable. Do nothing.
    }
    if( ter.fruit_climate && has_local_fruit_climate( get_abs( p ) ) ) {
        const auto ripe = local_fruit_ripe_day( *ter.fruit_climate, get_abs( p ) );
        if( ripe && local_fruit_is_ripe( *ter.fruit_climate, get_abs( p ), calendar::turn ) ) {
            const time_duration year = calendar::year_length();
            const double days = regional_climate::model_year_days;
            const time_duration opening = year * ( *ripe / days );
            const time_duration since_opening = ( time_past_new_year( calendar::turn ) - opening +
                                                  2 * year ) % year;
            if( time_since_last_actualize > since_opening ) {
                ter_set( p, ter.transforms_into );
            }
        }
        return;
    }
    // Make it harvestable again if the last actualization was during a different season or year.
    const time_point last_touched = calendar::turn - time_since_last_actualize;
    if( season_of_year( calendar::turn ) != season_of_year( last_touched ) ||
        time_since_last_actualize >= calendar::season_length() ) {
        ter_set( p, ter.transforms_into );
    }
}

void map::produce_sap( const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    if( time_since_last_actualize <= 0_turns ) {
        return;
    }

    if( !( ter( p ) == ter_t_tree_maple_tapped ) ) {
        return;
    }

    // Amount of maple sap liters produced per season per tap
    static const int maple_sap_per_season = 56;

    // How many turns to produce 1 charge (250 ml) of sap?
    const time_duration producing_length = 0.75 * calendar::season_length();

    const time_duration turns_to_produce = producing_length / ( maple_sap_per_season * 4 );

    // How long of this time_since_last_actualize have we been in the producing period (late winter, early spring)?
    time_duration time_producing = 0_turns;

    if( time_since_last_actualize >= calendar::year_length() ) {
        time_producing = producing_length;
    } else {
        // We are only producing sap on the intersection with the sap producing season.
        const time_duration early_spring_end = 0.5f * calendar::season_length();
        const time_duration late_winter_start = 3.75f * calendar::season_length();

        const time_point last_actualize = calendar::turn - time_since_last_actualize;
        const time_duration last_actualize_tof = time_past_new_year( last_actualize );
        bool last_producing = last_actualize_tof >= late_winter_start ||
                              last_actualize_tof < early_spring_end;
        const time_duration current_tof = time_past_new_year( calendar::turn );
        bool current_producing = current_tof >= late_winter_start ||
                                 current_tof < early_spring_end;

        const time_duration non_producing_length = 3.25 * calendar::season_length();

        if( last_producing && current_producing ) {
            if( time_since_last_actualize < non_producing_length ) {
                time_producing = time_since_last_actualize;
            } else {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( !last_producing && !current_producing ) {
            if( time_since_last_actualize > non_producing_length ) {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( last_producing && !current_producing ) {
            // We hit the end of early spring
            if( last_actualize_tof < early_spring_end ) {
                time_producing = early_spring_end - last_actualize_tof;
            } else {
                time_producing = calendar::year_length() - last_actualize_tof + early_spring_end;
            }
        } else if( !last_producing && current_producing ) {
            // We hit the start of late winter
            if( current_tof >= late_winter_start ) {
                time_producing = current_tof - late_winter_start;
            } else {
                time_producing = 0.25f * calendar::season_length() + current_tof;
            }
        }
    }

    int new_charges = roll_remainder( time_producing / turns_to_produce );
    // Not enough time to produce 1 charge of sap
    if( new_charges <= 0 ) {
        return;
    }

    item sap( itype_maple_sap, calendar::turn );

    sap.set_item_temperature( get_weather().get_temperature( p ) );
    sap.charges = new_charges;

    // Is there a proper container?
    map_stack items = i_at( p );
    for( item &it : items ) {
        if( it.will_spill() || it.is_watertight_container() ) {
            const int capacity = it.get_remaining_capacity_for_liquid( sap, true );
            if( capacity > 0 ) {
                sap.charges = std::min( sap.charges, capacity );

                // The environment might have poisoned the sap with animals passing by, insects, leaves or contaminants in the ground
                sap.poison = one_in( 10 ) ? 1 : 0;

                it.put_in( sap, pocket_type::CONTAINER );
            }
            // Only fill up the first container.
            break;
        }
    }
}

void map::cut_down_tree( tripoint_bub_ms p, point_rel_ms dir )
{
    if( !zlevels ) {
        debugmsg( "Call to cut_down_tree from a map that doesn't support zlevels." );
        return;
    }

    if( !ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        debugmsg( "Call to cut_down_tree on a tile that doesn't contain a tree." );
        return;
    }

    if( ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_STUMP ) ) {
        bash( p, 999, false, false, true );
        // Bashable fields are handled before terrain and prevent the terrain
        // from being bashed.  Retry if the tree survived the first bash.
        if( ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
            bash( p, 999, false, false, true );
        }
        return;
    }

    tripoint_bub_ms to = p + 3 * dir + point( rng( -1, 1 ), rng( -1, 1 ) );

    // TODO: make line_to type aware.
    std::vector<tripoint_bub_ms> tree = line_to( p, to, rng( 1, 8 ) );
    bool shattered_tree = false;
    const int bash_strength = 79; // arbitrary bash strength, not enough to ever destroy concrete wall
    const int bash_attempts = 1;
    for( tripoint_bub_ms &elem : tree ) {
        const ter_id original_terrain_at = ter( elem.xy() );
        bool did_bash_this_loop = false;
        if( !shattered_tree ) {
            // if this terrain is open, it's fine if we don't bash it.
            const bool open_ground = has_flag( ter_furn_flag::TFLAG_FLAT, elem );
            did_bash_this_loop = true;
            batter( elem, bash_strength, bash_attempts );
            const bool smashed_thru = ter( elem.xy() ) != original_terrain_at;
            if( ( open_ground || smashed_thru ) && passable( elem.xy() ) ) {
                ter_set( elem, ter_t_trunk ); // effectively continues, no further execution this loop.
                continue;                     // but just to be sure :)
            } else {
                shattered_tree = true;
            }
        }
        // completely new if block, instead of if-else. In case we set shattered_tree in this same pass through the for-loop.
        if( shattered_tree ) {
            // Then we do some shuffling to "simulate" the trunk being destroyed.
            // We bash the terrain normally once, and we pretend the trunk itself was bashed by spawning its bash results.
            // But we never set the trunk terrain, because a lower part of the trunk was destroyed.
            if( !did_bash_this_loop ) {
                batter( elem, bash_strength, bash_attempts );
            }
            // safety: trunk might not have bash data! It does right now, but maybe we remove that in the future(??)
            if( ter_t_trunk->bash ) {
                spawn_items( elem, item_group::items_from( ter_t_trunk->bash->drop_group, calendar::turn ) );
            }
        }
    }
    ter_set( p, ter_t_stump );
}

void map::rad_scorch( const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    const int rads = get_radiation( p );
    if( rads == 0 ) {
        return;
    }

    // TODO: More interesting rad scorch chance - base on season length?
    if( !x_in_y( 1.0 * rads * rads * time_since_last_actualize, 91_days ) ) {
        return;
    }

    // First destroy the farmable plants (those are furniture)
    // TODO: Rad-resistant mutant plants (that produce radioactive fruit)
    const furn_t &fid = furn( p ).obj();
    if( fid.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        i_clear( p );
        furn_set( p, furn_str_id::NULL_ID() );
    }

    const ter_id &tid = ter( p );
    // TODO: De-hardcode this
    static const std::map<ter_id, ter_str_id> dies_into {{
            {ter_t_grass, ter_t_dirt},
            {ter_t_tree_young, ter_t_dirt},
            {ter_t_tree_pine, ter_t_tree_deadpine},
            {ter_t_tree_birch, ter_t_tree_birch_harvested},
            {ter_t_tree_willow, ter_t_tree_willow_harvested},
            {ter_t_tree_hickory, ter_t_tree_hickory_dead},
            {ter_t_tree_hickory_harvested, ter_t_tree_hickory_dead},
        }};

    const auto iter = dies_into.find( north_america::canonical_soil( tid ) );
    if( iter != dies_into.end() ) {
        ter_set( p, north_america::preserve_soil( tid, iter->second.id() ) );
        return;
    }

    const ter_t &tr = tid.obj();
    if( tr.has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
        ter_set( p, ter_t_dirt );
    } else if( tr.has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        ter_set( p, ter_t_tree_dead );
    }
}

void map::decay_cosmetic_fields( const tripoint_bub_ms &p,
                                 const time_duration &time_since_last_actualize )
{
    for( auto &pr : field_at( p ) ) {
        field_entry &fd = pr.second;
        const time_duration hl = fd.get_field_type().obj().half_life;
        if( !fd.get_field_type()->accelerated_decay || hl <= 0_turns ) {
            continue;
        }

        const time_duration added_age = 2 * time_since_last_actualize / rng( 2, 4 );
        fd.mod_field_age( added_age );
        const int intensity_drop = fd.get_field_age() / hl;
        if( intensity_drop > 0 ) {
            fd.set_field_intensity( fd.get_field_intensity() - intensity_drop );
            fd.mod_field_age( -hl * intensity_drop );
        }
    }
}

void map::index_submap_location( const submap &sm, const point_sm_ms &local,
                                 const tripoint_bub_ms &p )
{
    const ter_t &ter = sm.get_ter( local ).obj();
    const furn_t &furn = sm.get_furn( local ).obj();
    if( !furn.emissions.empty() ) {
        field_furn_locs.push_back( p );
    }
    if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        crop_locs.insert( p );
    }
    if( !ter.emissions.empty() ) {
        field_ter_locs.push_back( p );
    }
    const trap_id tr = ter.trap == tr_null ? sm.get_trap( local ) : ter.trap;
    if( tr != tr_null ) {
        traplocs[tr.to_i()].push_back( p );
    }
}

void map::actualize( const tripoint_rel_sm &grid, const map_simulation_regions *regions )
{
    submap *const tmpsub = get_submap_at_grid( grid );
    if( tmpsub == nullptr ) {
        debugmsg( "Actualize called on null submap (%d,%d,%d)", grid.x(), grid.y(), grid.z() );
        return;
    }
    const bool already_active = regions && regions->loaded_elsewhere( *this, abs_sub.xy() + grid );
    const tripoint_bub_ms origin = rebase_bub( project_to<coords::ms>( grid ) );
    if( already_active || is_replica_window( *this ) ) {
        // Only the authoritative simulation owner catches up a submap.
        for( int x = 0; x < SEEX; ++x ) {
            for( int y = 0; y < SEEY; ++y ) {
                const point_sm_ms local( x, y );
                index_submap_location( *tmpsub, local, origin + local.raw() );
            }
        }
        return;
    }

    for( const std::unique_ptr<vehicle> &veh : tmpsub->vehicles ) {
        // spill out items too large, MIGRATION pockets etc from vehicle parts
        for( const vpart_reference &vp : veh->get_all_parts() ) {
            const item &base_const = vp.part().get_base();
            const_cast<item &>( base_const ).overflow( *this, vp.pos_bub( *this ) );
        }
        veh->refresh( );
    }

    const time_duration time_since_last_actualize = calendar::turn - tmpsub->last_touched;
    const bool do_funnels = grid.z() >= 0;

    // check spoiled stuff, and fill up funnels while we're at it
    process_items_in_vehicles( *tmpsub );
    process_items_in_submap( *tmpsub, grid );
    explosion_handler::process_explosions();
    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            const point_sm_ms local( x, y );
            const tripoint_bub_ms pnt = origin + local.raw();
            smoking_rack::reconcile( *this, pnt );
            index_submap_location( *tmpsub, local, pnt );
            const furn_t &furn = *this->furn( pnt );

            if( do_funnels ) {
                fill_funnels( pnt, tmpsub->last_touched );
            }

            if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                if( crop_is_sheltered( pnt ) ) {
                    grow_plant( pnt, &get_avatar(), false, false );
                } else {
                    grow_plant( pnt );
                }
            }
            grow_terrain_plant( pnt );

            restock_fruits( pnt, time_since_last_actualize );

            produce_sap( pnt, time_since_last_actualize );

            rad_scorch( pnt, time_since_last_actualize );

            decay_cosmetic_fields( pnt, time_since_last_actualize );
        }
    }

    // the last time we touched the submap, is right now.
    tmpsub->last_touched = calendar::turn;
}

void map::add_tree_tops( const tripoint_rel_sm &grid )
{
    if( !zlevels ) {
        // Can't add things on the level above when the map doesn't contain that level.
        return;
    }

    const bool check_tree_tops = grid.z() > min_z();
    if( !check_tree_tops && z_origin() != 0 ) {
        // The bottom of a shifted window is not the bottom of the world.
        return;
    }

    submap *const sub_here = get_submap_at_grid( grid );
    if( sub_here == nullptr ) {
        debugmsg( "Tried to add tree tops on null submap on %d,%d,%d",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    submap *const sub_below = check_tree_tops ? get_submap_at_grid( grid + tripoint_rel_sm::below ) :
                              nullptr;

    if( check_tree_tops && sub_below == nullptr ) {
        debugmsg( "Tried to add tree tops to sm at %d,%d,%d, but sm below doesn't exist",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            const ter_id &ter_here = sub_here->get_ter( { x, y } );

            if( !ter_here.id()->has_flag( "EMPTY_SPACE" ) ) {
                continue;
            }

            if( !check_tree_tops ) {
                // Make sure we don't have empty space at lowest z-level
                sub_here->set_ter( { x, y }, ter_t_rock_floor );
                continue;
            }

            const ter_t &ter_below = sub_below->get_ter( { x, y } ).obj();
            if( ter_below.has_flag( "TREE" ) && ter_below.roof ) {
                sub_here->set_ter( { x, y }, ter_below.roof.id() );
            } else
                // This code is needed to handle bashing during mapgen, because the Z level below
                // hasn't yet been generated when the bashing occurs.
                if( ter_here.id() == ter_t_open_air ) {
                    if( ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
                        sub_here->set_ter( {x, y}, ter_below.roof );
                    }
                }
        }
    }
}

void map::on_unload( const tripoint_rel_sm &loc )
{
    // Look up the existing map data summary entry, if it's already dynamic we don't
    // need to check all the submaps, just update it.
    tripoint_abs_sm submap_abs_origin = get_abs_sub().xy() + loc;
    tripoint_abs_omt omt_abs_origin;
    point_omt_sm offset_within_omt;
    std::tie( omt_abs_origin, offset_within_omt ) = project_remain<coords::omt>( submap_abs_origin );
    // uuuugh this should be const?
    std::shared_ptr<map_data_summary> const_summary = overmap_buffer.get_omt_summary( omt_abs_origin );
    if( !const_summary ) {
        return;
    }
    bool adjusted = !const_summary->placeholder;


    if( !adjusted ) {
        const tripoint_rel_sm sm_origin = project_to<coords::sm>( omt_abs_origin ) -
                                          get_abs_sub().xy();
        std::vector<point_rel_sm> offsets;
        offsets.reserve( 4 );
        offsets.push_back( point_rel_sm::zero );
        offsets.push_back( point_rel_sm::south );
        offsets.push_back( point_rel_sm::east );
        offsets.push_back( point_rel_sm::south_east );
        for( const point_rel_sm &offset : offsets ) {
            tripoint_rel_sm submap_offset = sm_origin + offset;
            // Is there a better option than this manual check?
            if( submap_offset.x() < 0 || submap_offset.x() >= my_MAPSIZE ||
                submap_offset.y() < 0 || submap_offset.y() >= my_MAPSIZE ||
                submap_offset.z() < min_z() || submap_offset.z() > max_z() ) {
                continue;
            }
            // Handle null submap ptr, it can definitely happen and we just ignore it.
            if( submap *sm = get_submap_at_grid( submap_offset ); sm && sm->player_adjusted_map ) {
                adjusted = true;
                break;
            }

        }
    }
    // Update just the quadrant of the map_data_summary matching the current submap.
    if( adjusted ) {
        // Just the passable data for now, in future might want to copy the whole thing.
        // TODO: The interface here should be "retrieve writable summary" that handles returning a
        // new summary if the existing one is a placeholder.
        std::shared_ptr<map_data_summary> new_summary = std::make_shared<map_data_summary>
                ( const_summary->passable );
        tripoint_bub_ms submap_origin = get_bub( project_to<coords::ms>( submap_abs_origin ) );
        point summary_origin = offset_within_omt.raw();
        for( point cursor; cursor.y < 12; cursor.y++ ) {
            int y_component = summary_origin.y * 12 + cursor.y;
            for( cursor.x = 0; cursor.x < 12; cursor.x++ ) {
                int x_component = summary_origin.x * 12 + cursor.x;
                bool passable_value = passable( submap_origin + cursor );
                new_summary->passable.set( ( y_component * 24 ) + x_component, passable_value );
            }
        }
        // TODO: minimize copying?
        overmap_buffer.set_passable( omt_abs_origin, new_summary->passable );
    }
}

void map::copy_grid( const tripoint_rel_sm &to, const tripoint_rel_sm &from )
{
    submap *smap = get_submap_at_grid( from );
    if( smap == nullptr ) {
        debugmsg( "Tried to copy grid from (%d,%d,%d) but the submap is not loaded", from.x(), from.y(),
                  from.z() );
        return;
    }
    setsubmap( get_nonant( to ), smap );
    for( auto &it : smap->vehicles ) {
        it->sm_pos = abs_sub.xy() + to;
    }
}

void map::spawn_monsters_submap_group( const tripoint_rel_sm &gp, mongroup &group,
                                       bool ignore_sight )
{
    if( group.nemesis_orphaned() ) {
        group.clear();
        return;
    }
    Character &player_character = get_player_character();
    const int s_range = std::min( HALF_MAPSIZE_X,
                                  player_character.sight_range( g->light_level( player_character.posz() ) ) );
    int pop = group.population;
    std::vector<tripoint_bub_ms> locations;
    if( !ignore_sight ) {
        // If the submap is one of the outermost submaps, assume that monsters are
        // invisible there.
        if( gp.x() == 0 || gp.y() == 0 || gp.x() + 1 == MAPSIZE || gp.y() + 1 == MAPSIZE ) {
            ignore_sight = true;
        }
    }

    if( gp.z() != player_character.posz() ) {
        // Note: this is only OK because 3D vision isn't a thing yet. 3D vision is a thing! Is this still OK?
        ignore_sight = true;
    }

    const auto allow_on_terrain = [&]( const tripoint_bub_ms & p ) {
        // TODO: flying creatures should be allowed to spawn without a floor,
        // but the new creature is created *after* determining the terrain, so
        // we can't check for it here.
        return passable( p ) && has_floor_or_water( p );
    };

    // If the submap is uniform, we can skip many checks
    const submap *current_submap = get_submap_at_grid( gp );
    if( current_submap == nullptr ) {
        debugmsg( "Tried spawn monster group at (%d,%d,%d) but the submap is not loaded", gp.x(), gp.y(),
                  gp.z() );
        return;
    }
    bool ignore_terrain_checks = false;
    bool ignore_inside_checks = gp.z() < 0;
    if( current_submap->is_uniform() ) {
        const tripoint_bub_ms upper_left{ SEEX * gp.x(), SEEY * gp.y(), gp.z()};
        if( !allow_on_terrain( upper_left ) ||
            ( !ignore_inside_checks && has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, upper_left ) ) ) {
            const tripoint_abs_ms glp = get_abs( tripoint_bub_ms( gp.x() * SEEX, gp.y() * SEEY, gp.z() ) );
            dbg( D_WARNING ) << "Empty locations for group " << group.type.str() <<
                             " at uniform submap " << gp.x() << "," << gp.y() << "," << gp.z() <<
                             " global " << glp.x() << "," << glp.y() << "," << glp.z();
            return;
        }

        ignore_terrain_checks = true;
        ignore_inside_checks = true;
    }

    creature_tracker &creatures = get_creature_tracker();
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            point_bub_ms f( x + SEEX * gp.x(), y + SEEY * gp.y() );
            tripoint_bub_ms fp{ f, gp.z()};
            if( creatures.creature_at( fp ) != nullptr ) {
                continue; // there is already some creature
            }

            if( !ignore_terrain_checks && !allow_on_terrain( fp ) ) {
                continue; // solid area, impassable
            }

            if( !ignore_sight && sees( player_character.pos_bub(), fp, s_range ) ) {
                continue; // monster must spawn outside the viewing range of the player
            }

            if( !ignore_inside_checks && has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, fp ) ) {
                continue; // monster must spawn outside.
            }

            locations.push_back( fp );
        }
    }

    if( locations.empty() ) {
        // TODO: what now? there is no possible place to spawn monsters, most
        // likely because the player can see all the places.
        const tripoint_abs_ms glp = get_abs( tripoint_bub_ms( gp.x() * SEEX, gp.y() * SEEY, gp.z() ) );
        dbg( D_WARNING ) << "Empty locations for group " << group.type.str() <<
                         " at " << gp.x() << "," << gp.y() << "," << gp.z() <<
                         " global " << glp.x() << "," << glp.y() << "," << glp.z();
        // Just kill the group. It's not like we're removing existing monsters
        // Unless it's a horde - then don't kill it and let it spawn behind a tree or smoke cloud
        if( !group.horde ) {
            group.clear();
        }

        return;
    }

    if( pop ) {
        // Populate the group from its population variable.
        const tripoint_bub_ms origin = rebase_bub( coords::project_to<coords::ms>( gp ) );
        const point_abs_ms spawn_area = get_abs( origin ).xy();
        for( int m = 0; m < pop; m++ ) {
            std::vector<MonsterGroupResult> spawn_details =
                MonsterGroupManager::GetResultFromGroup( group.type, &pop );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( !mgr.id ) {
                    continue;
                }
                monster tmp( north_america::regional_monster( mgr.id, spawn_area ) );

                // If a monster came from a horde population, configure them to always be willing to rejoin a horde.
                if( group.horde ) {
                    tmp.set_horde_attraction( MHA_ALWAYS );
                }
                for( int i = 0; i < mgr.pack_size; i++ ) {
                    group.monsters.push_back( tmp );
                }
            }
        }
    }

    // Find horde's target submap
    for( monster &tmp : group.monsters ) {
        if( tmp.is_nemesis() && group.nemesis_mission_id >= 0 ) {
            tmp.mission_ids.insert( group.nemesis_mission_id );
        }
        for( int tries = 0; tries < 10 && !locations.empty(); tries++ ) {
            const tripoint_bub_ms local_pos = random_entry_removed( locations );
            const tripoint_abs_ms abs_pos = get_abs( local_pos );
            if( !tmp.can_move_to( local_pos ) ) {
                continue; // target can not contain the monster
            }
            if( group.horde ) {
                // Give monster a random point near horde's expected destination
                const tripoint_sm_ms pos_in_sm( rng( 0, SEEX ), rng( 0, SEEY ), local_pos.z() );
                const tripoint_abs_ms rand_dest = project_combine( group.target, pos_in_sm );

                // The monster will wander to the rand_dest for several turns which is determined by the distance and interest
                const int turns = rl_dist( abs_pos, rand_dest ) + group.interest;
                tmp.wander_to( rand_dest, turns );
                add_msg_debug( debugmode::DF_MAP, "%s targeting %s", tmp.disp_name(),
                               tmp.wander_pos.to_string_writable() );
            }

            monster *const placed = g->place_critter_at( make_shared_fast<monster>( tmp ),
                                    local_pos );
            if( placed ) {
                placed->on_load();
                try_attach_paired_key_to_monster( *placed );
            }
            break;
        }
    }
    // indicates the group is empty, and can be removed later
    group.clear();
}

void map::spawn_monsters_submap( const tripoint_rel_sm &gp, bool ignore_sight, bool spawn_nonlocal )
{
    const tripoint_abs_sm submap_pos( gp + abs_sub.xy() );
    // Load unloaded monsters
    overmap_buffer.spawn_monster( submap_pos, spawn_nonlocal );
    // Only spawn new monsters after existing monsters are loaded.
    std::vector<mongroup *> groups = overmap_buffer.groups_at( submap_pos );
    for( mongroup *&mgp : groups ) {
        spawn_monsters_submap_group( gp, *mgp, ignore_sight );
    }

    submap *const current_submap = get_submap_at_grid( gp );
    if( current_submap == nullptr ) {
        debugmsg( "Tried spawn monsters at (%d,%d,%d) but the submap is not loaded", gp.x(), gp.y(),
                  gp.z() );
        return;
    }
    const tripoint_bub_ms gp_ms = rebase_bub( coords::project_to<coords::ms>( gp ) );

    // The list of spawns on the submap might be updated while we are iterating it.
    // For example, `monster::on_load` -> `monster::try_reproduce` calls `map::add_spawn`.
    // Therefore, this intentionally uses old-school indexed for-loop with re-check against `.size()` each step.
    // NOLINTNEXTLINE(modernize-loop-convert)
    for( size_t sp_i = 0; sp_i < current_submap->spawns.size(); ++sp_i ) {
        const spawn_point i = current_submap->spawns[sp_i]; // intentional copy
        const tripoint_bub_ms center = gp_ms + rebase_rel( i.pos );
        const tripoint_range<tripoint_bub_ms> points = points_in_radius( center, 3 );

        for( int j = 0; j < i.count; j++ ) {
            monster tmp( i.mission_id > 0 ? i.type :
                         north_america::regional_monster( i.type, get_abs( center ).xy() ) );

            if( tmp.type->in_species( species_FERAL ) ) {
                if( one_in( 100 ) ) {
                    // Same chances and duration of flu vs. cold as for the player.
                    if( one_in( 6 ) ) {
                        tmp.add_effect( effect_fake_flu, rng( 3_days, 10_days ) );
                    } else {
                        tmp.add_effect( effect_fake_common_cold, rng( 1_days, 14_days ) );
                    }
                }
            }

            if( i.mission_id > 0 ) {
                mission *found_mission = mission::find( i.mission_id );
                if( found_mission != nullptr ) {
                    tmp.mission_ids = { i.mission_id };
                    if( found_mission->get_type().goal == MGOAL_KILL_MONSTERS ) {
                        found_mission->register_kill_needed();
                    }
                }
            }
            if( i.name.has_value() ) {
                tmp.unique_name = i.name.value();
            }
            if( i.friendly ) {
                tmp.make_pet();
            }
            if( !i.data.ammo.empty() ) {
                for( std::pair<itype_id, jmapgen_int> ap : i.data.ammo ) {
                    tmp.ammo.emplace( ap.first, ap.second.get() );
                }
            } else {
                tmp.ammo = tmp.type->starting_ammo;
            }

            // This can fail, but there isn't much we can do about it if it does. We could output some
            // kind of info message, but, again, it's unlikely to result in anything that can be acted on.
            monster *const placed =
                g->place_critter_at_or_within( make_shared_fast<monster>( tmp ), this, center, points );
            // Ambient mapgen spawns need evolution and weather catch-up before their first turn.
            // Mission targets keep their original type so MGOAL_KILL_MONSTERS can still find them.
            if( placed != nullptr ) {
                if( i.mission_id <= 0 ) {
                    placed->try_upgrade( false );
                }
                placed->initialize_weather_exposure();
                try_attach_paired_key_to_monster( *placed );
            }
        }
    }
    current_submap->spawns.clear();
}

void map::spawn_monsters( bool ignore_sight, bool spawn_nonlocal,
                          const map_simulation_regions *regions )
{
    const int zmin = zlevels ? min_z() : abs_sub.z();
    const int zmax = zlevels ? max_z() : abs_sub.z();
    tripoint_rel_sm gp;
    int &gx = gp.x();
    int &gy = gp.y();
    int &gz = gp.z();
    for( gz = zmin; gz <= zmax; gz++ ) {
        for( gx = 0; gx < my_MAPSIZE; gx++ ) {
            for( gy = 0; gy < my_MAPSIZE; gy++ ) {
                if( !regions || regions->owns( *this, abs_sub.xy() + gp ) ) {
                    spawn_monsters_submap( gp, ignore_sight, spawn_nonlocal );
                }
            }
        }
    }
}

void map::clear_spawns()
{
    for( submap *&smap : grid ) {
        smap->spawns.clear();
    }
}

void map::clear_traps()
{
    for( submap *&smap : grid ) {
        for( int x = 0; x < SEEX; x++ ) {
            for( int y = 0; y < SEEY; y++ ) {
                const point_sm_ms p( x, y );
                smap->set_trap( p, tr_null );
            }
        }
    }

    // Forget about all trap locations.
    for( auto &i : traplocs ) {
        i.clear();
    }
}

const std::vector<tripoint_bub_ms> &map::get_furn_field_locations() const
{
    return field_furn_locs;
}

const std::vector<tripoint_bub_ms> &map::get_ter_field_locations() const
{
    return field_ter_locs;
}

const std::vector<tripoint_bub_ms> &map::trap_locations( const trap_id &type ) const
{
    return traplocs[type.to_i()];
}

bool map::inbounds( const tripoint_abs_ms &p ) const
{
    return inbounds( get_bub( p ) );
}

bool map::inbounds( const tripoint_bub_ms &p ) const
{
    return p.x() >= 0 && p.x() < my_MAPSIZE * SEEX &&
           p.y() >= 0 && p.y() < my_MAPSIZE * SEEY &&
           p.z() >= min_z() && p.z() <= max_z();
    // && ( zlevels || p.z == get_abs_sub().z() );
    // Cannot actually let inbounds check the bounds for maps not supporting Z levels, as
    // tests explicitly expect other Z level coordinates to return t_null when read
    // and write terrain to the Z level of the map rather than fail or do nothing.
}

bool map::inbounds( const tripoint_abs_omt &p ) const
{
    const tripoint_abs_omt map_origin = project_to<coords::omt>( abs_sub );
    return  p.z() >= min_z() && p.z() <= max_z() &&
            ( zlevels || p.z() == get_abs_sub().z() ) &&
            p.x() >= map_origin.x() &&
            p.y() >= map_origin.y() &&
            p.x() <= map_origin.x() + my_HALF_MAPSIZE &&
            p.y() <= map_origin.y() + my_HALF_MAPSIZE;
}

bool map::has_loaded_submap( const tripoint_bub_ms &p ) const
{
    return inbounds( p ) && ( zlevels || p.z() == abs_sub.z() ) && unsafe_get_submap_at( p );
}

bool map::has_loaded_submap( const tripoint_abs_sm &p ) const
{
    const tripoint_rel_sm local = p - abs_sub.xy();
    return local.x() >= 0 && local.x() < my_MAPSIZE &&
           local.y() >= 0 && local.y() < my_MAPSIZE && inbounds_z( local.z() ) &&
           ( zlevels || local.z() == abs_sub.z() ) && get_submap_at_grid( local );
}

tripoint_range<tripoint_omt_ms> tinymap::points_on_zlevel() const
{

    const tripoint_range <tripoint_bub_ms> temp = map::points_on_zlevel();
    return tripoint_range <tripoint_omt_ms>( rebase_omt( temp.min() ), rebase_omt( temp.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_on_zlevel( int z ) const
{
    const tripoint_range<tripoint_bub_ms> temp = map::points_on_zlevel( z );
    return tripoint_range <tripoint_omt_ms>( rebase_omt( temp.min() ), rebase_omt( temp.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_in_rectangle(
    const tripoint_omt_ms &from, const tripoint_omt_ms &to ) const
{
    const tripoint_range<tripoint_bub_ms> preliminary_result = map::points_in_rectangle( rebase_bub(
                from ),
            rebase_bub( to ) );
    return tripoint_range<tripoint_omt_ms>( rebase_omt( preliminary_result.min() ),
                                            rebase_omt( preliminary_result.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_in_radius(
    const tripoint_omt_ms &center, size_t radius, size_t radiusz ) const
{
    const tripoint_range<tripoint_bub_ms> preliminary_result = map::points_in_radius( rebase_bub(
                center ), radius,
            radiusz );
    return tripoint_range<tripoint_omt_ms>( rebase_omt( preliminary_result.min() ),
                                            rebase_omt( preliminary_result.max() ) );
}

maptile tinymap::maptile_at( const tripoint_omt_ms &p )
{
    return map::maptile_at( rebase_bub( p ) );
}


// set up a map just long enough scribble on it
// this tinymap should never, ever get saved
fake_map::fake_map( const ter_id &ter_type )
{
    const tripoint_abs_sm tripoint_below_zero( 0, 0, fake_map_z );

    set_abs_sub( tripoint_below_zero );
    for( int gridx = 0; gridx < get_my_MAPSIZE(); gridx++ ) {
        for( int gridy = 0; gridy < get_my_MAPSIZE(); gridy++ ) {
            std::unique_ptr<submap> sm = std::make_unique<submap>();

            sm->set_all_ter( ter_type );
            sm->set_all_furn( furn_str_id::NULL_ID() );
            sm->set_all_traps( tr_null );

            setsubmap( get_nonant( tripoint_rel_sm{ gridx, gridy, fake_map_z } ), sm.get() );

            temp_submaps_.emplace_back( std::move( sm ) );
        }
    }
}

fake_map::~fake_map() = default;

small_fake_map::small_fake_map( const ter_id &ter_type )
{
    set_abs_sub( tripoint_abs_sm::zero );

    for( int gridx = 0; gridx < get_my_MAPSIZE(); gridx++ ) {
        for( int gridy = 0; gridy < get_my_MAPSIZE(); gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                std::unique_ptr<submap> sm = std::make_unique<submap>();

                sm->set_all_ter( ter_type );
                sm->set_all_furn( furn_str_id::NULL_ID() );
                sm->set_all_traps( tr_null );

                setsubmap( get_nonant( tripoint_rel_sm{ gridx, gridy, gridz } ), sm.get() );

                temp_submaps_.emplace_back( std::move( sm ) );
            }
        }
    }
}

small_fake_map::~small_fake_map() = default;

void map::set_graffiti( const tripoint_bub_ms &p, const std::string &contents )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    current_submap->set_graffiti( l, contents );
    set_draw_points_cache_dirty();
}

void map::delete_graffiti( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to delete graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    current_submap->delete_graffiti( l );
    set_draw_points_cache_dirty();
}

const std::string &map::graffiti_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        static const std::string empty_string;
        return empty_string;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        static const std::string empty_string;
        return empty_string;
    }
    return current_submap->get_graffiti( l );
}

bool map::has_graffiti_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    return current_submap->has_graffiti( l );
}

int map::determine_wall_corner( const tripoint_bub_ms &p ) const
{
    const std::bitset<NUM_TERCONN> &test_connect_group = ter( p ).obj().connect_to_groups;
    uint8_t connections = get_known_connections( p, test_connect_group );
    // The bits in connections are SEWN, whereas the characters in LINE_
    // constants are NESW, so we want values in 8 | 2 | 1 | 4 order.
    switch( connections ) {
        case 8 | 2 | 1 | 4:
            return LINE_XXXX;
        case 0 | 2 | 1 | 4:
            return LINE_OXXX;

        case 8 | 0 | 1 | 4:
            return LINE_XOXX;
        case 0 | 0 | 1 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OOXX;

        case 8 | 2 | 0 | 4:
            return LINE_XXOX;
        case 0 | 2 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OXOX;
        case 8 | 0 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_XOOX;
        case 0 | 0 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OXOX; // LINE_OOOX would be better

        case 8 | 2 | 1 | 0:
            return LINE_XXXO;
        case 0 | 2 | 1 | 0: // NOLINT(misc-redundant-expression)
            return LINE_OXXO;
        case 8 | 0 | 1 | 0: // NOLINT(bugprone-branch-clone,misc-redundant-expression)
            return LINE_XOXO;
        case 0 | 0 | 1 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XOXO; // LINE_OOXO would be better
        case 8 | 2 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XXOO;
        case 0 | 2 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_OXOX; // LINE_OXOO would be better
        case 8 | 0 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XOXO; // LINE_XOOO would be better

        case 0 | 0 | 0 | 0: // NOLINT(misc-redundant-expression)
            return ter( p ).obj().symbol(); // technically just a column

        default:
            // cata_assert( false );
            // this shall not happen
            return '?';
    }
}

void map::build_outside_cache( const int zlev )
{
    auto *ch_lazy = get_cache_lazy( zlev );
    if( !ch_lazy || !ch_lazy->outside_cache_dirty ) {
        return;
    }
    level_cache &ch = *ch_lazy;
    ch.vehicle_overlay_dirty = true;

    // Make a bigger cache to avoid bounds checking
    // We will later copy it to our regular cache
    const size_t padded_w = MAPSIZE_X + 2;
    const size_t padded_h = MAPSIZE_Y + 2;
    cata::mdarray<bool, point_bub_ms, padded_w, padded_h> padded_cache;

    auto &outside_cache = ch.outside_cache;
    if( zlev < 0 ) {
        std::uninitialized_fill_n(
            &outside_cache[0][0], MAPSIZE_X * MAPSIZE_Y, false );
        ch.outside_cache_dirty = false;
        return;
    }

    padded_cache.fill( true );

    for( int smx = 0; smx < my_MAPSIZE; ++smx ) {
        for( int smy = 0; smy < my_MAPSIZE; ++smy ) {
            const submap *cur_submap = get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev } );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build outside cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev );
                continue;
            }

            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    point_sm_ms sp( sx, sy );
                    if( cur_submap->get_ter( sp ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
                        cur_submap->get_furn( sp ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ) {
                        const point p( sx + smx * SEEX, sy + smy * SEEY );
                        // Add 1 to both coordinates, because we're operating on the padded cache
                        for( int dx = 0; dx <= 2; dx++ ) {
                            for( int dy = 0; dy <= 2; dy++ ) {
                                padded_cache[p.x + dx][p.y + dy] = false;
                            }
                        }
                    }
                }
            }
        }
    }

    // Copy the padded cache back to the proper one, but with no padding
    for( int x = 0; x < SEEX * my_MAPSIZE; x++ ) {
        std::copy_n( &padded_cache[x + 1][1], SEEX * my_MAPSIZE, &outside_cache[x][0] );
    }

    ch.outside_cache_dirty = false;
}

void map::build_obstacle_cache(
    const tripoint_bub_ms &start, const tripoint_bub_ms &end,
    cata::mdarray<fragment_cloud, point_bub_ms> &obstacle_cache )
{
    const point_sm_ms min_submap{ std::max( 0, start.x() / SEEX ), std::max( 0, start.y() / SEEY ) };
    const point_sm_ms max_submap{
        std::min( my_MAPSIZE - 1, end.x() / SEEX ), std::min( my_MAPSIZE - 1, end.y() / SEEY ) };
    // Find and cache all the map obstacles.
    // For now setting obstacles to be extremely dense and fill their squares.
    // In future, scale effective obstacle density by the thickness of the obstacle.
    // Also consider modelling partial obstacles.
    // TODO: Support z-levels.
    for( int smx = min_submap.x(); smx <= max_submap.x(); ++smx ) {
        for( int smy = min_submap.y(); smy <= max_submap.y(); ++smy ) {
            const submap *cur_submap = get_submap_at_grid( tripoint_rel_sm{ smx, smy, start.z()} );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build obstacle cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          start.z() );
                continue;
            }

            // TODO: Init indices to prevent iterating over unused submap sections.
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point_sm_ms sp( sx, sy );
                    int ter_move = cur_submap->get_ter( sp ).obj().movecost;
                    int furn_move = cur_submap->get_furn( sp ).obj().movecost;
                    const point p2( sx + smx * SEEX, sy + smy * SEEY );
                    if( ter_move == 0 || furn_move < 0 || ter_move + furn_move == 0 ) {
                        obstacle_cache[p2.x][p2.y].velocity = 1000.0f;
                        obstacle_cache[p2.x][p2.y].density = 0.0f;
                    } else {
                        // Magic number warning, this is the density of air at sea level at
                        // some nominal temp and humidity.
                        // TODO: figure out if our temp/altitude/humidity variation is
                        // sufficient to bother setting this differently.
                        obstacle_cache[p2.x][p2.y].velocity = 1.2f;
                        obstacle_cache[p2.x][p2.y].density = 1.0f;
                    }
                }
            }
        }
    }
    VehicleList vehs = get_vehicles( start, end );
    const inclusive_cuboid<tripoint_bub_ms> bounds( start, end );
    // Cache all the vehicle stuff in one loop
    for( wrapped_vehicle &v : vehs ) {
        for( const vpart_reference &vp : v.v->get_all_parts() ) {
            tripoint_bub_ms p { v.pos + vp.part().precalc[0].raw()};
            if( p.z() != start.z() ) {
                break;
            }
            if( !bounds.contains( p ) ) {
                continue;
            }

            if( vp.obstacle_at_part() ) {
                obstacle_cache[p.x()][p.y()].velocity = 1000.0f;
                obstacle_cache[p.x()][p.y()].density = 0.0f;
            }
        }
    }
    // Iterate over creatures and set them to block their squares relative to their size.
    for( Creature &critter : g->all_creatures() ) {
        const tripoint_bub_ms loc = critter.pos_bub( *this );
        if( loc.z() != start.z() || !inbounds( loc ) ) {
            continue;
        }
        // TODO: scale this with expected creature "thickness".
        obstacle_cache[loc.x()][loc.y()].velocity = 1.2f;
        // ranged_target_size is "proportion of square that is blocked", and density needs to be
        // "transmissivity of square", so we need the reciprocal.
        obstacle_cache[loc.x()][loc.y()].density = 1.0 - critter.ranged_target_size();
    }
}

// If this ever shows up on profiling, maybe prepopulate one of these in the map cache for each level.
std::bitset<OVERMAP_LAYERS> map::get_inter_level_visibility( const int origin_zlevel ) const
{
    std::bitset<OVERMAP_LAYERS> seen_levels;
    if( !inbounds_z( origin_zlevel ) ) {
        return seen_levels;
    }
    seen_levels.set( layer_for_z( origin_zlevel ) );
    for( int z = origin_zlevel + 1; z <= max_z(); ++z ) {
        if( get_cache_ref( z ).no_floor_gaps ) {
            break;
        } else {
            seen_levels.set( layer_for_z( z ) );
        }
    }
    for( int z = origin_zlevel; z > min_z(); --z ) {
        if( get_cache_ref( z ).no_floor_gaps ) {
            break;
        } else {
            // No floor means we can see the *lower* level.
            seen_levels.set( layer_for_z( z - 1 ) );
        }
    }
    return seen_levels;
}

bool map::build_floor_cache( const int zlev )
{
    auto *ch_lazy = get_cache_lazy( zlev );
    if( !ch_lazy || !ch_lazy->floor_cache_dirty ) {
        return false;
    }
    level_cache &ch = *ch_lazy;
    ch.vehicle_overlay_dirty = true;

    auto &floor_cache = ch.floor_cache;
    std::uninitialized_fill_n(
        &floor_cache[0][0], MAPSIZE_X * MAPSIZE_Y, true );
    bool &no_floor_gaps = ch.no_floor_gaps;
    no_floor_gaps = true;

    bool lowest_z_lev = zlev <= min_z();

    for( int smx = 0; smx < my_MAPSIZE; ++smx ) {
        for( int smy = 0; smy < my_MAPSIZE; ++smy ) {
            const submap *cur_submap = get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev } );
            const submap *below_submap = !lowest_z_lev ? get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev - 1 } ) :
                                         nullptr;

            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build floor cache at (%d,%d,%d) but the submap is not loaded", smx, smy, zlev );
                continue;
            }
            if( !lowest_z_lev && below_submap == nullptr ) {
                debugmsg( "Tried to build floor cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev - 1 );
                continue;
            }

            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    point_sm_ms sp( sx, sy );
                    const ter_t &terrain = cur_submap->get_ter( sp ).obj();
                    if( terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
                        terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ||
                        terrain.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ||
                        terrain.has_flag( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR ) ) {
                        if( below_submap &&
                            below_submap->get_furn( sp ).obj().has_flag( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) ) {
                            continue;
                        }
                        const point p( sx + smx * SEEX, sy + smy * SEEY );
                        floor_cache[p.x][p.y] = false;
                        no_floor_gaps = false;
                    }
                }
            }
        }
    }

    ch.floor_cache_dirty = false;
    return zlevels;
}

void map::build_floor_caches()
{
    CATA_PROFILE_SCOPE();
    const int minz = zlevels ? min_z() : abs_sub.z();
    const int maxz = zlevels ? max_z() : abs_sub.z();
    for( int z = minz; z <= maxz; z++ ) {
        build_floor_cache( z );
    }
}

static void vehicle_caching_internal( level_cache &zch, const vpart_reference &vp, vehicle &v,
                                      const tripoint_bub_ms &part_pos )
{
    auto &outside_cache = zch.outside_cache;
    auto &transparency_cache = zch.transparency_cache;
    auto &floor_cache = zch.floor_cache;

    const size_t part = vp.part_index();

    bool vehicle_is_opaque = vp.has_feature( VPFLAG_OPAQUE ) && !vp.part().is_broken();

    if( vehicle_is_opaque ) {
        int dpart = v.part_with_feature( part, VPFLAG_OPENABLE, true );
        if( dpart < 0 || !v.part( dpart ).open ) {
            transparency_cache[part_pos.x()][part_pos.y()] = LIGHT_TRANSPARENCY_SOLID;
        } else {
            vehicle_is_opaque = false;
        }
    }

    if( vehicle_is_opaque || vp.is_inside() ) {
        outside_cache[part_pos.x()][part_pos.y()] = false;
    }

    if( ( vp.has_feature( VPFLAG_BOARDABLE ) && !vp.part().is_broken() ) ||
        ( v.is_subtile() && v.can_stand_on_part( static_cast<int>( vp.part_index() ) ) ) ) {
        if( v.is_subtile() ) {
            zch.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
        } else {
            floor_cache[part_pos.x()][part_pos.y()] = true;
        }
    }
}

void map::do_vehicle_caching( int z )
{
    level_cache *ch = get_cache_lazy( z );
    if( !ch ) {
        return;
    }
    for( vehicle *v : ch->vehicle_list ) {
        for( const vpart_reference &vp : v->get_all_parts_with_fakes() ) {
            const tripoint_bub_ms part_pos = v->bub_part_pos( *this, vp.part() );
            if( !inbounds( part_pos.xy() ) ) {
                continue;
            }
            vehicle_caching_internal( get_cache( part_pos.z() ), vp, *v, part_pos );
            if( part_pos.z() < max_z() &&
                ( vp.has_feature( VPFLAG_ROOF ) || vp.has_feature( VPFLAG_OPAQUE ) ) ) {
                level_cache &above = get_cache( part_pos.z() + 1 );
                if( v->is_subtile() ) {
                    above.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
                } else {
                    above.floor_cache[part_pos.x()][part_pos.y()] = true;
                }
            }
        }
    }
}

void map::build_map_cache( const int zlev, bool skip_lightmap )
{
    CATA_PROFILE_SCOPE();
    const int minz = zlevels ? min_z() : zlev;
    const int maxz = zlevels ? max_z() : zlev;
    bool seen_cache_dirty = false;
    bool camera_cache_dirty = false;
    bool vehicle_overlay_dirty = false;
    std::size_t vehicle_index = 0;
    for( int z = minz; z <= maxz; z++ ) {
        if( const level_cache *cache = get_cache_lazy( z ) ) {
            vehicle_overlay_dirty |= cache->vehicle_overlay_dirty ||
                                     cache->outside_cache_dirty || cache->floor_cache_dirty ||
                                     cache->transparency_cache_dirty.any();
            for( const vehicle *veh : cache->vehicle_list ) {
                const auto version = std::make_pair( veh, veh->map_cache_revision );
                if( vehicle_index == vehicle_overlay_versions_.size() ) {
                    vehicle_overlay_versions_.push_back( version );
                    vehicle_overlay_dirty = true;
                } else if( vehicle_overlay_versions_[vehicle_index] != version ) {
                    vehicle_overlay_versions_[vehicle_index] = version;
                    vehicle_overlay_dirty = true;
                }
                vehicle_overlay_dirty |= veh->map_cache_revision == UINT64_MAX;
                ++vehicle_index;
            }
        } else {
            vehicle_overlay_dirty = true;
        }
        build_outside_cache( z );
        build_transparency_cache( z );
        bool floor_cache_was_dirty = build_floor_cache( z );
        vehicle_overlay_dirty |= get_cache( z ).vehicle_overlay_dirty;
        seen_cache_dirty |= floor_cache_was_dirty;
        seen_cache_dirty |= get_cache( z ).seen_cache_dirty;
    }
    vehicle_overlay_dirty |= vehicle_index != vehicle_overlay_versions_.size();
    vehicle_overlay_versions_.resize( vehicle_index );
    // Reapply overlays after all terrain caches, including floors on adjacent levels.
    if( vehicle_overlay_dirty ) {
        for( int z = minz; z <= maxz; z++ ) {
            get_cache( z ).vehicle_roof_cache.fill( false );
        }
        for( int z = minz; z <= maxz; z++ ) {
            do_vehicle_caching( z );
        }
        for( int z = minz; z <= maxz; z++ ) {
            get_cache( z ).vehicle_overlay_dirty = false;
        }
    }
    for( int z = minz; z <= maxz; z++ ) {
        seen_cache_dirty |= build_vision_transparency_cache( z );
    }

    if( seen_cache_dirty ) {
        skew_vision_cache.clear();
        skew_vision_wo_fields_cache.clear();
    }
    avatar &u = get_avatar();
    Character::moncam_cache_t mcache = u.get_active_moncams();
    Character::moncam_cache_t diff;
    std::set_symmetric_difference( u.moncam_cache.begin(), u.moncam_cache.end(), mcache.begin(),
                                   mcache.end(), std::inserter( diff, diff.end() ) );
    camera_cache_dirty |= !diff.empty();
    const tripoint_abs_ms p = get_abs( observer_position( get_player_character() ) );
    int const sr = u.unimpaired_range();
    const auto observer = std::make_pair( p, sr );
    seen_cache_dirty |= !previous_visibility_observer ||
                        *previous_visibility_observer != observer || camera_cache_dirty;
    if( seen_cache_dirty ) {
        if( inbounds( p ) ) {
            build_seen_cache( get_bub( p ), zlev, sr );
        }
        previous_visibility_observer = observer;
        camera_cache_dirty = true;
        set_draw_points_cache_dirty();
    }
    if( camera_cache_dirty ) {
        u.moncam_cache = mcache;
        bool cumulative = seen_cache_dirty;
        for( Character::cached_moncam const &mon : u.moncam_cache ) {
            if( inbounds( mon.second ) ) {
                int const range = mon.first->type->vision_day;
                build_seen_cache( get_bub( mon.second ), mon.second.z(), range, cumulative,
                                  true, std::max( MAX_VIEW_DISTANCE - range, 0 ) );
                cumulative = true;
            }
        }
    }
    // Detect character/NPC light changes reactively.
    // Covers equipment, effects, trade/dialogue mutations, and position changes.
    {
        CATA_PROFILE_SCOPE_NAMED( "map.character_light_cache" );
        current_char_lights.clear();
        auto record_light = [this]( const Character & ch ) {
            float light = ch.active_light();
            if( ch.has_effect( effect_onfire ) ) {
                light += 8.0f;
            } else if( ch.has_effect( effect_haslight ) ) {
                light += 4.0f;
            }
            // A non-emitting character cannot change the lightmap by moving.
            // Still track all emitting characters so movement and extinction invalidate it.
            if( light != 0.0f ) {
                current_char_lights.push_back( { light, ch.pos_bub() } );
            }
        };

        record_light( get_player_character() );
        for( const npc &guy : g->all_npcs() ) {
            record_light( guy );
        }
        if( current_char_lights != cached_char_lights ) {
            for( const char_light_state &s : cached_char_lights ) {
                set_lightmap_cache_dirty( s.pos.z() );
            }
            for( const char_light_state &s : current_char_lights ) {
                set_lightmap_cache_dirty( s.pos.z() );
            }
            cached_char_lights.swap( current_char_lights );
        }
    }

    if( !skip_lightmap ) {
        generate_lightmap( zlev );
    }
}

//////////
///// coordinate helpers

tripoint_abs_ms map::get_abs( const tripoint_bub_ms &p ) const
{
    return tripoint_abs_ms{ p.x() + abs_ms.x(), p.y() + abs_ms.y(), p.z() };
}

tripoint_bub_ms map::get_bub( const tripoint_abs_ms &p ) const
{
    return tripoint_bub_ms { p.x() - abs_ms.x(), p.y() - abs_ms.y(), p.z()};
}

void map::set_abs_sub( const tripoint_abs_sm &p )
{
    context_lifetime_.reset();
    viewpoint_.reset();
    previous_visibility_observer.reset();
    invalidate_visibility_cache();
    abs_sub = p;
    abs_ms = point_abs_ms{ project_to<coords::ms>( abs_sub.xy() ) };
}

tripoint_abs_sm map::get_abs_sub() const
{
    return abs_sub;
}

safe_reference<map> map::get_context_reference()
{
    return context_lifetime_.reference_to( this );
}

template<typename Array>
static cata::copy_const<Array, submap> *getsubmap_helper(
    const Array &grid, const size_t grididx )
{
    if( grididx >= grid.size() ) {
        debugmsg( "Tried to access invalid grid index %d. Grid size: %d", grididx, grid.size() );
        return nullptr;
    }
    return grid[grididx];
}

submap *map::getsubmap( const size_t grididx )
{
    return getsubmap_helper( grid, grididx );
}

const submap *map::getsubmap( const size_t grididx ) const
{
    return getsubmap_helper( grid, grididx );
}

submap *map::unsafe_get_submap_at( const tripoint_bub_ms &p )
{
    cata_assert( inbounds( p ) );
    return get_submap_at_grid( tripoint_rel_sm{ p.x() / SEEX, p.y() / SEEY, p.z() } );
}

const submap *map::unsafe_get_submap_at( const tripoint_bub_ms &p ) const
{
    cata_assert( inbounds( p ) );
    return get_submap_at_grid( { p.x() / SEEX, p.y() / SEEY, p.z() } );
}

void map::setsubmap( const size_t grididx, submap *const smap )
{
    if( grididx >= grid.size() ) {
        debugmsg( "Tried to access invalid grid index %d", grididx );
        return;
    } else if( smap == nullptr ) {
        debugmsg( "Tried to set NULL submap pointer at index %d", grididx );
        return;
    }
    grid[grididx] = smap;
}

submap *map::get_submap_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        debugmsg( "Tried to access invalid map position %s", p.to_string() );
        return nullptr;
    }
    return unsafe_get_submap_at( p );
}

const submap *map::get_submap_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        debugmsg( "Tried to access invalid map position %s", p.to_string() );
        return nullptr;
    }
    return unsafe_get_submap_at( p );
}

submap *map::get_submap_at_grid( const tripoint_rel_sm &gridp )
{
    return getsubmap( get_nonant( gridp ) );
}

const submap *map::get_submap_at_grid( const tripoint_rel_sm &gridp ) const
{
    return getsubmap( get_nonant( gridp ) );
}

size_t map::get_nonant( const tripoint_rel_sm &gridp ) const
{
    if( gridp.x() < 0 || gridp.x() >= my_MAPSIZE ||
        gridp.y() < 0 || gridp.y() >= my_MAPSIZE ||
        gridp.z() < min_z() || gridp.z() > max_z() ) {
        debugmsg( "Tried to access invalid map position at grid (%d,%d,%d)", gridp.x(), gridp.y(),
                  gridp.z() );
        return 0;
    }

    if( zlevels ) {
        const int indexz = layer_for_z( gridp.z() ); // Can't be lower than 0
        return indexz + ( gridp.x() + gridp.y() * my_MAPSIZE ) * OVERMAP_LAYERS;
    } else {
        return gridp.x() + gridp.y() * my_MAPSIZE;
    }
}

void map::draw_line_ter( const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                         const int z,
                         bool avoid_creatures )
{
    draw_line( [this, type, avoid_creatures, z]( const point_bub_ms & p ) {
        this->ter_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}

void map::draw_line_furn( const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                          const int z,
                          bool avoid_creatures )
{
    draw_line( [this, type, avoid_creatures, z]( const point_bub_ms & p ) {
        this->furn_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}

void map::draw_fill_background( const ter_id &type )
{
    // Need to explicitly set caches dirty - set_ter would do it before
    set_transparency_cache_dirty( abs_sub.z() );
    set_seen_cache_dirty( abs_sub.z() );
    set_outside_cache_dirty( abs_sub.z() );
    set_pathfinding_cache_dirty( abs_sub.z() );

    // Fill each submap rather than each tile
    for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
        for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
            submap *sm = get_submap_at_grid( point_rel_sm{gridx, gridy} );
            if( sm == nullptr ) {
                debugmsg( "Tried to fill background at (%d,%d) but the submap is not loaded", gridx, gridy );
                continue;
            }
            sm->set_all_ter( type, true );
        }
    }
}

void map::draw_fill_background( ter_id( *f )() )
{
    draw_square_ter( f, point_bub_ms::zero, point_bub_ms( SEEX * my_MAPSIZE - 1,
                     SEEY * my_MAPSIZE - 1 ) );
}
void map::draw_fill_background( const weighted_int_list<ter_id> &f )
{
    draw_square_ter( f, point_bub_ms::zero, point_bub_ms( SEEX * my_MAPSIZE - 1,
                     SEEY * my_MAPSIZE - 1 ) );
}

void map::draw_square_ter( const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                           const int z,
                           bool avoid_creatures )
{
    draw_square( [this, type, avoid_creatures, z]( const point_bub_ms & p ) {
        this->ter_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}

void map::draw_square_furn( const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                            const int z,
                            bool avoid_creatures )
{
    draw_square( [this, type, avoid_creatures, z]( const point_bub_ms & p ) {
        this->furn_set( tripoint_bub_ms( p, z ), type, avoid_creatures );
    }, p1, p2 );
}

void map::draw_square_ter( ter_id( *f )(), const point_bub_ms &p1, const point_bub_ms &p2,
                           bool avoid_creatures )
{
    draw_square( [this, f, avoid_creatures]( const point_bub_ms & p ) {
        this->ter_set( p, f(), avoid_creatures );
    }, p1, p2 );
}

void map::draw_square_ter( const weighted_int_list<ter_id> &f, const point_bub_ms &p1,
                           const point_bub_ms &p2, bool avoid_creatures )
{
    draw_square( [this, f, avoid_creatures]( const point_bub_ms & p ) {
        const ter_id *tid = f.pick();
        this->ter_set( p, tid != nullptr ? *tid : ter_str_id::NULL_ID(), avoid_creatures );
    }, p1, p2 );
}

void map::draw_rough_circle_ter( const ter_id &type, const point_bub_ms &p, int rad )
{
    draw_rough_circle( [this, type]( const point_bub_ms & q ) {
        this->ter_set( q, type );
    }, p, rad );
}

void map::draw_rough_circle_furn( const furn_id &type, const point_bub_ms &p, int rad )
{
    draw_rough_circle( [this, type]( const point_bub_ms & q ) {
        if( !is_open_air( tripoint_bub_ms( q, abs_sub.z() ) ) ) {
            this->furn_set( q, type );
        }
    }, p, rad );
}

void map::draw_circle_ter( const ter_id &type, const rl_vec2d &p, double rad )
{
    draw_circle( [this, type]( const point_bub_ms & q ) {
        this->ter_set( q, type );
    }, p, rad );
}

void map::draw_circle_ter( const ter_id &type, const point_bub_ms &p, int rad )
{
    draw_circle( [this, type]( const point_bub_ms & q ) {
        this->ter_set( q, type );
    }, p, rad );
}

void map::draw_circle_furn( const furn_id &type, const point_bub_ms &p, int rad )
{
    draw_circle( [this, type]( const point_bub_ms & q ) {
        this->furn_set( q, type );
    }, p, rad );
}

void map::add_corpse( const tripoint_bub_ms &p )
{
    item body;

    const bool isReviveSpecial = one_in( 10 );

    if( !isReviveSpecial ) {
        body = item::make_corpse();
    } else {
        body = item::make_corpse( mon_zombie );
        body.set_flag( flag_REVIVE_SPECIAL );
    }

    put_items_from_loc( Item_spawn_data_default_zombie_clothes, p, calendar::turn_zero );
    if( one_in( 3 ) ) {
        put_items_from_loc( Item_spawn_data_default_zombie_items, p, calendar::turn_zero );
    }

    add_item_or_charges( p, body );
}

field &map::get_field( const tripoint_bub_ms &p )
{
    return field_at( p );
}

void map::creature_on_trap( Creature &c, const bool may_avoid ) const
{
    // gliding or boarded in a vehicle means the player is above the trap
    // like a flying monster and can never trigger the trap.
    const Character *const you = c.as_character();
    if( you != nullptr && ( you->in_vehicle || you->has_effect( effect_gliding ) ) ) {
        return;
    }

    tripoint_bub_ms pos = c.pos_bub();
    // proximity traps
    std::vector<tripoint_bub_ms> tr_proximity;
    // find proximity traps in adjacent tiles
    for( int x = pos.x() - 1; x <= pos.x() + 1; x++ ) {
        for( int y = pos.y() - 1; y <= pos.y() + 1; y++ ) {
            if( x == pos.x() && y == pos.y() ) {
                continue;
            }
            const tripoint_bub_ms loc{ x, y, pos.z()};
            const trap *trap_here = &tr_at( loc );
            if( trap_here->has_flag( json_flag_PROXIMITY ) ) {
                tr_proximity.push_back( loc );
            }
        }
    }
    // first trigger proximity traps
    for( tripoint_bub_ms &loc : tr_proximity ) {
        maybe_trigger_prox_trap( loc, c, may_avoid );
    }
    // then traps we stepped on
    maybe_trigger_trap( pos, c, may_avoid );
}


void map::maybe_trigger_prox_trap( const tripoint_bub_ms &pos, Creature &c,
                                   const bool may_avoid ) const
{
    const trap &tr = tr_at( pos );
    if( tr.is_null() ) {
        return;
    }

    //Don't trigger benign traps like cots and funnels
    if( tr.is_benign() ) {
        return;
    }

    if( tr.has_flag( json_flag_AVATAR_ONLY ) && !c.is_avatar() ) {
        return;
    }

    if( !tr.has_flag( json_flag_UNDODGEABLE ) && may_avoid && c.avoid_trap( pos, tr ) ) {
        Character *const pl = c.as_character();
        if( !tr.is_always_invisible() && pl && !pl->knows_trap( pos ) ) {
            pl->add_msg_if_player( _( "You've spotted a %1$s!" ), tr.name() );
            pl->add_known_trap( pos, tr );
        }
        return;
    }

    if( !tr.is_always_invisible() && tr.has_trigger_msg() ) {
        c.add_msg_player_or_npc( m_bad, tr.get_trigger_message_u(), tr.get_trigger_message_npc(),
                                 tr.name() );
    }
    tr.trigger( pos, c );
}

// TODO: Should be moved to submap or Creature?
bool map::try_fall( const tripoint_bub_ms &p, Creature *c )
{
    if( c == nullptr ) {
        return false;
    }
    // A character moving between seats is temporarily unboarded. Vehicle
    // support still prevents falling, including the zero-height case which
    // would otherwise push a monster below aside and drop through the deck.
    if( has_vehicle_floor( p ) ) {
        return false;
    }

    if( c->has_effect_with_flag( json_flag_LEVITATION ) && !c->has_effect( effect_slow_descent )
        && !c->has_effect( effect_stunned ) && !c->has_effect( effect_psi_stunned ) ) {
        return false;
    }

    int height = 0;
    tripoint_bub_ms where( p );
    tripoint_bub_ms below( where + tripoint_rel_ms::below );
    creature_tracker &creatures = get_creature_tracker();
    while( valid_move( where, below, false, true ) ) {
        where.z()--;
        if( get_creature_tracker().creature_at( where ) != nullptr ) {
            where.z()++;
            break;
        }

        below.z()--;
        height++;
    }

    if( height == 0 && c->as_character() && c->as_character()->is_player_controlled() ) {
        // Only player-controlled characters can land on and displace a zombie.
        Creature *critter = creatures.creature_at( below, true );
        if( critter == nullptr || !critter->is_monster() ) {
            return false;
        }

        std::vector<tripoint_bub_ms> valid;
        for( const tripoint_bub_ms &pt : points_in_radius( below, 1 ) ) {
            if( g->is_empty( pt ) ) {
                valid.push_back( pt );
            }
        }

        if( valid.empty() ) {
            critter->setpos( c->pos_abs() );
            add_msg( m_bad, _( "You fall down under %s!" ), critter->disp_name() );
        } else {
            critter->setpos( *this, random_entry( valid ) );
        }

        height++;
        where.z()--;
    } else if( height == 0 ) {
        return false;
    }

    c->add_msg_if_npc( _( "<npcname> falls down a level!" ) );
    Character *you = dynamic_cast<Character *>( c );
    if( you == nullptr ) {
        c->setpos( *this, where );
        if( c->get_size() == creature_size::tiny ) {
            height = std::max( 0, height - 1 );
        }
        if( c->has_effect( effect_weakened_gravity ) ) {
            height = std::max( 0, height - 1 );
        }
        if( c->has_effect( effect_strengthened_gravity ) ) {
            height += 1;
        }
        c->impact( height * 10, where );
        return true;
    }

    const character_action_guard lifetime( *you );
    if( !lifetime ) {
        return false;
    }
    const tripoint_abs_ms landing = get_abs( where );
    if( you->has_flag( json_flag_WALL_CLING ) &&  this->is_wall_adjacent( p ) ) {
        you->add_msg_player_or_npc( _( "You attach yourself to the nearby wall." ),
                                    _( "<npcname> clings to the wall." ) );
        return false;
    }

    if( you->is_player_controlled() ) {
        you->add_msg_if_player( m_bad, n_gettext( "You fall down %d story!", "You fall down %d stories!",
                                height ),
                                height );
        // Remote players use the same vertical costs and move hooks as the host.
        g->vertical_move( *you, -height, true );
    } else {
        you->setpos( *this, where );
    }
    if( !lifetime || you->pos_abs() != landing ) {
        return true;
    }

    if( you->get_size() == creature_size::tiny ) {
        height = std::max( 0, height - 1 );
    }

    if( you->has_flag( json_flag_ONE_STORY_FALL ) ) {
        height = std::max( 0, height - 1 );
    }

    if( you->has_effect( effect_weakened_gravity ) ) {
        height = std::max( 0, height - 1 );
    }

    if( you->has_effect( effect_strengthened_gravity ) ) {
        height += 1;
    }

    const bool can_slow_fall = you->can_fly();
    if( !lifetime || you->pos_abs() != landing ) {
        return true;
    }
    if( can_slow_fall ) {
        you->add_msg_player_or_npc( _( "You spread your wings to slow your fall." ),
                                    _( "<npcname> spreads their wings to slow their fall." ) );
        height = std::max( 0, height - 2 );
    }

    item jetpack = you->item_worn_with_flag( json_flag_JETPACK );

    if( you->has_active_bionic( bio_shock_absorber ) ) {
        you->add_msg_if_player( m_info,
                                _( "You hit the ground hard, but your grav chute handles the impact admirably!" ) );
    } else if( !jetpack.is_null() ) {
        if( jetpack.ammo_sufficient( you ) ) {
            you->add_msg_player_or_npc( _( "You ignite your %s and use it to break the fall." ),
                                        _( "<npcname> uses their %s to break the fall." ), jetpack.tname() );
            jetpack.activation_consume( 1, you->pos_bub(), you );
        } else {
            you->add_msg_if_player( m_bad,
                                    _( "You attempt to break the fall with your %s but it is out of fuel!" ), jetpack.tname() );
            you->impact( height * 30, where );

        }
    } else {
        you->impact( height * 30, where );
    }

    if( !lifetime || you->pos_abs() != landing ) {
        return true;
    }
    where = get_bub( landing );
    if( has_flag( ter_furn_flag::TFLAG_DEEP_WATER, where ) ) {
        you->set_underwater( true );
        g->water_affect_items( *you );
        if( !lifetime ) {
            return true;
        }
        you->add_msg_player_or_npc( _( "You dive into water." ), _( "<npcname> dives into water." ) );
    }

    return true;
}

void map::maybe_trigger_trap( const tripoint_bub_ms &pos, Creature &c, const bool may_avoid ) const
{
    const trap &tr = tr_at( pos );
    if( tr.is_null() ) {
        return;
    }

    //Don't trigger benign traps like cots and funnels
    if( tr.is_benign() ) {
        return;
    }

    if( tr.has_flag( json_flag_AVATAR_ONLY ) && !c.is_avatar() ) {
        return;
    }

    if( !tr.has_flag( json_flag_UNDODGEABLE ) && may_avoid && c.avoid_trap( pos, tr ) ) {
        Character *const pl = c.as_character();
        if( !tr.is_always_invisible() && pl && !pl->knows_trap( pos ) ) {
            pl->add_msg_if_player( _( "You've spotted a %1$s!" ), tr.name() );
            pl->add_known_trap( pos, tr );
        }
        return;
    }

    if( !tr.is_always_invisible() && tr.has_trigger_msg() ) {
        c.add_msg_player_or_npc( m_bad, tr.get_trigger_message_u(), tr.get_trigger_message_npc(),
                                 tr.name() );
    }
    tr.trigger( c.pos_bub(), c );
}

template<typename Functor>
void map::function_over( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                         Functor fun ) const
{
    // start and end are just two points, end can be "before" start
    // Also clip the area to map area
    const tripoint_bub_ms min( std::max( std::min( start.x(), end.x() ), 0 ),
                               std::max( std::min( start.y(), end.y() ),
                                         0 ), std::max( std::min( start.z(), end.z() ), min_z() ) );
    const tripoint_bub_ms max( std::min( std::max( start.x(), end.x() ), SEEX * my_MAPSIZE - 1 ),
                               std::min( std::max( start.y(), end.y() ), SEEY * my_MAPSIZE - 1 ), std::min( std::max( start.z(),
                                       end.z() ),
                                       max_z() ) );

    // Submaps that contain the bounding points
    const point_bub_sm min_sm( min.x() / SEEX, min.y() / SEEY );
    const point_bub_sm max_sm( max.x() / SEEX, max.y() / SEEY );
    // Z outermost, because submaps are flat
    tripoint_rel_sm gp;
    int &z = gp.z();
    int &smx = gp.x();
    int &smy = gp.y();
    for( z = min.z(); z <= max.z(); z++ ) {
        for( smx = min_sm.x(); smx <= max_sm.x(); smx++ ) {
            for( smy = min_sm.y(); smy <= max_sm.y(); smy++ ) {
                submap const *cur_submap = get_submap_at_grid( { smx, smy, z } );
                if( cur_submap == nullptr ) {
                    debugmsg( "Tried to function over (%d,%d,%d) but the submap is not loaded", smx, smy, z );
                    continue;
                }
                // Bounds on the submap coordinates
                const point_bub_sm sm_min( smx > min_sm.x() ? 0 : min.x() % SEEX,
                                           smy > min_sm.y() ? 0 : min.y() % SEEY );
                const point_bub_sm sm_max( smx < max_sm.x() ? SEEX - 1 : max.x() % SEEX,
                                           smy < max_sm.y() ? SEEY - 1 : max.y() % SEEY );

                point_sm_ms lp;
                int &sx = lp.x();
                int &sy = lp.y();
                for( sx = sm_min.x(); sx <= sm_max.x(); ++sx ) {
                    for( sy = sm_min.y(); sy <= sm_max.y(); ++sy ) {
                        const iteration_state rval = fun( gp, cur_submap, lp );
                        if( rval != ITER_CONTINUE ) {
                            switch( rval ) {
                                case ITER_SKIP_ZLEVEL:
                                    smx = my_MAPSIZE + 1;
                                    smy = my_MAPSIZE + 1;
                                    [[fallthrough]];
                                case ITER_SKIP_SUBMAP:
                                    sx = SEEX;
                                    sy = SEEY;
                                    break;
                                default:
                                    return;
                            }
                        }
                    }
                }
            }
        }
    }
}

void map::scent_blockers( std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &blocks_scent,
                          std::array<std::array<bool, MAPSIZE_X>, MAPSIZE_Y> &reduces_scent,
                          const point_bub_ms &min, const point_bub_ms &max )
{
    ter_furn_flag reduce = ter_furn_flag::TFLAG_REDUCE_SCENT;
    ter_furn_flag block = ter_furn_flag::TFLAG_NO_SCENT;
    auto fill_values = [&]( const tripoint_rel_sm & gp, const submap * sm, const point_sm_ms & lp ) {
        // We need to generate the x/y coordinates, because we can't get them "for free"
        const point_sm_ms p = lp + coords::project_to<coords::ms>( gp.xy() );
        if( sm->get_ter( lp ).obj().has_flag( block ) ) {
            blocks_scent[p.x()][p.y()] = true;
            reduces_scent[p.x()][p.y()] = false;
        } else if( sm->get_ter( lp ).obj().has_flag( reduce ) ||
                   sm->get_furn( lp ).obj().has_flag( reduce ) ) {
            blocks_scent[p.x()][p.y()] = false;
            reduces_scent[p.x()][p.y()] = true;
        } else {
            blocks_scent[p.x()][p.y()] = false;
            reduces_scent[p.x()][p.y()] = false;
        }

        return ITER_CONTINUE;
    };

    function_over( tripoint_bub_ms( min, abs_sub.z() ), tripoint_bub_ms( max, abs_sub.z() ),
                   fill_values );

    const inclusive_rectangle<point_bub_ms> local_bounds( min, max );

    // Now vehicles

    VehicleList vehs = get_vehicles();
    for( wrapped_vehicle &wrapped_veh : vehs ) {
        vehicle &veh = *( wrapped_veh.v );
        for( const vpart_reference &vp : veh.get_all_parts_with_fakes() ) {
            if( !vp.has_feature( VPFLAG_OBSTACLE ) &&
                ( !vp.has_feature( VPFLAG_OPENABLE ) || !vp.part().open ) ) {
                continue;
            }
            const tripoint_bub_ms part_pos = vp.pos_bub( *this );
            if( local_bounds.contains( part_pos.xy() ) ) {
                reduces_scent[part_pos.x()][part_pos.y()] = true;
            }
        }
    }
}

tripoint_range<tripoint_bub_ms> map::points_in_rectangle( const tripoint_bub_ms &from,
        const tripoint_bub_ms &to ) const
{
    const tripoint_bub_ms min( std::max( 0, std::min( from.x(), to.x() ) ), std::max( 0,
                               std::min( from.y(),
                                         to.y() ) ), std::max( min_z(), std::min( from.z(), to.z() ) ) );
    const tripoint_bub_ms max( std::min( SEEX * my_MAPSIZE - 1, std::max( from.x(), to.x() ) ),
                               std::min( SEEX * my_MAPSIZE - 1, std::max( from.y(), to.y() ) ), std::min( max_z(),
                                       std::max( from.z(), to.z() ) ) );
    return tripoint_range<tripoint_bub_ms>( min, max );
}

tripoint_range<tripoint_bub_ms> map::points_in_radius(
    const tripoint_bub_ms &center, size_t radius, size_t radiusz ) const
{
    const tripoint_bub_ms min(
        std::max<int>( 0, center.x() - radius ), std::max<int>( 0, center.y() - radius ),
        clamp<int>( center.z() - radiusz, min_z(), max_z() ) );
    const tripoint_bub_ms max(
        std::min<int>( SEEX * my_MAPSIZE - 1, center.x() + radius ),
        std::min<int>( SEEX * my_MAPSIZE - 1, center.y() + radius ),
        clamp<int>( center.z() + radiusz, min_z(), max_z() ) );
    return tripoint_range<tripoint_bub_ms>( min, max );
}

tripoint_range<tripoint_bub_ms> map::points_on_zlevel( const int z ) const
{
    if( z < min_z() || z > max_z() ) {
        // TODO: need a default constructor that creates an empty range.
        return tripoint_range<tripoint_bub_ms>( tripoint_bub_ms::zero,
                                                tripoint_bub_ms::zero - tripoint_rel_ms::above );
    }
    return tripoint_range<tripoint_bub_ms>(
    { 0, 0, z }, { SEEX * my_MAPSIZE - 1, SEEY * my_MAPSIZE - 1, z } );
}

tripoint_range<tripoint_bub_ms> map::points_on_zlevel() const
{
    return points_on_zlevel( abs_sub.z() );

}

std::list<item_location> map::get_active_items_in_radius(
    const tripoint_bub_ms &center, int radius )
{
    return get_active_items_in_radius( center, radius, special_item_type::none );
}

std::list<item_location> map::get_active_items_in_radius( const tripoint_bub_ms &center, int radius,
        special_item_type type )
{
    std::list<item_location> result;

    const point_bub_ms minp( center.xy() + point( -radius, -radius ) );
    const point_bub_ms maxp( center.xy() + point( radius, radius ) );

    const point_sm_ms ming( std::max( minp.x() / SEEX, 0 ),
                            std::max( minp.y() / SEEY, 0 ) );
    const point_sm_ms maxg( std::min( maxp.x() / SEEX, my_MAPSIZE - 1 ),
                            std::min( maxp.y() / SEEY, my_MAPSIZE - 1 ) );

    for( const tripoint_abs_sm &abs_submap_loc : submaps_with_active_items ) {
        const tripoint_rel_sm submap_loc = ( abs_submap_loc - abs_sub.xy() );
        if( submap_loc.x() < ming.x() || submap_loc.y() < ming.y() ||
            submap_loc.x() > maxg.x() || submap_loc.y() > maxg.y() ) {
            continue;
        }
        const point_bub_ms sm_offset( submap_loc.x() * SEEX, submap_loc.y() * SEEY );

        submap *sm = get_submap_at_grid( submap_loc );
        if( sm == nullptr ) {
            debugmsg( "Tried get active items in radius of (%d,%d,%d) but the submap is not loaded",
                      submap_loc.x(), submap_loc.y(), submap_loc.z() );
            continue;
        }
        std::vector<item_reference> items = type == special_item_type::none ? sm->active_items.get() :
                                            sm->active_items.get_special( type );
        for( const item_reference &elem : items ) {
            const tripoint_bub_ms pos( sm_offset + elem.location, submap_loc.z() );

            if( rl_dist( pos, center ) > radius ) {
                continue;
            }

            if( elem.item_ref ) {
                result.emplace_back( map_cursor( pos ), elem.item_ref.get() );
            }
        }
    }

    return result;
}

std::list<tripoint_bub_ms> map::find_furnitures_with_flag_in_radius( const tripoint_bub_ms &center,
        size_t radius,
        const std::string &flag,
        size_t radiusz ) const
{
    std::list<tripoint_bub_ms> furn_locs;
    for( const tripoint_bub_ms &furn_loc : points_in_radius( center, radius, radiusz ) ) {
        if( has_flag_furn( flag, furn_loc ) ) {
            furn_locs.push_back( furn_loc );
        }
    }
    return furn_locs;
}

std::list<tripoint_bub_ms> map::find_furnitures_with_flag_in_radius( const tripoint_bub_ms &center,
        size_t radius,
        const ter_furn_flag flag,
        size_t radiusz ) const
{
    std::list<tripoint_bub_ms> furn_locs;
    for( const tripoint_bub_ms &furn_loc : points_in_radius( center, radius, radiusz ) ) {
        if( has_flag_furn( flag, furn_loc ) ) {
            furn_locs.push_back( furn_loc );
        }
    }
    return furn_locs;
}

std::list<Creature *> map::get_creatures_in_radius( const tripoint_bub_ms &center, size_t radius,
        size_t radiusz ) const
{
    creature_tracker &creatures = get_creature_tracker();
    std::list<Creature *> creature_list;
    for( const tripoint_bub_ms &loc : points_in_radius( center, radius, radiusz ) ) {
        Creature *tmp_critter = creatures.creature_at( loc );
        if( tmp_critter != nullptr ) {
            creature_list.push_back( tmp_critter );
        }

    }
    return creature_list;
}

std::list<Creature *> map::get_creatures_in_radius_circ( const tripoint_bub_ms &center,
        size_t radius, size_t radiusz ) const
{
    creature_tracker &creatures = get_creature_tracker();
    std::list<Creature *> creature_list;
    for( const tripoint_bub_ms &loc : points_in_radius_circ( center, radius, radiusz ) ) {
        Creature *tmp_critter = creatures.creature_at( loc );
        if( tmp_critter != nullptr ) {
            creature_list.push_back( tmp_critter );
        }

    }
    return creature_list;
}

level_cache &map::access_cache( int zlev )
{
    if( zlev >= min_z() && zlev <= max_z() ) {
        std::unique_ptr<level_cache, level_cache_free> &cache = caches[layer_for_z( zlev )];
        if( !cache ) {
            cache = alloc_cache();
        }
        return *cache;
    }

    debugmsg( "access_cache called with invalid z-level: %d", zlev );
    return nullcache;
}

const level_cache &map::access_cache( int zlev ) const
{
    if( zlev >= min_z() && zlev <= max_z() ) {
        std::unique_ptr<level_cache, level_cache_free> &cache = caches[layer_for_z( zlev )];
        if( !cache ) {
            cache = alloc_cache();
        }
        return *cache;
    }

    debugmsg( "access_cache called with invalid z-level: %d", zlev );
    return nullcache;
}

pathfinding_cache::pathfinding_cache()
{
    dirty = true;
}

pathfinding_cache &map::get_pathfinding_cache( int zlev ) const
{
    return *pathfinding_caches[layer_for_z( zlev )];
}

void map::set_pathfinding_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        ++pathfinding_cache_revision_;
        get_pathfinding_cache( zlev ).dirty = true;
    }
}

void map::set_pathfinding_cache_dirty( const tripoint_bub_ms &p )
{
    if( inbounds( p ) ) {
        ++pathfinding_cache_revision_;
        get_pathfinding_cache( p.z() ).dirty_points.insert( p.xy() );
    }
}

void map::queue_main_cleanup()
{
    if( this != &reality_bubble() ) {
        _main_requires_cleanup = true;
    }
}

bool map::is_main_cleanup_queued() const
{
    return _main_requires_cleanup;
}

void map::main_cleanup_override( bool over )
{
    _main_cleanup_override = over;
}

const pathfinding_cache &map::get_pathfinding_cache_ref( int zlev ) const
{
    if( !inbounds_z( zlev ) ) {
        debugmsg( "Tried to get pathfinding cache for out of bounds z-level %d", zlev );
        return *pathfinding_caches[ OVERMAP_DEPTH ];
    }
    pathfinding_cache &cache = get_pathfinding_cache( zlev );
    if( cache.dirty || !cache.dirty_points.empty() ) {
        update_pathfinding_cache( zlev );
    }

    return cache;
}

void map::update_pathfinding_cache( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return;
    }
    pathfinding_cache &cache = get_pathfinding_cache( p.z() );
    PathfindingFlags cur_value = PathfindingFlag::Ground;

    const_maptile tile = maptile_at_internal( p );

    const ter_t &terrain = tile.get_ter_t();
    const furn_t &furniture = tile.get_furn_t();
    const field &field = tile.get_field();
    int part;
    const vehicle *veh = veh_at_internal( p, part );

    const int cost = move_cost_internal( furniture, terrain, field, veh, part );

    if( cost > 2 ) {
        cur_value |= PathfindingFlag::Slow;
    } else if( cost <= 0 ) {
        cur_value |= PathfindingFlag::Obstacle;
        if( terrain.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ) {
            cur_value |= PathfindingFlag::Climbable;
        }
    }

    if( veh != nullptr ) {
        cur_value |= PathfindingFlag::Vehicle;
    }

    for( const auto &fld : tile.get_field() ) {
        const field_entry &cur = fld.second;
        if( cur.is_dangerous() ) {
            cur_value |= PathfindingFlag::DangerousField;
        }
    }

    if( ( !tile.get_trap_t().is_benign() || !terrain.trap.obj().is_benign() ) &&
        !this->has_vehicle_floor( p ) ) {
        cur_value |= PathfindingFlag::DangerousTrap;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !this->has_vehicle_floor( p ) ) {
        cur_value |= PathfindingFlag::Air;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_GOES_UP ) ) {
        cur_value |= PathfindingFlag::GoesUp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ) {
        cur_value |= PathfindingFlag::GoesDown;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_RAMP ) ||
        terrain.has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ) {
        cur_value |= PathfindingFlag::GoesUp | PathfindingFlag::RampUp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) ) {
        cur_value |= PathfindingFlag::GoesDown | PathfindingFlag::RampDown;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_SHARP ) && !this->has_vehicle_floor( p ) ) {
        cur_value |= PathfindingFlag::Sharp;
    }

    if( terrain.has_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) {
        cur_value |= ( PathfindingFlag::RestrictLarge | PathfindingFlag::RestrictHuge );
    }

    cache.special[p.x()][p.y()] = cur_value;
}

void map::update_pathfinding_cache( int zlev ) const
{
    pathfinding_cache &cache = get_pathfinding_cache( zlev );

    if( cache.dirty ) {
        const int size = getmapsize();
        for( int x = 0; x < size * SEEX; ++x ) {
            for( int y = 0; y < size * SEEX; ++y ) {
                update_pathfinding_cache( { x, y, zlev } );
            }
        }
        cache.dirty = false;
    } else {
        for( const point_bub_ms &p : cache.dirty_points ) {
            update_pathfinding_cache( { p, zlev } );
        }
    }
    cache.dirty_points.clear();
}

void map::clip_to_bounds( tripoint_bub_ms &p ) const
{
    clip_to_bounds( p.x(), p.y(), p.z() );
}

void map::clip_to_bounds( int &x, int &y ) const
{
    if( x < 0 ) {
        x = 0;
    } else if( x >= SEEX * my_MAPSIZE ) {
        x = SEEX * my_MAPSIZE - 1;
    }

    if( y < 0 ) {
        y = 0;
    } else if( y >= SEEY * my_MAPSIZE ) {
        y = SEEY * my_MAPSIZE - 1;
    }
}

void map::clip_to_bounds( int &x, int &y, int &z ) const
{
    clip_to_bounds( x, y );
    if( z < min_z() ) {
        z = min_z();
    } else if( z > max_z() ) {
        z = max_z();
    }
}

bool map::is_cornerfloor( const tripoint_bub_ms &p ) const
{
    if( impassable( p ) ) {
        return false;
    }
    std::set<tripoint_bub_ms> impassable_adjacent;
    for( const tripoint_bub_ms &pt : points_in_radius( p, 1 ) ) {
        if( impassable( pt ) ) {
            impassable_adjacent.insert( pt );
        }
    }
    if( !impassable_adjacent.empty() ) {
        //to check if a floor is a corner we first search if any of its diagonal adjacent points is impassable
        std::set< tripoint_bub_ms> diagonals = { p + tripoint::north_east, p + tripoint::north_west, p + tripoint::south_east, p + tripoint::south_west };
        for( const tripoint_bub_ms &impassable_diagonal : diagonals ) {
            if( impassable_adjacent.count( impassable_diagonal ) != 0 ) {
                //for every impassable diagonal found, we check if that diagonal terrain has at least two impassable neighbors that also neighbor point p
                int f = 0;
                for( const tripoint_bub_ms &l : points_in_radius( impassable_diagonal, 1 ) ) {
                    if( impassable_adjacent.count( l ) != 0 ) {
                        f++;
                    }
                    if( f > 2 ) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

int map::calc_max_populated_zlev()
{
    // cache is filled and valid, skip recalculation
    if( max_populated_zlev && max_populated_zlev->first == get_abs_sub() ) {
        return max_populated_zlev->second;
    }

    // Ground is always populated when it belongs to the resident window.
    int max_z = std::clamp( 0, min_z(), this->max_z() );

    for( int sz = max_z + 1; sz <= this->max_z(); sz++ ) {
        bool level_done = false;
        for( int sx = 0; sx < my_MAPSIZE; sx++ ) {
            for( int sy = 0; sy < my_MAPSIZE; sy++ ) {
                const submap *sm = get_submap_at_grid( tripoint_rel_sm{ sx, sy, sz } );
                if( sm == nullptr ) {
                    debugmsg( "Tried to calc max populated zlev at (%d,%d,%d) but the submap is not loaded", sx, sy,
                              sz );
                    continue;
                }
                if( !sm->is_uniform() ) {
                    max_z = sz;
                    level_done = true;
                    break;
                }
            }
            if( level_done ) {
                break;
            }
        }
    }

    max_populated_zlev = std::make_pair( get_abs_sub(), max_z );
    return max_z;
}

void map::invalidate_max_populated_zlev( int zlev )
{
    if( max_populated_zlev && max_populated_zlev->second < zlev ) {
        max_populated_zlev->second = zlev;
    }
}

bool map::has_potential_los( const tripoint_bub_ms &from, const tripoint_bub_ms &to ) const
{
    const point key = sees_cache_key( from, to );
    char cached = skew_vision_cache.get( key, -1 );
    if( cached != -1 ) {
        return cached > 0;
    }
    return true;
}

static bool is_haulable( const item &it )
{
    // Liquid cannot be picked up
    return !it.made_of_from_type( phase_id::LIQUID );
}

bool map::has_haulable_items( const tripoint_bub_ms &pos )
{
    const map_stack items = i_at( pos );
    for( const item &it : items ) {
        if( is_haulable( it ) ) {
            return true;
        }
    }
    return false;
}

std::vector<item_location> map::get_haulable_items( const tripoint_bub_ms &pos )
{
    std::vector<item_location> target_items;
    map_stack items = i_at( pos );
    target_items.reserve( items.size() );
    for( item &it : items ) {
        if( is_haulable( it ) ) {
            target_items.emplace_back( map_cursor( pos ), &it );
        }
    }
    return target_items;
}

tripoint_bub_ms drawsq_params::center() const
{
    if( view_center.raw() == tripoint::min ) {
        avatar &player_character = get_avatar();
        return player_character.pos_bub() + player_character.view_offset;
    } else {
        return view_center;
    }
}

const ter_str_id &drawsq_params::terrain_override() const
{
    return ter_override;
}

const furn_str_id &drawsq_params::furniture_override() const
{
    return furn_override;
}

namespace
{
bool is_residential_house_omt( const oter_id &om )
{
    if( !om ) {
        return false;
    }
    const std::string &id = om.id().str();
    const auto starts = [&id]( std::string_view prefix ) {
        return id.rfind( prefix, 0 ) == 0;
    };
    return starts( "house" ) || starts( "bungalow" ) || starts( "rural_house" ) ||
           starts( "duplex" ) || starts( "apart" ) || starts( "mansion" ) ||
           starts( "trailer_residential" ) || starts( "mobile_home" ) ||
           starts( "trailer_hub" ) || starts( "farm" );
}

bool is_preferred_key_surface( const furn_id &fid )
{
    static const std::array<furn_str_id, 8> surfaces = {
        furn_str_id( "f_dresser" ), furn_str_id( "f_table" ), furn_str_id( "f_table_fancy" ),
        furn_str_id( "f_coffee_table" ), furn_str_id( "f_desk" ), furn_str_id( "f_counter" ),
        furn_str_id( "f_sofa" ), furn_str_id( "f_armchair" )
    };
    for( const furn_str_id &s : surfaces ) {
        if( fid == s.id() ) {
            return true;
        }
    }
    return false;
}

item make_paired_car_key( const vehicle &veh )
{
    item key( itype_car_key_fob, calendar::start_of_cataclysm );
    key.set_var( "vehicle_lock_id", std::to_string( veh.lock_key_id ) );
    key.set_var( "vehicle_key_name", veh.name );
    return key;
}

bool place_key_in_house_bounds( map &m, const tripoint_bub_ms &bmin, const tripoint_bub_ms &bmax,
                                const item &key )
{
    std::vector<tripoint_bub_ms> preferred;
    std::vector<tripoint_bub_ms> fallback;
    const int z = bmin.z();
    for( int y = bmin.y(); y <= bmax.y(); ++y ) {
        for( int x = bmin.x(); x <= bmax.x(); ++x ) {
            const tripoint_bub_ms p( x, y, z );
            if( !m.inbounds( p ) || m.veh_at( p ) || m.is_outside( p ) ||
                !m.can_put_items_ter_furn( p ) ||
                m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOITEM, p ) ) {
                continue;
            }
            if( m.has_furn( p ) && is_preferred_key_surface( m.furn( p ) ) ) {
                preferred.push_back( p );
            } else if( m.passable( p ) ) {
                fallback.push_back( p );
            }
        }
    }
    std::vector<tripoint_bub_ms> &pool = !preferred.empty() ? preferred : fallback;
    if( pool.empty() ) {
        return false;
    }
    const tripoint_bub_ms chosen = random_entry( pool );
    m.add_item_or_charges( chosen, key );
    return true;
}

bool monster_already_has_car_key( const monster &mon )
{
    return std::any_of( mon.inv.begin(), mon.inv.end(), []( const item & it ) {
        return it.typeId() == itype_car_key_fob;
    } );
}
} // namespace

void map::try_place_paired_key_for_vehicle( vehicle &veh )
{
    if( !veh.has_electronic_lock || veh.lock_key_id == 0 || !veh.key_spawn_pending ) {
        return;
    }
    const tripoint_bub_ms vpos = veh.pos_bub( *this );

    std::vector<monster *> zombie_cands;
    for( const shared_ptr_fast<monster> &mon_sp : get_creature_tracker().get_monsters_list() ) {
        monster *mon = mon_sp.get();
        if( mon == nullptr || mon->is_dead() || mon->is_hallucination() || !mon->death_drops ||
            !mon->type->in_species( species_ZOMBIE ) || mon->posz() != vpos.z() ||
            monster_already_has_car_key( *mon ) ) {
            continue;
        }
        if( rl_dist( mon->pos_bub( *this ), vpos ) <= 48 ) {
            zombie_cands.push_back( mon );
        }
    }

    std::vector<tripoint_bub_ms> house_preferred;
    std::vector<tripoint_bub_ms> house_fallback;
    const int min_x = std::max( 0, vpos.x() - 36 );
    const int max_x = std::min( my_MAPSIZE * SEEX - 1, vpos.x() + 36 );
    const int min_y = std::max( 0, vpos.y() - 36 );
    const int max_y = std::min( my_MAPSIZE * SEEY - 1, vpos.y() + 36 );
    tripoint_abs_omt cached_omt;
    bool cached_is_house = false;
    bool has_cached = false;
    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const tripoint_bub_ms p( x, y, vpos.z() );
            const tripoint_abs_omt omt = project_to<coords::omt>( get_abs( p ) );
            if( !has_cached || omt != cached_omt ) {
                cached_omt = omt;
                cached_is_house = is_residential_house_omt( overmap_buffer.ter_existing( omt ) );
                has_cached = true;
            }
            if( !cached_is_house || veh_at( p ) || is_outside( p ) ||
                !can_put_items_ter_furn( p ) ||
                has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOITEM, p ) ) {
                continue;
            }
            if( has_furn( p ) && is_preferred_key_surface( furn( p ) ) ) {
                house_preferred.push_back( p );
            } else if( passable( p ) ) {
                house_fallback.push_back( p );
            }
        }
    }
    const bool has_house = !house_preferred.empty() || !house_fallback.empty();
    const bool has_zombie = !zombie_cands.empty();
    if( !has_house && !has_zombie ) {
        return;
    }

    const bool choose_house = has_house && ( !has_zombie || one_in( 2 ) );
    if( choose_house ) {
        std::vector<tripoint_bub_ms> &pool = !house_preferred.empty() ? house_preferred : house_fallback;
        add_item_or_charges( random_entry( pool ), make_paired_car_key( veh ) );
        veh.key_spawn_pending = false;
    } else if( has_zombie ) {
        monster *chosen = random_entry( zombie_cands );
        chosen->inv.push_back( make_paired_car_key( veh ) );
        veh.key_spawn_pending = false;
    }
}

void map::try_place_keys_for_house_area( const tripoint_abs_omt &omt_pos )
{
    if( !is_residential_house_omt( overmap_buffer.ter_existing( omt_pos ) ) ) {
        return;
    }
    const tripoint_abs_ms abs_origin = project_to<coords::ms>( omt_pos );
    const tripoint_bub_ms bmin = get_bub( abs_origin );
    const tripoint_bub_ms bmax = bmin + point( SEEX * 2 - 1, SEEY * 2 - 1 );
    if( !inbounds( bmin ) ) {
        return;
    }
    const tripoint_bub_ms center = bmin + point( SEEX, SEEY );
    for( const wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr || !wv.v->key_spawn_pending || wv.v->lock_key_id == 0 ||
            wv.pos.z() != omt_pos.z() ) {
            continue;
        }
        if( rl_dist( wv.pos, center ) <= 60 && x_in_y( 55, 100 ) ) {
            if( place_key_in_house_bounds( *this, bmin, bmax, make_paired_car_key( *wv.v ) ) ) {
                wv.v->key_spawn_pending = false;
            }
        }
    }
}

void map::try_attach_paired_key_to_monster( monster &mon )
{
    if( !mon.type->in_species( species_ZOMBIE ) || mon.is_hallucination() ||
        !mon.death_drops || monster_already_has_car_key( mon ) ) {
        return;
    }
    const tripoint_bub_ms mpos = mon.pos_bub( *this );
    for( const wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr || !wv.v->key_spawn_pending || wv.v->lock_key_id == 0 ||
            wv.pos.z() != mpos.z() ) {
            continue;
        }
        if( rl_dist( wv.pos, mpos ) <= 48 && one_in( 6 ) ) {
            mon.inv.push_back( make_paired_car_key( *wv.v ) );
            wv.v->key_spawn_pending = false;
            break;
        }
    }
}
