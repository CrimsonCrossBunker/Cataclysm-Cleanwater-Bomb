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
        port->run_veh_interact( here, veh, mount_rel, deck );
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
        return port->select_vehicle_part_index( here, veh, sel, title );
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
        return port->select_vehicle_service_action(
                   here, veh, available_base_item_ids, repair_selector, out_selection );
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
        return port->query_vehicle_part_direction_on_veh_deg(
                   here, target, info, part_placement_rel );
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
        return port->query_vehicle_part_direction_at_pos_deg(
                   here, pos_bub, info, facing_deg );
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
        port->orient_vehicle_part( here, veh, vpinfo, partnum, part_placement_rel );
    }
}

void act_vehicle_siphon( map &here, vehicle *const veh )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->act_vehicle_siphon( here, veh );
    }
}

void change_vehicle_part_shape( map &here, vehicle &veh, const int part_index )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->change_vehicle_part_shape( here, veh, part_index );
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
        port->run_veh_appliance_ui( here, veh, mount_rel );
    }
}

void run_smart_controller_ui( bool &enabled, int &battery_lo, int &battery_hi )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->run_smart_controller_ui( enabled, battery_lo, battery_hi );
    }
}

bool query_veh_menu( veh_menu &menu )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->query_veh_menu( menu );
    }
    return false;
}

VehicleTileDecorationInfo query_vehicle_tile_decoration(
    const vehicle &veh,
    const ccb::protocol::world_coord mount_rel )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->query_vehicle_tile_decoration( veh, mount_rel );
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
        return port->choose_adjacent_tile( message, allow_vertical );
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
        return port->choose_adjacent_tile_from( origin_bub, message, allow_vertical );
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
        return port->choose_direction_delta( message, allow_vertical, allow_mouse );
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
        return port->choose_adjacent_highlight_action(
                   here, message, failure_message, action, allow_vertical, allow_autoselect );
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
        return port->choose_adjacent_highlight_pred(
                   here, message, failure_message, allowed_bub, allow_vertical, allow_autoselect );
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
        return port->choose_adjacent_highlight_from_pred(
                   here, origin_bub, message, failure_message, allowed_bub,
                   allow_vertical, allow_autoselect );
    }
    return std::nullopt;
}

action_id get_movement_action_from_delta(
    const ccb::protocol::world_coord delta_rel,
    const iso_rotate rot )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->get_movement_action_from_delta( delta_rel, rot );
    }
    return static_cast<action_id>( 0 );
}

ccb::protocol::world_coord get_delta_from_movement_action(
    const action_id act,
    const iso_rotate rot )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->get_delta_from_movement_action( act, rot );
    }
    return ccb::protocol::world_coord{ 0, 0, 0 };
}

action_id handle_action_menu_ui( map &here )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->handle_action_menu_ui( here );
    }
    return static_cast<action_id>( 0 );
}

action_id handle_interact_menu_ui( map &here, const ccb::protocol::world_coord pos_bub )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->handle_interact_menu_ui( here, pos_bub );
    }
    return static_cast<action_id>( 0 );
}

action_id handle_main_menu_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<action_id>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->handle_main_menu_ui();
    }
    return static_cast<action_id>( 0 );
}

void omap_display()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->omap_display();
    }
}

void omap_display_visible_weather()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->omap_display_visible_weather();
    }
}

void omap_force_quit()
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->omap_force_quit();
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
        return port->omap_choose_point( message, show_debug_info, distance );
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
        return port->omap_choose_point_z( message, z, show_debug_info, distance );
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
        return port->omap_choose_point_from( message, origin_omt, show_debug_info, distance );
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
        port->omap_range_mark( origin_omt, range, add_notes, message );
    }
}

void omap_line_mark(
    const ccb::protocol::world_coord origin_omt,
    const ccb::protocol::world_coord dest_omt,
    const bool add_notes,
    const std::string &message )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->omap_line_mark( origin_omt, dest_omt, add_notes, message );
    }
}

void omap_path_mark(
    const std::vector<ccb::protocol::world_coord> &pts_omt,
    const bool add_notes,
    const std::string &message )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->omap_path_mark( pts_omt, add_notes, message );
    }
}

std::string query_oter_colorized_symbol(
    const ccb::protocol::world_coord omp,
    oter_display_args &args,
    const oter_display_options &opts,
    oter_display_lru *const lru )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->query_oter_colorized_symbol( omp, args, opts, lru );
    }
    return {};
}

std::string query_blended_omt_colorized_name(
    const ccb::protocol::world_coord omp,
    const om_vision_level vision )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->query_blended_omt_colorized_name( omp, vision );
    }
    return {};
}

void update_avatar_map_memory( map &here, avatar &you )
{
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->update_avatar_map_memory( here, you );
    }
}

void place_construction_ui( const std::vector<std::string> &group_ids )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->place_construction_ui( group_ids );
    }
}

std::optional<std::string> construction_menu_ui( const bool blueprint )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->construction_menu_ui( blueprint );
    }
    return std::nullopt;
}

void display_zone_manager_ui( const std::shared_ptr<zone_edit_session> &server_draft )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->display_zone_manager_ui( server_draft );
    }
}

void display_zone_actions_ui( const std::shared_ptr<zone_edit_session> &server_draft )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->display_zone_actions_ui( server_draft );
    }
}

study_zone_ui_result query_study_zone_skills_ui( study_zone_options &options )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return static_cast<study_zone_ui_result>( 0 );
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        return port->query_study_zone_skills_ui( options );
    }
    return static_cast<study_zone_ui_result>( 0 );
}

void run_surroundings_menu(
    avatar &you,
    map &m,
    const bool defer_action,
    const int width,
    const std::function<void( const std::function<std::optional<ccb::protocol::world_coord>()> & )> &attach_trail,
    const std::function<void( const view_action & )> &emit_selection )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->run_surroundings_menu(
            you, m, defer_action, width, attach_trail, emit_selection );
    }
}

void run_editmap_handle_action()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IVehicleMapPromptPort *const port = vehicle_map_prompt_port() ) {
        port->run_editmap_handle_action();
    }
}

} // namespace ccb::sim::prompts
