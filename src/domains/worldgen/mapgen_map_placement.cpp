#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/map/level_cache.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/power_network.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

#define dbg(x) DebugLog((x),D_MAP_GEN) << __FILE__ << ":" << __LINE__ << ": "

static const furn_str_id furn_f_toilet( "f_toilet" );
static const furn_str_id furn_f_vending_c( "f_vending_c" );
static const furn_str_id furn_f_vending_c_networked( "f_vending_c_networked" );
static const furn_str_id furn_f_vending_c_off( "f_vending_c_off" );
static const furn_str_id furn_f_vending_reinforced( "f_vending_reinforced" );
static const furn_str_id furn_f_vending_reinforced_networked( "f_vending_reinforced_networked" );
static const furn_str_id furn_f_vending_reinforced_off( "f_vending_reinforced_off" );
static const itype_id itype_glass_shard( "glass_shard" );
static const itype_id itype_water( "water" );
static const trait_id trait_NPC_STATIC_NPC( "NPC_STATIC_NPC" );
static const vpart_location_id vpart_location_structure( "structure" );
static const vproto_id vehicle_prototype_shopping_cart( "shopping_cart" );

void map::place_spawns( const mongroup_id &group, const int chance,
                        const point_bub_ms &p1, const point_bub_ms &p2, const int z_level, const float density,
                        const bool individual, const bool friendly, const std::optional<std::string> &name,
                        const int mission_id )
{
    if( !group.is_valid() ) {
        tripoint_abs_omt omt = project_to<coords::omt>( get_abs_sub() );
        omt.z() = z_level;
        overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
        if( omb != nullptr ) {
            const oter_id &oid = omb->ter( omt );
            debugmsg( "place_spawns: invalid mongroup '%s', om_terrain = '%s' (%s)", group.c_str(),
                      oid.id().c_str(), oid->get_mapgen_id().c_str() );
        } else {
            debugmsg( "place_spawns: invalid mongroup '%s'", group.c_str() );
        }
        return;
    }

    if( !ccb::sim::random::chance( world(),  chance ) ) {
        return;
    }

    float spawn_density = 1.0f;
    if( MonsterGroupManager::is_animal( group ) ) {
        spawn_density = options_manager::get_option<float>(
                            world() != nullptr ? world()->options() : nullptr,  "SPAWN_ANIMAL_DENSITY" );
    } else {
        spawn_density = options_manager::get_option<float>(
                            world() != nullptr ? world()->options() : nullptr,  "SPAWN_DENSITY" );
    }

    float multiplier = density * spawn_density;
    float thenum = individual ? 1 : ( multiplier * rng_float( world(),  10.0f, 50.0f ) );
    int num = roll_remainder( world(),  thenum );

    while( num > 0 ) {
        int tries = 10;
        point_bub_ms p;

        do {
            p = { ccb::sim::random::range( world(),  p1.x(), p2.x() ), ccb::sim::random::range( world(),  p1.y(), p2.y() ) };
            tries--;
        } while( impassable( p ) && tries > 0 );

        std::vector<MonsterGroupResult> spawn_details =
            MonsterGroupManager::GetResultFromGroup( group, &num, nullptr, false, nullptr, false, world() );
        for( const MonsterGroupResult &mgr : spawn_details ) {
            add_spawn( mgr.id, mgr.pack_size, { p, abs_sub.z() },
                       friendly, -1, mission_id, name, mgr.data );
        }
    }
}

void map::place_gas_pump( const tripoint_bub_ms &p, int charges, const itype_id &fuel_type )
{
    item fuel( fuel_type, calendar::start_of_cataclysm_for( world() ) );
    fuel.charges = charges;
    add_item( p, fuel );
    ter_set( p, ter_id( ccb::domains::items::fuel_pump_terrain( fuel ) ) );
}

void map::place_gas_pump( const tripoint_bub_ms &p, int charges )
{
    place_gas_pump( p, charges,
                    ccb::sim::random::chance( world(),  4 ) ? ccb::internal::mapgen_split::itype_diesel :
                    ccb::internal::mapgen_split::itype_gasoline );
}

void map::place_toilet( const tripoint_bub_ms &p, int charges )
{
    item water( itype_water, calendar::start_of_cataclysm_for( world() ) );
    water.charges = charges;
    add_item( p, water );
    furn_set( p, furn_f_toilet );
}

void map::place_vending( const tripoint_bub_ms &p, const item_group_id &type, bool reinforced,
                         bool lootable, bool powered, bool networked )
{
    if( !powered ) {
        if( reinforced ) {
            furn_set( p, furn_f_vending_reinforced_off );
        } else {
            furn_set( p, furn_f_vending_c_off );
        }
    } else {
        if( reinforced ) {
            if( networked ) {
                furn_set( p, furn_f_vending_reinforced_networked );
            } else {
                furn_set( p, furn_f_vending_reinforced );
            }
        } else {
            if( networked ) {
                furn_set( p, furn_f_vending_c_networked );
            } else {
                furn_set( p, furn_f_vending_c );
            }
        }
    }
    if( lootable &&
        !ccb::sim::random::chance( world(),
                                   std::max( to_days<int>( calendar::now( world() ) - calendar::start_of_cataclysm_for( world() ) ),
                                           0 ) + 4 ) ) {
        ccb::domains::maps::bash( *this,  p, 9999 );
        for( const tripoint_bub_ms &loc : points_in_radius( p, 1 ) ) {
            if( ccb::sim::random::chance( world(),  4 ) ) {
                spawn_item( loc, itype_glass_shard, ccb::sim::random::range( world(),  1, 25 ) );
            }
        }
    } else {
        place_items( type, 100, p, p, false, calendar::start_of_cataclysm_for( world() ) );
    }
}

character_id map::place_npc( const point_bub_ms &p, const string_id<npc_template> &type )
{
    shared_ptr_fast<npc> temp = make_shared_fast<npc>();
    temp->bind_world( world() );
    temp->normalize();
    temp->load_npc_template( type );
    temp->spawn_at_precise( get_abs( { p, abs_sub.z() } ) );
    temp->toggle_trait( trait_NPC_STATIC_NPC );
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->insert_npc( temp );
    }
    return temp->getID();
}

void map::apply_faction_ownership( const point_bub_ms &p1, const point_bub_ms &p2,
                                   const faction_id &id )
{
    for( const tripoint_bub_ms &p : points_in_rectangle( tripoint_bub_ms( p1, abs_sub.z() ),
            tripoint_bub_ms( p2, abs_sub.z() ) ) ) {
        map_stack items = i_at( p.xy() );
        for( item &elem : items ) {
            elem.set_owner( id );
        }
        vehicle *source_veh = veh_pointer_or_null( veh_at( p ) );
        if( source_veh ) {
            if( !source_veh->has_owner() ) {
                source_veh->set_owner( id );
            }
        }
    }
}

namespace
{
std::optional<computer> detached_null_computer;

void spawn_extra_category_items( map &m, const item_group_id &group_id, const int chance,
                                 const time_point &turn, const item &itm,
                                 const float item_cat_spawn_rate, const tripoint_bub_ms &p,
                                 std::vector<item *> &res )
{
    Item_list extra_spawn = item_group::items_from( group_id, turn, spawn_flags::use_spawn_rate,
                            m.world() );
    extra_spawn.erase( std::remove_if( extra_spawn.begin(), extra_spawn.end(), [&itm]( item & it ) {
        return ccb::domains::items::get_category_of_contents( it ) !=
               ccb::domains::items::get_category_of_contents( itm );
    } ), extra_spawn.end() );

    for( int j = 0; j < item_cat_spawn_rate; j++ ) {
        for( const item &it : extra_spawn ) {
            if( ccb::sim::random::range( m.world(), 1, 100 ) <= chance ) {
                item &placed = m.add_item_or_charges( p, it );
                if( !placed.is_null() ) {
                    res.push_back( &placed );
                }
            }
        }
    }
}

void place_group_items_once( map &m, const item_group_id &group_id, const int chance,
                             const tripoint_bub_ms &p1, const tripoint_bub_ms &p2,
                             const bool ongrass, const time_point &turn,
                             std::vector<item *> &res )
{
    int tries = 0;
    auto is_invalid_terrain = [&m, ongrass]( const tripoint_bub_ms & p ) {
        const ter_t &terrain = m.ter( p ).obj();
        return terrain.movecost == 0 &&
               !terrain.has_flag( ter_furn_flag::TFLAG_PLACE_ITEM ) &&
               !ongrass &&
               !terrain.has_flag( ter_furn_flag::TFLAG_FLAT );
    };

    tripoint_bub_ms p;
    do {
        p.x() = ccb::sim::random::range( m.world(), p1.x(), p2.x() );
        p.y() = ccb::sim::random::range( m.world(), p1.y(), p2.y() );
        p.z() = ccb::sim::random::range( m.world(), p1.z(), p2.z() );
        tries++;
    } while( is_invalid_terrain( p ) && tries < 20 );
    if( tries >= 20 ) {
        return;
    }

    auto add_res_itm = [&m, &p, &res]( const item & itm ) {
        item &it = m.add_item_or_charges( p, itm );
        if( !it.is_null() ) {
            res.push_back( &it );
        }
    };

    for( const item &itm : item_group::items_from( group_id, turn, spawn_flags::use_spawn_rate,
            m.world() ) ) {
        const float item_cat_spawn_rate = std::max( 0.0f,
                                          ccb::domains::maps::item_category_spawn_rate( m, itm ) );
        if( item_cat_spawn_rate == 0.0f ) {
            continue;
        }
        if( item_cat_spawn_rate < 1.0f ) {
            if( rng_float( m.world(), 0.0f, 1.0f ) <= item_cat_spawn_rate ) {
                add_res_itm( itm );
            }
            continue;
        }
        add_res_itm( itm );
        if( item_cat_spawn_rate > 1.0f ) {
            spawn_extra_category_items( m, group_id, chance, turn, itm, item_cat_spawn_rate, p, res );
        }
    }
}

bool try_merge_overlapping_wreck( map &map_self, vehicle &first_veh, vehicle &veh_to_add )
{
    std::unique_ptr<RemovePartHandler> handler_ptr;
    bool did_merge = false;
    const std::set<tripoint_abs_ms> first_points = first_veh.get_points( true );
    for( const tripoint_abs_ms &map_pos : first_points ) {
        std::vector<vehicle_part *> parts_to_move = veh_to_add.get_parts_at( map_pos, "",
                part_status_flag::any );
        if( parts_to_move.empty() ) {
            continue;
        }
        std::vector<vehicle_part *> first_veh_parts = first_veh.get_parts_at( map_pos, "",
                part_status_flag::any );
        if( first_veh_parts.empty() || first_veh_parts.front()->is_fake ) {
            continue;
        }
        if( !map_self.inbounds( map_pos ) ) {
            debugmsg( "Existing vehicle %s (%s; origin %s; rot %g) and "
                      "new vehicle %s (%s; origin %s; rot %g) "
                      "out of map bounds at %s",
                      first_veh.name, first_veh.type.str(),
                      first_veh.pos_abs().to_string(),
                      to_degrees( first_veh.turn_dir ),
                      veh_to_add.name, veh_to_add.type.str(),
                      veh_to_add.pos_abs().to_string(),
                      to_degrees( veh_to_add.turn_dir ),
                      map_self.get_bub( map_pos ).to_string() );
        }
        const tripoint_rel_ms target_point = first_veh_parts.front()->mount_pos3();
        std::vector<tripoint_rel_ms> source_points;
        for( const vehicle_part *vp : parts_to_move ) {
            if( vp->removed || vp->is_fake ) {
                continue;
            }
            const tripoint_rel_ms src_pt = vp->mount_pos3();
            if( std::find( source_points.begin(), source_points.end(), src_pt ) ==
                source_points.end() ) {
                source_points.push_back( src_pt );
            }
            const vpart_info &vpi = vp->info();
            const ret_val<void> valid_mount =
                ccb::domains::vehicles::topology::can_mount( first_veh, target_point, vpi );
            if( valid_mount.success() ) {
                ccb::domains::vehicles::topology::install_part(
                    first_veh, map_self, target_point, vehicle_part( *vp ) );
            }
        }
        if( !handler_ptr && ( map_self.world() == nullptr || !map_self.is_reality_bubble() ) ) {
            handler_ptr = std::make_unique<MapgenRemovePartHandler>( map_self );
        }
        std::set<int> parts_to_check;
        for( const tripoint_rel_ms &source_point : source_points ) {
            for( const int idx : veh_to_add.parts_at_relative( source_point, true ) ) {
                parts_to_check.insert( idx );
            }
        }
        for( std::set<int>::const_reverse_iterator it = parts_to_check.rbegin();
             it != parts_to_check.rend(); ++it ) {
            vehicle_part &vp = veh_to_add.part( *it );
            if( handler_ptr ) {
                ccb::domains::vehicles::topology::remove_part( veh_to_add, vp, *handler_ptr );
            } else {
                DefaultRemovePartHandler default_handler( map_self );
                ccb::domains::vehicles::topology::remove_part( veh_to_add, vp, default_handler );
            }
        }
        if( !parts_to_check.empty() ) {
            did_merge = true;
            ccb::domains::vehicles::topology::find_and_split_vehicles(
                veh_to_add, map_self, parts_to_check );
        }
    }
    return did_merge;
}

int total_veh_parts( const vehicle &veh )
{
    int count = 0;
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        ( void )vpr;
        ++count;
    }
    return count;
}
} // namespace

std::vector<item *> map::place_items(
    const item_group_id &group_id, const int chance, const tripoint_bub_ms &p1,
    const tripoint_bub_ms &p2, const bool ongrass, const time_point &turn, const int magazine,
    const int ammo, const std::string &faction )
{
    std::vector<item *> res;

    if( chance > 100 || chance <= 0 ) {
        debugmsg( "map::place_items() called with an invalid chance (%d)", chance );
        return res;
    }
    if( !item_group::group_is_defined( group_id ) ) {
        const tripoint_abs_omt omt = project_to<coords::omt>( get_abs_sub() );
        overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
        if( omb != nullptr ) {
            const oter_id &oid = omb->ter( omt );
            debugmsg( "place_items: invalid item group '%s', om_terrain = '%s' (%s)",
                      group_id.c_str(), oid.id().c_str(), oid->get_mapgen_id().c_str() );
        } else {
            debugmsg( "place_items: invalid item group '%s'", group_id.c_str() );
        }
        return res;
    }

    const float spawn_rate = std::max( options_manager::get_option<float>(
                                           world() != nullptr ? world()->options() : nullptr,
                                           "ITEM_SPAWNRATE" ), 1.0f );
    const int spawn_count = roll_remainder( world(),  chance * spawn_rate / 100.0f );
    for( int i = 0; i < spawn_count; i++ ) {
        place_group_items_once( *this, group_id, chance, p1, p2, ongrass, turn, res );
    }
    for( item *e : res ) {
        if( e->is_tool() || e->is_gun() || e->is_magazine() ) {
            const std::vector<itype_id> well_defaults = ccb::domains::items::magazines_default( *( e ) );
            const bool is_multi_well = well_defaults.size() > 1;
            bool roll_mag = ccb::sim::random::range( world(),  0, 99 ) < magazine &&
                            !ccb::domains::items::magazine_integral( *( e ) );
            if( !is_multi_well ) {
                roll_mag = roll_mag && !ccb::domains::items::magazine_current( *( e ) );
            }
            const bool roll_ammo = ccb::sim::random::range( world(),  0, 99 ) < ammo;
            if( is_multi_well ) {
                ccb::domains::items::dress_magazine_wells( *( e ),  roll_mag, roll_ammo );
            } else {
                if( roll_mag && ccb::domains::items::magazine_default( *( e ) ) ) {
                    e->put_in( item( ccb::domains::items::magazine_default( *( e ) ),
                                     ccb::domains::items::birthday( *( e ) ) ), pocket_type::MAGAZINE_WELL );
                }
                if( roll_ammo && e->ammo_default() && e->ammo_remaining() == 0 ) {
                    e->ammo_set( e->ammo_default() );
                }
            }
        }

        ccb::domains::items::randomize_rot( *( e ), turn, world() );
        ccb::domains::items::preserve_location( *( e ),  project_to<coords::ms>( get_abs_sub() ) );
        e->set_owner( faction_id( faction ) );
    }
    return res;
}

std::vector<item *> ccb::domains::maps::put_items_from_loc( map &map_self,
        const item_group_id &group_id,
        const tripoint_bub_ms &p,
        const time_point &turn )
{
    const time_point resolved_turn = ( turn == calendar::before_time_starts ) ?
                                     calendar::start_of_cataclysm_for( map_self.world() ) : turn;
    const std::vector<item> items =
        item_group::items_from( group_id, resolved_turn, spawn_flags::use_spawn_rate, map_self.world() );
    return map_self.spawn_items( p, items );
}

void map::add_spawn( const MonsterGroupResult &spawn_details, const tripoint_bub_ms &p )
{
    add_spawn( spawn_details.id, spawn_details.pack_size, p, false, -1, -1, std::nullopt,
               spawn_details.data );
}

void map::add_spawn( const mtype_id &type, int count, const tripoint_bub_ms &p, bool friendly,
                     int faction_id, int mission_id, const std::optional<std::string> &name )
{
    add_spawn( type, count, p, friendly, faction_id, mission_id, name, spawn_data() );
}

void map::add_spawn(
    const mtype_id &type, int count, const tripoint_bub_ms &p, bool friendly, int faction_id,
    int mission_id, const std::optional<std::string> &name, const spawn_data &data )
{
    if( p.x() < 0 || p.x() >= SEEX * grid_view_.mapsize() || p.y() < 0 ||
        p.y() >= SEEY * grid_view_.mapsize() ) {
        debugmsg( "Out of bounds add_spawn(%s, %d, %d, %d)", type.c_str(), count, p.x(), p.y() );
        return;
    }
    point_sm_ms offset;
    submap *place_on_submap = get_submap_at( p, offset );
    if( place_on_submap == nullptr ) {
        debugmsg( "Tried to add spawn at (%d,%d) but the submap is not loaded", offset.x(), offset.y() );
        return;
    }

    if( !place_on_submap ) {
        debugmsg( "centadodecamonant doesn't exist in grid; within add_spawn(%s, %d, %d, %d, %d)",
                  type.c_str(), count, p.x(), p.y(), p.z() );
        return;
    }
    if( MonsterGroupManager::monster_is_blacklisted( type ) ) {
        return;
    }
    place_on_submap->spawns.emplace_back( type, count, offset, faction_id, mission_id, friendly, name,
                                          data );
}

vehicle *map::add_vehicle( const vproto_id &type, const tripoint_bub_ms &p,
                           const units::angle &dir,
                           const int veh_fuel, veh_spawn_status init_veh_status, const bool merge_wrecks,
                           const bool force_status )
{
    if( !type.is_valid() ) {
        debugmsg( "Nonexistent vehicle type: \"%s\"", type.c_str() );
        return nullptr;
    }
    if( !inbounds( p ) ) {
        dbg( D_WARNING ) << string_format( "Out of bounds add_vehicle t=%s d=%f p=%d,%d,%d",
                                           type.c_str(), to_degrees( dir ), p.x(), p.y(), p.z() );
        return nullptr;
    }
    ccb::domains::maps::materialize_deferred_at_bub( *this, p );

    std::unique_ptr<vehicle> veh = std::make_unique<vehicle>( type );
    veh->bind_world( world() );
    tripoint_bub_ms p_ms( p );
    tripoint_bub_sm quotient;
    point_sm_ms remainder;
    std::tie( quotient, remainder ) = coords::project_remain<coords::sm>( p_ms );
    veh->sm_pos = abs_sub.xy() + rebase_rel( quotient );
    veh->pos = remainder;
    veh->init_state( *this, veh_fuel, init_veh_status, force_status );
    veh->place_spawn_items( *this );
    veh->face.init( dir );
    veh->turn_dir = dir;
    ccb::domains::vehicles::topology::precalc_mounts( *( veh ),  0, dir, point_rel_ms::zero );

    std::unique_ptr<vehicle> placed_vehicle_up =
        ccb::domains::maps::add_vehicle_to_map( *this,  std::move( veh ), merge_wrecks );
    vehicle *placed_vehicle = placed_vehicle_up.get();

    if( placed_vehicle != nullptr ) {
        submap *place_on_submap = get_submap_at_grid( placed_vehicle->sm_pos - abs_sub.xy() );
        if( place_on_submap == nullptr ) {
            debugmsg( "Tried to add vehicle at %s but the submap is not loaded",
                      placed_vehicle->sm_pos.to_string() );
            return placed_vehicle;
        }
        place_on_submap->ensure_nonuniform();
        place_on_submap->vehicles.push_back( std::move( placed_vehicle_up ) );
        ccb::domains::maps::invalidate_max_populated_zlev( *this,  p.z() );

        level_cache &ch = get_cache( placed_vehicle->sm_pos.z() );
        ch.vehicle_list.insert( placed_vehicle );
        ccb::domains::vehicles::sleep::sync_level_cache_vehicle_lists( ch, *placed_vehicle );
        ccb::domains::maps::add_vehicle_to_cache( *this,  placed_vehicle );
        cache_state_.appliance_power_dirty = true;
        if( world() != nullptr && world()->power_networks() != nullptr ) {
            world()->power_networks()->mark_topology_dirty();
        }

        ccb::domains::maps::rebuild_vehicle_level_caches( *this );
        set_pathfinding_cache_dirty( p.z() );
        placed_vehicle->place_zones( *this );
        if( !force_status ) {
            try_place_paired_key_for_vehicle( *placed_vehicle );
        }
    }
    return placed_vehicle;
}

std::unique_ptr<vehicle> ccb::domains::maps::add_vehicle_to_map( map &map_self,
        std::unique_ptr<vehicle> veh_to_add, const bool merge_wrecks )
{
    std::vector<int> frame_indices = veh_to_add->all_parts_at_location( vpart_location_structure );
    const bool can_float = size( veh_to_add->get_avail_parts( "FLOATS" ) ) > 2;
    bool needs_smashing = false;

    for( std::vector<int>::const_iterator part = frame_indices.begin();
         part != frame_indices.end(); part++ ) {
        const tripoint_bub_ms p = veh_to_add->bub_part_pos( map_self, *part );

        if( veh_to_add->part( *part ).is_fake ) {
            continue;
        }
        if( map_self.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p ) && !can_float ) {
            return nullptr;
        }

        if( veh_to_add->type == vehicle_prototype_shopping_cart ) {
            if( map_self.veh_at( p ) || map_self.impassable( p ) ) {
                return nullptr;
            }
        }

        vehicle *const first_veh = veh_pointer_or_null( map_self.veh_at( p ) );
        if( first_veh != nullptr && first_veh->type != vehicle_prototype_shopping_cart ) {
            if( !merge_wrecks ) {
                return nullptr;
            }

            if( frame_indices.size() + first_veh->all_parts_at_location( vpart_location_structure ).size() >
                200 ) {
                return nullptr;
            }

            const int parts_before_merge = total_veh_parts( *veh_to_add );
            if( try_merge_overlapping_wreck( map_self, *first_veh, *veh_to_add ) ) {
                ccb::domains::vehicles::collision::smash( *( first_veh ),  map_self );
                ccb::domains::maps::remove_vehicle_from_cache(
                    map_self, veh_to_add.get(), map_self.min_z(), map_self.max_z() );
                ccb::domains::maps::rebuild_vehicle_level_caches( map_self );
                const int parts_after_merge = total_veh_parts( *veh_to_add );
                if( parts_after_merge == 0 || parts_after_merge >= parts_before_merge ) {
                    return nullptr;
                }
                std::unique_ptr<vehicle> new_veh = ccb::domains::maps::add_vehicle_to_map( map_self,
                                                   std::move( veh_to_add ), true );
                if( new_veh != nullptr ) {
                    ccb::domains::vehicles::collision::smash( *( new_veh ),  map_self );
                    return new_veh;
                }
                return nullptr;
            }
        } else if( map_self.impassable( p ) ) {
            if( !merge_wrecks ) {
                return nullptr;
            }

            ccb::domains::maps::destroy( map_self,  p, true );

            if( map_self.impassable( p ) ) {
                return nullptr;
            }

            needs_smashing = true;
        }
    }

    if( needs_smashing ) {
        ccb::domains::vehicles::collision::smash( *( veh_to_add ),  map_self );
    }

    veh_to_add->refresh();
    return veh_to_add;
}

computer *map::add_computer( const tripoint_bub_ms &p, const std::string &name, int security )
{
    furn_set( p, ccb::internal::mapgen_split::furn_f_console );
    point_sm_ms l;
    submap *const place_on_submap = get_submap_at( p, l );
    if( place_on_submap == nullptr ) {
        debugmsg( "Tried to add computer at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        if( world() != nullptr ) {
            auto slot_comp = std::make_shared<computer>( name, security, *this, p );
            world()->set_domain_slot( ccb::sim::WorldDomainSlot::map_null_computer, slot_comp );
            return slot_comp.get();
        }
        detached_null_computer.emplace( name, security, *this, p );
        return &*detached_null_computer;
    }
    place_on_submap->set_computer( l, computer( name, security, *this, p ) );
    return place_on_submap->get_computer( l );
}
