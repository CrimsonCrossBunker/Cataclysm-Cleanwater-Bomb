#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_VEHICLE_MAP_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_VEHICLE_MAP_PROMPT_PORT_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/character_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class map;
class study_zone_options;
class vehicle;
class vpart_info;
class zone_edit_session;
struct oter_display_args;
struct oter_display_lru;
struct oter_display_options;
struct vehicle_part;
struct vehicle_service_selection;
struct view_action;
enum action_id : int;
enum class iso_rotate : int;
enum class om_vision_level : std::int8_t;
enum class study_zone_ui_result;

namespace ccb::sim::prompts
{

struct VehicleTileDecorationInfo {
    bool has_part = false;
    bool is_open = false;
    bool is_broken = false;
    std::string tileset_id;
};

struct VehMenuEntrySpec {
    std::string text;
    std::string desc;
    int symbol = 0;
    ColorAttrView symbol_color;
    ColorAttrView text_color;
    std::optional<ccb::protocol::world_coord> location;
    bool enabled = true;
    bool selected = true;
    std::optional<char> hotkey_char;
    std::optional<std::string> hotkey_action;
};

struct VehMenuPromptSpec {
    std::string title;
    std::vector<VehMenuEntrySpec> entries;
    std::optional<int> last_selected;
    std::function<void( int )> on_highlight_index;
};

struct VehMenuPromptResult {
    int selected_index = -1;
    int highlighted_index = -1;
};

class IVehicleMapPromptPort
{
    public:
        virtual ~IVehicleMapPromptPort() = default;

        virtual void run_veh_interact(
            map &here,
            vehicle &veh,
            ccb::protocol::world_coord mount_rel,
            int deck ) = 0;
        virtual std::optional<int> select_vehicle_part_index(
            map &here,
            const vehicle &veh,
            const std::function<bool( const map &, const vehicle_part & )> &sel,
            const std::string &title ) = 0;
        virtual bool select_vehicle_service_action(
            map &here,
            vehicle &veh,
            const std::vector<std::string> &available_base_item_ids,
            const std::function<bool( const map &, const vehicle_part & )> &repair_selector,
            vehicle_service_selection &out_selection ) = 0;
        virtual double query_vehicle_part_direction_on_veh_deg(
            map &here,
            const vehicle &target,
            const vpart_info &info,
            const std::optional<ccb::protocol::world_coord> &part_placement_rel ) = 0;
        virtual double query_vehicle_part_direction_at_pos_deg(
            map &here,
            ccb::protocol::world_coord pos_bub,
            const vpart_info &info,
            double facing_deg ) = 0;
        virtual void orient_vehicle_part(
            map &here,
            vehicle *veh,
            const vpart_info &vpinfo,
            int partnum,
            const std::optional<ccb::protocol::world_coord> &part_placement_rel ) = 0;
        virtual void act_vehicle_siphon( map &here, vehicle *veh ) = 0;
        virtual void change_vehicle_part_shape( map &here, vehicle &veh, int part_index ) = 0;
        virtual void run_veh_appliance_ui(
            map &here,
            vehicle &veh,
            ccb::protocol::world_coord mount_rel ) = 0;
        virtual void run_smart_controller_ui(
            bool &enabled, int &battery_lo, int &battery_hi ) = 0;
        virtual VehMenuPromptResult choose_veh_menu_index(
            const VehMenuPromptSpec &spec ) = 0;
        virtual VehicleTileDecorationInfo query_vehicle_tile_decoration(
            const vehicle &veh,
            ccb::protocol::world_coord mount_rel ) = 0;

        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_tile(
            const std::string &message,
            bool allow_vertical ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_tile_from(
            ccb::protocol::world_coord origin_bub,
            const std::string &message,
            bool allow_vertical ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_direction_delta(
            const std::string &message,
            bool allow_vertical,
            bool allow_mouse ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_action(
            map &here,
            const std::string &message,
            const std::string &failure_message,
            action_id action,
            bool allow_vertical,
            bool allow_autoselect ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_pred(
            map &here,
            const std::string &message,
            const std::string &failure_message,
            const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
            bool allow_vertical,
            bool allow_autoselect ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_from_pred(
            map &here,
            ccb::protocol::world_coord origin_bub,
            const std::string &message,
            const std::string &failure_message,
            const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
            bool allow_vertical,
            bool allow_autoselect ) = 0;
        virtual action_id get_movement_action_from_delta(
            ccb::protocol::world_coord delta_rel,
            iso_rotate rot ) = 0;
        virtual ccb::protocol::world_coord get_delta_from_movement_action(
            action_id act,
            iso_rotate rot ) = 0;
        virtual action_id handle_action_menu_ui( map &here ) = 0;
        virtual action_id handle_interact_menu_ui(
            map &here, ccb::protocol::world_coord pos_bub ) = 0;
        virtual action_id handle_main_menu_ui() = 0;

        virtual void omap_display() = 0;
        virtual void omap_display_visible_weather() = 0;
        virtual void omap_force_quit() = 0;
        virtual std::optional<ccb::protocol::world_coord> omap_choose_point(
            const std::string &message,
            bool show_debug_info,
            int distance ) = 0;
        virtual std::optional<ccb::protocol::world_coord> omap_choose_point_z(
            const std::string &message,
            int z,
            bool show_debug_info,
            int distance ) = 0;
        virtual std::optional<ccb::protocol::world_coord> omap_choose_point_from(
            const std::string &message,
            ccb::protocol::world_coord origin_omt,
            bool show_debug_info,
            int distance ) = 0;
        virtual void omap_range_mark(
            ccb::protocol::world_coord origin_omt,
            int range,
            bool add_notes,
            const std::string &message ) = 0;
        virtual void omap_line_mark(
            ccb::protocol::world_coord origin_omt,
            ccb::protocol::world_coord dest_omt,
            bool add_notes,
            const std::string &message ) = 0;
        virtual void omap_path_mark(
            const std::vector<ccb::protocol::world_coord> &pts_omt,
            bool add_notes,
            const std::string &message ) = 0;
        virtual std::string query_oter_colorized_symbol(
            ccb::protocol::world_coord omp,
            oter_display_args &args,
            const oter_display_options &opts,
            oter_display_lru *lru ) = 0;
        virtual std::string query_blended_omt_colorized_name(
            ccb::protocol::world_coord omp,
            om_vision_level vision ) = 0;

        virtual void place_construction_ui( const std::vector<std::string> &group_ids ) = 0;
        virtual std::optional<std::string> construction_menu_ui( bool blueprint ) = 0;
        virtual void display_zone_manager_ui(
            const std::shared_ptr<zone_edit_session> &server_draft ) = 0;
        virtual void display_zone_actions_ui(
            const std::shared_ptr<zone_edit_session> &server_draft ) = 0;
        virtual study_zone_ui_result query_study_zone_skills_ui(
            study_zone_options &options ) = 0;
        virtual void run_surroundings_menu(
            avatar &you,
            map &m,
            bool defer_action,
            int width,
            const std::function<void( const std::function<std::optional<ccb::protocol::world_coord>()> & )> &attach_trail,
            const std::function<void( const view_action & )> &emit_selection ) = 0;
        virtual void run_editmap_handle_action() = 0;
};

void run_veh_interact(
    map &here,
    vehicle &veh,
    ccb::protocol::world_coord mount_rel,
    int deck = -1 );
std::optional<int> select_vehicle_part_index(
    map &here,
    const vehicle &veh,
    const std::function<bool( const map &, const vehicle_part & )> &sel,
    const std::string &title = {} );
bool select_vehicle_service_action(
    map &here,
    vehicle &veh,
    const std::vector<std::string> &available_base_item_ids,
    const std::function<bool( const map &, const vehicle_part & )> &repair_selector,
    vehicle_service_selection &out_selection );
double query_vehicle_part_direction_on_veh_deg(
    map &here,
    const vehicle &target,
    const vpart_info &info,
    const std::optional<ccb::protocol::world_coord> &part_placement_rel );
double query_vehicle_part_direction_at_pos_deg(
    map &here,
    ccb::protocol::world_coord pos_bub,
    const vpart_info &info,
    double facing_deg );
void orient_vehicle_part(
    map &here,
    vehicle *veh,
    const vpart_info &vpinfo,
    int partnum,
    const std::optional<ccb::protocol::world_coord> &part_placement_rel = std::nullopt );
void act_vehicle_siphon( map &here, vehicle *veh );
void change_vehicle_part_shape( map &here, vehicle &veh, int part_index );
void run_veh_appliance_ui(
    map &here,
    vehicle &veh,
    ccb::protocol::world_coord mount_rel = {} );
void run_smart_controller_ui( bool &enabled, int &battery_lo, int &battery_hi );
VehMenuPromptResult choose_veh_menu_index( const VehMenuPromptSpec &spec );
VehicleTileDecorationInfo query_vehicle_tile_decoration(
    const vehicle &veh,
    ccb::protocol::world_coord mount_rel );

std::optional<ccb::protocol::world_coord> choose_adjacent_tile(
    const std::string &message,
    bool allow_vertical = false );
std::optional<ccb::protocol::world_coord> choose_adjacent_tile_from(
    ccb::protocol::world_coord origin_bub,
    const std::string &message,
    bool allow_vertical = false );
std::optional<ccb::protocol::world_coord> choose_direction_delta(
    const std::string &message,
    bool allow_vertical = false,
    bool allow_mouse = false );
std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_action(
    map &here,
    const std::string &message,
    const std::string &failure_message,
    action_id action,
    bool allow_vertical = false,
    bool allow_autoselect = true );
std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_pred(
    map &here,
    const std::string &message,
    const std::string &failure_message,
    const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
    bool allow_vertical = false,
    bool allow_autoselect = true );
std::optional<ccb::protocol::world_coord> choose_adjacent_highlight_from_pred(
    map &here,
    ccb::protocol::world_coord origin_bub,
    const std::string &message,
    const std::string &failure_message,
    const std::function<bool( ccb::protocol::world_coord )> &allowed_bub,
    bool allow_vertical = false,
    bool allow_autoselect = true );
action_id get_movement_action_from_delta(
    ccb::protocol::world_coord delta_rel,
    iso_rotate rot );
ccb::protocol::world_coord get_delta_from_movement_action(
    action_id act,
    iso_rotate rot );
action_id handle_action_menu_ui( map &here );
action_id handle_interact_menu_ui( map &here, ccb::protocol::world_coord pos_bub );
action_id handle_main_menu_ui();

void omap_display();
void omap_display_visible_weather();
void omap_force_quit();
std::optional<ccb::protocol::world_coord> omap_choose_point(
    const std::string &message,
    bool show_debug_info,
    int distance );
std::optional<ccb::protocol::world_coord> omap_choose_point_z(
    const std::string &message,
    int z,
    bool show_debug_info,
    int distance );
std::optional<ccb::protocol::world_coord> omap_choose_point_from(
    const std::string &message,
    ccb::protocol::world_coord origin_omt,
    bool show_debug_info,
    int distance );
void omap_range_mark(
    ccb::protocol::world_coord origin_omt,
    int range,
    bool add_notes,
    const std::string &message );
void omap_line_mark(
    ccb::protocol::world_coord origin_omt,
    ccb::protocol::world_coord dest_omt,
    bool add_notes,
    const std::string &message );
void omap_path_mark(
    const std::vector<ccb::protocol::world_coord> &pts_omt,
    bool add_notes,
    const std::string &message );
std::string query_oter_colorized_symbol(
    ccb::protocol::world_coord omp,
    oter_display_args &args,
    const oter_display_options &opts,
    oter_display_lru *lru = nullptr );
std::string query_blended_omt_colorized_name(
    ccb::protocol::world_coord omp,
    om_vision_level vision );

void place_construction_ui( const std::vector<std::string> &group_ids );
std::optional<std::string> construction_menu_ui( bool blueprint );
void display_zone_manager_ui(
    const std::shared_ptr<zone_edit_session> &server_draft = nullptr );
void display_zone_actions_ui(
    const std::shared_ptr<zone_edit_session> &server_draft = nullptr );
study_zone_ui_result query_study_zone_skills_ui( study_zone_options &options );
void run_surroundings_menu(
    avatar &you,
    map &m,
    bool defer_action,
    int width,
    const std::function<void( const std::function<std::optional<ccb::protocol::world_coord>()> & )> &attach_trail,
    const std::function<void( const view_action & )> &emit_selection );
void run_editmap_handle_action();

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_VEHICLE_MAP_PROMPT_PORT_H
