#include "domains/worldgen/mapgen_atlas_sites.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "item.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_hvac_climate.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/worldgen/weather_gen.h"

static const furn_str_id furn_f_rack( "f_rack" );
static const furn_str_id furn_f_table( "f_table" );
static const itype_id itype_atlas_hvac_remote( "atlas_hvac_remote" );
static const itype_id itype_atlas_split_hvac_indoor( "atlas_split_hvac_indoor" );
static const itype_id itype_pipe( "pipe" );
static const std::string flag_APPLIANCE( "APPLIANCE" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_linoleum_gray( "t_linoleum_gray" );
static const ter_str_id ter_t_linoleum_white( "t_linoleum_white" );
static const ter_str_id ter_t_null( "t_null" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_wall_wood( "t_wall_wood" );
static const ter_str_id ter_t_zebra( "t_zebra" );
static const vpart_id vpart_atlas_split_hvac_indoor( "atlas_split_hvac_indoor" );
static const vpart_id vpart_atlas_split_hvac_outdoor( "atlas_split_hvac_outdoor" );
static const vproto_id vehicle_prototype_none( "none" );

namespace
{

struct regional_site_style {
    ter_str_id siding;
    ter_str_id barn_siding;
    ter_str_id diner_floor;
    furn_str_id farm_storage;
    furn_str_id diner_table;
};

const regional_site_style &site_style_at( point_abs_ms pos )
{
    static const regional_site_style northern = {
        ter_str_id( "t_wood_wall_gray" ), ter_str_id( "t_wood_wall_gray" ),
        ter_str_id( "t_linoleum_white" ), furn_str_id( "f_rack_wood" ),
        furn_str_id( "f_table" )
    };
    static const regional_site_style pacific = {
        ter_str_id( "t_wood_wall_brown" ), ter_str_id( "t_wood_wall_brown" ),
        ter_str_id( "t_linoleum_gray" ), furn_str_id( "f_rack_wood" ),
        furn_str_id( "f_table_fancy" )
    };
    static const regional_site_style prairie = {
        ter_str_id( "t_wood_wall_r" ), ter_str_id( "t_wood_wall_r" ),
        ter_str_id( "t_linoleum_gray" ), furn_str_id( "f_rack" ),
        furn_str_id( "f_table" )
    };
    static const regional_site_style southern = {
        ter_str_id( "t_wood_wall_w" ), ter_str_id( "t_wood_wall_w" ),
        ter_str_id( "t_linoleum_white" ), furn_str_id( "f_rack_wood" ),
        furn_str_id( "f_table_fancy" )
    };
    static const regional_site_style southwest = {
        ter_str_id( "t_adobe_brick_wall" ), ter_str_id( "t_adobe_brick_wall" ),
        ter_str_id( "t_linoleum_gray" ), furn_str_id( "f_rack_wood" ),
        furn_str_id( "f_table" )
    };
    static const regional_site_style eastern = {
        ter_str_id( "t_brick_wall" ), ter_str_id( "t_wood_wall_r" ),
        ter_str_id( "t_linoleum_white" ), furn_str_id( "f_rack" ),
        furn_str_id( "f_table_fancy" )
    };
    const std::string_view region = north_america::jurisdiction_at( pos );
    const overmap_special_id house = north_america::regional_house_for( region );
    const std::string_view name = house.str();
    if( name == "house_regional_adobe" || name == "house_regional_mexican_patio" ) {
        return southwest;
    }
    if( name == "house_regional_craftsman" ) {
        return pacific;
    }
    if( name == "house_regional_shotgun" || region == "US-FL" ) {
        return southern;
    }
    if( name == "house_regional_prairie" || name == "house_regional_ranch" ) {
        return prairie;
    }
    if( name == "house_regional_cape_cod" || name == "house_regional_quebec" ) {
        return northern;
    }
    return eastern;
}

bool place_unowned_hvac_appliance( map &here, const tripoint_bub_ms &p, const vpart_id &vpart,
                                   const std::optional<item> &base = std::nullopt )
{
    const vpart_info &vpinfo = vpart.obj();
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, p, 0_degrees, 0,
                                     veh_spawn_status::UNDAMAGED );
    if( veh == nullptr ) {
        return false;
    }
    veh->add_tag( flag_APPLIANCE );
    int partnum = -1;
    if( base ) {
        item copied = *base;
        if( vpinfo.base_item != copied.typeId() ) {
            copied.convert( vpinfo.base_item );
        }
        partnum = ccb::domains::vehicles::topology::install_part(
                      *veh, here, point_rel_ms::zero, vpart, std::move( copied ) );
    } else {
        partnum = ccb::domains::vehicles::topology::install_part(
                      *veh, here, point_rel_ms::zero, vpart );
    }
    if( partnum == -1 ) {
        here.destroy_vehicle( veh );
        return false;
    }
    veh->name = vpart->name();
    veh->last_update = calendar::now( here.world() );
    ccb::domains::maps::add_vehicle_to_cache( here, veh );

    std::unordered_set<const vehicle *> connected_vehicles;
    for( const tripoint_bub_ms &trip : here.points_in_radius( p, 1 ) ) {
        const optional_vpart_position vp = here.veh_at( trip );
        if( !vp ) {
            continue;
        }
        vehicle &veh_target = vp->vehicle();
        if( !veh_target.has_tag( flag_APPLIANCE ) ) {
            continue;
        }
        if( veh->is_powergrid() && veh_target.is_powergrid() &&
            ccb::domains::vehicles::topology::merge_appliance_into_grid( *veh, &here, veh_target ) ) {
            continue;
        }
        if( connected_vehicles.find( &veh_target ) == connected_vehicles.end() ) {
            ccb::domains::vehicles::topology::connect( *veh, &here, p, trip );
            connected_vehicles.insert( &veh_target );
        }
    }
    ccb::domains::vehicles::topology::part_removal_cleanup( *veh, here );
    return true;
}

bool is_hvac_clear_tile( map &here, const tripoint_bub_ms &p )
{
    return here.passable( p ) && !ccb::domains::maps::is_open_air( here, p ) &&
           !here.has_furn( p ) && !here.veh_at( p ) && here.i_at( p ).empty() &&
           !here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, p ) &&
           !here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, p );
}

bool try_install_hvac_on_wall( map &here, const tripoint_bub_ms &in )
{
    for( const point &step : {
             point::north, point::east, point::south, point::west
         } ) {
        const tripoint_bub_ms wall = in + step;
        const tripoint_bub_ms out = wall + step;
        if( ( !here.has_flag_ter( ter_furn_flag::TFLAG_WALL, wall ) &&
              !here.has_flag_ter( ter_furn_flag::TFLAG_WINDOW, wall ) ) ||
            is_hvac_indoors( here, out ) || !is_hvac_clear_tile( here, out ) ||
            here.has_flag_ter( ter_furn_flag::TFLAG_ROAD, out ) ||
            here.has_flag_ter( ter_furn_flag::TFLAG_DOOR, out ) ) {
            continue;
        }
        if( !place_unowned_hvac_appliance( here, out, vpart_atlas_split_hvac_outdoor ) ) {
            continue;
        }
        item head( itype_atlas_split_hvac_indoor );
        set_hvac_link( head, here.get_abs( out ), itype_pipe, 1 );
        if( place_unowned_hvac_appliance( here, in, vpart_atlas_split_hvac_indoor, head ) ) {
            return true;
        }
        if( const optional_vpart_position placed = here.veh_at( out ) ) {
            here.destroy_vehicle( &placed->vehicle() );
        }
    }
    return false;
}

std::optional<tripoint_bub_ms> install_atlas_hvac( mapgendata &dat, double economic_adjustment )
{
    if( !north_america::active( dat.m.world() ) ) {
        return std::nullopt;
    }
    const tripoint_abs_ms absolute = project_to<coords::ms>( dat.pos() );
    const auto climate = dat.region.get_settings_weather().climate_at( dat.m.world(), absolute );
    if( !climate ) {
        return std::nullopt;
    }
    double summer = 0;
    for( int month = 5; month <= 7; ++month ) {
        summer += ( climate->months[month].high_c + climate->months[month].low_c ) / 6;
    }
    const double hot_climate = std::clamp( ( 29 - summer ) / 8, 0.0, 1.0 );
    const int chance = std::clamp( static_cast<int>( 4 + 6 * ( summer - 13 ) +
                                   economic_adjustment * hot_climate ), 3, 98 );
    if( ccb::sim::random::range( dat.m.world(), 1, 100 ) > chance ) {
        return std::nullopt;
    }
    if( !vpart_atlas_split_hvac_indoor.is_valid() || !vpart_atlas_split_hvac_outdoor.is_valid() ) {
        return std::nullopt;
    }
    map &here = dat.m;
    for( int y = 2; y < 2 * SEEY - 2; ++y ) {
        for( int x = 2; x < 2 * SEEX - 2; ++x ) {
            const tripoint_bub_ms in( x, y, dat.zlevel() );
            if( is_hvac_indoors( here, in ) && is_hvac_clear_tile( here, in ) &&
                try_install_hvac_on_wall( here, in ) ) {
                return in;
            }
        }
    }
    return std::nullopt;
}

void apply_regional_site_style( map &here, const point_bub_ms &p,
                                const regional_site_style &style, bool diner, bool farm,
                                bool barn )
{
    const ter_id ground = here.ter( p );
    if( ground == ter_t_wall_wood ) {
        here.ter_set( p, ( barn ? style.barn_siding : style.siding ).id() );
    } else if( diner && ( ground == ter_t_linoleum_white || ground == ter_t_linoleum_gray ) ) {
        here.ter_set( p, style.diner_floor.id() );
    }
    if( farm && here.furn( p ) == furn_f_rack ) {
        here.furn_set( p, style.farm_storage.id() );
    } else if( diner && here.furn( p ) == furn_f_table ) {
        here.furn_set( p, style.diner_table.id() );
    }
}

bool is_rural_farm_site( std::string_view id )
{
    const auto starts = [id]( std::string_view prefix ) {
        return id.rfind( prefix, 0 ) == 0;
    };
    return starts( "2farm_" ) || starts( "farm_" ) || starts( "dairy_farm_" ) ||
           starts( "house_farm" ) || starts( "rural_house" ) || starts( "desolatebarn" ) ||
           starts( "barn_aban" ) || starts( "cabin_aban" ) || starts( "orchard_processing" ) ||
           starts( "orchard_stall" ) || starts( "rural_church" ) || starts( "sugar_house" ) ||
           starts( "2silos" ) || starts( "coop_chicken" );
}

bool is_rural_barn_structure( std::string_view id )
{
    const auto starts = [id]( std::string_view prefix ) {
        return id.rfind( prefix, 0 ) == 0;
    };
    return starts( "2farm_3" ) || starts( "2farm_4" ) || starts( "2farm_6" ) ||
           starts( "2farm_7" ) || starts( "2farm_8" ) || starts( "2farm_roof_3" ) ||
           starts( "2farm_roof_4" ) || starts( "farm_3" ) || starts( "farm_horse_stable" ) ||
           starts( "farm_horse_carriage" ) || starts( "dairy_farm_" ) ||
           starts( "farm_dairy_twd_" ) || starts( "desolatebarn" ) || starts( "barn_aban" ) ||
           starts( "coop_chicken" );
}

bool try_plant_atlas_street_tree( map &here, const mapgendata &dat, const point_abs_ms &origin,
                                  const point_bub_ms &p, int width, int height,
                                  std::optional<ter_id> &street_tree )
{
    const ter_id ground = here.ter( p );
    if( ( ground != ter_t_sidewalk && ground != ter_t_grass ) ||
        here.has_furn( p ) || !here.i_at( p ).empty() ) {
        return true;
    }
    for( const point &inward : {
             point::north, point::east, point::south, point::west
         } ) {
        const point along( -inward.y, inward.x );
        const point curb = p.raw() + inward * 3;
        const point_abs_ms abs_pos = origin + p.raw();
        const int spacing = inward.x == 0 ? abs_pos.x() : abs_pos.y();
        const int spacing_offset = inward.x == 0 ? abs_pos.y() : abs_pos.x();
        const int planting_index = spacing + spacing_offset * 3;
        if( ( planting_index % 13 + 13 ) % 13 != 6 || curb.x < 0 || curb.x >= width ||
            curb.y < 0 || curb.y >= height || p.x() < 2 || p.x() >= width - 2 ||
            p.y() < 2 || p.y() >= height - 2 ) {
            continue;
        }
        const point_bub_ms edge( curb );
        if( here.ter( p + inward ) == ter_t_sidewalk &&
            here.ter( p + inward * 2 ) == ter_t_sidewalk &&
            here.ter( p + inward + along * 2 ) == ter_t_sidewalk &&
            here.ter( p + inward - along * 2 ) == ter_t_sidewalk &&
            here.has_flag_ter( ter_furn_flag::TFLAG_ROAD, edge ) && here.ter( edge ) != ter_t_zebra ) {
            if( !street_tree ) {
                street_tree = north_america::street_tree_at( dat.pos().xy() );
            }
            if( *street_tree == ter_t_null ) {
                return false;
            }
            here.ter_set( p, *street_tree );
            break;
        }
    }
    return true;
}

} // namespace

void map::generate_atlas_tower_floor( const tripoint_abs_omt &p )
{
    restore_on_out_of_scope generation_mode( cache_state_.mapgen_in_progress );
    cache_state_.mapgen_in_progress = true;
    cache_state_.vertical_origin = p.z();
    grid_view_ = ccb::sim::SubmapGridView<submap>(
                     grid_view_.mapsize(), grid_view_.zlevels(), min_z(), max_z(), SEEX, SEEY );
    const tripoint_abs_sm base = project_to<coords::sm>( p );
    set_abs_sub( base );
    const int mapsize = grid_view_.mapsize();
    std::vector<std::unique_ptr<submap>> scratch;
    for( int y = 0; y < mapsize; ++y ) {
        for( int x = 0; x < mapsize; ++x ) {
            auto tile = std::make_unique<submap>();
            tile->set_all_ter( ter_t_open_air, true );
            setsubmap( get_nonant( tripoint_rel_sm( x, y, p.z() ) ), tile.get() );
            scratch.push_back( std::move( tile ) );
        }
    }

    mapgendata dat( p, *this, 1.0f, calendar::now( world() ), nullptr );
    ccb::domains::maps::draw_map( *this, dat );
    if( world() != nullptr ) {
        set_queued_points( *world() );
    }
    for( int y = 0; y < mapsize; ++y ) {
        for( int x = 0; x < mapsize; ++x ) {
            auto &tile = scratch[y * mapsize + x];
            tile->last_touched = calendar::now( world() );
            if( x < 2 && y < 2 && !submaps().submap_exists( base + point( x, y ) ) ) {
                submaps().add_submap( base + point( x, y ), tile );
            }
        }
    }
    std::fill( grid_view_.raw_grid().begin(), grid_view_.raw_grid().end(), nullptr );
}

namespace ccb::internal::mapgen_split
{

void place_atlas_hvac( mapgendata &dat, std::string_view id )
{
    if( dat.zlevel() < 0 ) {
        return;
    }
    const auto starts = [id]( std::string_view prefix ) {
        return id.rfind( prefix, 0 ) == 0;
    };
    const bool upscale = starts( "mansion" ) || starts( "hotel" ) || starts( "office_tower" ) ||
                         starts( "office_skyscraper" );
    const bool modest = starts( "trailer_residential" ) || starts( "mobile_home" ) ||
                        starts( "trailer_hub" );
    if( !upscale && !modest && !starts( "house" ) && !starts( "bungalow" ) &&
        !starts( "rural_house" ) && !starts( "house_farm" ) && !starts( "farm_2" ) &&
        !starts( "duplex" ) && !starts( "apart" ) &&
        !starts( "office" ) && !starts( "atlas_campus_dorm" ) ) {
        return;
    }
    const double economic_adjustment = upscale ? 18 : modest ? -12 : 0;
    const std::optional<tripoint_bub_ms> head = install_atlas_hvac( dat, economic_adjustment );
    if( !head && !ccb::sim::random::chance( dat.m.world(), 10 ) ) {
        return;
    }

    static const std::array<furn_str_id, 7> remote_surfaces = {
        furn_str_id( "f_dresser" ), furn_str_id( "f_sofa" ), furn_str_id( "f_armchair" ),
        furn_str_id( "f_desk" ), furn_str_id( "f_table" ), furn_str_id( "f_table_fancy" ),
        furn_str_id( "f_coffee_table" )
    };
    map &here = dat.m;
    std::vector<tripoint_bub_ms> candidates;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            if( !here.has_furn( p ) || !is_hvac_indoors( here, p ) ||
                ( head && square_dist( p.xy(), head->xy() ) > 8 ) ) {
                continue;
            }
            const furn_str_id &furniture = here.furn( p ).id();
            if( std::find( remote_surfaces.begin(), remote_surfaces.end(), furniture ) !=
                remote_surfaces.end() ) {
                candidates.push_back( p );
            }
        }
    }
    if( const auto surface = random_entry_opt( dat.m.world(), candidates ) ) {
        here.add_item_or_charges( *surface, item( itype_atlas_hvac_remote ), false );
    }
}

void dress_atlas_site( mapgendata &dat, std::string_view id )
{
    if( dat.zlevel() != 0 || !north_america::active( dat.m.world() ) ) {
        return;
    }
    const bool diner = id == "s_restaurant" || id == "s_restaurant_3";
    const bool farm = is_rural_farm_site( id );
    const bool barn = farm && is_rural_barn_structure( id );
    const oter_id &terrain = dat.terrain_type();
    const bool street = terrain->is_road() || terrain->is_highway() ||
                        north_america::is_avenue_flank( terrain ) || terrain->is_highway_reserved();
    if( ( !diner && !farm && !street ) ||
        ( street && !north_america::in_urban_footprint( dat.pos().xy() ) ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const regional_site_style *style = street ? nullptr : &site_style_at( origin );
    std::optional<ter_id> street_tree;
    map &here = dat.m;
    constexpr int width = 2 * SEEX;
    constexpr int height = 2 * SEEY;
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const point_bub_ms p( x, y );
            if( style != nullptr ) {
                apply_regional_site_style( here, p, *style, diner, farm, barn );
            } else if( !try_plant_atlas_street_tree( here, dat, origin, p, width, height,
                       street_tree ) ) {
                return;
            }
        }
    }
}

} // namespace ccb::internal::mapgen_split
