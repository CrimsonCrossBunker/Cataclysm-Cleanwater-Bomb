#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_INTERNAL_H

#include <functional>
#include <string>

#include "avatar.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/menus/inventory_ui.h"

class Character;
class item;

namespace ccb::legacy_frontends::menus::game_inv_detail
{

using item_filter = std::function<bool ( const item & )>;
using item_location_filter = std::function<bool ( const item_location & )>;

std::string good_bad_none( int value );
std::string highlight_good_bad_none( int value );
item_location_filter convert_filter( const item_filter &filter );

item_location inv_internal( Character &u, const inventory_selector_preset &preset,
                            const std::string &title, int radius,
                            const std::string &none_message,
                            const std::string &hint = std::string(),
                            item_location container = item_location(),
                            bool add_ebooks = false,
                            bool using_consume_menu = false );

drop_locations inv_internal_multi( Character &u, const inventory_selector_preset &preset,
                                   const std::string &title, int radius,
                                   const std::string &none_message,
                                   const std::string &hint = std::string(),
                                   item_location container = item_location() );

class pickup_inventory_preset : public inventory_selector_preset
{
    public:
        explicit pickup_inventory_preset( const Character &you,
                                          bool skip_wield_check = false,
                                          bool ignore_liquidcont = false );

        std::string get_denial( const item_location &loc ) const override;
        bool is_shown( const item_location &loc ) const override;

    private:
        const Character &you;
        bool skip_wield_check;
        bool ignore_liquidcont;
};

void view_recipe_crafting_menu( const item &it );

class item_pocket;
class input_context;
struct input_event;
enum class hint_rating : int;

hint_rating rate_action_change_side( const avatar &you, const item &it );
hint_rating rate_action_disassemble( avatar &you, const item &it );
hint_rating rate_action_view_recipe( avatar &you, const item &it );
hint_rating rate_action_eat( const avatar &you, const item &it );
hint_rating rate_action_collapse( const item &it );
hint_rating rate_action_expand( const item &it );
hint_rating rate_action_mend( const avatar &, const item &it );
hint_rating rate_action_read( const avatar &you, const item &it );
hint_rating rate_action_take_off( const avatar &you, const item &it );
hint_rating rate_action_use( const avatar &you, const item &it );
hint_rating rate_action_wear( const avatar &you, const item &it );
hint_rating rate_action_wield( const avatar &you, const item &it );

void handle_fav_priority( item_pocket *selected_pocket );
void handle_fav_item( item_pocket *selected_pocket, bool whitelist );
void handle_fav_category( item_pocket *selected_pocket, bool whitelist );
void handle_fav_save_preset( item_pocket *selected_pocket );
void handle_fav_apply_or_del_preset( item_pocket *selected_pocket, bool delete_mode );
bool handle_fav_context_menu( const input_context &ctxt,
                              const std::function<bool( const input_event & )> &dispatch );

} // namespace ccb::legacy_frontends::menus::game_inv_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_INTERNAL_H
