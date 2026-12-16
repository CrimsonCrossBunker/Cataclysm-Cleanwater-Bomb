#include "domains/vehicles/vehicle_drivetrain.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_fuel_solver.h"

namespace ccb::domains::vehicles::drivetrain
{

namespace
{

std::set<int> nearest_axles_for_mount( int mount_x, const std::set<int> &wheel_axles )
{
    std::set<int> nearest;
    int best_dist = std::numeric_limits<int>::max();
    for( const int axle : wheel_axles ) {
        const int dist = std::abs( axle - mount_x );
        if( dist < best_dist ) {
            best_dist = dist;
            nearest.clear();
            nearest.insert( axle );
        } else if( dist == best_dist ) {
            nearest.insert( axle );
        }
    }
    return nearest;
}

std::string format_axle_positions( const std::set<int> &axles )
{
    std::string out;
    for( const int x : axles ) {
        if( !out.empty() ) {
            out += ", ";
        }
        out += string_format( "x=%d", x );
    }
    return out;
}

std::string issue_summary( const driveline_status &st )
{
    switch( st.issue ) {
        case driveline_issue::no_working_engine:
            return _( "no active engine" );
        case driveline_issue::no_differential:
            return _( "no axle differential installed on any wheel axle" );
        case driveline_issue::misaligned_differential:
            return string_format( _( "axle differential not aligned with wheel axles (%s)" ),
                                  format_axle_positions( st.wheel_axles ) );
        case driveline_issue::broken_differential:
            return _( "axle differential is broken" );
        case driveline_issue::missing_propeller_shaft:
            return _( "remote axle differential needs a propeller shaft" );
        case driveline_issue::broken_propeller_shaft:
            return _( "propeller shaft is broken" );
        case driveline_issue::transfer_case_broken:
            return _( "transfer case is broken" );
        case driveline_issue::transverse_needs_transfer_case:
            return _( "transverse engine driving remote axle needs a transfer case (or mount longitudinally)" );
        case driveline_issue::remote_axle_needs_transfer_case:
            return _( "driving both axles requires a transfer case" );
        case driveline_issue::none:
        case driveline_issue::no_driveline_required:
        case driveline_issue::no_wheels:
        default:
            return std::string();
    }
}

std::string compute_layout_name( const vehicle &veh, const std::vector<int> &driven )
{
    if( driven.empty() ) {
        return "disconnected";
    }
    int front = std::numeric_limits<int>::min();
    int rear = std::numeric_limits<int>::max();
    for( const int p : veh.wheelcache ) {
        front = std::max( front, veh.parts[p].mount.x() );
        rear = std::min( rear, veh.parts[p].mount.x() );
    }
    const double middle = ( static_cast<double>( front ) + rear ) / 2.0;
    bool front_drive = false;
    bool rear_drive = false;
    for( const int p : driven ) {
        front_drive = front_drive || veh.parts[p].mount.x() > middle;
        rear_drive = rear_drive || veh.parts[p].mount.x() <= middle;
    }
    return front_drive && rear_drive ? "AWD" : front_drive ? "FWD" : "RWD";
}

std::vector<const vehicle_part *> collect_active_engines( const vehicle &veh )
{
    std::vector<const vehicle_part *> active;
    if( veh.engine_on ) {
        for( const int p : veh.engines ) {
            const vehicle_part &cand = veh.parts[p];
            if( !cand.has_flag( vp_flag::carried_flag ) && cand.is_available() &&
                fuel::is_engine_on( veh, cand ) ) {
                active.push_back( &cand );
            }
        }
    }
    if( !active.empty() ) {
        return active;
    }
    for( const int p : veh.engines ) {
        const vehicle_part &cand = veh.parts[p];
        if( !cand.has_flag( vp_flag::carried_flag ) && cand.is_available() ) {
            active.push_back( &cand );
        }
    }
    return active;
}

void collect_driveline_parts( const vehicle &veh, driveline_status &st )
{
    for( const vehicle_part &p : veh.parts ) {
        if( p.removed || p.is_fake || p.has_flag( vp_flag::carried_flag ) || p.mount_level != 0 ) {
            continue;
        }
        if( p.info().has_flag( "DRIVE_DIFFERENTIAL" ) ) {
            if( st.wheel_axles.count( p.mount.x() ) ) {
                if( p.is_available() ) {
                    st.live_differential_axles.insert( p.mount.x() );
                } else {
                    st.broken_differential_axles.insert( p.mount.x() );
                }
            } else if( p.is_available() ) {
                st.misaligned_differential = true;
            }
        }
        if( p.info().has_flag( "DRIVE_SHAFT" ) ) {
            st.shaft_present = true;
            st.has_shaft = st.has_shaft || p.is_available();
        }
        if( p.info().has_flag( "TRANSFER_CASE" ) ) {
            st.transfer_present = true;
            st.has_transfer = st.has_transfer || p.is_available();
        }
    }
}

bool evaluate_remote_drive( const std::vector<const vehicle_part *> &active_engines,
                            const driveline_status &st,
                            bool &remote_local_blocked,
                            bool &remote_transverse_blocked )
{
    bool any_remote_drive = false;
    remote_local_blocked = false;
    remote_transverse_blocked = false;
    if( !st.has_shaft ) {
        return false;
    }
    for( const vehicle_part *eng : active_engines ) {
        const std::set<int> eng_local = nearest_axles_for_mount( eng->mount.x(), st.wheel_axles );
        const bool transverse = eng->info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                                std::abs( units::sin( eng->direction ) ) > 0.5;
        const bool local_diff = std::any_of( st.live_differential_axles.begin(),
        st.live_differential_axles.end(), [&]( int ax ) {
            return eng_local.count( ax ) != 0;
        } );
        if( st.has_transfer || ( !local_diff && !transverse && !st.transfer_present ) ) {
            any_remote_drive = true;
        } else if( !st.transfer_present && local_diff ) {
            remote_local_blocked = true;
        } else if( !st.transfer_present && transverse ) {
            remote_transverse_blocked = true;
        }
    }
    return any_remote_drive;
}

driveline_issue classify_driveline_issue( const driveline_status &st, bool remote_drive,
        bool remote_local_blocked, bool remote_transverse_blocked )
{
    const bool has_remote_live_diff = std::any_of( st.live_differential_axles.begin(),
    st.live_differential_axles.end(), [&]( int ax ) {
        return st.local_axles.count( ax ) == 0;
    } );
    if( st.driven_wheels.empty() ) {
        if( st.live_differential_axles.empty() ) {
            return !st.broken_differential_axles.empty() ? driveline_issue::broken_differential :
                   st.misaligned_differential ? driveline_issue::misaligned_differential :
                   driveline_issue::no_differential;
        }
        if( !st.has_shaft ) {
            return st.shaft_present ? driveline_issue::broken_propeller_shaft :
                   driveline_issue::missing_propeller_shaft;
        }
        if( st.transfer_present && !st.has_transfer ) {
            return driveline_issue::transfer_case_broken;
        }
        if( remote_transverse_blocked ) {
            return driveline_issue::transverse_needs_transfer_case;
        }
        if( remote_local_blocked ) {
            return driveline_issue::remote_axle_needs_transfer_case;
        }
        return driveline_issue::none;
    }
    if( has_remote_live_diff && !remote_drive ) {
        if( !st.has_shaft ) {
            return st.shaft_present ? driveline_issue::broken_propeller_shaft :
                   driveline_issue::missing_propeller_shaft;
        }
        if( st.transfer_present && !st.has_transfer ) {
            return driveline_issue::transfer_case_broken;
        }
        return driveline_issue::remote_axle_needs_transfer_case;
    }
    return driveline_issue::none;
}

} // namespace

driveline_status diagnose_driveline( const vehicle &veh )
{
    driveline_status st;
    std::vector<int> healthy;
    for( const int p : veh.wheelcache ) {
        const vehicle_part &wheel = veh.parts[p];
        if( wheel.removed || wheel.is_fake || wheel.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        st.wheel_axles.insert( wheel.mount.x() );
        if( wheel.is_available() ) {
            healthy.push_back( p );
        }
    }
    st.requires_driveline = veh.tags.count( "DRIVELINE_REQUIRED" ) != 0;
    if( !st.requires_driveline || st.wheel_axles.empty() ) {
        st.driven_wheels = std::move( healthy );
        st.issue = st.requires_driveline ? driveline_issue::no_wheels : driveline_issue::no_driveline_required;
        st.layout = compute_layout_name( veh, st.driven_wheels );
        return st;
    }
    const std::vector<const vehicle_part *> active_engines = collect_active_engines( veh );
    if( active_engines.empty() ) {
        st.issue = driveline_issue::no_working_engine;
        st.layout = "disconnected";
        st.disconnect_reason = issue_summary( st );
        return st;
    }
    st.has_working_engine = true;
    const vehicle_part *primary = nullptr;
    for( const vehicle_part *eng : active_engines ) {
        if( !primary || eng->info().power > primary->info().power ) {
            primary = eng;
        }
        for( const int ax : nearest_axles_for_mount( eng->mount.x(), st.wheel_axles ) ) {
            st.local_axles.insert( ax );
        }
    }
    st.engine_transverse = primary->info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                           std::abs( units::sin( primary->direction ) ) > 0.5;
    collect_driveline_parts( veh, st );
    bool remote_local_blocked = false;
    bool remote_transverse_blocked = false;
    const bool remote_drive = evaluate_remote_drive( active_engines, st, remote_local_blocked,
                              remote_transverse_blocked );
    for( const int p : healthy ) {
        const int axle = veh.parts[p].mount.x();
        if( st.live_differential_axles.count( axle ) &&
            ( st.local_axles.count( axle ) || remote_drive ) ) {
            st.driven_wheels.push_back( p );
        }
    }
    st.issue = classify_driveline_issue( st, remote_drive, remote_local_blocked,
                                         remote_transverse_blocked );
    st.layout = compute_layout_name( veh, st.driven_wheels );
    st.disconnect_reason = issue_summary( st );
    return st;
}

std::string format_driveline_status_line( const vehicle &veh )
{
    const driveline_status st = diagnose_driveline( veh );
    if( st.driven_wheels.empty() ) {
        return _( "Driveline: <color_light_red>disconnected</color>" );
    }
    if( st.issue != driveline_issue::none &&
        st.issue != driveline_issue::no_driveline_required ) {
        return string_format( _( "Driveline: <color_yellow>%s (partial)</color>" ), st.layout );
    }
    return string_format( _( "Driveline: <color_light_green>%s</color>" ), st.layout );
}

std::string format_driveline_detail_hint( const vehicle &veh )
{
    const driveline_status st = diagnose_driveline( veh );
    if( st.disconnect_reason.empty() ) {
        return std::string();
    }
    return string_format( "<color_yellow>%s</color>", st.disconnect_reason );
}

std::string format_driveline_install_hint( const vehicle &veh, const vpart_info &part,
        const point_rel_ms &mount_xy )
{
    if( !veh.tags.count( "DRIVELINE_REQUIRED" ) ) {
        return std::string();
    }
    const bool rel_diff = part.has_flag( "DRIVE_DIFFERENTIAL" );
    const bool rel_shaft = part.has_flag( "DRIVE_SHAFT" );
    const bool rel_xfer = part.has_flag( "TRANSFER_CASE" );
    const bool rel_engine = part.has_flag( VPFLAG_ENGINE ) || part.has_flag( "SELECTABLE_ORIENTATION" );
    if( !rel_diff && !rel_shaft && !rel_xfer && !rel_engine ) {
        return std::string();
    }
    const driveline_status st = diagnose_driveline( veh );
    std::string out = format_driveline_status_line( veh );
    if( !st.disconnect_reason.empty() ) {
        out += string_format( " (%s)", st.disconnect_reason );
    }
    out += "\n";
    if( rel_diff && !st.wheel_axles.empty() ) {
        if( st.wheel_axles.count( mount_xy.x() ) ) {
            out += string_format( _( "> <color_light_green>Aligned</color> with wheel axle x=%d.\n" ),
                                  mount_xy.x() );
        } else {
            out += string_format(
                       _( "> <color_yellow>Off-axle mount</color> (cursor x=%1$d; wheel axles: %2$s).\n" ),
                       mount_xy.x(), format_axle_positions( st.wheel_axles ) );
        }
    }
    if( rel_engine && part.has_flag( "SELECTABLE_ORIENTATION" ) ) {
        out += _( "> Longitudinal connects propeller shaft to a remote axle; transverse drives the nearest axle (requires transfer case for remote axles).\n" );
    }
    return out;
}

} // namespace ccb::domains::vehicles::drivetrain
