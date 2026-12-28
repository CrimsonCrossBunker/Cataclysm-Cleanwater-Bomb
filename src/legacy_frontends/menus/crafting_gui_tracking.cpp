#include "legacy_frontends/menus/crafting_gui_internal.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/items/itype.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"

namespace ccb::legacy_frontends::menus::crafting_detail
{

namespace
{

std::vector<std::string> split_priority_tokens( const std::string &csv )
{
    std::vector<std::string> tokens;
    for( const std::string &part : string_split( csv, ',' ) ) {
        const std::string trimmed = trim( part );
        if( !trimmed.empty() ) {
            tokens.push_back( trimmed );
        }
    }
    return tokens;
}

void push_priority_history_if_changed()
{
    if( uistate.list_item_priority.empty() ) {
        uistate.list_item_priority_active = false;
        return;
    }
    uistate.list_item_priority_active = true;
    std::vector<std::string> &hist = uistate.gethistory( "list_item_priority" );
    if( hist.empty() || hist.back() != uistate.list_item_priority ) {
        hist.push_back( uistate.list_item_priority );
    }
}

} // namespace

void prioritize_components( const recipe &recipe, Character &crafter,
                            const temp_crafting_inventory &crafting_inv, const int batch_size )
{
    std::vector<std::string> tokens = split_priority_tokens( uistate.list_item_priority );
    std::set<std::string> existing( tokens.begin(), tokens.end() );
    std::vector<std::string> added;

    for( const itype_id &id : ccb::domains::crafting::collect_unsatisfied_recipe_items(
             recipe, crafter, crafting_inv, batch_size ) ) {
        const std::string nname = trim( item::nname( id, 1 ) );
        if( !nname.empty() && existing.insert( nname ).second ) {
            tokens.push_back( nname );
            added.push_back( nname );
        }
    }

    if( !added.empty() ) {
        uistate.list_item_priority = string_join( tokens, "," );
        push_priority_history_if_changed();
        const std::string added_str = string_join( added, ", " );
        popup( string_format(
                   _( "Added %d missing items to the priority filter.\nAdded: %s\nNew Filter: %s" ),
                   static_cast<int>( added.size() ), added_str, uistate.list_item_priority ) );
    } else {
        popup( string_format(
                   _( "Did not find anything to add to the priority filter.\n\nFilter: %s" ),
                   uistate.list_item_priority ) );
    }
}

void deprioritize_components( const recipe &recipe )
{
    std::set<std::string> target_names;
    for( const itype_id &id : ccb::domains::crafting::collect_all_recipe_items( recipe ) ) {
        const std::string nname = trim( item::nname( id, 1 ) );
        if( !nname.empty() ) {
            target_names.insert( nname );
        }
    }

    std::vector<std::string> kept;
    std::vector<std::string> removed;
    for( const std::string &tok : split_priority_tokens( uistate.list_item_priority ) ) {
        if( target_names.count( tok ) > 0 ) {
            removed.push_back( tok );
        } else {
            kept.push_back( tok );
        }
    }

    uistate.list_item_priority = string_join( kept, "," );
    push_priority_history_if_changed();

    if( !removed.empty() ) {
        const std::string removed_str = string_join( removed, ", " );
        popup( string_format(
                   _( "Removed %d items from the priority filter.\nRemoved: %s\nNew Filter: %s" ),
                   static_cast<int>( removed.size() ), removed_str, uistate.list_item_priority ) );
    } else {
        popup( string_format(
                   _( "Did not find anything to remove from the priority filter.\nFilter: %s" ),
                   uistate.list_item_priority ) );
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
                            *crafter, inventory_override );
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

bool crafting_ui_impl::handle_tracking_or_batch_action( const std::string &action )
{
    if( action == "TRACK_RECIPE" && selection_ok( current, line, false ) ) {
        const recipe &rec = *current[line];
        uistate.read_recipes.insert( rec.ident() );
        const int batch_size = get_batch_size();
        const auto *existing = ccb::domains::crafting::find_tracked_recipe( *crafter, rec.ident() );
        if( existing != nullptr && existing->batch_size == batch_size ) {
            ccb::domains::crafting::untrack_recipe( *crafter, rec.ident() );
        } else {
            const bool auto_pick = existing != nullptr ? existing->auto_pickup : true;
            ccb::domains::crafting::track_recipe( *crafter, rec.ident(), batch_size, auto_pick );
        }
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        return true;
    }
    if( action == "TOGGLE_TRACKED_RECIPE_AUTOPICKUP" && selection_ok( current, line, false ) ) {
        const recipe &rec = *current[line];
        uistate.read_recipes.insert( rec.ident() );
        const auto *existing = ccb::domains::crafting::find_tracked_recipe( *crafter, rec.ident() );
        if( existing == nullptr ) {
            ccb::domains::crafting::track_recipe( *crafter, rec.ident(), get_batch_size(), false );
        } else {
            ccb::domains::crafting::toggle_tracked_recipe_autopickup( *crafter, rec.ident() );
        }
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        return true;
    }
    if( action == "PRIORITIZE_MISSING_COMPONENTS" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        const temp_crafting_inventory &crafting_inv =
            inventory_override ? *inventory_override : crafter->crafting_inventory();
        prioritize_components( *current[line], *crafter, crafting_inv, get_batch_size() );
        return true;
    }
    if( action == "DEPRIORITIZE_COMPONENTS" && selection_ok( current, line, false ) ) {
        uistate.read_recipes.insert( current[line]->ident() );
        sync_crafter_ui_to_world( crafter );
        recalc_unread = highlight_unread;
        deprioritize_components( *current[line] );
        return true;
    }
    if( action == "BATCH_SIZE_UP" ) {
        pending_batch_delta = 1;
        return true;
    }
    if( action == "BATCH_SIZE_DOWN" ) {
        pending_batch_delta = -1;
        return true;
    }
    if( action == "SET_BATCH_SIZE" && selection_ok( current, line, false ) ) {
        handle_set_batch_size_action();
        return true;
    }
    return false;
}

void crafting_ui_impl::draw_status_header()
{
    if( ImGui::BeginTable( "##STATUS", 1, ImGuiTableFlags_None ) ) {
        ImGui::TableSetupColumn( "info", ImGuiTableColumnFlags_WidthStretch );
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if( cataimgui::BeginRightAlign( "##CRAFTER_NAME" ) ) {
            ImGui::Text( "%s: %s", _( "Crafter" ),
                         crafter->name_and_maybe_activity().c_str() );
            cataimgui::EndRightAlign();
        }
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if( !show_hidden ) {
            draw_hidden_count();
        }
        ImGui::EndTable();
    }
}

void crafting_ui_impl::draw_hidden_count()
{
    nc_color col = c_green;
    std::string text;
    if( num_hidden == 1 ) {
        col = c_red;
        text = string_format( _( "* %d hidden recipe - %d in category *" ),
                              num_hidden, num_recipe );
    } else if( num_hidden >= 2 ) {
        col = c_red;
        text = string_format( _( "* %d hidden recipes - %d in category *" ),
                              num_hidden, num_recipe );
    } else {
        text = string_format( _( "* No hidden recipe - %d in category *" ), num_recipe );
    }
    if( cataimgui::BeginRightAlign( "##HIDDEN_COUNT" ) ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s", text.c_str() );
        cataimgui::EndRightAlign();
    }
}

void crafting_ui_impl::rebuild_keybinding_tips()
{
    if( !ctxt_ptr ) {
        return;
    }
    std::vector<std::string> act_descs;
    const auto add_action_desc = [&]( const std::string & act, const std::string & txt ) {
        act_descs.emplace_back(
            ctxt_ptr->get_desc( act, txt, input_context::allow_all_keys ) );
    };
    if( info_panel.info_nav_active ) {
        add_action_desc( "CONFIRM", pgettext( "crafting gui", "Activate" ) );
        add_action_desc( "TOGGLE_INFO_NAV", pgettext( "crafting gui", "Exit nav" ) );
        add_action_desc( "QUIT", pgettext( "crafting gui", "Back" ) );
    } else {
        add_action_desc( "CONFIRM", pgettext( "crafting gui", "Craft" ) );
        add_action_desc( "HELP_RECIPE", pgettext( "crafting gui", "Describe" ) );
        add_action_desc( "FILTER", pgettext( "crafting gui", "Filter" ) );
        add_action_desc( "RESET_FILTER", pgettext( "crafting gui", "Reset filter" ) );
        if( highlight_unread ) {
            add_action_desc( "TOGGLE_RECIPE_UNREAD", pgettext( "crafting gui", "Read/unread" ) );
            add_action_desc( "MARK_ALL_RECIPES_READ", pgettext( "crafting gui", "Mark all as read" ) );
            add_action_desc( "TOGGLE_UNREAD_RECIPES_FIRST",
                             pgettext( "crafting gui", "Show unread recipes first" ) );
        }
        add_action_desc( "HIDE_SHOW_RECIPE", pgettext( "crafting gui", "Show/hide" ) );
        add_action_desc( "RELATED_RECIPES", pgettext( "crafting gui", "Related" ) );
        add_action_desc( "TOGGLE_FAVORITE", pgettext( "crafting gui", "Favorite" ) );
        add_action_desc( "TRACK_RECIPE", pgettext( "crafting gui", "Track" ) );
        add_action_desc( "TOGGLE_TRACKED_RECIPE_AUTOPICKUP",
                         pgettext( "crafting gui", "Track auto-pickup" ) );
        add_action_desc( "CYCLE_BATCH", pgettext( "crafting gui", "Batch" ) );
        add_action_desc( "BATCH_SIZE_UP", pgettext( "crafting gui", "Batch +" ) );
        add_action_desc( "BATCH_SIZE_DOWN", pgettext( "crafting gui", "Batch -" ) );
        add_action_desc( "SET_BATCH_SIZE", pgettext( "crafting gui", "Set batch" ) );
        add_action_desc( "CHOOSE_CRAFTER", pgettext( "crafting gui", "Choose crafter" ) );
        add_action_desc( "PRIORITIZE_MISSING_COMPONENTS", pgettext( "crafting gui", "Prioritize" ) );
        add_action_desc( "DEPRIORITIZE_COMPONENTS", pgettext( "crafting gui", "Deprioritize" ) );
        add_action_desc( "TOGGLE_INFO_NAV", pgettext( "crafting gui", "Navigate details" ) );
        add_action_desc( "HELP_KEYBINDINGS", pgettext( "crafting gui", "Keybindings" ) );
    }
    keybinding_tips = enumerate_as_string( act_descs, enumeration_conjunction::none );
}

void crafting_ui_impl::draw_keybinding_footer()
{
    ImGui::Separator();
    cataimgui::TextColoredParagraph( c_dark_gray, keybinding_tips );
}

} // namespace ccb::legacy_frontends::menus::crafting_detail

std::pair<Character *, const recipe *> select_crafter_and_crafting_recipe(
    int &batch_size_out, const recipe_id &goto_recipe, Character *crafter,
    std::string filterstring, bool camp_crafting, temp_crafting_inventory *inventory_override )
{
    if( crafter == nullptr ) {
        return { nullptr, nullptr };
    }

    ccb::legacy_frontends::menus::crafting_detail::crafting_ui_impl impl(
        crafter, goto_recipe, std::move( filterstring ), camp_crafting, inventory_override );
    input_context ctxt = ccb::legacy_frontends::menus::crafting_detail::make_crafting_context(
                             get_option<bool>( "HIGHLIGHT_UNREAD_RECIPES" ) );
    ctxt.set_timeout( 10 );
    impl.set_input_context( &ctxt );

    while( !impl.is_done() ) {
        ui_manager::redraw_invalidated();
        std::string action = ctxt.handle_input();
        if( !impl.get_is_open() ) {
            return { nullptr, nullptr };
        }
        impl.process_action( action, ctxt );
    }

    batch_size_out = impl.get_batch_size();
    return { impl.get_crafter(), impl.get_chosen() };
}
