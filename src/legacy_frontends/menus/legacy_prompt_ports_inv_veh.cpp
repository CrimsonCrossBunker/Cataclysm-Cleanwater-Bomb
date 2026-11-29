#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "action.h"
#include "bionics.h"
#include "character.h"
#include "character_attire.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/systems_internal.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "gunmod_ui.h"
#include "game_inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "legacy_frontends/menus/advanced_inv.h"
#include "legacy_frontends/menus/editmap.h"
#include "legacy_frontends/menus/smart_controller_ui.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/menus/trade_ui.h"
#include "legacy_frontends/menus/veh_appliance_ui.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "omdata.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "pet_inventory_ui.h"
#include "point.h"
#include "sim/prompts/prompt_port_registry.h"
#include "study_zone_ui.h"
#include "type_id.h"
#include "units.h"
#include "veh_shape.h"
#include "veh_utils.h"
#include "vpart_position.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

using ccb::protocol::world_coord;
namespace sp = ccb::sim::prompts;

tripoint_bub_ms to_bub( const world_coord &wc )
{
    return tripoint_bub_ms( wc.x, wc.y, wc.z );
}

tripoint_rel_ms to_rel_3d( const world_coord &wc )
{
    return tripoint_rel_ms( wc.x, wc.y, wc.z );
}

point_rel_ms to_rel_2d( const world_coord &wc )
{
    return point_rel_ms( wc.x, wc.y );
}

tripoint_abs_omt to_omt( const world_coord &wc )
{
    return tripoint_abs_omt( wc.x, wc.y, wc.z );
}

template<typename PointT>
world_coord to_wc( const PointT &pt )
{
    return world_coord{ pt.x(), pt.y(), pt.z() };
}

world_coord to_wc_2d( const point_rel_ms &pt )
{
    return world_coord{ pt.x(), pt.y(), 0 };
}

template<typename PointT>
std::optional<world_coord> from_opt_coord( const std::optional<PointT> &pt )
{
    if( !pt.has_value() ) {
        return std::nullopt;
    }
    return to_wc( *pt );
}

std::optional<point_rel_ms> to_opt_rel_2d( const std::optional<world_coord> &wc )
{
    if( !wc.has_value() ) {
        return std::nullopt;
    }
    return to_rel_2d( *wc );
}

void emit_drop_locations(
    const drop_locations &drops,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( !emit_selected ) {
        return;
    }
    for( const drop_location &entry : drops ) {
        emit_selected( entry.first, entry.second );
    }
}

class LegacyInventoryPromptPort final : public sp::IInventoryPromptPort
{
    public:
        void inv_titled_menu_into(
            Character &you,
            const std::string &title,
            const std::string &none_message,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::titled_menu( you, title, none_message );
        }
        void inv_titled_filter_item_into(
            const std::function<bool( const item & )> &filter,
            Character &you,
            const std::string &title,
            const int radius,
            const std::string &none_message,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::titled_filter_menu(
                               filter, you, title, radius, none_message );
        }
        void inv_titled_filter_loc_into(
            const std::function<bool( const item_location & )> &filter,
            Character &you,
            const std::string &title,
            const int radius,
            const std::string &none_message,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::titled_filter_menu(
                               filter, you, title, radius, none_message );
        }
        void inv_titled_multi_filter_into(
            const std::function<bool( const item_location & )> &filter,
            Character &you,
            const std::string &title,
            const int radius,
            const std::string &none_message,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations(
                game_menus::inv::titled_multi_filter_menu(
                    filter, you, title, radius, none_message ),
                emit_selected );
        }
        void inv_common() override {
            game_menus::inv::common();
        }
        void inv_common_loc( item_location &loc ) override {
            game_menus::inv::common( loc );
        }
        void inv_compare( const std::optional<world_coord> &offset_rel ) override {
            std::optional<tripoint_rel_ms> legacy_off;
            if( offset_rel.has_value() ) {
                legacy_off = to_rel_3d( *offset_rel );
            }
            game_menus::inv::compare( legacy_off );
        }
        void inv_reassign_letter( item &it ) override {
            game_menus::inv::reassign_letter( it );
        }
        void inv_swap_letters() override {
            game_menus::inv::swap_letters();
        }
        bool inv_confirm_compare_items(
            const item &first,
            const item &second,
            const std::string &confirm_message ) override {
            return game_menus::inv::confirm_compare_items( first, second, confirm_message );
        }
        void inv_multidrop_into(
            Character &you,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations( game_menus::inv::multidrop( you ), emit_selected );
        }
        void inv_pickup_into(
            const std::vector<world_coord> &targets_bub,
            const std::vector<sp::SelectedItemLocationRef> &selection,
            Pickup::pick_info *const info,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            std::set<tripoint_bub_ms> target_set;
            for( const world_coord &wc : targets_bub ) {
                target_set.insert( to_bub( wc ) );
            }
            std::vector<drop_location> legacy_sel;
            legacy_sel.reserve( selection.size() );
            for( const sp::SelectedItemLocationRef &entry : selection ) {
                if( entry.loc != nullptr ) {
                    legacy_sel.emplace_back( *entry.loc, entry.count );
                }
            }
            if( info != nullptr ) {
                emit_drop_locations(
                    game_menus::inv::pickup( target_set, legacy_sel, *info ), emit_selected );
            } else if( !legacy_sel.empty() ) {
                emit_drop_locations(
                    game_menus::inv::pickup( target_set, legacy_sel ), emit_selected );
            } else {
                emit_drop_locations( game_menus::inv::pickup( target_set ), emit_selected );
            }
        }
        void inv_smoke_food_into(
            Character &you,
            const std::int64_t total_capacity_ml,
            const std::int64_t used_capacity_ml,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations(
                game_menus::inv::smoke_food(
                    you,
                    units::from_milliliter( total_capacity_ml ),
                    units::from_milliliter( used_capacity_ml ) ),
                emit_selected );
        }
        void inv_consume_into(
            const std::string &comestible_type_filter,
            const item_location *const container_loc,
            item_location &out_selected ) override {
            out_selected = container_loc != nullptr
                           ? game_menus::inv::consume( comestible_type_filter, *container_loc )
                           : game_menus::inv::consume( comestible_type_filter );
        }
        void inv_container_for_into(
            Character &you,
            const item &liquid,
            const int radius,
            const item *const avoid,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::container_for( you, liquid, radius, avoid );
        }
        void inv_disassemble_into( Character &you, item_location &out_selected ) override {
            out_selected = game_menus::inv::disassemble( you );
        }
        void inv_gun_to_modify_into(
            Character &you, const item &gunmod, item_location &out_selected ) override {
            out_selected = game_menus::inv::gun_to_modify( you, gunmod );
        }
        void inv_gunmod_to_remove_into(
            Character &you, item &gun, item_location &out_selected ) override {
            out_selected = game_menus::inv::gunmod_to_remove( you, gun );
        }
        void inv_read_into( Character &you, item_location &out_selected ) override {
            out_selected = game_menus::inv::read( you );
        }
        std::string inv_read_chapter_time(
            const Character &you, const item &book, const Character &reader ) override {
            return game_menus::inv::read_chapter_time( you, book, reader );
        }
        void inv_ereader_to_use_into( Character &you, item_location &out_selected ) override {
            out_selected = game_menus::inv::ereader_to_use( you );
        }
        void inv_ebookread_into(
            Character &you, item_location &ereader, item_location &out_selected ) override {
            out_selected = game_menus::inv::ebookread( you, ereader );
        }
        void inv_ebooksave_into(
            Character &who,
            item_location &ereader,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations( game_menus::inv::ebooksave( who, ereader ), emit_selected );
        }
        void inv_edevice_select_into(
            Character &who,
            item_location &used_edevice,
            const bool browse_equals,
            const bool auto_include_used_edevice,
            const bool unusable_only,
            const efile_action action,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations(
                game_menus::inv::edevice_select(
                    who, used_edevice, browse_equals,
                    auto_include_used_edevice, unusable_only, action ),
                emit_selected );
        }
        void inv_efile_select_into(
            Character &who,
            item_location &used_edevice,
            const std::vector<item_location> &target_edevices,
            const efile_action action,
            const bool from_used_edevice,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations(
                game_menus::inv::efile_select(
                    who, used_edevice, target_edevices, action, from_used_edevice ),
                emit_selected );
        }
        void inv_steal_into( Character &victim, item_location &out_selected ) override {
            out_selected = game_menus::inv::steal( victim );
        }
        void inv_use_into( item_location &out_selected ) override {
            out_selected = game_menus::inv::use();
        }
        void inv_wield_into( item_location &out_selected ) override {
            out_selected = game_menus::inv::wield();
        }
        void inv_holster_into(
            const item_location &holster,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations( game_menus::inv::holster( holster ), emit_selected );
        }
        void inv_insert_items( item_location &holster ) override {
            game_menus::inv::insert_items( holster );
        }
        void inv_unload_container_into(
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations( game_menus::inv::unload_container(), emit_selected );
        }
        void inv_saw_barrel_into(
            Character &you, item &tool, item_location &out_selected ) override {
            out_selected = game_menus::inv::saw_barrel( you, tool );
        }
        void inv_saw_stock_into(
            Character &you, item &tool, item_location &out_selected ) override {
            out_selected = game_menus::inv::saw_stock( you, tool );
        }
        void inv_pick_target_practice_gun_into(
            Character &you, item_location &out_selected ) override {
            out_selected = game_menus::inv::pick_target_practice_gun( you );
        }
        void inv_molle_attach_into(
            Character &you, item &tool, item_location &out_selected ) override {
            out_selected = game_menus::inv::molle_attach( you, tool );
        }
        void inv_veh_tool_attach_into(
            Character &you,
            const std::string &vp_name,
            const std::vector<std::string> &allowed_type_ids,
            item_location &out_selected ) override {
            std::set<itype_id> legacy_ids;
            for( const std::string &id_str : allowed_type_ids ) {
                legacy_ids.insert( itype_id( id_str ) );
            }
            out_selected = game_menus::inv::veh_tool_attach( you, vp_name, legacy_ids );
        }
        void inv_wear_into(
            Character &you,
            const std::string &bodypart_id_str,
            item_location &out_selected ) override {
            out_selected = bodypart_id_str.empty()
                           ? game_menus::inv::wear( you )
                           : game_menus::inv::wear( you, bodypart_str_id( bodypart_id_str ).id() );
        }
        void inv_take_off_into( item_location &out_selected ) override {
            out_selected = game_menus::inv::take_off();
        }
        void inv_salvage_into(
            Character &you, const salvage_actor *const actor, item_location &out_selected ) override {
            out_selected = game_menus::inv::salvage( you, actor );
        }
        void inv_repair_into(
            Character &you,
            const repair_item_actor *const actor,
            const item *const main_tool,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::repair( you, actor, main_tool );
        }
        void inv_install_bionic_into(
            Character &installer,
            Character &patron,
            Character &patient,
            const bool surgeon,
            item_location &out_selected ) override {
            out_selected = game_menus::inv::install_bionic( installer, patron, patient, surgeon );
        }
        void inv_change_sprite_into( Character &you, item_location &out_selected ) override {
            out_selected = game_menus::inv::change_sprite( you );
        }
        bool inv_unload_into( Character &you, item_location &out_selected ) override {
            std::pair<item_location, bool> res = game_menus::inv::unload( you );
            out_selected = std::move( res.first );
            return res.second;
        }
        void inv_select_ammo_into(
            Character &you,
            const item_location &loc,
            const bool prompt,
            const bool empty,
            ccb::domains::items::ItemReloadOption &out_option ) override {
            out_option = game_menus::inv::select_ammo( you, loc, prompt, empty );
        }
        void show_gunmod_ui(
            Character &who, const item_location &gun, const bool resume ) override {
            gunmod_ui::show( who, gun, resume );
        }
        void collect_trade_item_locations(
            Character &you, npc &trader, trade_item_locations &out_locations ) override {
            out_locations = trade_ui::get_item_locations( you, trader );
        }
        void run_trade_ui(
            Character &you,
            npc &trader,
            const int cost,
            const std::string &title,
            trade_run_result &out_result ) override {
            trade_ui ui( you, trader, cost, title );
            out_result = ui.perform_trade();
        }
        void pocket_management_menu(
            const std::string &title,
            const std::vector<item_location> &to_organize ) override {
            ::pocket_management_menu( title, to_organize );
        }
        void favorite_settings_menu( const item_location &il ) override {
            if( il ) {
                item_location copy( il );
                copy->get_contents().favorite_settings_menu( il );
            }
        }
        void sort_armor_ui( Character &guy ) override {
            guy.inventory_state().worn.sort_armor( guy );
        }
        void create_advanced_inv() override {
            ::create_advanced_inv();
        }
        void cancel_aim_processing() override {
            ::cancel_aim_processing();
        }
        void show_pet_equipment( monster &pet ) override {
            pet_inventory_ui::show_equipment( pet );
        }
        void show_pet_transfer( monster &pet ) override {
            pet_inventory_ui::show_transfer( pet );
        }
        char get_free_bionic_invlet( Character &p ) override {
            return ::get_free_invlet( p );
        }
        const std::set<int> &reserved_spell_invlets() override {
            return ccb::internal::magic_split::reserved_spell_invlets();
        }
};

class LegacyVehicleMapPromptPort final : public sp::IVehicleMapPromptPort
{
    public:
        void run_veh_interact(
            map &here, vehicle &veh, const world_coord mount_rel, const int deck ) override {
            veh_interact::run( here, veh, to_rel_2d( mount_rel ), deck );
        }
        std::optional<int> select_vehicle_part_index(
            map &here,
            const vehicle &veh,
            const std::function<bool( const map &, const vehicle_part & )> &sel,
            const std::string &title ) override {
            const std::optional<vpart_reference> picked =
                veh_interact::select_part( here, veh, sel, title );
            if( !picked.has_value() ) {
                return std::nullopt;
            }
            return static_cast<int>( picked->part_index() );
        }
        bool select_vehicle_service_action(
            map &here,
            vehicle &veh,
            const std::vector<std::string> &available_base_item_ids,
            const std::function<bool( const map &, const vehicle_part & )> &repair_selector,
            vehicle_service_selection &out_selection ) override {
            std::set<itype_id> legacy_ids;
            for( const std::string &id_str : available_base_item_ids ) {
                legacy_ids.insert( itype_id( id_str ) );
            }
            const std::optional<veh_interact::service_selection> picked =
                veh_interact::select_service_action_at_grid(
                    here, veh, legacy_ids, repair_selector );
            if( !picked.has_value() ) {
                return false;
            }
            out_selection = *picked;
            return true;
        }
        double query_vehicle_part_direction_on_veh_deg(
            map &here,
            const vehicle &target,
            const vpart_info &info,
            const std::optional<world_coord> &part_placement_rel ) override {
            return units::to_degrees( ::query_vehicle_part_direction(
                                          here, target, info, to_opt_rel_2d( part_placement_rel ) ) );
        }
        double query_vehicle_part_direction_at_pos_deg(
            map &here,
            const world_coord pos_bub,
            const vpart_info &info,
            const double facing_deg ) override {
            return units::to_degrees( ::query_vehicle_part_direction(
                                          here, to_bub( pos_bub ), info,
                                          units::from_degrees( facing_deg ) ) );
        }
        void orient_vehicle_part(
            map &here,
            vehicle *const veh,
            const vpart_info &vpinfo,
            const int partnum,
            const std::optional<world_coord> &part_placement_rel ) override {
            ::orient_part( here, veh, vpinfo, partnum, to_opt_rel_2d( part_placement_rel ) );
        }
        void act_vehicle_siphon( map &here, vehicle *const veh ) override {
            ::act_vehicle_siphon( here, veh );
        }
        void change_vehicle_part_shape(
            map &here, vehicle &veh, const int part_index ) override {
            if( part_index >= 0 ) {
                veh_shape( here, veh ).change_part_shape(
                    vpart_reference( veh, static_cast<size_t>( part_index ) ) );
            }
        }
        void run_veh_appliance_ui(
            map &here, vehicle &veh, const world_coord mount_rel ) override {
            veh_app_interact::run( here, veh, to_rel_2d( mount_rel ) );
        }
        void run_smart_controller_ui(
            bool &enabled, int &battery_lo, int &battery_hi ) override {
            smart_controller_ui( smart_controller_settings( enabled, battery_lo, battery_hi ) )
                .control();
        }
        bool query_veh_menu( veh_menu &menu ) override {
            return menu.query();
        }
        sp::VehicleTileDecorationInfo query_vehicle_tile_decoration(
            const vehicle &veh, const world_coord mount_rel ) override {
            const vpart_display vd =
                ccb::domains::vehicles::interaction::get_display_of_tile(
                    veh, to_rel_3d( mount_rel ) );
            sp::VehicleTileDecorationInfo out;
            out.has_part = !vd.id.is_null();
            if( out.has_part ) {
                out.is_open = vd.is_open;
                out.is_broken = vd.is_broken;
                out.tileset_id = vd.get_tileset_id();
            }
            return out;
        }
        std::optional<world_coord> choose_adjacent_tile(
            const std::string &message, const bool allow_vertical ) override {
            return from_opt_coord( ::choose_adjacent( message, allow_vertical ) );
        }
        std::optional<world_coord> choose_adjacent_tile_from(
            const world_coord origin_bub,
            const std::string &message,
            const bool allow_vertical ) override {
            return from_opt_coord(
                       ::choose_adjacent( to_bub( origin_bub ), message, allow_vertical ) );
        }
        std::optional<world_coord> choose_direction_delta(
            const std::string &message,
            const bool allow_vertical,
            const bool allow_mouse ) override {
            return from_opt_coord( ::choose_direction( message, allow_vertical, allow_mouse ) );
        }
        std::optional<world_coord> choose_adjacent_highlight_action(
            map &here,
            const std::string &message,
            const std::string &failure_message,
            const action_id action,
            const bool allow_vertical,
            const bool allow_autoselect ) override {
            return from_opt_coord(
                       ::choose_adjacent_highlight(
                           here, message, failure_message, action,
                           allow_vertical, allow_autoselect ) );
        }
        std::optional<world_coord> choose_adjacent_highlight_pred(
            map &here,
            const std::string &message,
            const std::string &failure_message,
            const std::function<bool( world_coord )> &allowed_bub,
            const bool allow_vertical,
            const bool allow_autoselect ) override {
            return from_opt_coord(
                       ::choose_adjacent_highlight(
                           here, message, failure_message,
                           [&allowed_bub]( const tripoint_bub_ms &p ) {
                               return allowed_bub && allowed_bub( to_wc( p ) );
                           },
                           allow_vertical, allow_autoselect ) );
        }
        std::optional<world_coord> choose_adjacent_highlight_from_pred(
            map &here,
            const world_coord origin_bub,
            const std::string &message,
            const std::string &failure_message,
            const std::function<bool( world_coord )> &allowed_bub,
            const bool allow_vertical,
            const bool allow_autoselect ) override {
            return from_opt_coord(
                       ::choose_adjacent_highlight(
                           here, to_bub( origin_bub ), message, failure_message,
                           [&allowed_bub]( const tripoint_bub_ms &p ) {
                               return allowed_bub && allowed_bub( to_wc( p ) );
                           },
                           allow_vertical, allow_autoselect ) );
        }
        action_id get_movement_action_from_delta(
            const world_coord delta_rel, const iso_rotate rot ) override {
            return ::get_movement_action_from_delta( to_rel_3d( delta_rel ), rot );
        }
        world_coord get_delta_from_movement_action(
            const action_id act, const iso_rotate rot ) override {
            return to_wc_2d( ::get_delta_from_movement_action( act, rot ) );
        }
        action_id handle_action_menu_ui( map &here ) override {
            return ::handle_action_menu( here );
        }
        action_id handle_interact_menu_ui( map &here, const world_coord pos_bub ) override {
            return ::handle_interact( here, to_bub( pos_bub ) );
        }
        action_id handle_main_menu_ui() override {
            return ::handle_main_menu();
        }
        void omap_display() override {
            ui::omap::display();
        }
        void omap_display_visible_weather() override {
            ui::omap::display_visible_weather();
        }
        void omap_force_quit() override {
            ui::omap::force_quit();
        }
        std::optional<world_coord> omap_choose_point(
            const std::string &message, const bool show_debug_info, const int distance ) override {
            const tripoint_abs_omt picked =
                ui::omap::choose_point( message, show_debug_info, distance );
            if( picked.is_invalid() ) {
                return std::nullopt;
            }
            return to_wc( picked );
        }
        std::optional<world_coord> omap_choose_point_z(
            const std::string &message,
            const int z,
            const bool show_debug_info,
            const int distance ) override {
            const tripoint_abs_omt picked =
                ui::omap::choose_point( message, z, show_debug_info, distance );
            if( picked.is_invalid() ) {
                return std::nullopt;
            }
            return to_wc( picked );
        }
        std::optional<world_coord> omap_choose_point_from(
            const std::string &message,
            const world_coord origin_omt,
            const bool show_debug_info,
            const int distance ) override {
            const tripoint_abs_omt picked = ui::omap::choose_point(
                                                message, to_omt( origin_omt ),
                                                show_debug_info, distance );
            if( picked.is_invalid() ) {
                return std::nullopt;
            }
            return to_wc( picked );
        }
        void omap_range_mark(
            const world_coord origin_omt,
            const int range,
            const bool add_notes,
            const std::string &message ) override {
            ui::omap::range_mark( to_omt( origin_omt ), range, add_notes, message );
        }
        void omap_line_mark(
            const world_coord origin_omt,
            const world_coord dest_omt,
            const bool add_notes,
            const std::string &message ) override {
            ui::omap::line_mark( to_omt( origin_omt ), to_omt( dest_omt ), add_notes, message );
        }
        void omap_path_mark(
            const std::vector<world_coord> &pts_omt,
            const bool add_notes,
            const std::string &message ) override {
            std::vector<tripoint_abs_omt> legacy_pts;
            legacy_pts.reserve( pts_omt.size() );
            for( const world_coord &wc : pts_omt ) {
                legacy_pts.push_back( to_omt( wc ) );
            }
            ui::omap::path_mark( legacy_pts, add_notes, message );
        }
        std::string query_oter_colorized_symbol(
            const world_coord omp,
            oter_display_args &args,
            const oter_display_options &opts,
            oter_display_lru *const lru ) override {
            const std::pair<std::string, nc_color> sym_col =
                ::oter_symbol_and_color( to_omt( omp ), args, opts, lru );
            return colorize( sym_col.first, sym_col.second );
        }
        std::string query_blended_omt_colorized_name(
            const world_coord omp, const om_vision_level vision ) override {
            const oter_vision::blended_omt blended =
                oter_vision::get_blended_omt_info( to_omt( omp ), vision );
            return colorize( blended.name, blended.color );
        }
        void update_avatar_map_memory( map &here, avatar &you ) override {
            ccb::domains::maps::update_map_memory( here, you );
        }
        void place_construction_ui( const std::vector<std::string> &group_ids ) override {
            std::vector<construction_group_str_id> legacy_groups;
            legacy_groups.reserve( group_ids.size() );
            for( const std::string &id_str : group_ids ) {
                legacy_groups.emplace_back( id_str );
            }
            ::place_construction( legacy_groups );
        }
        std::optional<std::string> construction_menu_ui( const bool blueprint ) override {
            const construction_id cid = ::construction_menu( blueprint );
            if( !cid.is_valid() ) {
                return std::nullopt;
            }
            return cid.id().str();
        }
        void display_zone_manager_ui(
            const std::shared_ptr<zone_edit_session> &server_draft ) override {
            zone_manager_ui::display_zone_manager( server_draft );
        }
        void display_zone_actions_ui(
            const std::shared_ptr<zone_edit_session> &server_draft ) override {
            zone_manager_ui::display_zone_actions( server_draft );
        }
        study_zone_ui_result query_study_zone_skills_ui( study_zone_options &options ) override {
            return ::query_study_zone_skills( options );
        }
        void run_surroundings_menu(
            avatar &you,
            map &m,
            const bool defer_action,
            const int width,
            const std::function<void( const std::function<std::optional<world_coord>()> & )> &attach_trail,
            const std::function<void( const view_action & )> &emit_selection ) override {
            std::optional<tripoint_bub_ms> path_end = std::nullopt;
            ::surroundings_menu vmenu( you, m, path_end, width );
            if( attach_trail ) {
                attach_trail( [&path_end]() {
                    return from_opt_coord( path_end );
                } );
            }
            const std::optional<view_action> sel = vmenu.execute( defer_action );
            if( sel.has_value() && emit_selection ) {
                emit_selection( *sel );
            }
        }
        void run_editmap_handle_action() override {
            editmap_ui editmap;
            editmap.handle_action();
        }
};

LegacyInventoryPromptPort inventory_port_instance;
LegacyVehicleMapPromptPort vehicle_map_port_instance;

} // namespace

void register_legacy_prompt_ports_inv_veh() noexcept
{
    sp::register_inventory_prompt_port( &inventory_port_instance );
    sp::register_vehicle_map_prompt_port( &vehicle_map_port_instance );
}

} // namespace ccb::legacy_frontends::menus
