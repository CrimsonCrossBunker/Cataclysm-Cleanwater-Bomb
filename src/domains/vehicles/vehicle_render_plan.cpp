#include "domains/vehicles/vehicle_render_plan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <unordered_map>

#include "domains/systems/enums.h"
#include "domains/systems/options.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace rp = ccb::domains::vehicles::render_plan;

const vpart_location_id vpart_location_armor( "armor" );
const vpart_location_id vpart_location_axle( "axle" );
const vpart_location_id vpart_location_center( "center" );
const vpart_location_id vpart_location_differential( "differential" );
const vpart_location_id vpart_location_drive_shaft( "drive_shaft" );
const vpart_location_id vpart_location_engine_block( "engine_block" );
const vpart_location_id vpart_location_exhaust_pipe( "exhaust_pipe" );
const vpart_location_id vpart_location_fuel_source( "fuel_source" );
const vpart_location_id vpart_location_gasifier_pipe( "gasifier_pipe" );
const vpart_location_id vpart_location_gear_selector( "gear_selector" );
const vpart_location_id vpart_location_on_battery_mount( "on_battery_mount" );
const vpart_location_id vpart_location_on_cargo( "on_cargo" );
const vpart_location_id vpart_location_on_door( "on_door" );
const vpart_location_id vpart_location_on_roof( "on_roof" );
const vpart_location_id vpart_location_on_seat( "on_seat" );
const vpart_location_id vpart_location_on_windshield( "on_windshield" );
const vpart_location_id vpart_location_roof( "roof" );
const vpart_location_id vpart_location_shell( "shell" );
const vpart_location_id vpart_location_structural( "structural" );
const vpart_location_id vpart_location_structure( "structure" );
const vpart_location_id vpart_location_transfer_case( "transfer_case" );
const vpart_location_id vpart_location_transmission( "transmission" );
const vpart_location_id vpart_location_under( "under" );

const vpart_id vpart_trunk_floor( "trunk_floor" );

void hash_mix( std::uint64_t &seed, const std::uint64_t value )
{
    seed ^= value + 0x9e3779b97f4a7c15ULL + ( seed << 6 ) + ( seed >> 2 );
}

std::uint64_t compute_vehicle_render_fingerprint( const vehicle &veh )
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    hash_mix( h, veh.render_revision );
    hash_mix( h, veh.map_cache_revision );
    hash_mix( h, static_cast<std::uint64_t>( veh.grid_scale ) );
    hash_mix( h, static_cast<std::uint64_t>( veh.parts.size() ) );
    const bool use_tint = options_manager::get_option<bool>(
                              veh.world() != nullptr ? veh.world()->options() : nullptr,
                              "VEHICLE_PART_COLOR" );
    hash_mix( h, use_tint ? 1ULL : 0ULL );

    for( const vehicle_part &vp : veh.parts ) {
        if( vp.is_fake ) {
            continue;
        }
        std::uint64_t bits = 0;
        bits |= vp.removed ? ( 1ULL << 0 ) : 0ULL;
        bits |= vp.hidden ? ( 1ULL << 1 ) : 0ULL;
        bits |= vp.open ? ( 1ULL << 2 ) : 0ULL;
        bits |= vp.is_broken() ? ( 1ULL << 3 ) : 0ULL;
        bits |= vp.enabled ? ( 1ULL << 4 ) : 0ULL;
        bits |= vp.power_disabled ? ( 1ULL << 5 ) : 0ULL;
        bits |= vp.has_custom_color() ? ( 1ULL << 6 ) : 0ULL;
        if( vp.info().has_flag( VPFLAG_CARGO ) && !veh.get_items( vp ).empty() ) {
            bits |= ( 1ULL << 7 );
        }
        hash_mix( h, bits );
        hash_mix( h, static_cast<std::uint64_t>( static_cast<std::int64_t>( vp.mount.x() ) ) );
        hash_mix( h, static_cast<std::uint64_t>( static_cast<std::int64_t>( vp.mount.y() ) ) );
        hash_mix( h, static_cast<std::uint64_t>( static_cast<std::int64_t>( vp.mount_level ) ) );
        hash_mix( h, static_cast<std::uint64_t>(
                      std::llround( units::to_degrees( vp.direction ) * 10.0 ) ) );
        hash_mix( h, std::hash<std::string> {}( vp.variant ) );
        if( vp.has_custom_color() ) {
            const RGBColorPair col = vp.get_color( true );
            const std::uint64_t col_bits =
                ( static_cast<std::uint64_t>( col.fg.r ) << 40 ) |
                ( static_cast<std::uint64_t>( col.fg.g ) << 32 ) |
                ( static_cast<std::uint64_t>( col.fg.b ) << 24 ) |
                ( static_cast<std::uint64_t>( col.bg.r ) << 16 ) |
                ( static_cast<std::uint64_t>( col.bg.g ) << 8 ) |
                static_cast<std::uint64_t>( col.bg.b );
            hash_mix( h, col_bits );
        }
    }
    return h;
}

std::uint8_t diagonal_roof_mask_bit( const int dx, const int dy )
{
    if( dx > 0 && dy > 0 ) {
        return rp::roof_mask_front_right;
    }
    if( dx < 0 && dy > 0 ) {
        return rp::roof_mask_rear_right;
    }
    if( dx < 0 && dy < 0 ) {
        return rp::roof_mask_rear_left;
    }
    if( dx > 0 && dy < 0 ) {
        return rp::roof_mask_front_left;
    }
    return 0;
}

std::uint8_t classify_roof_neighbor_bit( const rp::render_part_item &a,
        const rp::render_part_item &b, const bool subtile )
{
    if( a.mount_level != b.mount_level ) {
        return 0;
    }
    const int dx = b.mount.x() - a.mount.x();
    const int dy = b.mount.y() - a.mount.y();
    if( dx == 0 && dy == 0 ) {
        return 0;
    }
    if( !subtile ) {
        if( std::abs( dx ) > 1 || std::abs( dy ) > 1 ) {
            return 0;
        }
        if( dy == 0 ) {
            return dx > 0 ? rp::roof_mask_front : rp::roof_mask_rear;
        }
        if( dx == 0 ) {
            return dy > 0 ? rp::roof_mask_right : rp::roof_mask_left;
        }
        return diagonal_roof_mask_bit( dx, dy );
    }

    const double touch_x = 0.5 * ( a.eff_sub_size.x + b.eff_sub_size.x ) + 1.5;
    const double touch_y = 0.5 * ( a.eff_sub_size.y + b.eff_sub_size.y ) + 1.5;
    if( std::abs( dx ) > touch_x || std::abs( dy ) > touch_y ) {
        return 0;
    }
    const double align_x = 0.5 * std::max( a.eff_sub_size.x, b.eff_sub_size.x );
    const double align_y = 0.5 * std::max( a.eff_sub_size.y, b.eff_sub_size.y );
    const bool same_row = std::abs( dy ) < align_y;
    const bool same_col = std::abs( dx ) < align_x;

    if( same_row && !same_col ) {
        return dx > 0 ? rp::roof_mask_front : rp::roof_mask_rear;
    }
    if( same_col && !same_row ) {
        return dy > 0 ? rp::roof_mask_right : rp::roof_mask_left;
    }
    if( !same_row && !same_col ) {
        return diagonal_roof_mask_bit( dx, dy );
    }
    return 0;
}

void compute_roof_neighbor_masks( const vehicle &veh, std::vector<rp::render_part_item> &items )
{
    std::vector<std::size_t> roof_indices;
    roof_indices.reserve( items.size() );
    for( std::size_t i = 0; i < items.size(); ++i ) {
        const rp::render_part_item &item = items[i];
        if( item.layer != rp::render_layer::roof_deck || item.subtile_state == broken ) {
            continue;
        }
        if( item.id->has_flag( VPFLAG_SHELL ) ) {
            continue;
        }
        roof_indices.push_back( i );
    }

    const bool subtile = veh.is_subtile();
    for( const std::size_t idx_a : roof_indices ) {
        rp::render_part_item &a = items[idx_a];
        std::uint8_t mask = 0;
        for( const std::size_t idx_b : roof_indices ) {
            if( idx_a != idx_b ) {
                mask |= classify_roof_neighbor_bit( a, items[idx_b], subtile );
            }
        }
        a.roof_neighbor_mask = mask;
    }
}

void push_unique_box( std::vector<rp::render_mount_box> &boxes,
                      const int mount_level, const point_rel_ms &mount, const point &sz )
{
    for( rp::render_mount_box &existing : boxes ) {
        if( existing.mount_level == mount_level && existing.mount == mount ) {
            existing.eff_sub_size.x = std::max( existing.eff_sub_size.x, sz.x );
            existing.eff_sub_size.y = std::max( existing.eff_sub_size.y, sz.y );
            return;
        }
    }
    boxes.push_back( rp::render_mount_box{ mount_level, mount, sz } );
}

bool is_on_roof_part( const vpart_info &info )
{
    return info.location == vpart_location_on_roof ||
           info.location == vpart_location_structural ||
           info.has_flag( VPFLAG_SOLAR_PANEL ) ||
           info.has_flag( "TURRET" ) ||
           info.has_flag( VPFLAG_ROTOR ) ||
           info.has_flag( VPFLAG_BALLOON ) ||
           info.has_flag( VPFLAG_PROPELLER );
}

bool is_under_chassis_part( const vpart_info &info )
{
    return info.location == vpart_location_under ||
           info.location == vpart_location_exhaust_pipe ||
           info.location == vpart_location_gasifier_pipe ||
           info.location == vpart_location_differential ||
           info.location == vpart_location_drive_shaft ||
           info.location == vpart_location_transfer_case ||
           info.location == vpart_location_axle ||
           info.has_flag( "EXHAUST_PIPE" ) ||
           info.has_flag( "WOOD_GAS_PIPE" ) ||
           info.has_flag( "MUFFLER" ) ||
           info.has_flag( "DRIVE_DIFFERENTIAL" ) ||
           info.has_flag( "DRIVE_SHAFT" ) ||
           info.has_flag( "TRANSFER_CASE" );
}

bool is_controls_part( const vpart_info &info )
{
    return info.has_flag( VPFLAG_CONTROLS ) ||
           info.has_flag( "CTRL_ELECTRONIC" ) ||
           info.has_flag( "GEAR_SELECTOR" ) ||
           info.location == vpart_location_gear_selector ||
           info.has_flag( "ON_CONTROLS" ) ||
           info.has_flag( VPFLAG_TURRET_CONTROLS );
}

bool is_exterior_trim_part( const vpart_info &info )
{
    return info.is_illumination_part() ||
           info.has_flag( VPFLAG_EXTENDS_VISION ) ||
           info.has_flag( "CAMERA" ) ||
           info.has_flag( "HORN" ) ||
           info.has_flag( "ALARM" ) ||
           info.location == vpart_location_armor ||
           info.has_flag( VPFLAG_ARMOR ) ||
           info.location == vpart_location_on_windshield ||
           info.location == vpart_location_on_door;
}

bool is_body_wall_part( const vpart_info &info )
{
    return info.has_flag( "DOOR" ) ||
           info.has_flag( VPFLAG_OPENABLE ) ||
           info.has_flag( "ENGINE_HOOD" ) ||
           info.has_flag( "FULL_BOARD" ) ||
           info.has_flag( "HALF_BOARD" ) ||
           info.has_flag( "BOARD_INTERNAL" ) ||
           info.has_flag( "BUMPER" ) ||
           info.has_flag( "RAM" ) ||
           info.has_flag( "SHARP" ) ||
           info.has_flag( VPFLAG_CURTAIN ) ||
           ( info.has_flag( VPFLAG_OBSTACLE ) && !info.has_flag( VPFLAG_BOARDABLE ) &&
             !info.has_flag( VPFLAG_CARGO ) && info.location != vpart_location_structure );
}

bool is_interior_low_part( const vpart_info &info )
{
    return info.location == vpart_location_engine_block ||
           info.location == vpart_location_fuel_source ||
           info.location == vpart_location_on_battery_mount ||
           info.location == vpart_location_transmission ||
           info.has_flag( VPFLAG_ENGINE ) ||
           info.has_flag( VPFLAG_ALTERNATOR ) ||
           info.has_flag( VPFLAG_BATTERY ) ||
           info.has_flag( VPFLAG_FLUIDTANK ) ||
           info.has_flag( VPFLAG_REACTOR ) ||
           info.has_flag( "TRANSMISSION" );
}

bool is_interior_mid_part( const vpart_info &info )
{
    return info.has_flag( "SEAT" ) ||
           info.has_flag( "BED" ) ||
           info.has_flag( VPFLAG_CARGO ) ||
           info.has_flag( VPFLAG_APPLIANCE ) ||
           info.has_flag( "WORKBENCH" ) ||
           info.has_flag( VPFLAG_FRIDGE ) ||
           info.has_flag( VPFLAG_FREEZER ) ||
           info.has_flag( VPFLAG_SPACE_HEATER ) ||
           info.has_flag( VPFLAG_COOLER ) ||
           info.has_flag( VPFLAG_BOARDABLE ) ||
           info.location == vpart_location_on_cargo ||
           info.location == vpart_location_on_seat ||
           info.location == vpart_location_center;
}

std::unordered_map<tripoint_rel_ms, bool> collect_board_covered_mounts( const vehicle &veh )
{
    std::unordered_map<tripoint_rel_ms, bool> covered;
    for( const vehicle_part &vp : veh.parts ) {
        if( vp.removed || vp.is_fake || vp.is_broken() ) {
            continue;
        }
        const vpart_info &info = vp.info();
        if( !info.has_flag( VPFLAG_OPENABLE ) &&
            ( info.has_flag( "HALF_BOARD" ) || info.has_flag( "FULL_BOARD" ) ) ) {
            covered[vp.mount_pos3()] = true;
        }
    }
    return covered;
}

struct plan_bounds_acc {
    bool valid = false;
    int min_x = std::numeric_limits<int>::max();
    int max_x = std::numeric_limits<int>::min();
    int min_y = std::numeric_limits<int>::max();
    int max_y = std::numeric_limits<int>::min();
    int min_z = std::numeric_limits<int>::max();
    int max_z = std::numeric_limits<int>::min();

    void include( const point_rel_ms &mount, const int mount_level ) {
        if( !valid ) {
            valid = true;
            min_x = max_x = mount.x();
            min_y = max_y = mount.y();
            min_z = max_z = mount_level;
            return;
        }
        min_x = std::min( min_x, mount.x() );
        max_x = std::max( max_x, mount.x() );
        min_y = std::min( min_y, mount.y() );
        max_y = std::max( max_y, mount.y() );
        min_z = std::min( min_z, mount_level );
        max_z = std::max( max_z, mount_level );
    }
};

rp::render_part_item make_render_part_item( const vehicle &veh, const int idx, const bool use_tint )
{
    const vehicle_part &vp = veh.parts[idx];
    const vpart_info &info = vp.info();
    const rp::render_layer layer = rp::classify_part_layer( info );
    const point eff_sz = veh.effective_sub_size( vp );
    const bool open_door = vp.open && info.has_flag( VPFLAG_OPENABLE );

    rp::render_part_item item;
    item.part_index = idx;
    item.id = info.id;
    item.variant = vp.variant;
    item.mount_level = vp.mount_level;
    item.mount = vp.mount;
    item.eff_sub_size = eff_sz;
    item.local_rot_deg = units::to_degrees( vp.direction );
    item.layer = layer;
    item.bucket = rp::classify_composite_bucket( vp, layer );
    item.sub_priority = rp::compute_part_sub_priority( info, layer );
    item.subtile_state = open_door ? open_ : ( vp.is_broken() ? broken : 0 );
    item.is_roof = rp::is_roof_layer( layer );
    item.is_open_door = open_door;
    item.is_emissive_active =
        info.is_illumination_part() && vp.enabled && !vp.is_broken() && !vp.power_disabled;
    item.is_point_accessory = rp::is_point_accessory_part( info );
    item.has_cargo = info.has_flag( VPFLAG_CARGO ) && !veh.get_items( vp ).empty() &&
                     ( !info.has_flag( "ENGINE_HOOD" ) || vp.open || vp.is_broken() );
    item.carried_furn = vp.get_base().get_var( "tied_down_furniture" );

    if( use_tint && !info.suppresses_body_paint_tint() ) {
        if( vp.has_custom_color() ) {
            const RGBColorPair col = vp.get_color( true );
            item.primary_tint = col.fg;
            if( col.bg != col.fg ) {
                item.secondary_tint = col.bg;
            }
        } else if( info.default_tint_color ) {
            item.primary_tint = info.default_tint_color;
        }
    }
    return item;
}

void sort_render_plan_items( std::vector<rp::render_part_item> &items )
{
    std::sort( items.begin(), items.end(),
    []( const rp::render_part_item & a, const rp::render_part_item & b ) {
        if( a.mount_level != b.mount_level ) {
            return a.mount_level < b.mount_level;
        }
        if( a.layer != b.layer ) {
            return static_cast<int>( a.layer ) < static_cast<int>( b.layer );
        }
        if( a.sub_priority != b.sub_priority ) {
            return a.sub_priority < b.sub_priority;
        }
        const int area_a = a.eff_sub_size.x * a.eff_sub_size.y;
        const int area_b = b.eff_sub_size.x * b.eff_sub_size.y;
        if( area_a != area_b ) {
            return area_a > area_b;
        }
        const int abs_ya = std::abs( a.mount.y() );
        const int abs_yb = std::abs( b.mount.y() );
        if( abs_ya != abs_yb ) {
            return abs_ya < abs_yb;
        }
        if( a.mount.x() != b.mount.x() ) {
            return a.mount.x() > b.mount.x();
        }
        return a.part_index < b.part_index;
    } );
}

} // namespace

namespace ccb::domains::vehicles::render_plan
{

render_layer classify_part_layer( const vpart_info &info )
{
    if( is_on_roof_part( info ) ) {
        return render_layer::on_roof;
    }
    if( info.location == vpart_location_roof || info.has_flag( VPFLAG_ROOF ) ||
        info.location == vpart_location_shell || info.has_flag( VPFLAG_SHELL ) ) {
        return render_layer::roof_deck;
    }
    if( info.has_flag( VPFLAG_WHEEL ) ) {
        return render_layer::wheel;
    }
    if( is_under_chassis_part( info ) ) {
        return render_layer::under_chassis;
    }
    // Controls checked before illumination so dashboard (which carries DOME_LIGHT) stays interior_high.
    if( is_controls_part( info ) ) {
        return render_layer::interior_high;
    }
    if( info.has_flag( VPFLAG_WINDOW ) || info.has_flag( "WINDSHIELD" ) ) {
        return render_layer::glass;
    }
    if( is_exterior_trim_part( info ) ) {
        return render_layer::exterior_trim;
    }
    if( is_body_wall_part( info ) ) {
        return render_layer::body_wall;
    }
    if( is_interior_low_part( info ) ) {
        return render_layer::interior_low;
    }
    if( info.location == vpart_location_structure || info.has_flag( VPFLAG_AISLE ) ||
        info.id == vpart_trunk_floor ) {
        return render_layer::floor;
    }
    if( is_interior_mid_part( info ) ) {
        return render_layer::interior_mid;
    }

    const int z = info.location->z_order;
    if( z >= 9 ) {
        return render_layer::on_roof;
    }
    if( z <= 4 ) {
        return render_layer::interior_low;
    }
    if( z == 5 ) {
        return render_layer::floor;
    }
    return render_layer::interior_mid;
}

float physical_height_3d_for_layer( const render_layer layer )
{
    switch( layer ) {
        case render_layer::under_chassis:
            return 0.12f;
        case render_layer::wheel:
            return 0.20f;
        case render_layer::floor:
            return 0.30f;
        case render_layer::interior_low:
            return 0.55f;
        case render_layer::interior_mid:
            return 0.75f;
        case render_layer::interior_high:
            return 0.90f;
        case render_layer::body_wall:
            return 1.05f;
        case render_layer::glass:
            return 1.15f;
        case render_layer::exterior_trim:
            return 1.20f;
        case render_layer::roof_deck:
            return 1.45f;
        case render_layer::on_roof:
            return 1.65f;
    }
    return 1.05f;
}

int compute_part_sub_priority( const vpart_info &info, const render_layer layer )
{
    switch( layer ) {
        case render_layer::floor:
            if( info.location == vpart_location_structure ) {
                return 0;
            }
            return info.has_flag( VPFLAG_AISLE ) ? 2 : 1;
        case render_layer::interior_high:
            if( info.has_flag( "GEAR_SELECTOR" ) ||
                info.location == vpart_location_gear_selector ) {
                return 0;
            }
            if( info.has_flag( "CTRL_ELECTRONIC" ) ) {
                return 1;
            }
            return 2;
        case render_layer::body_wall:
            if( info.has_flag( "ENGINE_HOOD" ) ) {
                return 0;
            }
            if( info.has_flag( "FULL_BOARD" ) || info.has_flag( "HALF_BOARD" ) ) {
                return 1;
            }
            if( info.has_flag( "DOOR" ) || info.has_flag( VPFLAG_OPENABLE ) ) {
                return 2;
            }
            return 3;
        case render_layer::exterior_trim:
            if( info.has_flag( VPFLAG_ARMOR ) ) {
                return 0;
            }
            if( info.has_flag( VPFLAG_EXTENDS_VISION ) ) {
                return 1;
            }
            return info.is_illumination_part() ? 3 : 2;
        case render_layer::roof_deck:
            return info.has_flag( VPFLAG_SHELL ) ? 1 : 0;
        case render_layer::on_roof:
            if( info.has_flag( VPFLAG_SOLAR_PANEL ) ) {
                return 0;
            }
            if( info.is_illumination_part() ) {
                return 2;
            }
            if( info.has_flag( "TURRET" ) ) {
                return 3;
            }
            return 1;
        default:
            return 0;
    }
}

bool is_point_accessory_part( const vpart_info &info )
{
    return info.is_illumination_part() ||
           info.has_flag( VPFLAG_CONTROLS ) ||
           info.has_flag( "CTRL_ELECTRONIC" ) ||
           info.has_flag( "GEAR_SELECTOR" ) ||
           info.location == vpart_location_gear_selector ||
           info.has_flag( VPFLAG_EXTENDS_VISION ) ||
           info.has_flag( "CAMERA" ) ||
           info.has_flag( "HORN" ) ||
           info.has_flag( "ALARM" ) ||
           info.has_flag( "SEATBELT" ) ||
           info.has_flag( "STEREO" ) ||
           info.has_flag( "CHIMES" ) ||
           info.has_flag( "ON_CONTROLS" );
}

bool is_roof_layer( const render_layer layer )
{
    return layer == render_layer::roof_deck || layer == render_layer::on_roof;
}

bool should_include_part_in_visuals( const vpart_info &info )
{
    if( info.location->z_order >= 0 ) {
        return true;
    }
    // Always preserve illumination fixtures (e.g. aisle_lights on_ceiling) and controls/dashboard
    // even if their legacy installation slot carried z_order < 0.
    return info.is_illumination_part() ||
           info.has_flag( VPFLAG_CONTROLS ) ||
           info.has_flag( "CTRL_ELECTRONIC" ) ||
           info.has_flag( VPFLAG_ROOF );
}

composite_bucket classify_composite_bucket( const vehicle_part &vp, const render_layer layer )
{
    const vpart_info &info = vp.info();
    if( ( vp.open && info.has_flag( VPFLAG_OPENABLE ) ) || info.has_flag( "TURRET" ) ) {
        return composite_bucket::dynamic_overlay;
    }
    switch( layer ) {
        case render_layer::under_chassis:
        case render_layer::wheel:
        case render_layer::floor:
            return composite_bucket::floor_pass;
        case render_layer::interior_low:
        case render_layer::interior_mid:
        case render_layer::interior_high:
        case render_layer::body_wall:
        case render_layer::glass:
        case render_layer::exterior_trim:
            return composite_bucket::hull_interior;
        case render_layer::roof_deck:
        case render_layer::on_roof:
            return composite_bucket::canopy;
    }
    return composite_bucket::hull_interior;
}

std::shared_ptr<const vehicle_render_plan> build_vehicle_render_plan( const vehicle &veh )
{
    auto plan = std::make_shared<vehicle_render_plan>();
    plan->revision = veh.render_revision;
    plan->grid_scale = std::max( 1, veh.grid_scale );

    const std::unordered_map<tripoint_rel_ms, bool> board_covered_mounts =
        collect_board_covered_mounts( veh );
    const bool use_tint = options_manager::get_option<bool>(
                              veh.world() != nullptr ? veh.world()->options() : nullptr,
                              "VEHICLE_PART_COLOR" );

    plan_bounds_acc bounds;
    plan->items.reserve( veh.parts.size() );
    for( int idx = 0; idx < static_cast<int>( veh.parts.size() ); ++idx ) {
        const vehicle_part &vp = veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.hidden ) {
            continue;
        }
        const vpart_info &info = vp.info();
        if( !should_include_part_in_visuals( info ) || veh.part_hidden_by_hood( idx ) ) {
            continue;
        }
        if( ( info.location == vpart_location_engine_block ||
              info.has_flag( VPFLAG_ALTERNATOR ) ) &&
            board_covered_mounts.count( vp.mount_pos3() ) > 0 ) {
            continue;
        }

        render_part_item item = make_render_part_item( veh, idx, use_tint );
        bounds.include( vp.mount, vp.mount_level );
        if( item.layer == render_layer::floor || info.has_flag( VPFLAG_BOARDABLE ) ) {
            push_unique_box( plan->floor_boxes, vp.mount_level, vp.mount, item.eff_sub_size );
        }
        if( info.has_flag( "SEAT" ) || info.has_flag( "BED" ) || info.has_flag( VPFLAG_AISLE ) ||
            info.has_flag( VPFLAG_BOARDABLE ) ||
            ( item.layer == render_layer::roof_deck && !info.has_flag( VPFLAG_SHELL ) ) ) {
            push_unique_box( plan->cabin_cutaway_boxes, vp.mount_level, vp.mount,
                             item.eff_sub_size );
        }
        plan->items.emplace_back( std::move( item ) );
    }

    if( bounds.valid ) {
        plan->min_mount_x = bounds.min_x;
        plan->max_mount_x = bounds.max_x;
        plan->min_mount_y = bounds.min_y;
        plan->max_mount_y = bounds.max_y;
        plan->min_deck = bounds.min_z;
        plan->max_deck = bounds.max_z;
    }

    compute_roof_neighbor_masks( veh, plan->items );
    sort_render_plan_items( plan->items );
    return plan;
}

} // namespace ccb::domains::vehicles::render_plan

void vehicle::bump_render_revision()
{
    if( render_revision < UINT64_MAX ) {
        ++render_revision;
    }
    cached_render_plan_.reset();
}

std::shared_ptr<const ccb::domains::vehicles::render_plan::vehicle_render_plan>
vehicle::get_render_plan() const
{
    const std::uint64_t fp = compute_vehicle_render_fingerprint( *this );
    if( cached_render_plan_ && cached_render_plan_fingerprint_ == fp ) {
        return cached_render_plan_;
    }
    auto built = ccb::domains::vehicles::render_plan::build_vehicle_render_plan( *this );
    // Keep plan->revision strictly monotonic across any detected state mutation
    // (including door open/close or HP damage that did not trigger refresh()).
    const std::uint64_t prev_rev = cached_render_plan_ ? cached_render_plan_->revision : 0;
    const std::uint64_t next_seq = prev_rev < UINT64_MAX ? prev_rev + 1 : UINT64_MAX;
    const std::uint64_t effective_rev = std::max( render_revision, next_seq );
    cached_render_plan_seq_ = effective_rev;
    auto mutable_plan = std::const_pointer_cast <
                        ccb::domains::vehicles::render_plan::vehicle_render_plan > ( built );
    mutable_plan->revision = effective_rev;
    cached_render_plan_ = std::move( built );
    cached_render_plan_fingerprint_ = fp;
    return cached_render_plan_;
}
