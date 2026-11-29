#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_INVENTORY_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_INVENTORY_PROMPT_PORT_H

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/character_fwd.h"
#include "core/item_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class repair_item_actor;
class salvage_actor;
enum efile_action : int;
struct trade_item_locations;
struct trade_run_result;

namespace Pickup
{
struct pick_info;
} // namespace Pickup

namespace ccb::domains::items
{
class ItemReloadOption;
} // namespace ccb::domains::items

namespace ccb::sim::prompts
{

class IInventoryPromptPort
{
    public:
        virtual ~IInventoryPromptPort() = default;

        virtual void inv_titled_menu_into(
            Character &you,
            const std::string &title,
            const std::string &none_message,
            item_location &out_selected ) = 0;
        virtual void inv_titled_filter_item_into(
            const std::function<bool( const item & )> &filter,
            Character &you,
            const std::string &title,
            int radius,
            const std::string &none_message,
            item_location &out_selected ) = 0;
        virtual void inv_titled_filter_loc_into(
            const std::function<bool( const item_location & )> &filter,
            Character &you,
            const std::string &title,
            int radius,
            const std::string &none_message,
            item_location &out_selected ) = 0;
        virtual void inv_titled_multi_filter_into(
            const std::function<bool( const item_location & )> &filter,
            Character &you,
            const std::string &title,
            int radius,
            const std::string &none_message,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;

        virtual void inv_common() = 0;
        virtual void inv_common_loc( item_location &loc ) = 0;
        virtual void inv_compare( const std::optional<ccb::protocol::world_coord> &offset_rel ) = 0;
        virtual void inv_reassign_letter( item &it ) = 0;
        virtual void inv_swap_letters() = 0;
        virtual bool inv_confirm_compare_items(
            const item &first,
            const item &second,
            const std::string &confirm_message ) = 0;

        virtual void inv_multidrop_into(
            Character &you,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_pickup_into(
            const std::vector<ccb::protocol::world_coord> &targets_bub,
            const std::vector<SelectedItemLocationRef> &selection,
            Pickup::pick_info *info,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_smoke_food_into(
            Character &you,
            std::int64_t total_capacity_ml,
            std::int64_t used_capacity_ml,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;

        virtual void inv_consume_into(
            const std::string &comestible_type_filter,
            const item_location *container_loc,
            item_location &out_selected ) = 0;
        virtual void inv_container_for_into(
            Character &you,
            const item &liquid,
            int radius,
            const item *avoid,
            item_location &out_selected ) = 0;
        virtual void inv_disassemble_into( Character &you, item_location &out_selected ) = 0;
        virtual void inv_gun_to_modify_into(
            Character &you, const item &gunmod, item_location &out_selected ) = 0;
        virtual void inv_gunmod_to_remove_into(
            Character &you, item &gun, item_location &out_selected ) = 0;
        virtual void inv_read_into( Character &you, item_location &out_selected ) = 0;
        virtual std::string inv_read_chapter_time(
            const Character &you, const item &book, const Character &reader ) = 0;
        virtual void inv_ereader_to_use_into( Character &you, item_location &out_selected ) = 0;
        virtual void inv_ebookread_into(
            Character &you, item_location &ereader, item_location &out_selected ) = 0;
        virtual void inv_ebooksave_into(
            Character &who,
            item_location &ereader,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_edevice_select_into(
            Character &who,
            item_location &used_edevice,
            bool browse_equals,
            bool auto_include_used_edevice,
            bool unusable_only,
            efile_action action,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_efile_select_into(
            Character &who,
            item_location &used_edevice,
            const std::vector<item_location> &target_edevices,
            efile_action action,
            bool from_used_edevice,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_steal_into( Character &victim, item_location &out_selected ) = 0;
        virtual void inv_use_into( item_location &out_selected ) = 0;
        virtual void inv_wield_into( item_location &out_selected ) = 0;
        virtual void inv_holster_into(
            const item_location &holster,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_insert_items( item_location &holster ) = 0;
        virtual void inv_unload_container_into(
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void inv_saw_barrel_into(
            Character &you, item &tool, item_location &out_selected ) = 0;
        virtual void inv_saw_stock_into(
            Character &you, item &tool, item_location &out_selected ) = 0;
        virtual void inv_pick_target_practice_gun_into(
            Character &you, item_location &out_selected ) = 0;
        virtual void inv_molle_attach_into(
            Character &you, item &tool, item_location &out_selected ) = 0;
        virtual void inv_veh_tool_attach_into(
            Character &you,
            const std::string &vp_name,
            const std::vector<std::string> &allowed_type_ids,
            item_location &out_selected ) = 0;
        virtual void inv_wear_into(
            Character &you,
            const std::string &bodypart_id_str,
            item_location &out_selected ) = 0;
        virtual void inv_take_off_into( item_location &out_selected ) = 0;
        virtual void inv_salvage_into(
            Character &you, const salvage_actor *actor, item_location &out_selected ) = 0;
        virtual void inv_repair_into(
            Character &you,
            const repair_item_actor *actor,
            const item *main_tool,
            item_location &out_selected ) = 0;
        virtual void inv_install_bionic_into(
            Character &installer,
            Character &patron,
            Character &patient,
            bool surgeon,
            item_location &out_selected ) = 0;
        virtual void inv_change_sprite_into( Character &you, item_location &out_selected ) = 0;
        virtual bool inv_unload_into( Character &you, item_location &out_selected ) = 0;
        virtual void inv_select_ammo_into(
            Character &you,
            const item_location &loc,
            bool prompt,
            bool empty,
            ccb::domains::items::ItemReloadOption &out_option ) = 0;

        virtual void show_gunmod_ui(
            Character &who, const item_location &gun, bool resume ) = 0;
        virtual void collect_trade_item_locations(
            Character &you, npc &trader, trade_item_locations &out_locations ) = 0;
        virtual void run_trade_ui(
            Character &you,
            npc &trader,
            int cost,
            const std::string &title,
            trade_run_result &out_result ) = 0;
        virtual void pocket_management_menu(
            const std::string &title,
            const std::vector<item_location> &to_organize ) = 0;
        virtual void favorite_settings_menu( const item_location &il ) = 0;
        virtual void sort_armor_ui( Character &guy ) = 0;
        virtual void create_advanced_inv() = 0;
        virtual void cancel_aim_processing() = 0;
        virtual void show_pet_equipment( monster &pet ) = 0;
        virtual void show_pet_transfer( monster &pet ) = 0;
        virtual char get_free_bionic_invlet( Character &p ) = 0;
        virtual const std::set<int> &reserved_spell_invlets() = 0;
};

void inv_titled_menu_into(
    Character &you,
    const std::string &title,
    const std::string &none_message,
    item_location &out_selected );
void inv_titled_filter_item_into(
    const std::function<bool( const item & )> &filter,
    Character &you,
    const std::string &title,
    int radius,
    const std::string &none_message,
    item_location &out_selected );
void inv_titled_filter_loc_into(
    const std::function<bool( const item_location & )> &filter,
    Character &you,
    const std::string &title,
    int radius,
    const std::string &none_message,
    item_location &out_selected );
void inv_titled_multi_filter_into(
    const std::function<bool( const item_location & )> &filter,
    Character &you,
    const std::string &title,
    int radius,
    const std::string &none_message,
    const std::function<void( const item_location &, int )> &emit_selected );

void inv_common();
void inv_common_loc( item_location &loc );
void inv_compare( const std::optional<ccb::protocol::world_coord> &offset_rel = std::nullopt );
void inv_reassign_letter( item &it );
void inv_swap_letters();
bool inv_confirm_compare_items(
    const item &first,
    const item &second,
    const std::string &confirm_message = {} );

void inv_multidrop_into(
    Character &you,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_pickup_into(
    const std::vector<ccb::protocol::world_coord> &targets_bub,
    const std::vector<SelectedItemLocationRef> &selection,
    Pickup::pick_info *info,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_smoke_food_into(
    Character &you,
    std::int64_t total_capacity_ml,
    std::int64_t used_capacity_ml,
    const std::function<void( const item_location &, int )> &emit_selected );

void inv_consume_into(
    const std::string &comestible_type_filter,
    const item_location *container_loc,
    item_location &out_selected );
void inv_container_for_into(
    Character &you,
    const item &liquid,
    int radius,
    const item *avoid,
    item_location &out_selected );
void inv_disassemble_into( Character &you, item_location &out_selected );
void inv_gun_to_modify_into(
    Character &you, const item &gunmod, item_location &out_selected );
void inv_gunmod_to_remove_into(
    Character &you, item &gun, item_location &out_selected );
void inv_read_into( Character &you, item_location &out_selected );
std::string inv_read_chapter_time(
    const Character &you, const item &book, const Character &reader );
void inv_ereader_to_use_into( Character &you, item_location &out_selected );
void inv_ebookread_into(
    Character &you, item_location &ereader, item_location &out_selected );
void inv_ebooksave_into(
    Character &who,
    item_location &ereader,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_edevice_select_into(
    Character &who,
    item_location &used_edevice,
    bool browse_equals,
    bool auto_include_used_edevice,
    bool unusable_only,
    efile_action action,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_efile_select_into(
    Character &who,
    item_location &used_edevice,
    const std::vector<item_location> &target_edevices,
    efile_action action,
    bool from_used_edevice,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_steal_into( Character &victim, item_location &out_selected );
void inv_use_into( item_location &out_selected );
void inv_wield_into( item_location &out_selected );
void inv_holster_into(
    const item_location &holster,
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_insert_items( item_location &holster );
void inv_unload_container_into(
    const std::function<void( const item_location &, int )> &emit_selected );
void inv_saw_barrel_into(
    Character &you, item &tool, item_location &out_selected );
void inv_saw_stock_into(
    Character &you, item &tool, item_location &out_selected );
void inv_pick_target_practice_gun_into(
    Character &you, item_location &out_selected );
void inv_molle_attach_into(
    Character &you, item &tool, item_location &out_selected );
void inv_veh_tool_attach_into(
    Character &you,
    const std::string &vp_name,
    const std::vector<std::string> &allowed_type_ids,
    item_location &out_selected );
void inv_wear_into(
    Character &you,
    const std::string &bodypart_id_str,
    item_location &out_selected );
void inv_take_off_into( item_location &out_selected );
void inv_salvage_into(
    Character &you, const salvage_actor *actor, item_location &out_selected );
void inv_repair_into(
    Character &you,
    const repair_item_actor *actor,
    const item *main_tool,
    item_location &out_selected );
void inv_install_bionic_into(
    Character &installer,
    Character &patron,
    Character &patient,
    bool surgeon,
    item_location &out_selected );
void inv_change_sprite_into( Character &you, item_location &out_selected );
bool inv_unload_into( Character &you, item_location &out_selected );
void inv_select_ammo_into(
    Character &you,
    const item_location &loc,
    bool prompt,
    bool empty,
    ccb::domains::items::ItemReloadOption &out_option );

void show_gunmod_ui(
    Character &who, const item_location &gun, bool resume = false );
void collect_trade_item_locations(
    Character &you, npc &trader, trade_item_locations &out_locations );
void run_trade_ui(
    Character &you,
    npc &trader,
    int cost,
    const std::string &title,
    trade_run_result &out_result );
void pocket_management_menu(
    const std::string &title,
    const std::vector<item_location> &to_organize );
void favorite_settings_menu( const item_location &il );
void sort_armor_ui( Character &guy );
void create_advanced_inv();
void cancel_aim_processing();
void show_pet_equipment( monster &pet );
void show_pet_transfer( monster &pet );
char get_free_bionic_invlet( Character &p );
const std::set<int> &reserved_spell_invlets();

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_INVENTORY_PROMPT_PORT_H
