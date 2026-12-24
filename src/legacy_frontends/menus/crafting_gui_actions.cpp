#include "legacy_frontends/menus/crafting_gui_internal.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/char_progression_social_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/quality_providers_ui.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "domains/character/character.h"

namespace ccb::legacy_frontends::menus::crafting_detail
{

namespace
{

bool recipe_list_has_unread_entries( const std::vector<const recipe *> &current )
{
    for( const recipe *const rcp : current ) {
        for( const recipe_id &nested_rcp : rcp->nested_category_data ) {
            if( !uistate.read_recipes.count( nested_rcp->ident() ) ) {
                return true;
            }
        }
        if( !uistate.read_recipes.count( rcp->ident() ) ) {
            return true;
        }
    }
    return false;
}

template<typename Container>
void mark_recipes_and_nested_read( const Container &recipes )
{
    for( const recipe *const rcp : recipes ) {
        for( const recipe_id &nested_rcp : rcp->nested_category_data ) {
            uistate.read_recipes.insert( nested_rcp->ident() );
        }
        uistate.read_recipes.insert( rcp->ident() );
    }
}

void show_recipe_help_popup( const recipe *rec, recipe_result_info_cache &result_info,
                             int &line_item_info_popup )
{
    const int info_width = std::min( static_cast<int>( ImGui::GetMainViewport()->Size.x /
                                     ImGui::CalcTextSize( "X" ).x ), 80 );
    const int info_height = static_cast<int>( ImGui::GetMainViewport()->Size.y /
                            ImGui::GetTextLineHeightWithSpacing() );
    item_info_data data = result_info.get_result_data( rec, 1, line_item_info_popup, info_width );
    data.handle_scrolling = true;
    data.arrow_scrolling = true;
    iteminfo_window info_window( data, point::north_west, info_width, info_height );
    info_window.execute();
}

void toggle_recipe_unread_state( const recipe_id &rcp )
{
    const bool was_read = uistate.read_recipes.count( rcp ) > 0;
    for( const recipe_id &nested_rcp : rcp->nested_category_data ) {
        if( was_read ) {
            uistate.read_recipes.erase( nested_rcp );
        } else {
            uistate.read_recipes.insert( nested_rcp );
        }
    }
    if( was_read ) {
        uistate.read_recipes.erase( rcp );
    } else {
        uistate.read_recipes.insert( rcp );
    }
}

} // namespace

void crafting_ui_impl::recalculate_recipes()
{
    recalc = false;
    const recipe *prev_rcp = nullptr;
    if( keepline && line >= 0 && static_cast<size_t>( line ) < current.size() ) {
        prev_rcp = current[line];
    }
    show_hidden = false;
    available.clear();

    if( batch ) {
        current.clear();
        for( int i = 1; i <= 50; i++ ) {
            current.push_back( chosen );
            available.emplace_back( *crafter, chosen, i, camp_crafting, inventory_override );
        }
        indent_vec.assign( current.size(), 0 );
    } else {
        static_popup popup;
        std::chrono::steady_clock::time_point last_update = std::chrono::steady_clock::now();
        static constexpr std::chrono::milliseconds update_interval( 500 );
        const std::string cancel_btn = ctxt_ptr->get_button_text( "QUIT", _( "Cancel" ) );
        std::function<void( size_t, size_t )> progress_callback =
        [&]( size_t at, size_t out_of ) {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if( now - last_update < update_interval ) {
                return;
            }
            last_update = now;
            const double percent = 100.0 * at / out_of;
            popup.message( _( "Searching\u2026 %3.0f%%\n%s\n" ), percent, cancel_btn );
            ui_manager::redraw();
            refresh_display();
            inp_mngr.pump_events();
        };

        std::vector<const recipe *> picking;
        bool skip_hidden = false;
        if( !filterstring.empty() ) {
            const std::string qry = trim( filterstring );
            recipe_subset filtered_recipes =
                filter_recipes( *available_recipes, qry, *crafter, progress_callback );
            picking.insert( picking.end(), filtered_recipes.begin(), filtered_recipes.end() );
        } else {
            const std::pair<std::vector<const recipe *>, bool> result = recipes_from_cat(
                        *available_recipes,
                        crafting_category_id( tab.cur() ), subtab.cur(),
                        crafter->world() );
            picking = result.first;
            skip_hidden = result.second;
            show_hidden = result.second;
        }

        const bool skip_sort = ( subtab.cur() == "CSC_*_RECENT" );
        num_recipe = picking.size();
        recipe_list_data list_result = build_recipe_list(
                                           std::move( picking ), skip_hidden, skip_sort,
                                           *crafter, camp_crafting, inventory_override,
                                           highlight_unread, unread_recipes_first,
                                           *availability_cache, *available_recipes );
        current = std::move( list_result.entries );
        indent_vec = std::move( list_result.indent );
        available = std::move( list_result.available );
        num_hidden = list_result.num_hidden;
    }

    line = 0;
    if( keepline && prev_rcp ) {
        int rcp_idx = 0;
        for( const recipe *const rcp : current ) {
            if( rcp == prev_rcp ) {
                line = rcp_idx;
                break;
            }
            ++rcp_idx;
        }
    }
    keepline = false;
    if( batch ) {
        line = std::clamp( manual_batch - 1, 0,
                           std::max( 0, static_cast<int>( current.size() ) - 1 ) );
    }
    invalidate_info_panels( selected_recipe() );
    recalc_unread = highlight_unread;
}

void crafting_ui_impl::recalculate_category_unread( const std::string &cat )
{
    is_cat_unread[cat] = false;
    const crafting_category_id cat_id( cat );
    auto &subcat_map = is_subcat_unread[cat];
    const std::vector<std::string> &subcats = cat_id->subcategories;
    for( const std::string &sc : subcats ) {
        subcat_map[sc] = false;
    }
    if( cat_id->is_wildcard ) {
        for( const std::string &sc : subcats ) {
            const auto result = recipes_from_cat( *available_recipes, cat_id, sc, crafter->world() );
            const bool include_hidden = result.second;
            for( const recipe *const rcp : result.first ) {
                const recipe_id &rcp_id = rcp->ident();
                if( ( !include_hidden && uistate.hidden_recipes.count( rcp_id ) ) ||
                    uistate.read_recipes.count( rcp_id ) ) {
                    continue;
                }
                is_cat_unread[cat] = true;
                subcat_map[sc] = true;
                break;
            }
        }
        return;
    }
    size_t remaining_subcats = 0;
    bool has_all_subcat = false;
    for( const std::string &sc : subcats ) {
        if( sc == "CSC_ALL" ) {
            has_all_subcat = true;
        } else {
            ++remaining_subcats;
        }
    }
    for( const recipe *const rcp : available_recipes->in_category_set( cat_id ) ) {
        if( rcp->obsolete ) {
            continue;
        }
        const recipe_id &rcp_id = rcp->ident();
        if( uistate.hidden_recipes.count( rcp_id ) || uistate.read_recipes.count( rcp_id ) ) {
            continue;
        }
        is_cat_unread[cat] = true;
        if( has_all_subcat ) {
            subcat_map["CSC_ALL"] = true;
        }
        auto sc_it = subcat_map.find( rcp->subcategory );
        if( sc_it != subcat_map.end() && !sc_it->second ) {
            sc_it->second = true;
            if( --remaining_subcats == 0 ) {
                break;
            }
        }
    }
}

void crafting_ui_impl::recalculate_unread()
{
    recalc_unread = false;
    if( !highlight_unread ) {
        return;
    }
    if( filterstring.empty() ) {
        for( const std::string &cat : crafting_cats ) {
            recalculate_category_unread( cat );
        }
        return;
    }
    is_filtered_unread = false;
    for( const recipe *const rcp : current ) {
        const recipe_id &rcp_id = rcp->ident();
        if( !uistate.hidden_recipes.count( rcp_id ) && !uistate.read_recipes.count( rcp_id ) ) {
            is_filtered_unread = true;
            break;
        }
    }
}

void crafting_ui_impl::invalidate_info_panels( const recipe *const next_recipe )
{
    need_scroll_to_selected = true;
    const bool was_info_nav = info_panel.info_nav_active;
    if( !info_panel.sync_displayed_recipe( next_recipe ) ) {
        return;
    }
    recipe_info_scroll = cataimgui::scroll::begin;
    item_info_scroll = cataimgui::scroll::begin;
    if( was_info_nav ) {
        rebuild_keybinding_tips();
    }
}

void crafting_ui_impl::apply_pending_ui_intents( std::string &action,
        const bool previously_toggled_unread )
{
    if( pending_line_click >= 0 && info_panel.info_nav_active ) {
        info_panel.info_nav_active = false;
        rebuild_keybinding_tips();
    }
    if( pending_line_click >= 0 ) {
        if( pending_line_click == line ) {
            action = "CONFIRM";
        } else {
            if( !previously_toggled_unread ) {
                last_line = line;
            }
            line = pending_line_click;
            user_moved_line = highlight_unread;
        }
    }
    pending_line_click = -1;

    if( pending_enter_batch && !batch && !current.empty() &&
        line >= 0 && line < static_cast<int>( current.size() ) && !current[line]->is_nested() ) {
        chosen = current[line];
        batch_line = line;
        batch = true;
        if( manual_batch < 2 ) {
            manual_batch = 2;
        }
        recalc = true;
    }
    pending_enter_batch = false;
    if( pending_exit_batch && batch ) {
        batch = false;
        manual_batch = 1;
        keepline = true;
        recalc = true;
    }
    pending_exit_batch = false;

    if( pending_batch_delta != 0 ) {
        const bool can_batch_here = !current.empty() && line >= 0 &&
                                    line < static_cast<int>( current.size() ) &&
                                    !current[line]->is_nested();
        if( can_batch_here ) {
            const int upper = batch ? crafting_batch_quick_max : crafting_batch_input_max;
            const int new_batch = std::clamp( manual_batch + pending_batch_delta, 1, upper );
            if( new_batch != manual_batch ) {
                if( manual_batch == 1 && new_batch > 1 && !batch ) {
                    chosen = current[line];
                    batch_line = line;
                    batch = true;
                    recalc = true;
                }
                manual_batch = new_batch;
                if( batch && !recalc ) {
                    line = manual_batch - 1;
                    need_scroll_to_selected = true;
                }
            }
        }
        pending_batch_delta = 0;
    }
}

bool crafting_ui_impl::handle_info_nav_action( const std::string &action )
{
    if( info_panel.release_info_nav_for_action( action ) ) {
        rebuild_keybinding_tips();
        return false;
    }
    if( info_panel.info_nav_active ) {
        if( action == "DOWN" ) {
            info_panel.info_nav_cursor =
                std::min( info_panel.info_nav_cursor + 1, std::max( 0, info_nav_count - 1 ) );
            need_scroll_to_selected_recipe_details = true;
        } else if( action == "UP" ) {
            info_panel.info_nav_cursor = std::max( info_panel.info_nav_cursor - 1, 0 );
            need_scroll_to_selected_recipe_details = true;
        } else if( action == "CONFIRM" ) {
            info_nav_activated = info_panel.info_nav_cursor;
        } else if( action == "TOGGLE_INFO_NAV" || action == "QUIT" ) {
            info_panel.info_nav_active = false;
            rebuild_keybinding_tips();
        } else if( action == "PAGE_UP" ) {
            recipe_info_scroll = cataimgui::scroll::page_up;
        } else if( action == "PAGE_DOWN" ) {
            recipe_info_scroll = cataimgui::scroll::page_down;
        } else if( action == "BATCH_SIZE_UP" ) {
            pending_batch_delta = 1;
        } else if( action == "BATCH_SIZE_DOWN" ) {
            pending_batch_delta = -1;
        }
        return true;
    }
    if( action == "TOGGLE_INFO_NAV" ) {
        info_panel.info_nav_active = true;
        info_panel.info_nav_cursor = 0;
        rebuild_keybinding_tips();
        return true;
    }
    return false;
}

bool crafting_ui_impl::handle_list_navigation_action( const std::string &action,
        const bool previously_toggled_unread, const int scroll_rate, const int recmax )
{
    if( action == "SCROLL_RECIPE_INFO_UP" ) {
        recipe_info_scroll = cataimgui::scroll::page_up;
    } else if( action == "SCROLL_RECIPE_INFO_DOWN" ) {
        recipe_info_scroll = cataimgui::scroll::page_down;
    } else if( action == "SCROLL_ITEM_INFO_UP" ) {
        item_info_scroll = cataimgui::scroll::page_up;
    } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
        item_info_scroll = cataimgui::scroll::page_down;
    } else if( action == "LEFT" || action == "RIGHT" ) {
        if( !batch && filterstring.empty() ) {
            const std::string start = subtab.cur();
            do {
                action == "LEFT" ? subtab.prev() : subtab.next();
            } while( subtab.cur() != start &&
                     available_recipes->empty_category( crafting_category_id( tab.cur() ),
                             subtab.cur() != "CSC_ALL" ? subtab.cur() : "",
                             crafter->world() ) );
            recalc = true;
            force_select_subtab = true;
        }
    } else if( action == "PREV_TAB" || action == "NEXT_TAB" ) {
        action == "PREV_TAB" ? tab.prev() : tab.next();
        subtab = tab_list( crafting_category_id( tab.cur() )->subcategories );
        recalc = true;
        force_select_tab = true;
        force_select_subtab = true;
    } else if( action == "DOWN" || action == "UP" ) {
        if( !previously_toggled_unread ) {
            last_line = line;
        }
        line += ( action == "DOWN" ? 1 : -1 );
        user_moved_line = highlight_unread;
    } else if( action == "PAGE_UP" || action == "PAGE_DOWN" ) {
        if( recmax > 0 ) {
            line = inc_clamp( line, action == "PAGE_UP" ? -scroll_rate : scroll_rate, recmax - 1 );
        }
    } else if( action == "HOME" ) {
        line = 0;
        user_moved_line = highlight_unread;
    } else if( action == "END" ) {
        line = -1;
        user_moved_line = highlight_unread;
    } else {
        return false;
    }
    return true;
}

void crafting_ui_impl::handle_confirm_action()
{
    if( current.empty() ) {
        popup( _( "Nothing selected!" ) );
        return;
    }
    if( current[line]->is_nested() ) {
        nested_toggle( current[line]->ident(), recalc, keepline, crafter );
        return;
    }
    const int bs = get_batch_size();
    const craft_confirm_result confirm = can_start_craft( *current[line], available[line], *crafter );
    switch( confirm ) {
        case craft_confirm_result::cannot_craft:
            popup( _( "Crafter can't craft that!" ) );
            break;
        case craft_confirm_result::too_dark:
            popup( _( "Crafter can't see!" ) );
            break;
        case craft_confirm_result::ok:
            if( available[line].inv_override == nullptr &&
                !ccb::domains::character::check_eligible_containers_for_crafting( *( crafter ), *current[line],
                        bs ) ) {
                break;
            }
            chosen = current[line];
            done = true;
            uistate.read_recipes.insert( chosen->ident() );
            sync_crafter_ui_to_world( crafter );
            break;
    }
}

void crafting_ui_impl::handle_choose_crafter_action()
{
    const bool rec_valid = !current.empty();
    const recipe *rec = rec_valid ? current[line] : nullptr;
    const int new_crafter_i = choose_crafter( crafting_group, crafter_i, rec, rec_valid );
    if( new_crafter_i < 0 || new_crafter_i == crafter_i ) {
        return;
    }
    crafter_i = new_crafter_i;
    crafter = crafting_group[crafter_i];
    sync_crafter_ui_to_world( crafter );
    reset_quality_cache();
    available_recipes = &ccb::domains::character::get_group_available_recipes(
                            *( crafter ), inventory_override );
    availability_cache = &guy_availability_cache[crafter->getID()];
    result_info = std::make_unique<recipe_result_info_cache>( *crafter );
    component_cache.clear();
    expected_time_cache.clear();
    recalc = true;
    keepline = true;
    recipe_info_scroll = cataimgui::scroll::begin;
    item_info_scroll = cataimgui::scroll::begin;
    need_scroll_to_selected = true;
}

void crafting_ui_impl::handle_toggle_favorite_action()
{
    keepline = true;
    recalc = filterstring.empty() && subtab.cur() == "CSC_*_FAVORITE";
    if( uistate.favorite_recipes.find( current[line]->ident() ) != uistate.favorite_recipes.end() ) {
        uistate.favorite_recipes.erase( current[line]->ident() );
        if( recalc ) {
            line += ( static_cast<size_t>( line ) + 1 < current.size() ) ? 1 : -1;
        }
    } else {
        uistate.favorite_recipes.insert( current[line]->ident() );
        uistate.read_recipes.insert( current[line]->ident() );
    }
    sync_crafter_ui_to_world( crafter );
    recalc_unread = highlight_unread;
}

void crafting_ui_impl::handle_mark_all_recipes_read_action( input_context &ctxt )
{
    const bool current_list_has_unread = recipe_list_has_unread_entries( current );
    std::string query_str;
    if( !current_list_has_unread ) {
        query_str = _( "<color_yellow>/!\\</color> Mark all recipes as read?  "
                       // NOLINTNEXTLINE(cata-text-style): single spaced for symmetry
                       "This cannot be undone. <color_yellow>/!\\</color>" );
    } else if( filterstring.empty() ) {
        query_str = string_format( _( "Mark recipes in this tab as read?  This cannot be undone.  "
                                      "You can mark all recipes by choosing yes and pressing %s again." ),
                                   ctxt.get_desc( "MARK_ALL_RECIPES_READ" ) );
    } else {
        query_str = string_format( _( "Mark filtered recipes as read?  This cannot be undone.  "
                                      "You can mark all recipes by choosing yes and pressing %s again." ),
                                   ctxt.get_desc( "MARK_ALL_RECIPES_READ" ) );
    }
    if( query_yn( query_str ) ) {
        if( current_list_has_unread ) {
            mark_recipes_and_nested_read( current );
        } else {
            mark_recipes_and_nested_read( *available_recipes );
        }
        sync_crafter_ui_to_world( crafter );
    }
    recalc_unread = highlight_unread;
}

void crafting_ui_impl::handle_set_batch_size_action()
{
    if( current[line]->is_nested() ) {
        return;
    }
    number_input_popup<int> popup( 38, manual_batch, _( "Set batch size" ) );
    popup.set_description( string_format( _( "Enter amount to craft (1-%d):" ),
                                          crafting_batch_input_max ) );
    int new_batch = popup.query();
    if( popup.cancelled() || new_batch < 1 ) {
        return;
    }
    new_batch = std::clamp( new_batch, 1, crafting_batch_input_max );
    if( new_batch <= crafting_batch_quick_max ) {
        if( !batch ) {
            chosen = current[line];
            batch_line = line;
            batch = true;
            recalc = true;
        }
        manual_batch = new_batch;
        if( batch && !recalc ) {
            line = manual_batch - 1;
            need_scroll_to_selected = true;
        }
        return;
    }
    if( batch ) {
        batch = false;
        keepline = true;
        recalc = true;
    }
    manual_batch = new_batch;
}

void crafting_ui_impl::handle_crafting_command_action( const std::string &action,
        input_context &ctxt )
{
    if( action == "CONFIRM" && !info_panel.info_nav_active ) {
        handle_confirm_action();
    } else if( action == "HELP_RECIPE" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        show_recipe_help_popup( current[line], *result_info, line_item_info_popup );
    } else if( action == "FILTER" ) {
        if( filter_crafting_recipes( filterstring ) ) {
            recalc = true;
            recalc_unread = highlight_unread;
            if( batch ) {
                batch = false;
                manual_batch = 1;
                line = batch_line;
            }
        }
    } else if( action == "RESET_FILTER" ) {
        filterstring.clear();
        recalc = true;
        recalc_unread = highlight_unread;
    } else if( action == "CYCLE_BATCH" && selection_ok( current, line, false ) ) {
        batch = !batch;
        if( batch ) {
            batch_line = line;
            chosen = current[batch_line];
            manual_batch = std::max( manual_batch, 2 );
            uistate.read_recipes.insert( chosen->ident() );
            sync_crafter_ui_to_world( crafter );
            recalc_unread = highlight_unread;
        } else {
            manual_batch = 1;
            keepline = true;
        }
        recalc = true;
    } else if( action == "CHOOSE_CRAFTER" ) {
        handle_choose_crafter_action();
    } else if( action == "TOGGLE_FAVORITE" && selection_ok( current, line, true ) ) {
        handle_toggle_favorite_action();
    } else if( action == "HIDE_SHOW_RECIPE" && selection_ok( current, line, true ) ) {
        if( show_hidden ) {
            uistate.hidden_recipes.erase( current[line]->ident() );
        } else {
            uistate.hidden_recipes.insert( current[line]->ident() );
            uistate.read_recipes.insert( current[line]->ident() );
        }
        sync_crafter_ui_to_world( crafter );
        recalc = true;
        recalc_unread = highlight_unread;
        keepline = true;
        line += ( static_cast<size_t>( line ) + 1 < current.size() ) ? 1 : -1;
    } else if( action == "TOGGLE_RECIPE_UNREAD" && selection_ok( current, line, true ) ) {
        toggle_recipe_unread_state( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        just_toggled_unread = true;
    } else if( action == "MARK_ALL_RECIPES_READ" ) {
        handle_mark_all_recipes_read_action( ctxt );
    } else if( action == "TOGGLE_UNREAD_RECIPES_FIRST" ) {
        unread_recipes_first = !unread_recipes_first;
        recalc = true;
        keepline = true;
    } else if( action == "RELATED_RECIPES" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        const std::string recipe_name = peek_related_recipe( current[line], *available_recipes, *crafter );
        if( !recipe_name.empty() ) {
            filterstring = recipe_name;
            recalc = true;
            recalc_unread = highlight_unread;
        }
    } else if( action == "COMPARE" && selection_ok( current, line, false ) ) {
        hide_ui = true;
        const item recipe_result = get_recipe_result_item( *current[line], *crafter );
        compare_recipe_with_item( recipe_result, *crafter );
        hide_ui = false;
    } else if( action == "PRIORITIZE_MISSING_COMPONENTS" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        prioritize_components( *current[line], *crafter );
    } else if( action == "DEPRIORITIZE_COMPONENTS" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        deprioritize_components( *current[line] );
    } else if( action == "BATCH_SIZE_UP" ) {
        pending_batch_delta = 1;
    } else if( action == "BATCH_SIZE_DOWN" ) {
        pending_batch_delta = -1;
    } else if( action == "SET_BATCH_SIZE" && selection_ok( current, line, false ) ) {
        handle_set_batch_size_action();
    } else if( action == "QUIT" ) {
        if( batch ) {
            batch = false;
            manual_batch = 1;
            keepline = true;
            recalc = true;
        } else if( !filterstring.empty() ) {
            filterstring.clear();
            recalc = true;
        } else {
            chosen = nullptr;
            done = true;
        }
    } else if( action == "HELP_KEYBINDINGS" ) {
        rebuild_keybinding_tips();
    }
}

void crafting_ui_impl::process_action( const std::string &action_in, input_context &ctxt )
{
    std::string action = action_in;
    const int prev_line = line;
    const bool previously_toggled_unread = just_toggled_unread;
    just_toggled_unread = false;

    if( !pending_quality_providers.empty() ) {
        std::vector<quality_requirement> alternatives;
        alternatives.swap( pending_quality_providers );
        const temp_crafting_inventory &crafting_inv = available[line].inv_override
                ? *available[line].inv_override : crafter->crafting_inventory();
        show_quality_providers( alternatives, crafting_inv, *crafter );
        return;
    }

    apply_pending_ui_intents( action, previously_toggled_unread );
    if( recalc ) {
        recalculate_recipes();
    }

    const bool handled_by_nav = handle_info_nav_action( action );
    if( !handled_by_nav && highlight_unread && !current.empty() && user_moved_line ) {
        user_moved_line = false;
        uistate.read_recipes.insert( current[line]->ident() );
        if( last_line != -1 ) {
            uistate.read_recipes.insert( current[last_line]->ident() );
            last_line = -1;
        }
        sync_crafter_ui_to_world( crafter );
        recalc_unread = true;
    }

    const int recmax = static_cast<int>( current.size() );
    const int scroll_rate = recmax > 20 ? 10 : 3;
    if( !handled_by_nav &&
        !handle_list_navigation_action( action, previously_toggled_unread, scroll_rate, recmax ) ) {
        handle_crafting_command_action( action, ctxt );
    }

    if( current.empty() || line >= static_cast<int>( current.size() ) ) {
        line = 0;
    } else if( line < 0 ) {
        line = static_cast<int>( current.size() ) - 1;
    }
    if( !recalc && batch && line != prev_line && line >= 0 &&
        line < static_cast<int>( current.size() ) ) {
        manual_batch = line + 1;
    }
    if( !recalc && line != prev_line ) {
        invalidate_info_panels( selected_recipe() );
    }
}

} // namespace ccb::legacy_frontends::menus::crafting_detail
