#include "item_contents.h"
#include "domains/items/item_sub_internal.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "character.h"
#include "color.h"
#include "core/ui_prompt_hook.h"
#include "enums.h"
#include "flat_set.h"
#include "imgui/imgui.h"
#include "input.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "item.h"
#include "item_category.h"
#include "item_location.h"
#include "item_pocket.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "messages.h"
#include "output.h"
#include "pocket_type.h"
#include "ret_val.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"

using namespace ccb::internal::item_sub_split;

namespace
{

int resolve_headless_choice( const std::optional<int> &chosen,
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
    if( i.get_container_pockets().empty() ) {
        return;
    }
    options.push_back( { -1, "", string_format( "%s%s", depth, i.display_name() ), false } );
    int pocket_num = 1;
    for( item_pocket *it_pocket : i.get_container_pockets() ) {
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
        // whitelist or blacklist, for interactions
        bool whitelist = true;
        std::pair<item *, item_pocket *> item_to_move = { nullptr, nullptr };

        bool needs_to_refresh = false;

        std::string uilist_text;

        // items to create pockets for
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
} // namespace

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
        if( pocket == nullptr || ( pocket->get_pocket_data()  &&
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

        selected_pocket->general_info( info, pocket_num, true );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->favorite_info( info );
        cataimgui::draw_colored_text( format_item_info( info, {} ) );
        info.clear();

        selected_pocket->contents_info( info, pocket_num, true );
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
    if( i.get_container_pockets().empty() ) {
        // if it doesn't have pockets skip it
        return;
    }

    pocket_selector.addentry( -1, false, '\0', string_format( "%s%s", depth, i.display_name() ) );
    // pad list with empty entries for the items themselves
    saved_pockets.emplace_back( nullptr, 0, nullptr, item_location() );

    uilist_entry *item_entry = &pocket_selector.entries.back();
    int pocket_num = 1;
    for( item_pocket *it_pocket : i.get_container_pockets() ) {
        std::string temp = string_format( "%d -", pocket_num );

        pocket_selector.addentry( 0, true, '\0', string_format( "%s%s %s/%s",
                depth,
                temp,
                vol_to_info( "", "", it_pocket->contents_volume() ).sValue,
                vol_to_info( "", "", it_pocket->volume_capacity() ).sValue ) );
        // pocket number is displayed from 1 stored from 0
        saved_pockets.emplace_back( it_pocket, pocket_num - 1, item_entry, il );
        pocket_num++;

        // display the items
        for( item *it : it_pocket->all_items_top() ) {
            // check for pockets in that pocket
            add_pockets( item_location( il, it ), pocket_selector, depth + "  " );
        }
    }
}

void pocket_favorite_callback::refresh_columns( uilist *menu )
{
    // rebuild the list of rows can't fully clear or the menu will close
    // clear all but one entry repopulate then delete that initial
    menu->entries.clear();
    saved_pockets.clear();
    for( const item_location &il : to_organize ) {
        add_pockets( il, *menu, "" );
    }
    // there might be a better way to refresh this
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
            selected_ret = resolve_headless_choice(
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
            // These make sure we exit back to the top level of the menu regardless of how the function was called.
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

            // if we have an item already selected for moving update some info
            auto itt = saved_pockets.begin();
            for( uilist_entry &entry : menu->entries ) {
                if( entry.enabled && !std::get<0>( *itt )->can_contain( *item_to_move.first ).success() ) {
                    entry.enabled = false;
                }

                // make sure we dont try to put anything in itself
                if( entry.enabled && is_pocket_in_item( item_to_move.first, std::get<0>( *itt ) ) ) {
                    entry.enabled = false;
                }

                // parent can contain
                if( entry.enabled
                    && !std::get<3>( *itt ).parents_can_contain_recursive( item_to_move.first ).success()
                  ) {
                    entry.enabled = false;
                }

                // move through the pockets as you process entries
                ++itt;
            }
        }
    } else {
        // If no pockets are enabled, uilist allows scrolling through them, so we need to recheck
        ret_val<item_pocket::contain_code> contain = selected_pocket->can_contain( *item_to_move.first );

        bool cant_reload = false;
        std::string reload_fail;
        if( selected_pocket->get_pocket_data()->_no_reload ) {
            cant_reload = true;
            reload_fail = _( "destination container can't be reloaded." );
        }

        if( contain.success() && !cant_reload ) {
            // storage should mimick character inserting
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
        // reset the moved item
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
        if( pocket == nullptr || ( pocket->get_pocket_data()  &&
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

    const std::string remove_prefix = "<color_light_red>-</color> ";
    const std::string add_prefix = "<color_green>+</color> ";
    const std::string &action = ctxt.input_to_action( event );
    if( action == "FAV_WHITELIST" ) {
        whitelist = true;
        return true;
    } else if( action == "FAV_BLACKLIST" ) {
        whitelist = false;
        return true;
    } else if( action == "FAV_PRIORITY" ) {
        const std::string prompt_title = _( "Enter Priority" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<double> val = ccb::core::try_headless_number_input(
                    "item_contents::fav_priority", prompt_title,
                    static_cast<double>( selected_pocket->settings.priority() ) ) ) {
                selected_pocket->settings.set_priority( static_cast<int>( *val ) );
                selected_pocket->settings.set_was_edited();
            }
        } else {
            number_input_popup<int> popup( 34, selected_pocket->settings.priority(), prompt_title );
            const int ret = popup.query();
            if( !popup.cancelled() ) {
                selected_pocket->settings.set_priority( ret );
                selected_pocket->settings.set_was_edited();
            }
        }
        return true;
    } else if( action == "FAV_AUTO_PICKUP" ) {
        selected_pocket->settings.set_disabled( !selected_pocket->settings.is_disabled() );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_AUTO_UNLOAD" ) {
        selected_pocket->settings.set_unloadable( !selected_pocket->settings.is_unloadable() );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_MOVE_ITEM" ) {
        move_item( menu, selected_pocket );
        selected_pocket->settings.set_was_edited();
        return true;
    } else if( action == "FAV_ITEM" ) {
        const cata::flat_set<itype_id> &listed_itypes = whitelist
            ? selected_pocket->settings.get_item_whitelist()
            : selected_pocket->settings.get_item_blacklist();
        const std::string prompt_title = _( "Select an item from nearby" );
        std::vector<std::pair<itype_id, std::string>> listed_names;
        std::vector<std::pair<itype_id, std::string>> nearby_names;
        collect_nearby_pocket_item_names( selected_pocket, listed_itypes, listed_names, nearby_names );
        int selected = UILIST_CANCEL;
        if( listed_names.empty() && nearby_names.empty() ) {
            const std::string msg = _( "No nearby items would fit here." );
            if( ccb::core::try_headless_notify_popup( "item_contents::fav_item", msg ) ) {
                add_msg( m_info, "%s", msg );
            } else {
                popup( msg, PF_GET_KEY );
            }
        } else if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( listed_names.size() + nearby_names.size() );
            int idx = 0;
            for( const std::pair<itype_id, std::string> &it : listed_names ) {
                options.push_back( { idx++, it.first.str(), remove_prefix + it.second, true } );
            }
            for( const std::pair<itype_id, std::string> &it : nearby_names ) {
                options.push_back( { idx++, it.first.str(), add_prefix + it.second, true } );
            }
            selected = resolve_headless_choice(
                           ccb::core::try_headless_choose(
                               "item_contents::fav_item", prompt_title, options, true ),
                           options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const std::pair<itype_id, std::string> &it : listed_names ) {
                selector_menu.addentry( remove_prefix + it.second );
            }
            for( const std::pair<itype_id, std::string> &it : nearby_names ) {
                selector_menu.addentry( add_prefix + it.second );
            }
            selector_menu.query();
            selected = selector_menu.ret;
        }

        itype_id selected_id = itype_id::NULL_ID();
        if( selected >= 0 ) {
            size_t idx = selected;
            const std::vector<std::pair<itype_id, std::string>> *names = nullptr;
            if( idx < listed_names.size() ) {
                names = &listed_names;
            } else {
                idx -= listed_names.size();
            }
            if( !names && idx < nearby_names.size() ) {
                names = &nearby_names;
            }
            if( names ) {
                selected_id = ( *names )[idx].first;
            }
        }

        if( !selected_id.is_null() ) {
            if( whitelist ) {
                selected_pocket->settings.whitelist_item( selected_id );
            } else {
                selected_pocket->settings.blacklist_item( selected_id );
            }
            selected_pocket->settings.set_was_edited();
        }

        return true;
    } else if( action == "FAV_CATEGORY" ) {
        const cata::flat_set<item_category_id> &listed_cat = whitelist
            ? selected_pocket->settings.get_category_whitelist()
            : selected_pocket->settings.get_category_blacklist();
        const std::vector<item_category> all_cat = sorted_pocket_categories( listed_cat );
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( all_cat.size() );
            for( size_t idx = 0; idx < all_cat.size(); ++idx ) {
                const item_category &cat = all_cat[idx];
                const bool in_list = listed_cat.count( cat.get_id() );
                const std::string &prefix = in_list ? remove_prefix : add_prefix;
                options.push_back( {
                    static_cast<int>( idx ),
                    cat.get_id().str(),
                    prefix + cat.name_header(),
                    true
                } );
            }
            selected_ret = resolve_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_category", std::string(), options, true ),
                               options );
        } else {
            uilist selector_menu;
            for( const item_category &cat : all_cat ) {
                const bool in_list = listed_cat.count( cat.get_id() );
                const std::string &prefix = in_list ? remove_prefix : add_prefix;
                selector_menu.addentry( prefix + cat.name_header() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < all_cat.size() ) {
            const item_category_id id( all_cat.at( selected_ret ).get_id() );
            if( whitelist ) {
                selected_pocket->settings.whitelist_category( id );
            } else {
                selected_pocket->settings.blacklist_category( id );
            }
            selected_pocket->settings.set_was_edited();
        }
        return true;
    } else if( action == "FAV_SAVE_PRESET" ) {
        const std::string prompt_title = _( "Enter a preset name:" );
        const std::string default_name = selected_pocket->settings.get_preset_name().value_or( "" );
        std::optional<std::string> entered_name;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            entered_name = ccb::core::try_headless_text_input(
                               "item_contents::fav_save_preset", prompt_title, default_name );
        } else {
            string_input_popup_imgui popup( 34, default_name, prompt_title );
            const std::string &rval = popup.query();
            if( !popup.cancelled() ) {
                entered_name = rval;
            }
        }
        if( entered_name.has_value() ) {
            const std::string &rval = *entered_name;
            // Check if already exists
            item_pocket::load_presets();
            if( item_pocket::has_preset( rval ) ) {
                const std::string overwrite_msg = _( "Preset already exists, overwrite?" );
                const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                    "item_contents::fav_save_preset_overwrite", overwrite_msg );
                if( ans ? *ans : query_yn( overwrite_msg ) ) {
                    item_pocket::delete_preset( item_pocket::find_preset( rval ) );
                    selected_pocket->settings.set_preset_name( rval );
                    item_pocket::add_preset( selected_pocket->settings );
                }
            } else {
                selected_pocket->settings.set_preset_name( rval );
                item_pocket::add_preset( selected_pocket->settings );
            }
        }
        return true;
    } else if( action == "FAV_APPLY_PRESET" ) {
        item_pocket::load_presets();
        const std::string prompt_title = _( "Select a preset" );
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_pocket::pocket_presets.size() );
            for( size_t idx = 0; idx < item_pocket::pocket_presets.size(); ++idx ) {
                const std::string &name = item_pocket::pocket_presets[idx].get_preset_name().value();
                options.push_back( { static_cast<int>( idx ), name, name, true } );
            }
            selected_ret = resolve_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_apply_preset", prompt_title, options, true ),
                               options );
        } else {
            uilist selector_menu;
            selector_menu.title = prompt_title;
            for( const item_pocket::favorite_settings &preset : item_pocket::pocket_presets ) {
                selector_menu.addentry( preset.get_preset_name().value() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 &&
            static_cast<size_t>( selected_ret ) < item_pocket::pocket_presets.size() ) {
            selected_pocket->settings = item_pocket::pocket_presets[selected_ret];
        }
        return true;
    } else if( action == "FAV_DEL_PRESET" ) {
        item_pocket::load_presets();
        int selected_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( item_pocket::pocket_presets.size() );
            for( size_t idx = 0; idx < item_pocket::pocket_presets.size(); ++idx ) {
                const std::string &name = item_pocket::pocket_presets[idx].get_preset_name().value();
                options.push_back( { static_cast<int>( idx ), name, name, true } );
            }
            selected_ret = resolve_headless_choice(
                               ccb::core::try_headless_choose(
                                   "item_contents::fav_del_preset", std::string(), options, true ),
                               options );
        } else {
            uilist selector_menu;
            for( const item_pocket::favorite_settings &preset : item_pocket::pocket_presets ) {
                selector_menu.addentry( preset.get_preset_name().value() );
            }
            selector_menu.query();
            selected_ret = selector_menu.ret;
        }

        if( selected_ret >= 0 &&
            static_cast<size_t>( selected_ret ) < item_pocket::pocket_presets.size() ) {
            const std::string msg = string_format(
                                        _( "Are you sure you wish to delete preset %s?" ),
                                        item_pocket::pocket_presets[selected_ret].get_preset_name().value() );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "item_contents::fav_del_preset_confirm", msg );
            if( ans ? *ans : query_yn( msg ) ) {
                item_pocket::delete_preset( item_pocket::pocket_presets.begin() + selected_ret );
            }
        }
        return true;
    } else if( action == "FAV_WHITELIST_CONTENTS" ) {
        whitelist_pocket_contents( selected_pocket );
        return true;
    } else if( action == "FAV_CLEAR" ) {
        const std::string msg = string_format(
                                    _( "Are you sure you want to clear settings for pocket %d?" ), pocket_num );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "item_contents::fav_clear", msg );
        if( ans ? *ans : query_yn( msg ) ) {
            selected_pocket->settings.clear();
            selected_pocket->settings.set_was_edited();
        }
        return true;
    } else if( action == "FAV_CONTEXT_MENU" ) {
        static const std::array<std::string, 13> fav_actions = {
            "FAV_MOVE_ITEM",
            "FAV_ITEM",
            "FAV_CATEGORY",
            "FAV_WHITELIST",
            "FAV_BLACKLIST",
            "FAV_PRIORITY",
            "FAV_AUTO_PICKUP",
            "FAV_AUTO_UNLOAD",
            "FAV_SAVE_PRESET",
            "FAV_APPLY_PRESET",
            "FAV_DEL_PRESET",
            "FAV_WHITELIST_CONTENTS",
            "FAV_CLEAR"
        };
        const std::string prompt_title = _( "Action to take on this pocket" );
        int cmenu_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( fav_actions.size() );
            for( size_t idx = 0; idx < fav_actions.size(); ++idx ) {
                options.push_back( {
                    static_cast<int>( idx ),
                    fav_actions[idx],
                    ctxt.get_action_name( fav_actions[idx] ),
                    true
                } );
            }
            cmenu_ret = resolve_headless_choice(
                            ccb::core::try_headless_choose(
                                "item_contents::fav_context_menu", prompt_title, options, true ),
                            options );
        } else {
            uilist cmenu( prompt_title, {} );
            for( size_t idx = 0; idx < fav_actions.size(); ++idx ) {
                cmenu.addentry( static_cast<int>( idx ), true,
                                inp_mngr.get_first_char_for_action( fav_actions[idx], "INVENTORY" ),
                                ctxt.get_action_name( fav_actions[idx] ) );
            }
            cmenu.query();
            cmenu_ret = cmenu.ret;
        }

        std::string ev;
        if( cmenu_ret >= 0 && static_cast<size_t>( cmenu_ret ) < fav_actions.size() ) {
            ev = fav_actions[cmenu_ret];
        }
        const std::vector<input_event> evlist = inp_mngr.get_input_for_action( ev, "INVENTORY" );
        if( cmenu_ret >= 0 && static_cast<size_t>( cmenu_ret ) < fav_actions.size() && !evlist.empty() ) {
            return key( ctxt, evlist.front(), -1, menu );
        }
        return true;
    }

    return false;
}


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
        resolve_headless_choice(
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
    // Override CONFIRM with FAV_CONTEXT_MENU
    pocket_selector.allow_confirm = false;
    pocket_selector.allow_additional = true;

    pocket_selector.query();
}

