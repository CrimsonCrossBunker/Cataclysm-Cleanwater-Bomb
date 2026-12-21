#include "sim/prompts/inventory_prompt_port.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

void inv_titled_menu_into(
    Character &you,
    const std::string &title,
    const std::string &none_message,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_titled_menu_into( you, title, none_message, out_selected );
        } );
    }
}

void inv_titled_filter_item_into(
    const std::function<bool( const item & )> &filter,
    Character &you,
    const std::string &title,
    const int radius,
    const std::string &none_message,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_titled_filter_item_into( filter, you, title, radius, none_message, out_selected );
        } );
    }
}

void inv_titled_filter_loc_into(
    const std::function<bool( const item_location & )> &filter,
    Character &you,
    const std::string &title,
    const int radius,
    const std::string &none_message,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_titled_filter_loc_into( filter, you, title, radius, none_message, out_selected );
        } );
    }
}

void inv_titled_multi_filter_into(
    const std::function<bool( const item_location & )> &filter,
    Character &you,
    const std::string &title,
    const int radius,
    const std::string &none_message,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_titled_multi_filter_into(
                filter, you, title, radius, none_message, emit_selected );
        } );
    }
}

void inv_common()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_common();
        } );
    }
}

void inv_common_loc( item_location &loc )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_common_loc( loc );
        } );
    }
}

void inv_compare( const std::optional<ccb::protocol::world_coord> &offset_rel )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_compare( offset_rel );
        } );
    }
}

void inv_reassign_letter( item &it )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_reassign_letter( it );
        } );
    }
}

void inv_swap_letters()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_swap_letters();
        } );
    }
}

bool inv_confirm_compare_items(
    const item &first,
    const item &second,
    const std::string &confirm_message )
{
    if( !confirm_message.empty() ) {
        if( const std::optional<bool> ans =
                detail::try_scripted_confirm_yn( "inventory::confirm_compare_items", confirm_message ) ) {
            return *ans;
        }
    }
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->inv_confirm_compare_items( first, second, confirm_message );
        } );
    }
    return false;
}

void inv_multidrop_into(
    Character &you,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_multidrop_into( you, emit_selected );
        } );
    }
}

void inv_pickup_into(
    const std::vector<ccb::protocol::world_coord> &targets_bub,
    const std::vector<SelectedItemLocationRef> &selection,
    Pickup::pick_info *const info,
    const std::function<void( const item_location &, int )> &emit_selected,
    const bool highlight_target )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_pickup_into(
                targets_bub, selection, info, emit_selected, highlight_target );
        } );
    }
}

void inv_smoke_food_into(
    Character &you,
    const std::int64_t total_capacity_ml,
    const std::int64_t used_capacity_ml,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_smoke_food_into(
                you, total_capacity_ml, used_capacity_ml, emit_selected );
        } );
    }
}

void inv_consume_into(
    const std::string &comestible_type_filter,
    const item_location *const container_loc,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_consume_into( comestible_type_filter, container_loc, out_selected );
        } );
    }
}

void inv_container_for_into(
    Character &you,
    const item &liquid,
    const int radius,
    const item *const avoid,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_container_for_into( you, liquid, radius, avoid, out_selected );
        } );
    }
}

void inv_disassemble_into( Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_disassemble_into( you, out_selected );
        } );
    }
}

void inv_gun_to_modify_into(
    Character &you, const item &gunmod, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_gun_to_modify_into( you, gunmod, out_selected );
        } );
    }
}

void inv_gunmod_to_remove_into(
    Character &you, item &gun, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_gunmod_to_remove_into( you, gun, out_selected );
        } );
    }
}

void inv_read_into( Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_read_into( you, out_selected );
        } );
    }
}

void inv_ereader_to_use_into( Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_ereader_to_use_into( you, out_selected );
        } );
    }
}

void inv_ebookread_into(
    Character &you, item_location &ereader, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_ebookread_into( you, ereader, out_selected );
        } );
    }
}

void inv_ebooksave_into(
    Character &who,
    item_location &ereader,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_ebooksave_into( who, ereader, emit_selected );
        } );
    }
}

void inv_edevice_select_into(
    Character &who,
    item_location &used_edevice,
    const bool browse_equals,
    const bool auto_include_used_edevice,
    const bool unusable_only,
    const efile_action action,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_edevice_select_into(
                who, used_edevice, browse_equals, auto_include_used_edevice,
                unusable_only, action, emit_selected );
        } );
    }
}

void inv_efile_select_into(
    Character &who,
    item_location &used_edevice,
    const std::vector<item_location> &target_edevices,
    const efile_action action,
    const bool from_used_edevice,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_efile_select_into(
                who, used_edevice, target_edevices, action, from_used_edevice, emit_selected );
        } );
    }
}

void inv_steal_into( Character &victim, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_steal_into( victim, out_selected );
        } );
    }
}

void inv_use_into( item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_use_into( out_selected );
        } );
    }
}

void inv_wield_into( item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_wield_into( out_selected );
        } );
    }
}

void inv_holster_into(
    const item_location &holster,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_holster_into( holster, emit_selected );
        } );
    }
}

void inv_insert_items( item_location &holster )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_insert_items( holster );
        } );
    }
}

void inv_unload_container_into(
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_unload_container_into( emit_selected );
        } );
    }
}

void inv_saw_barrel_into(
    Character &you, item &tool, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_saw_barrel_into( you, tool, out_selected );
        } );
    }
}

void inv_saw_stock_into(
    Character &you, item &tool, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_saw_stock_into( you, tool, out_selected );
        } );
    }
}

void inv_pick_target_practice_gun_into(
    Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_pick_target_practice_gun_into( you, out_selected );
        } );
    }
}

void inv_molle_attach_into(
    Character &you, item &tool, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_molle_attach_into( you, tool, out_selected );
        } );
    }
}

void inv_veh_tool_attach_into(
    Character &you,
    const std::string &vp_name,
    const std::vector<std::string> &allowed_type_ids,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_veh_tool_attach_into( you, vp_name, allowed_type_ids, out_selected );
        } );
    }
}

void inv_wear_into(
    Character &you,
    const std::string &bodypart_id_str,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_wear_into( you, bodypart_id_str, out_selected );
        } );
    }
}

void inv_take_off_into( item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_take_off_into( out_selected );
        } );
    }
}

void inv_salvage_into(
    Character &you, const salvage_actor *const actor, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_salvage_into( you, actor, out_selected );
        } );
    }
}

void inv_repair_into(
    Character &you,
    const repair_item_actor *const actor,
    const item *const main_tool,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_repair_into( you, actor, main_tool, out_selected );
        } );
    }
}

void inv_install_bionic_into(
    Character &installer,
    Character &patron,
    Character &patient,
    const bool surgeon,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_install_bionic_into( installer, patron, patient, surgeon, out_selected );
        } );
    }
}

void inv_change_sprite_into( Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_change_sprite_into( you, out_selected );
        } );
    }
}

bool inv_unload_into( Character &you, item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->inv_unload_into( you, out_selected );
        } );
    }
    return false;
}

void inv_select_ammo_into(
    Character &you,
    const item_location &loc,
    const bool prompt,
    const bool empty,
    ccb::domains::items::ItemReloadOption &out_option )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->inv_select_ammo_into( you, loc, prompt, empty, out_option );
        } );
    }
}

void show_gunmod_ui(
    Character &who, const item_location &gun, const bool resume )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->show_gunmod_ui( who, gun, resume );
        } );
    }
}

void run_trade_ui(
    Character &you,
    npc &trader,
    const int cost,
    const std::string &title,
    trade_run_result &out_result )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_trade_ui( you, trader, cost, title, out_result );
        } );
    }
}

void pocket_management_menu(
    const std::string &title,
    const std::vector<item_location> &to_organize )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->pocket_management_menu( title, to_organize );
        } );
    }
}

void favorite_settings_menu( const item_location &il )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->favorite_settings_menu( il );
        } );
    }
}

void sort_armor_ui( Character &guy )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->sort_armor_ui( guy );
        } );
    }
}

void create_advanced_inv()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->create_advanced_inv();
        } );
    }
}

void show_pet_equipment( monster &pet )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->show_pet_equipment( pet );
        } );
    }
}

void show_pet_transfer( monster &pet )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( IInventoryPromptPort *const port = inventory_prompt_port() ) {
        detail::ui_call( [&]() {
            port->show_pet_transfer( pet );
        } );
    }
}

} // namespace ccb::sim::prompts
