#include "sim/prompts/vehicle_map_prompt_port.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

void run_veh_interact(
    map &here,
    vehicle &veh,
    const ccb::protocol::world_coord mount_rel,
    const int deck )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_veh_interact( here, veh, mount_rel, deck );
        } );
    }
}

std::optional<int> select_vehicle_part_index(
    map &here,
    const vehicle &veh,
    const std::function<bool( const map &, const vehicle_part & )> &sel,
    const std::string &title )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->select_vehicle_part_index( here, veh, sel, title );
        } );
    }
    return std::nullopt;
}

bool select_vehicle_service_action(
    map &here,
    vehicle &veh,
    const std::vector<std::string> &available_base_item_ids,
    const std::function<bool( const map &, const vehicle_part & )> &repair_selector,
    vehicle_service_selection &out_selection )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->select_vehicle_service_action(
                       here, veh, available_base_item_ids, repair_selector, out_selection );
        } );
    }
    return false;
}

double query_vehicle_part_direction_on_veh_deg(
    map &here,
    const vehicle &target,
    const vpart_info &info,
    const std::optional<ccb::protocol::world_coord> &part_placement_rel )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return 0.0;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->query_vehicle_part_direction_on_veh_deg(
                       here, target, info, part_placement_rel );
        } );
    }
    return 0.0;
}

double query_vehicle_part_direction_at_pos_deg(
    map &here,
    const ccb::protocol::world_coord pos_bub,
    const vpart_info &info,
    const double facing_deg )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return facing_deg;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->query_vehicle_part_direction_at_pos_deg(
                       here, pos_bub, info, facing_deg );
        } );
    }
    return facing_deg;
}

void orient_vehicle_part(
    map &here,
    vehicle *const veh,
    const vpart_info &vpinfo,
    const int partnum,
    const std::optional<ccb::protocol::world_coord> &part_placement_rel )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->orient_vehicle_part( here, veh, vpinfo, partnum, part_placement_rel );
        } );
    }
}

void act_vehicle_siphon( map &here, vehicle *const veh )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->act_vehicle_siphon( here, veh );
        } );
    }
}

void change_vehicle_part_shape( map &here, vehicle &veh, const int part_index )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->change_vehicle_part_shape( here, veh, part_index );
        } );
    }
}

void run_veh_appliance_ui(
    map &here,
    vehicle &veh,
    const ccb::protocol::world_coord mount_rel )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_veh_appliance_ui( here, veh, mount_rel );
        } );
    }
}

void run_smart_controller_ui( bool &enabled, int &battery_lo, int &battery_hi )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_smart_controller_ui( enabled, battery_lo, battery_hi );
        } );
    }
}

VehMenuPromptResult choose_veh_menu_index( const VehMenuPromptSpec &spec )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return {};
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_veh_menu_index( spec );
        } );
    }
    return {};
}

std::optional<ccb::protocol::world_coord> choose_adjacent_tile(
    const std::string &message,
    const bool allow_vertical )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_tile( message, allow_vertical );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_adjacent_tile_from(
    const ccb::protocol::world_coord origin_bub,
    const std::string &message,
    const bool allow_vertical )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_tile_from( origin_bub, message, allow_vertical );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_direction_delta(
    const std::string &message,
    const bool allow_vertical,
    const bool allow_mouse )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_direction_delta( message, allow_vertical, allow_mouse );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_action(
    map &here,
    const std::string &message,
    const std::string &failure_message,
    const action_id action,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_highlight_action(
                       here, message, failure_message, action, allow_vertical, allow_autoselect );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_pred(
    map &here,
    const std::string &message,
    const std::string &failure_message,
    const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_highlight_pred(
                       here, message, failure_message, allowed_bub, allow_vertical, allow_autoselect );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_from_pred(
    map &here,
    const ccb::protocol::world_coord origin_bub,
    const std::string &message,
    const std::string &failure_message,
    const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
    const bool allow_vertical,
    const bool allow_autoselect )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_adjacent_highlight_from_pred(
                       here, origin_bub, message, failure_message, allowed_bub,
                       allow_vertical, allow_autoselect );
        } );
    }
    return std::nullopt;
}

action_id handle_action_menu_ui( map &here )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->handle_action_menu_ui( here );
        } );
    }
    return static_cast<action_id>( 0 );
}

action_id handle_interact_menu_ui( map &here, const ccb::protocol::world_coord pos_bub )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->handle_interact_menu_ui( here, pos_bub );
        } );
    }
    return static_cast<action_id>( 0 );
}

action_id handle_main_menu_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->handle_main_menu_ui();
        } );
    }
    return static_cast<action_id>( 0 );
}

void omap_display()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_display();
        } );
    }
}

void omap_display_visible_weather()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_display_visible_weather();
        } );
    }
}

void omap_force_quit()
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_force_quit();
        } );
    }
}

std::optional<ccb::protocol::world_coord> omap_choose_point(
    const std::string &message,
    const bool show_debug_info,
    const int distance )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->omap_choose_point( message, show_debug_info, distance );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> omap_choose_point_z(
    const std::string &message,
    const int z,
    const bool show_debug_info,
    const int distance )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->omap_choose_point_z( message, z, show_debug_info, distance );
        } );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> omap_choose_point_from(
    const std::string &message,
    const ccb::protocol::world_coord origin_omt,
    const bool show_debug_info,
    const int distance )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->omap_choose_point_from( message, origin_omt, show_debug_info, distance );
        } );
    }
    return std::nullopt;
}

void omap_range_mark(
    const ccb::protocol::world_coord origin_omt,
    const int range,
    const bool add_notes,
    const std::string &message )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_range_mark( origin_omt, range, add_notes, message );
        } );
    }
}

void omap_line_mark(
    const ccb::protocol::world_coord origin_omt,
    const ccb::protocol::world_coord dest_omt,
    const bool add_notes,
    const std::string &message )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_line_mark( origin_omt, dest_omt, add_notes, message );
        } );
    }
}

void omap_path_mark(
    const std::vector<ccb::protocol::world_coord> &pts_omt,
    const bool add_notes,
    const std::string &message )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->omap_path_mark( pts_omt, add_notes, message );
        } );
    }
}

void place_construction_ui( const std::vector<std::string> &group_ids )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->place_construction_ui( group_ids );
        } );
    }
}

std::optional<std::string> construction_menu_ui( const bool blueprint )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->construction_menu_ui( blueprint );
        } );
    }
    return std::nullopt;
}

void display_zone_manager_ui( const std::shared_ptr<zone_edit_session> &server_draft )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->display_zone_manager_ui( server_draft );
        } );
    }
}

void display_zone_actions_ui( const std::shared_ptr<zone_edit_session> &server_draft )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->display_zone_actions_ui( server_draft );
        } );
    }
}

study_zone_ui_result query_study_zone_skills_ui( study_zone_options &options )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<study_zone_ui_result>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->query_study_zone_skills_ui( options );
        } );
    }
    return static_cast<study_zone_ui_result>( 0 );
}

void run_surroundings_menu(
    Character &you,
    map &m,
    const bool defer_action,
    const int width,
    const std::optional<ccb::protocol::world_coord> &path_start,
    const std::function<void( const view_action & )> &emit_selection )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_surroundings_menu(
                you, m, defer_action, width, path_start, emit_selection );
        } );
    }
}

void run_editmap_handle_action()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_editmap_handle_action();
        } );
    }
}

} // namespace ccb::sim::prompts
