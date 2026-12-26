#include "domains/items/game_inventory.h"

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/coordinates.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#endif
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/items/contents_change_handler.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/zone_manager_ui.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/character_actions.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/view_action.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

#include "legacy_frontends/menus/game_inventory_internal.h"

namespace
{

int resolve_pocket_headless_choice( const std::optional<int> &chosen,
                                    const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() ) {
        return UILIST_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : UILIST_CANCEL;
}

void collect_pocket_prompt_options( item_location il, const std::string &depth,
                                    std::vector<ccb::core::ui_prompt_option> &options,
                                    int &next_idx )
{
    item &i = *il;
    if( ccb::domains::items::get_container_pockets( i ).empty() ) {
        return;
    }
    options.push_back( { -1, "", string_format( "%s%s", depth, i.display_name() ), false } );
    int pocket_num = 1;
    for( item_pocket *it_pocket : ccb::domains::items::get_container_pockets( i ) ) {
        const std::string temp = string_format( "%d -", pocket_num );
        options.push_back( {
            next_idx,
            string_format( "pocket_%d", next_idx ),
            string_format( "%s%s %s/%s",
                           depth,
                           temp,
                           vol_to_info( "", "", it_pocket->contents_volume() ).sValue,
                           vol_to_info( "", "", it_pocket->volume_capacity() ).sValue ),
            true
        } );
        ++next_idx;
        ++pocket_num;
        for( item *it : it_pocket->all_items_top() ) {
            collect_pocket_prompt_options( item_location( il, it ), depth + "  ", options, next_idx );
        }
    }
}

class pocket_favorite_callback : public uilist_callback
{
    private:
        std::vector<std::tuple<item_pocket *, int, uilist_entry *, item_location>> saved_pockets;
        bool whitelist = true;
        std::pair<item *, item_pocket *> item_to_move = { nullptr, nullptr };
        bool needs_to_refresh = false;
        std::string uilist_text;
        std::vector<item_location> to_organize;

        void move_item( uilist *menu, item_pocket *selected_pocket );
        void refresh_columns( uilist *menu );
        void add_pockets( item_location il, uilist &pocket_selector, const std::string &depth );
    public:
        explicit pocket_favorite_callback( const std::string &uilist_text,
                                           const std::vector<item_location> &to_organize,
                                           uilist &pocket_selector );
        void refresh( uilist *menu ) override;
        float desired_extra_space_right( ) override {
            return std::max( ImGui::GetMainViewport()->Size.x / 2,
                             ImGui::GetMainViewport()->Size.x - ( 50 * ImGui::CalcTextSize( "X" ).x ) );
        }
        bool key( const input_context &, const input_event &event, int entnum, uilist *menu ) override;
};

void pocket_favorite_callback::refresh( uilist *menu )
{
    if( needs_to_refresh ) {
        refresh_columns( menu );
        needs_to_refresh = false;
    }

    item_pocket *selected_pocket = nullptr;
    int i = 0;
    int pocket_num = 0;
    for( std::tuple<item_pocket *, int, uilist_entry *, item_location> &pocket_val : saved_pockets ) {
        item_pocket *pocket = std::get<0>( pocket_val );
        if( pocket == nullptr || ( pocket->get_pocket_data() &&
                                   !pocket->is_type( pocket_type::CONTAINER ) ) ) {
            ++i;
            continue;
        }

        if( i == menu->previewing ) {
            selected_pocket = pocket;
            pocket_num = std::get<1>( pocket_val ) + 1;
            break;
        }
        ++i;
    }

    if( selected_pocket != nullptr && !selected_pocket->is_forbidden() ) {
        std::vector<iteminfo> info;

        ImGui::TableSetColumnIndex( 2 );
        ImGui::PushStyleColor( ImGuiCol_Text, c_light_gray );
        ImGui::TextWrapped( "%s", _( "Currently modifying " ) );
        ImGui::SameLine( 0.0, 0.0 );
        ImGui::PushStyleColor( ImGuiCol_Text, c_light_blue );
        ImGui::TextWrapped( "%s", whitelist ? _( "whitelist" ) : _( "blacklist" ) );
        ImGui::PopStyleColor();
        ImGui::PopStyleColor();
        ImGui::NewLine();
        ImGui::NewLine();

        ccb::sim::WorldRuntime *const wr = g != nullptr ? &g->runtime() : nullptr;
        const Character *const viewer = wr != nullptr ? &wr->player() : nullptr;
        selected_pocket->general_info( info, pocket_num, true, viewer );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->favorite_info( info, wr );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->contents_info( info, pocket_num, true, viewer );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
    }
}

pocket_favorite_callback::pocket_favorite_callback( const std::string &uilist_text,
        const std::vector<item_location> &to_organize, uilist &pocket_selector )
    : uilist_text( uilist_text ), to_organize( to_organize )
{
    for( const item_location &il : to_organize ) {
        add_pockets( il, pocket_selector, "" );
    }
}

void pocket_favorite_callback::add_pockets( item_location il,
        uilist &pocket_selector,
        const std::string &depth )
{
    item &i = *il;
    if( ccb::domains::items::get_container_pockets( i ).empty() ) {
        return;
    }

    pocket_selector.addentry( -1, false, '\0', string_format( "%s%s", depth, i.display_name() ) );
    saved_pockets.emplace_back( nullptr, 0, nullptr, item_location() );

    uilist_entry *item_entry = &pocket_selector.entries.back();
    int pocket_num = 1;
    for( item_pocket *it_pocket : ccb::domains::items::get_container_pockets( i ) ) {
        std::string temp = string_format( "%d -", pocket_num );

        pocket_selector.addentry( 0, true, '\0', string_format( "%s%s %s/%s",
                                  depth,
                                  temp,
                                  vol_to_info( "", "", it_pocket->contents_volume() ).sValue,
                                  vol_to_info( "", "", it_pocket->volume_capacity() ).sValue ) );
        saved_pockets.emplace_back( it_pocket, pocket_num - 1, item_entry, il );
        pocket_num++;

        for( item *it : it_pocket->all_items_top() ) {
            add_pockets( item_location( il, it ), pocket_selector, depth + "  " );
        }
    }
}

void pocket_favorite_callback::refresh_columns( uilist *menu )
{
    menu->entries.clear();
    saved_pockets.clear();
    for( const item_location &il : to_organize ) {
        add_pockets( il, *menu, "" );
    }
    menu->setup();
}

void pocket_favorite_callback::move_item( uilist *menu, item_pocket *selected_pocket )
{
    if( item_to_move.second == nullptr ) {
        const std::string prompt_title = _( "Select an item from the pocket" );
        std::vector<item *> item_list;
        for( item *it_in : selected_pocket->all_items_top() ) {
            item_list.emplace_back( it_in );
        }

        std::sort( item_list.begin(), item_list.end() );

        int selected_ret = UILIST_CANCEL;
        if( item_list.empty() ) {
            const std::string msg = _( "No items in the pocket." );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
        } else if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_list.size() );
            for( size_t idx = 0; idx < item_list.size(); ++idx ) {
                options.push_back( {
                    static_cast<int>( idx ),
                    std::to_string( idx ),
                    item_list[idx]->display_name(),
                    true
                } );
            }
            selected_ret = resolve_pocket_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::move_item", prompt_title, options, true ),
                               options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const item *it : item_list ) {
                selector_menu.addentry( it->display_name() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_pocket->get_pocket_data()->_no_unload ) {
            const std::string msg = _( "Can't unload that." );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
            selected_ret = -1;
            item_to_move = { nullptr, nullptr };
            refresh_columns( menu );
        }

        if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < item_list.size() ) {
            item_to_move = { item_list[selected_ret], selected_pocket };
        }

        if( item_to_move.first != nullptr ) {
            menu->settext( string_format( "%s: %s", _( "Moving" ), item_to_move.first->display_name() ) );
            refresh_columns( menu );

            auto itt = saved_pockets.begin();
            for( uilist_entry &entry : menu->entries ) {
                if( entry.enabled && !std::get<0>( *itt )->can_contain( *item_to_move.first ).success() ) {
                    entry.enabled = false;
                }

                if( entry.enabled && ccb::internal::item_sub_split::is_pocket_in_item( item_to_move.first,
                        std::get<0>( *itt ) ) ) {
                    entry.enabled = false;
                }

                if( entry.enabled
                    && !std::get<3>( *itt ).parents_can_contain_recursive( item_to_move.first ).success()
                  ) {
                    entry.enabled = false;
                }

                ++itt;
            }
        }
    } else {
        ret_val<item_pocket::contain_code> contain = selected_pocket->can_contain( *item_to_move.first );

        bool cant_reload = false;
        std::string reload_fail;
        if( selected_pocket->get_pocket_data()->_no_reload ) {
            cant_reload = true;
            reload_fail = _( "destination container can't be reloaded." );
        }

        if( contain.success() && !cant_reload ) {
            get_avatar().as_character()->store( selected_pocket, *item_to_move.first );
        } else {
            const std::string base_string = _( "Cannot put item in pocket because %s" );
            const std::string msg = string_format( base_string, cant_reload ? reload_fail : contain.str() );
            if( ccb::core::try_headless_notify_popup( "item_contents::move_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg );
            }
        }
        item_to_move = { nullptr, nullptr };

        menu->settext( uilist_text );

        refresh_columns( menu );
    }
}


bool pocket_favorite_callback::key( const input_context &ctxt, const input_event &event, int,
                                    uilist *menu )
{
    item_pocket *selected_pocket = nullptr;
    int i = 0;
    int pocket_num = 0;
    for( std::tuple<item_pocket *, int, uilist_entry *, item_location> &pocket_val : saved_pockets ) {
        item_pocket *pocket = std::get<0>( pocket_val );
        if( pocket == nullptr || ( pocket->get_pocket_data() &&
                                   !pocket->is_type( pocket_type::CONTAINER ) ) ) {
            ++i;
            continue;
        }
        if( i == menu->selected ) {
            selected_pocket = pocket;
            pocket_num = std::get<1>( pocket_val ) + 1;
            break;
        }
        ++i;
    }
    if( selected_pocket == nullptr ) {
        return false;
    }

    const std::string &action = ctxt.input_to_action( event );
    if( action == "FAV_WHITELIST" ) {
        whitelist = true;
    } else if( action == "FAV_BLACKLIST" ) {
        whitelist = false;
    } else if( action == "FAV_PRIORITY" ) {
        ccb::legacy_frontends::menus::game_inv_detail::handle_fav_priority( selected_pocket );
    } else if( action == "FAV_AUTO_PICKUP" ) {
        selected_pocket->settings.set_disabled(
            !selected_pocket->settings.is_disabled( g != nullptr ? &g->runtime() : nullptr ) );
        selected_pocket->settings.set_was_edited();
    } else if( action == "FAV_AUTO_UNLOAD" ) {
        selected_pocket->settings.set_unloadable( !selected_pocket->settings.is_unloadable() );
        selected_pocket->settings.set_was_edited();
    } else if( action == "FAV_MOVE_ITEM" ) {
        move_item( menu, selected_pocket );
        selected_pocket->settings.set_was_edited();
    } else if( action == "FAV_ITEM" ) {
        ccb::legacy_frontends::menus::game_inv_detail::handle_fav_item( selected_pocket, whitelist );
    } else if( action == "FAV_CATEGORY" ) {
        ccb::legacy_frontends::menus::game_inv_detail::handle_fav_category( selected_pocket, whitelist );
    } else if( action == "FAV_SAVE_PRESET" ) {
        ccb::legacy_frontends::menus::game_inv_detail::handle_fav_save_preset( selected_pocket );
    } else if( action == "FAV_APPLY_PRESET" || action == "FAV_DEL_PRESET" ) {
        ccb::legacy_frontends::menus::game_inv_detail::handle_fav_apply_or_del_preset( selected_pocket,
                action == "FAV_DEL_PRESET" );
    } else if( action == "FAV_WHITELIST_CONTENTS" ) {
        ccb::internal::item_sub_split::whitelist_pocket_contents( selected_pocket );
    } else if( action == "FAV_CLEAR" ) {
        const std::string msg = string_format(
                                    _( "Are you sure you want to clear settings for pocket %d?" ), pocket_num );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( "item_contents::fav_clear",
                                        msg );
        if( ans ? *ans : query_yn( msg ) ) {
            selected_pocket->settings.clear();
            selected_pocket->settings.set_was_edited();
        }
    } else if( action == "FAV_CONTEXT_MENU" ) {
        return ccb::legacy_frontends::menus::game_inv_detail::handle_fav_context_menu( ctxt, [&](
        const input_event & ev ) {
            return key( ctxt, ev, -1, menu );
        } );
    } else {
        return false;
    }
    return true;
}

} // namespace

void item_contents::favorite_settings_menu( item_location il )
{
    std::vector<item_location> to_organize;
    to_organize.push_back( il );
    pocket_management_menu( remove_color_tags( il->display_name() ), to_organize );
}

void pocket_management_menu( const std::string &title,
                             const std::vector<item_location> &to_organize )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        int next_idx = 0;
        for( const item_location &il : to_organize ) {
            collect_pocket_prompt_options( il, "", options, next_idx );
        }
        resolve_pocket_headless_choice(
            ccb::core::try_headless_choose(
                "item_contents::pocket_management_menu", title, options, true ),
            options );
        return;
    }

    static const std::string input_category = "INVENTORY";
    input_context ctxt( input_category );
    const std::string uilist_text = string_format(
                                        _( "Modify pocket settings and move items between pockets.  [<color_yellow>%s</color>] Context menu" ),
                                        ctxt.get_desc( "FAV_CONTEXT_MENU", 1 ) );
    uilist pocket_selector;
    pocket_favorite_callback cb( uilist_text, to_organize, pocket_selector );
    pocket_selector.title = title;
    pocket_selector.text = uilist_text;
    pocket_selector.callback = &cb;
    pocket_selector.desired_bounds = { -1.0, -1.0, 1.0, 1.0 };
    pocket_selector.input_category = input_category;
    pocket_selector.additional_actions = {
        { "FAV_PRIORITY", translation() },
        { "FAV_AUTO_PICKUP", translation() },
        { "FAV_AUTO_UNLOAD", translation() },
        { "FAV_ITEM", translation() },
        { "FAV_CATEGORY", translation() },
        { "FAV_WHITELIST", translation() },
        { "FAV_BLACKLIST", translation() },
        { "FAV_CLEAR", translation() },
        { "FAV_MOVE_ITEM", translation() },
        { "FAV_CONTEXT_MENU", translation() },
        { "FAV_SAVE_PRESET", translation() },
        { "FAV_APPLY_PRESET", translation() },
        { "FAV_DEL_PRESET", translation() },
        { "FAV_WHITELIST_CONTENTS", translation() }
    };
    pocket_selector.allow_confirm = false;
    pocket_selector.allow_additional = true;

    pocket_selector.query();
}
