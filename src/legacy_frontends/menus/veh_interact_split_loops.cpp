#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/creatures/creature_tracker.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace
{
std::optional<veh_interact::service_selection> handle_service_menu_action(
    map &here, vehicle *veh, const std::string &action,
    const std::vector<int> &parts_here, const std::set<itype_id> *service_install_items,
    const std::function<bool( const map &, const vehicle_part & )> &service_repair_filter,
    std::optional<std::string> &msg, std::function<void()> on_install,
    std::function<std::optional<int>()> pick_part,
    std::function<std::optional<veh_interact::service_selection>()> batch_install,
    const point_rel_ms &cursor_vp_mount, int cursor_level, vehicle_action &sel_cmd,
    const vpart_info *&sel_vpart_info,
    std::function<bool( const map &, const vehicle_part & )> &part_selection_filter )
{
    ( void )here;
    if( action == "BATCH_INSTALL" ) {
        if( service_install_items == nullptr || service_install_items->empty() ) {
            msg = _( "Neither side has a tradable vehicle part available for installation." );
            return std::nullopt;
        }
        return batch_install();
    }
    if( action == "INSTALL" ) {
        if( service_install_items == nullptr || service_install_items->empty() ) {
            msg = _( "Neither side has a tradable vehicle part available for installation." );
            return std::nullopt;
        }
        sel_cmd = VEHICLE_QUIT;
        on_install();
        if( sel_cmd == VEHICLE_INSTALL && sel_vpart_info != nullptr ) {
            veh_interact::service_selection result;
            result.action = veh_interact::service_action::install;
            result.mount = -cursor_vp_mount;
            result.mount_level = cursor_level;
            result.part_id = sel_vpart_info->id;
            return result;
        }
        return std::nullopt;
    }
    if( action == "REPAIR" ) {
        part_selection_filter = service_repair_filter;
        if( const std::optional<int> selected = pick_part() ) {
            veh_interact::service_selection result;
            result.action = veh_interact::service_action::repair;
            result.part_index = *selected;
            result.mount = veh->part( *selected ).mount;
            result.mount_level = veh->part( *selected ).mount_level;
            result.part_id = veh->part( *selected ).info().id;
            return result;
        }
        return std::nullopt;
    }
    if( action == "REMOVE" ) {
        part_selection_filter = [veh]( const map &, const vehicle_part & part ) {
            return !veh_interact::service_removal_denial( *veh, veh->index_of_part( &part ) );
        };
        if( const std::optional<int> selected = pick_part() ) {
            veh_interact::service_selection result;
            result.action = veh_interact::service_action::remove;
            result.part_index = *selected;
            result.mount = veh->part( *selected ).mount;
            result.mount_level = veh->part( *selected ).mount_level;
            result.part_id = veh->part( *selected ).info().id;
            return result;
        }
        for( const int index : parts_here ) {
            if( const std::optional<std::string> denial =
                    veh_interact::service_removal_denial( *veh, index ) ) {
                msg = *denial;
                break;
            }
        }
    }
    return std::nullopt;
}
} // namespace

std::optional<vpart_reference> veh_interact::select_part_at_grid( map &here, vehicle &veh,
        const part_selector &sel )
{
    const vehicle_part_range all_parts = veh.get_all_parts();
    const bool has_matching_part = std::any_of( all_parts.begin(), all_parts.end(),
    [&here, &sel]( const vpart_reference & vpr ) {
        return sel( here, vpr.part() );
    } );
    if( !has_matching_part ) {
        return std::nullopt;
    }

    veh_interact vehint( here, veh );
    vehint.part_selection_mode = true;
    vehint.part_selection_filter = sel;
    const std::optional<int> selected_part_index = vehint.do_part_selection_loop( here );
    if( !selected_part_index ) {
        return std::nullopt;
    }
    return vpart_reference( veh, *selected_part_index );
}

std::optional<veh_interact::service_selection>
veh_interact::select_service_action_at_grid( map &here, vehicle &veh,
        const std::set<itype_id> &available_base_items, const part_selector &repair_selector )
{
    veh_interact vehint( here, veh );
    vehint.vehicle_service_mode = true;
    vehint.main_context.register_action( "BATCH_INSTALL" );
    vehint.service_install_items = &available_base_items;
    vehint.service_repair_filter = repair_selector;
    vehint.move_cursor( here, point_rel_ms::zero );
    return vehint.do_vehicle_service_loop( here );
}

std::optional<veh_interact::service_selection> veh_interact::do_vehicle_service_loop(
    map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    while( true ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "SELECT" ) {
            handle_preview_click( here );
        } else if( action == "QUIT" ) {
            return std::nullopt;
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        } else if( const std::optional<service_selection> selected = handle_service_menu_action(
                       here, veh, action, parts_here, service_install_items,
                       service_repair_filter, msg,
        [this, &here]() {
            do_install( here );
        },
        [this, &here]() {
            return select_part_at_cursor( here );
        },
        [this, &here]() {
            std::optional<service_selection> res = do_service_batch_install( here );
            if( !res ) {
                move_cursor( here, point_rel_ms::zero );
            }
            return res;
        },
        cursor_vp_mount, cursor_level, sel_cmd, sel_vpart_info, part_selection_filter ) ) {
            return selected;
        }
    }
}

std::optional<veh_interact::service_selection> veh_interact::do_service_batch_install( map &here )
{
    restore_on_out_of_scope restore_start( service_area_start );
    restore_on_out_of_scope restore_end( service_area_end );
    restore_on_out_of_scope restore_title( title );
    service_area_start = -cursor_vp_mount;
    service_area_end.reset();
    bool first_corner_selected = false;
    while( true ) {
        if( !first_corner_selected ) {
            service_area_start = -cursor_vp_mount;
        }
        title = first_corner_selected ? _( "Batch install: choose the opposite corner" ) :
                _( "Batch install: choose the first corner" );
        msg = string_format( _( "Move the cursor and use %1$s to select a corner.  %2$s cancels "
                                "the selection and returns to vehicle services.\n"
                                "The selected rectangle may contain at most %3$d tiles." ),
                             main_context.get_desc( "CONFIRM" ), main_context.get_desc( "QUIT" ),
                             service_installation_area_limit );
        calc_overview( here );
        ui_manager::redraw();
        const std::string action = main_context.handle_input();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "SELECT" ) {
            handle_preview_click( here );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            const int previous_level = cursor_level;
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
            if( cursor_level != previous_level ) {
                first_corner_selected = false;
                service_area_start = -cursor_vp_mount;
            }
        } else if( action == "QUIT" ) {
            msg.reset();
            return std::nullopt;
        } else if( action == "CONFIRM" || action == "BATCH_INSTALL" ) {
            if( !first_corner_selected ) {
                first_corner_selected = true;
                continue;
            }
            if( vehicle_service_installation_area_size( *service_area_start, -cursor_vp_mount ) == 0 ) {
                popup( _( "Select a smaller rectangle (at most %d tiles)." ),
                       service_installation_area_limit );
                continue;
            }
            service_area_end = -cursor_vp_mount;
            move_cursor( here, point_rel_ms::zero );
            sel_cmd = VEHICLE_QUIT;
            do_install( here );
            if( sel_cmd != VEHICLE_INSTALL || sel_vpart_info == nullptr ) {
                return std::nullopt;
            }
            service_selection result;
            result.action = service_action::install_batch;
            result.mount_level = cursor_level;
            result.part_id = sel_vpart_info->id;
            result.mounts = service_installation_mounts( here, *veh, *service_area_start,
                *service_area_end, *sel_vpart_info, cursor_level );
            if( result.mounts.empty() ) {
                return std::nullopt;
            }
            const int skipped = vehicle_service_installation_area_size( *service_area_start,
                *service_area_end ) - static_cast<int>( result.mounts.size() );
            if( skipped > 0 ) {
                uilist menu;
                menu.text = string_format( _( "%1$d tiles in the selected rectangle cannot accept %2$s.  "
                                              "%3$d tiles can accept it.  How would you like to proceed?" ),
                                           skipped, sel_vpart_info->name(), result.mounts.size() );
                menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Cancel installation" ) );
                menu.addentry( 1, true, MENU_AUTOASSIGN,
                               _( "Ignore incompatible tiles and install on the remaining tiles" ) );
                menu.query();
                if( menu.ret != 1 ) {
                    return std::nullopt;
                }
            }
            result.mount = result.mounts.front();
            return result;
        }
    }
}

std::optional<int> veh_interact::do_part_selection_loop( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( true ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "SELECT" ) {
            handle_preview_click( here );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        } else if( action == "CONFIRM" ) {
            if( const std::optional<int> selected = select_part_at_cursor( here ) ) {
                return selected;
            }
        } else if( action == "QUIT" ) {
            return std::nullopt;
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        }
    }
}

std::optional<int> veh_interact::select_part_at_cursor( map &here )
{
    std::vector<int> selectable_parts;
    for( size_t i = 0; i < parts_here.size(); ++i ) {
        vehicle_part &pt = veh->part( parts_here[i] );
        if( part_selection_filter && part_selection_filter( here, pt ) ) {
            selectable_parts.push_back( static_cast<int>( i ) );
        }
    }
    if( selectable_parts.empty() ) {
        msg = _( "There are no selectable parts at this position." );
        return std::nullopt;
    }

    restore_on_out_of_scope previous_title( title );
    title = _( "Choose a part here:" );
    restore_on_out_of_scope previous_highlight( highlight_part );
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    int pos = 0;

    while( true ) {
        highlight_part = selectable_parts[pos];
        ui_manager::redraw();
        const std::string action = main_context.handle_input();
        if( action == "CONFIRM" ) {
            return parts_here[selectable_parts[pos]];
        }
        if( action == "QUIT" ) {
            return std::nullopt;
        }
        move_in_list( pos, action, selectable_parts.size() );
    }
}

void veh_interact::change_deck( map &here, int dz )
{
    int highest = 0;
    for( const vpart_reference &part : veh->get_all_parts() ) {
        highest = std::max( highest, part.part().mount_level );
    }
    const int next = cursor_level + dz;
    if( next < 0 || next > std::min( highest + 1, 10 ) ||
        !here.inbounds( ccb::domains::vehicles::topology::mount_to_tripoint( *( veh ), &here,
                tripoint_rel_ms( -cursor_vp_mount, next ) ) ) ) {
        return;
    }
    cursor_level = next;
    start_at = 0;
    start_limit = 0;
    move_cursor( here, point_rel_ms::zero );
}

void veh_interact::move_cursor( map &here, const point_rel_ms &d, int dstart_at )
{
    cursor_vp_mount += d.rotate( 3 );
    if( d != point_rel_ms::zero ) {
        start_limit = 0;
    } else {
        start_at += dstart_at;
    }

    cpart = part_at( point_rel_ms::zero );
    const point_rel_ms vd = -cursor_vp_mount;
    const tripoint_bub_ms vehp = ccb::domains::vehicles::topology::mount_to_tripoint( *( veh ), &here,
        tripoint_rel_ms( vd, cursor_level ) );
    const bool has_critter = get_creature_tracker().creature_at( vehp );
    terrain_here = here.ter( vehp ).obj();
    bool obstruct = ccb::domains::maps::impassable_ter_furn( here, vehp );
    const optional_vpart_position ovp = here.veh_at( vehp );
    if( ovp && &ovp->vehicle() != veh ) {
        obstruct = true;
    }

    can_mount.clear();
    if( !obstruct || service_area_end ) {
        std::vector<const vpart_info *> req_missing;
        for( const vpart_info *candidate : install_candidates_by_name ) {
            const vpart_info &vpi = *candidate;
            if( !service_area_end && has_critter && vpi.has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            if( vpi.has_flag( "NO_INSTALL_HIDDEN" ) || vpi.has_flag( VPFLAG_APPLIANCE ) ) {
                continue;
            }
            if( vehicle_service_mode &&
                ( service_install_items == nullptr ||
                  service_install_items->count( vpi.base_item ) == 0 ) ) {
                continue;
            }
            if( service_area_end && service_installation_mounts( here, *veh, *service_area_start,
                    *service_area_end, vpi, cursor_level ).empty() ) {
                continue;
            }
            if( can_potentially_install( vpi ) ) {
                can_mount.push_back( &vpi );
            } else if( !vehicle_service_mode ) {
                req_missing.push_back( &vpi );
            }
        }
        can_mount.insert( can_mount.end(), req_missing.cbegin(), req_missing.cend() );
    }

    need_repair.clear();
    parts_here.clear();
    if( cpart >= 0 ) {
        parts_here = veh->parts_at_relative( veh->part( cpart ).mount_pos3(), true );
        for( size_t i = 0; i < parts_here.size(); i++ ) {
            vehicle_part &pt = veh->part( parts_here[i] );
            if( pt.is_repairable() || pt.is_broken() ) {
                need_repair.push_back( i );
            }
        }
    }

    cache_tool_availability_update_lifting( vehp );
}
