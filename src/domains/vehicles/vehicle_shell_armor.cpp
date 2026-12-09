#include "domains/vehicles/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>

#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_kinematics.h"

namespace
{

const vpart_location_id vpart_location_shell( "shell" );

bool engine_bay_component( const vehicle_part &component )
{
    const vpart_info &info = component.info();
    return !info.has_flag( "ENGINE_HOOD" ) &&
           ( component.is_engine() || component.is_battery() || component.is_tank() ||
             component.is_fuel_store() || component.is_reactor() ||
             info.has_flag( "ALTERNATOR" ) || info.has_flag( "SECURITY" ) ||
             info.has_flag( VPFLAG_CARGO ) );
}

bool subtile_shell_touches( const point_rel_ms &ma, const point &sa,
                            const point_rel_ms &mb, const point &sb )
{
    const int ax1 = 2 * ma.x() - sa.x;
    const int ax2 = 2 * ma.x() + sa.x;
    const int ay1 = 2 * ma.y() - sa.y;
    const int ay2 = 2 * ma.y() + sa.y;
    const int bx1 = 2 * mb.x() - sb.x;
    const int bx2 = 2 * mb.x() + sb.x;
    const int by1 = 2 * mb.y() - sb.y;
    const int by2 = 2 * mb.y() + sb.y;
    const point overlap( std::min( ax2, bx2 ) - std::max( ax1, bx1 ),
                         std::min( ay2, by2 ) - std::max( ay1, by1 ) );
    return ( overlap.x > 0 && overlap.y >= -1 ) || ( overlap.y > 0 && overlap.x >= -1 );
}

} // namespace

bool vehicle::hood_covers_part( const vehicle_part &hood, const vehicle_part &component ) const
{
    if( !hood.info().has_flag( "ENGINE_HOOD" ) || !engine_bay_component( component ) ||
        hood.mount_level != component.mount_level ) {
        return false;
    }
    if( !is_subtile() ) {
        return hood.mount == component.mount;
    }
    const point size = effective_sub_size( hood );
    return 2 * std::abs( hood.mount.x() - component.mount.x() ) < size.x &&
           2 * std::abs( hood.mount.y() - component.mount.y() ) < size.y;
}

bool vehicle::part_hidden_by_hood( int part_index ) const
{
    const vehicle_part &component = part( part_index );
    if( !engine_bay_component( component ) ) {
        return false;
    }
    return std::any_of( parts.begin(), parts.end(), [this, &component]( const vehicle_part & hood ) {
        return !hood.removed && !hood.is_fake && hood.is_available() && !hood.open &&
               hood_covers_part( hood, component );
    } );
}

void vehicle::init_chassis_ballast( units::mass target_curb_mass )
{
    int struct_cnt = 0;
    units::mass raw_mass = 0_gram;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        raw_mass += vp.base.weight();
        if( vp.info().location == ccb::internal::vehicle_split::vpart_location_structure &&
            !vp.info().has_flag( "PROTRUSION" ) ) {
            struct_cnt++;
        }
    }
    initial_structure_count = std::max( 1, struct_cnt );
    chassis_ballast_mass = target_curb_mass > raw_mass ? target_curb_mass - raw_mass : 0_gram;
    ccb::domains::vehicles::kinematics::invalidate_mass( *this );
}

units::mass vehicle::current_chassis_ballast() const
{
    if( chassis_ballast_mass <= 0_gram || initial_structure_count <= 0 ) {
        return 0_gram;
    }
    int cur_struct = 0;
    for( const vehicle_part &vp : parts ) {
        if( !vp.removed && !vp.is_fake &&
            vp.info().location == ccb::internal::vehicle_split::vpart_location_structure &&
            !vp.info().has_flag( "PROTRUSION" ) ) {
            cur_struct++;
        }
    }
    if( cur_struct <= 0 ) {
        return 0_gram;
    }
    const double ratio = std::clamp( static_cast<double>( cur_struct ) /
                                     static_cast<double>( initial_structure_count ), 0.0, 1.0 );
    return units::from_gram( static_cast<int64_t>(
                                 std::llround( units::to_gram<double>( chassis_ballast_mass ) * ratio ) ) );
}

double vehicle::metric_length() const
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    double min_x = std::numeric_limits<double>::infinity();
    double max_x = -std::numeric_limits<double>::infinity();
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const double cx = static_cast<double>( vp.mount.x() ) * inv_scale;
        const double hx = is_subtile() ? static_cast<double>( effective_sub_size( vp ).x ) / 16.0 : 0.5;
        min_x = std::min( min_x, cx - hx );
        max_x = std::max( max_x, cx + hx );
    }
    return ( std::isfinite( min_x ) && std::isfinite( max_x ) ) ? std::max( 0.25, max_x - min_x ) : 1.0;
}

double vehicle::metric_width() const
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    double min_y = std::numeric_limits<double>::infinity();
    double max_y = -std::numeric_limits<double>::infinity();
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const double cy = static_cast<double>( vp.mount.y() ) * inv_scale;
        const double hy = is_subtile() ? static_cast<double>( effective_sub_size( vp ).y ) / 16.0 : 0.5;
        min_y = std::min( min_y, cy - hy );
        max_y = std::max( max_y, cy + hy );
    }
    return ( std::isfinite( min_y ) && std::isfinite( max_y ) ) ? std::max( 0.25, max_y - min_y ) : 1.0;
}

double vehicle::shell_integrity() const
{
    int total_shells = 0;
    double healthy_sum = 0.0;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
            total_shells++;
            if( !vp.is_broken() ) {
                healthy_sum += std::clamp( vp.health_percent(), 0.1, 1.0 );
            }
        }
    }
    if( total_shells == 0 ) {
        return 0.0;
    }
    return std::clamp( healthy_sum / static_cast<double>( total_shells ), 0.0, 1.0 );
}

double vehicle::aerodynamic_cd() const
{
    int total_shells = 0;
    double cd_sum = 0.0;
    int exposed_boards = 0;
    int fairings = 0;
    int open_doors = 0;
    int seat_count = 0;
    int windshield_count = 0;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
            total_shells++;
            cd_sum += vpi.shell_info ? static_cast<double>( vpi.shell_info->drag_coeff ) : 0.35;
        }
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) && vp.open ) {
            open_doors++;
        }
        if( vpi.has_flag( "HALF_BOARD" ) ) {
            fairings++;
        } else if( vpi.has_flag( "FULL_BOARD" ) ) {
            exposed_boards++;
        }
        if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ) {
            seat_count++;
        }
        if( vpi.has_flag( VPFLAG_WINDOW ) && vp.is_available() ) {
            windshield_count++;
        }
    }
    const double integrity = shell_integrity();
    double cd = 0.56;
    if( total_shells > 0 ) {
        cd = cd_sum / static_cast<double>( total_shells ) + ( 1.0 - integrity ) * 0.42;
    } else if( fairings > 0 && windshield_count > 0 ) {
        cd = 0.46;
    } else if( exposed_boards > seat_count ) {
        cd = 0.68;
    } else if( seat_count <= 2 && metric_width() <= 1.0 ) {
        cd = 0.58;
    }
    cd += 0.05 * static_cast<double>( turret_locations.size() );
    cd += 0.008 * static_cast<double>( solar_panels.size() );
    cd += 0.16 * static_cast<double>( wind_turbines.size() );
    cd += 0.20 * static_cast<double>( rotors.size() );
    cd += 0.24 * static_cast<double>( sails.size() );
    cd += 0.04 * static_cast<double>( open_doors );
    return std::clamp( cd, 0.18, 1.45 );
}

int vehicle::average_hardness() const
{
    int64_t sum = 0;
    int count = 0;
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.location == ccb::internal::vehicle_split::vpart_location_structure ||
            vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ||
            vpi.has_flag( VPFLAG_ARMOR ) ) {
            sum += effective_part_hardness( i );
            count++;
        }
    }
    return count == 0 ? 5 : static_cast<int>( std::lround( static_cast<double>( sum ) / count ) );
}

int vehicle::shell_covering_part( int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return -1;
    }
    const vehicle_part &target = parts[part_idx];
    const point target_sz = effective_sub_size( target );
    int best_idx = -1;
    int best_score = -1;
    for( const int s_idx : shells ) {
        if( s_idx < 0 || s_idx >= static_cast<int>( parts.size() ) ) {
            continue;
        }
        const vehicle_part &sp = parts[s_idx];
        if( sp.removed || sp.is_broken() || sp.mount_level != target.mount_level ) {
            continue;
        }
        if( sp.mount == target.mount ||
            ( is_subtile() && subtile_shell_touches( sp.mount, effective_sub_size( sp ),
                    target.mount, target_sz ) ) ) {
            const int h = sp.info().shell_info
                          ? sp.info().shell_info->hardness
                          : sp.info().hardness;
            const int score = h + ( sp.mount == target.mount ? 1000 : 0 );
            if( score > best_score ) {
                best_score = score;
                best_idx = s_idx;
            }
        }
    }
    return best_idx;
}

int vehicle::effective_part_hardness( int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return 1;
    }
    const vehicle_part &vp = parts[part_idx];
    const int base_h = std::max( 1, vp.info().hardness );
    const double hp_factor = vp.is_broken() ? 0.35 : ( 0.60 + 0.40 * vp.health_percent() );
    int best_h = std::max( 1, static_cast<int>( std::lround( base_h * hp_factor ) ) );

    const int armor_idx = part_with_feature( vp.mount_pos3(), "ARMOR", true );
    if( armor_idx >= 0 ) {
        const vehicle_part &ap = parts[armor_idx];
        const int armor_h = static_cast<int>( std::lround(
                std::max( 1, ap.info().hardness ) * ( 0.65 + 0.35 * ap.health_percent() ) ) );
        best_h = std::max( best_h, armor_h );
    }
    const int shell_idx = shell_covering_part( part_idx );
    if( shell_idx >= 0 ) {
        const vehicle_part &sp = parts[shell_idx];
        const int shell_base = sp.info().shell_info
                               ? std::max( sp.info().hardness, sp.info().shell_info->hardness )
                               : sp.info().hardness;
        const int shell_h = static_cast<int>( std::lround(
                std::max( 1, shell_base ) * ( 0.60 + 0.40 * sp.health_percent() ) ) );
        best_h = std::max( best_h, shell_h );
    }
    return best_h;
}
