#include "domains/map/map_internal.h"
#include "domains/map/tinymap.h"

#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/vehicles/vpart_position.h"

tinymap::tinymap( int mapsize, bool zlev )
    : backing_map_( mapsize, zlev )
{
}

tinymap::tinymap()
    : tinymap( 2, false )
{
}

tinymap::tinymap( ccb::sim::WorldRuntime *w )
    : tinymap( 2, false )
{
    backing_map_.bind_world( w );
}

tinymap::~tinymap() = default;

void tinymap::bind_world( ccb::sim::WorldRuntime *w ) noexcept
{
    backing_map_.bind_world( w );
}

ccb::sim::WorldRuntime *tinymap::world() const noexcept
{
    return backing_map_.world();
}

// NOLINTNEXTLINE(performance-noexcept-move-constructor)
tinymap::tinymap( tinymap && ) = default;
// NOLINTNEXTLINE(performance-noexcept-move-constructor)
tinymap &tinymap::operator=( tinymap && ) = default;

map *tinymap::cast_to_map()
{
    return &backing_map_;
}

const map *tinymap::cast_to_map() const
{
    return &backing_map_;
}

ccb::sim::SubmapGridView<submap> &tinymap::grid_view()
{
    return backing_map_.grid_view();
}

const ccb::sim::SubmapGridView<submap> &tinymap::grid_view() const
{
    return backing_map_.grid_view();
}

void tinymap::cut_down_tree( tripoint_omt_ms p, point_rel_ms dir )
{
    ccb::domains::maps::cut_down_tree( backing_map_,  rebase_bub( p ), dir );
}

bool tinymap::inbounds( const tripoint_omt_ms &p ) const
{
    return backing_map_.inbounds( rebase_bub( p ) );
}

void tinymap::save( const map_simulation_regions *regions )
{
    backing_map_.save( regions );
}

void tinymap::load( const tripoint_abs_omt &w, bool update_vehicles, bool pump_events )
{
    backing_map_.load( project_to<coords::sm>( w ), update_vehicles, pump_events );
}

bool tinymap::is_main_cleanup_queued() const
{
    return backing_map_.is_main_cleanup_queued();
}

void tinymap::main_cleanup_override( bool over )
{
    backing_map_.main_cleanup_override( over );
}

void tinymap::generate( const tripoint_abs_omt &p, const time_point &when, bool save_results,
                        bool run_post_process )
{
    backing_map_.generate( p, when, save_results, run_post_process );
}

void tinymap::delete_unmerged_submaps()
{
    backing_map_.delete_unmerged_submaps();
}

void tinymap::place_spawns( const mongroup_id &group, int chance,
                            const point_omt_ms &p1, const point_omt_ms &p2, int z_level, float density,
                            bool individual, bool friendly,
                            const std::optional<std::string> &name,
                            int mission_id )
{
    backing_map_.place_spawns( group, chance, rebase_bub( p1 ), rebase_bub( p2 ), z_level, density,
                               individual, friendly, name, mission_id );
}

void tinymap::translate( const ter_id &from, const ter_id &to )
{
    ccb::domains::maps::translate( backing_map_,  from, to );
}

ter_id tinymap::ter( const tripoint_omt_ms &p ) const
{
    return backing_map_.ter( rebase_bub( p ) );
}

bool tinymap::ter_set( const tripoint_omt_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    return backing_map_.ter_set( rebase_bub( p ), new_terrain, avoid_creatures );
}

bool tinymap::has_flag_ter( ter_furn_flag flag, const tripoint_omt_ms &p ) const
{
    return backing_map_.has_flag_ter( flag, rebase_bub( p ) );
}

void tinymap::draw_line_ter( const ter_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                             bool avoid_creature )
{
    ccb::domains::maps::draw_line_ter( backing_map_,  type, rebase_bub( p1 ), rebase_bub( p2 ),
                                       avoid_creature );
}

bool tinymap::is_last_ter_wall( bool no_furn, const point_omt_ms &p,
                                const point_omt_ms &max, direction dir ) const
{
    return ccb::domains::maps::is_last_ter_wall( backing_map_,  no_furn, rebase_bub( p ),
            rebase_bub( max ), dir );
}

furn_id tinymap::furn( const point_omt_ms &p ) const
{
    return backing_map_.furn( rebase_bub( p ) );
}

furn_id tinymap::furn( const tripoint_omt_ms &p ) const
{
    return backing_map_.furn( rebase_bub( p ) );
}

bool tinymap::has_furn( const tripoint_omt_ms &p ) const
{
    return backing_map_.has_furn( rebase_bub( p ) );
}

bool tinymap::has_furn( const point_omt_ms &p ) const
{
    return backing_map_.has_furn( rebase_bub( p ) );
}

void tinymap::set( const tripoint_omt_ms &p, const ter_id &new_terrain,
                   const furn_id &new_furniture )
{
    backing_map_.set( rebase_bub( p ), new_terrain, new_furniture );
}

bool tinymap::furn_set( const tripoint_omt_ms &p, const furn_id &new_furniture, bool furn_reset,
                        bool avoid_creatures )
{
    return backing_map_.furn_set( rebase_bub( p ), new_furniture, furn_reset, avoid_creatures );
}

void tinymap::draw_line_furn( const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                              bool avoid_creatures )
{
    ccb::domains::maps::draw_line_furn( backing_map_,  type, rebase_bub( p1 ), rebase_bub( p2 ),
                                        avoid_creatures );
}

void tinymap::draw_square_furn( const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                                bool avoid_creatures )
{
    ccb::domains::maps::draw_square_furn( backing_map_,  type, rebase_bub( p1 ), rebase_bub( p2 ),
                                          avoid_creatures );
}

bool tinymap::has_flag_furn( ter_furn_flag flag, const tripoint_omt_ms &p ) const
{
    return backing_map_.has_flag_furn( flag, rebase_bub( p ) );
}

void tinymap::grow_plant( const tripoint_omt_ms &p )
{
    ccb::domains::maps::grow_plant( backing_map_,  rebase_bub( p ) );
}

computer *tinymap::add_computer( const tripoint_omt_ms &p, const std::string &name, int security )
{
    return backing_map_.add_computer( rebase_bub( p ), name, security );
}

std::string tinymap::name( const tripoint_omt_ms &p )
{
    return backing_map_.name( rebase_bub( p ) );
}

bool tinymap::impassable( const tripoint_omt_ms &p ) const
{
    return backing_map_.impassable( rebase_bub( p ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_on_zlevel() const
{
    const tripoint_range<tripoint_bub_ms> temp = backing_map_.points_on_zlevel();
    return tripoint_range<tripoint_omt_ms>( rebase_omt( temp.min() ), rebase_omt( temp.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_on_zlevel( int z ) const
{
    const tripoint_range<tripoint_bub_ms> temp = backing_map_.points_on_zlevel( z );
    return tripoint_range<tripoint_omt_ms>( rebase_omt( temp.min() ), rebase_omt( temp.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_in_rectangle(
    const tripoint_omt_ms &from, const tripoint_omt_ms &to ) const
{
    const tripoint_range<tripoint_bub_ms> preliminary_result =
        backing_map_.points_in_rectangle( rebase_bub( from ), rebase_bub( to ) );
    return tripoint_range<tripoint_omt_ms>( rebase_omt( preliminary_result.min() ),
                                            rebase_omt( preliminary_result.max() ) );
}

tripoint_range<tripoint_omt_ms> tinymap::points_in_radius(
    const tripoint_omt_ms &center, size_t radius, size_t radiusz ) const
{
    const tripoint_range<tripoint_bub_ms> preliminary_result =
        backing_map_.points_in_radius( rebase_bub( center ), radius, radiusz );
    return tripoint_range<tripoint_omt_ms>( rebase_omt( preliminary_result.min() ),
                                            rebase_omt( preliminary_result.max() ) );
}

map_stack tinymap::i_at( const tripoint_omt_ms &p )
{
    return backing_map_.i_at( rebase_bub( p ) );
}

void tinymap::spawn_item( const tripoint_omt_ms &p, const itype_id &type_id,
                          unsigned quantity, int charges,
                          const time_point &birthday, int damlevel,
                          const std::set<flag_id> &flags, const std::string &variant,
                          const std::string &faction )
{
    backing_map_.spawn_item( rebase_bub( p ), type_id, quantity, charges, birthday, damlevel, flags,
                             variant, faction );
}

std::vector<item *> tinymap::spawn_items( const tripoint_omt_ms &p,
        const std::vector<item> &new_items )
{
    return backing_map_.spawn_items( rebase_bub( p ), new_items );
}

item &tinymap::add_item( const tripoint_omt_ms &p, item new_item )
{
    return backing_map_.add_item( rebase_bub( p ), std::move( new_item ) );
}

item &tinymap::add_item_or_charges( const point_omt_ms &p, const item &obj, bool overflow )
{
    return backing_map_.add_item_or_charges(
               tripoint_bub_ms( rebase_bub( p ), backing_map_.get_abs_sub().z() ), obj, overflow );
}

std::vector<item *> tinymap::put_items_from_loc(
    const item_group_id &group_id, const tripoint_omt_ms &p, const time_point &turn )
{
    return ccb::domains::maps::put_items_from_loc( backing_map_,  group_id, rebase_bub( p ), turn );
}

item &tinymap::add_item_or_charges( const tripoint_omt_ms &pos, item obj, bool overflow )
{
    return backing_map_.add_item_or_charges( rebase_bub( pos ), std::move( obj ), overflow );
}

std::vector<item *> tinymap::place_items(
    const item_group_id &group_id, int chance, const tripoint_omt_ms &p1, const tripoint_omt_ms &p2,
    bool ongrass, const time_point &turn, int magazine, int ammo, const std::string &faction )
{
    return backing_map_.place_items( group_id, chance, rebase_bub( p1 ), rebase_bub( p2 ), ongrass,
                                     turn, magazine, ammo, faction );
}

void tinymap::add_corpse( const tripoint_omt_ms &p )
{
    ccb::domains::maps::add_corpse( backing_map_,  rebase_bub( p ) );
}

void tinymap::i_rem( const tripoint_omt_ms &p, item *it )
{
    backing_map_.i_rem( rebase_bub( p ), it );
}

void tinymap::i_clear( const tripoint_omt_ms &p )
{
    backing_map_.i_clear( rebase_bub( p ) );
}

bool tinymap::add_field( const tripoint_omt_ms &p, const field_type_id &type_id, int intensity,
                         const time_duration &age, bool hit_player )
{
    return backing_map_.add_field( rebase_bub( p ), type_id, intensity, age, hit_player );
}

void tinymap::delete_field( const tripoint_omt_ms &p, const field_type_id &field_to_remove )
{
    backing_map_.delete_field( rebase_bub( p ), field_to_remove );
}

bool tinymap::has_flag( ter_furn_flag flag, const tripoint_omt_ms &p ) const
{
    return backing_map_.has_flag( flag, rebase_bub( p ) );
}

void tinymap::destroy( const tripoint_omt_ms &p, bool silent )
{
    ccb::domains::maps::destroy( backing_map_,  rebase_bub( p ), silent );
}

const trap &tinymap::tr_at( const tripoint_omt_ms &p ) const
{
    return backing_map_.tr_at( rebase_bub( p ) );
}

void tinymap::trap_set( const tripoint_omt_ms &p, const trap_id &type )
{
    backing_map_.trap_set( rebase_bub( p ), type );
}

void tinymap::set_signage( const tripoint_omt_ms &p, const std::string &message )
{
    backing_map_.set_signage( rebase_bub( p ), message );
}

void tinymap::delete_signage( const tripoint_omt_ms &p )
{
    ccb::domains::maps::delete_signage( backing_map_,  rebase_bub( p ) );
}

VehicleList tinymap::get_vehicles()
{
    return backing_map_.get_vehicles();
}

optional_vpart_position tinymap::veh_at( const tripoint_omt_ms &p ) const
{
    return backing_map_.veh_at( rebase_bub( p ) );
}

vehicle *tinymap::add_vehicle( const vproto_id &type, const tripoint_omt_ms &p,
                               const units::angle &dir, int init_veh_fuel,
                               veh_spawn_status init_veh_status, bool merge_wrecks,
                               bool force_status )
{
    return backing_map_.add_vehicle( type, rebase_bub( p ), dir, init_veh_fuel, init_veh_status,
                                     merge_wrecks, force_status );
}

void tinymap::add_splatter_trail( const field_type_id &type, const tripoint_omt_ms &from,
                                  const tripoint_omt_ms &to )
{
    ccb::domains::maps::add_splatter_trail( backing_map_,  type, rebase_bub( from ), rebase_bub( to ) );
}

void tinymap::collapse_at( const tripoint_omt_ms &p, bool silent,
                           bool was_supporting, bool destroy_pos )
{
    ccb::domains::maps::collapse_at( backing_map_,  rebase_bub( p ), silent, was_supporting,
                                     destroy_pos );
}

tripoint_abs_sm tinymap::get_abs_sub() const
{
    return backing_map_.get_abs_sub();
}

tripoint_abs_ms tinymap::get_abs( const tripoint_omt_ms &p ) const
{
    return backing_map_.get_abs( rebase_bub( p ) );
}

tripoint_omt_ms tinymap::get_omt( const tripoint_abs_ms &p ) const
{
    return rebase_omt( backing_map_.get_bub( p ) );
}

bool tinymap::is_outside( const tripoint_omt_ms &p ) const
{
    return backing_map_.is_outside( rebase_bub( p ) );
}

bool tinymap::is_roofed( const tripoint_omt_ms &p, const bool include_vehicles ) const
{
    return ccb::domains::maps::is_roofed( backing_map_,  rebase_bub( p ), include_vehicles );
}

int tinymap::get_radiation( const tripoint_omt_ms &p ) const
{
    return ccb::domains::maps::get_radiation( backing_map_,  rebase_bub( p ) );
}

bool tinymap::has_graffiti_at( const tripoint_omt_ms &p ) const
{
    return ccb::domains::maps::has_graffiti_at( backing_map_,  rebase_bub( p ) );
}

field &tinymap::field_at( const tripoint_omt_ms &p )
{
    return backing_map_.field_at( rebase_bub( p ) );
}

maptile tinymap::maptile_at( const tripoint_omt_ms &p )
{
    return backing_map_.maptile_at( rebase_bub( p ) );
}

bool tinymap::sees_some_items( const tripoint_omt_ms &p, const tripoint_omt_ms &from ) const
{
    return ccb::domains::maps::sees_some_items( backing_map_,  rebase_bub( p ), rebase_bub( from ) );
}

void tinymap::rotate( int turns )
{
    ccb::domains::maps::rotate( backing_map_,  turns );
}

void tinymap::mirror( bool mirror_horizontal, bool mirror_vertical )
{
    ccb::domains::maps::mirror( backing_map_,  mirror_horizontal, mirror_vertical );
}

void tinymap::build_outside_cache( int zlev )
{
    ccb::domains::maps::build_outside_cache( backing_map_,  zlev );
}

void tinymap::set_abs_sub( const tripoint_abs_sm &p )
{
    backing_map_.set_abs_sub( p );
}

void tinymap::setsubmap( size_t grididx, submap *smap )
{
    backing_map_.setsubmap( grididx, smap );
}

size_t tinymap::get_nonant( const tripoint_rel_sm &gridp ) const
{
    return backing_map_.get_nonant( gridp );
}

size_t tinymap::get_nonant( const point_rel_sm &gridp ) const
{
    return backing_map_.get_nonant( gridp );
}

int tinymap::get_my_MAPSIZE() const
{
    return backing_map_.getmapsize();
}

fake_map::fake_map()
    : fake_map( ter_str_id( "t_dirt" ).id() )
{
}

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

smallmap::smallmap()
    : tinymap( 2, true )
{
}

smallmap::smallmap( ccb::sim::WorldRuntime *w )
    : tinymap( 2, true )
{
    bind_world( w );
}

smallmap::~smallmap() = default;

void smallmap::cut_down_tree( tripoint_omt_ms p, point_rel_ms dir )
{
    tinymap::cut_down_tree( p, dir );
}

small_fake_map::small_fake_map()
    : small_fake_map( ter_str_id( "t_dirt" ).id() )
{
}

small_fake_map::small_fake_map( const ter_id &ter_type )
{
    set_abs_sub( tripoint_abs_sm::zero );

    temp_submaps_.reserve(
        static_cast<std::size_t>( get_my_MAPSIZE() ) *
        static_cast<std::size_t>( get_my_MAPSIZE() ) * OVERMAP_LAYERS );
    for( int gridx = 0; gridx < get_my_MAPSIZE(); gridx++ ) {
        for( int gridy = 0; gridy < get_my_MAPSIZE(); gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                std::unique_ptr<submap> sm = std::make_unique<submap>();

                sm->set_all_ter( ter_type, true );

                setsubmap( get_nonant( tripoint_rel_sm{ gridx, gridy, gridz } ), sm.get() );

                temp_submaps_.emplace_back( std::move( sm ) );
            }
        }
    }
}

small_fake_map::~small_fake_map() = default;
