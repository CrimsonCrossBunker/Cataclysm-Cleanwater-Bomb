#include "legacy_frontends/menus/crafting_gui.h"
#include "legacy_frontends/menus/crafting_gui_internal.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "legacy_frontends/menus/crafting_gui_helpers.h"
#include "domains/systems/display.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/systems/magic_type.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"


namespace ccb::legacy_frontends::menus::crafting_detail
{

crafting_ui_impl::crafting_ui_impl( Character *crafter, const recipe_id &goto_recipe,
                                    std::string filterstring, bool camp_crafting,
                                    temp_crafting_inventory *inventory_override )
    : cataimgui::window( _( "Crafting" ),
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav ),
      crafter( crafter ),
      camp_crafting( camp_crafting ),
      inventory_override( inventory_override ),
      tab( crafting_cats ),
      subtab( crafting_cats ),
      filterstring( std::move( filterstring ) ),
      highlight_unread( get_option<bool>( "HIGHLIGHT_UNREAD_RECIPES" ) ),
      recalc_unread( highlight_unread )
{
    if( crafter != nullptr && crafter->world() != nullptr ) {
        sync_crafting_ui_from_world_runtime( *crafter->world() );
    }
    reset_quality_cache();
    crafting_group = ccb::domains::character::get_crafting_group( *( crafter ) );
    crafter_i = std::find( crafting_group.begin(), crafting_group.end(),
                           crafter ) - crafting_group.begin();

    available_recipes = &ccb::domains::character::get_group_available_recipes( *( crafter ),
                        inventory_override );
    availability_cache = &guy_availability_cache[crafter->getID()];

    result_info = std::make_unique<recipe_result_info_cache>( *crafter );

    // Build category list (non-hidden categories that have known recipes)
    const generic_factory<crafting_category> &craft_cats =
        cata::lua_platform::detail::crafting_category_registry();
    crafting_cats.reserve( craft_cats.size() );
    for( const crafting_category &cat : craft_cats.get_all() ) {
        if( !cat.is_hidden && available_recipes->has_category( cat.id ) ) {
            crafting_cats.emplace_back( cat.id.str() );
        }
    }
    tab = tab_list( crafting_cats );
    subtab = tab_list( crafting_category_id( tab.cur() )->subcategories );

    if( goto_recipe.is_valid() ) {
        const std::vector<const recipe *> &gotocat =
            available_recipes->in_category( goto_recipe->category );
        if( !gotocat.empty() ) {
            const auto gotorec = std::find_if( gotocat.begin(), gotocat.end(),
            [&goto_recipe]( const recipe * r ) {
                return r && r->ident() == goto_recipe;
            } );
            if( gotorec != gotocat.end() && ( *gotorec )->category.is_valid() ) {
                while( tab.cur() != goto_recipe->category.str() ) {
                    tab.next();
                }
                subtab = tab_list( crafting_category_id( tab.cur() )->subcategories );
                chosen = *gotorec;
                show_hidden = true;
                keepline = true;
                current = gotocat;
                line = gotorec - gotocat.begin();
            }
        }
    }
}

// --- get_bounds ---

cataimgui::bounds crafting_ui_impl::get_bounds()
{
    ImVec2 viewport = ImGui::GetMainViewport()->Size;
    float char_w = ImGui::CalcTextSize( "X" ).x;
    float full_screen_w = 80.f * char_w;

    float free_w = viewport.x - full_screen_w;
    bool wide = viewport.x > full_screen_w && free_w > 15.f * char_w;
    float width;
    if( wide ) {
        width = ( free_w > full_screen_w ) ? full_screen_w * 2.f : viewport.x;
    } else {
        width = full_screen_w;
    }

    float x = ( viewport.x - width ) / 2.f;
    return { x, 0.f, width, viewport.y };
}

// --- draw_controls ---

void crafting_ui_impl::draw_controls()
{
    hide_if_hidden();
    // Debug: set to true to show borders around all child regions and table cells
    static constexpr bool debug_layout = false;
    if( debug_layout ) {
        ImGui::PushStyleVar( ImGuiStyleVar_ChildBorderSize, 1.0f );
    }

    if( recalc_unread ) {
        recalculate_unread();
    }

    // Wide/narrow decision
    float char_w = ImGui::CalcTextSize( "X" ).x;
    float full_screen_width = 80.f * char_w;
    float window_width = ImGui::GetWindowWidth();
    float free_width = window_width - full_screen_width;
    is_wide = ( window_width > full_screen_width && free_width > 15.f * char_w );

    if( is_bounds_changed() || keybinding_tips.empty() ) {
        rebuild_keybinding_tips();
    }

    // Reserve a fixed height for the footer (separator + ~3 lines of tips)
    float line_height = ImGui::GetTextLineHeightWithSpacing();
    float footer_height = line_height * 4.f;

    // Main content area (above footer)
    ImGuiChildFlags content_flags = debug_layout ? ImGuiChildFlags_Borders : ImGuiChildFlags_None;
    if( ImGui::BeginChild( "##CRAFT_CONTENT", ImVec2( 0, -footer_height ), content_flags ) ) {
        // Section 1: split header (category tabs left, status right)
        ImGuiTableFlags header_flags = debug_layout
                                       ? ImGuiTableFlags_Borders : ImGuiTableFlags_None;
        if( ImGui::BeginTable( "##HEADER_TOP", 2, header_flags ) ) {
            int window_chars = static_cast<int>( window_width / char_w );
            int status_chars = window_chars / 4;
            float status_width = static_cast<float>( status_chars ) * char_w;

            ImGui::TableSetupColumn( "tabs", ImGuiTableColumnFlags_WidthStretch );
            ImGui::TableSetupColumn( "status", ImGuiTableColumnFlags_WidthFixed, status_width );

            ImGui::TableNextColumn();
            draw_category_tabs();
            // Apply pending category change immediately so subcategory
            // tabs render with the correct list on the same frame
            if( pending_tab_index >= 0 ) {
                tab.set_index( pending_tab_index );
                subtab = tab_list( crafting_category_id( tab.cur() )->subcategories );
                recalc = true;
                pending_tab_index = -1;
                force_select_subtab = true;
            }
            draw_subcategory_tabs();
            // Apply pending subcategory change immediately
            if( pending_subtab_index >= 0 ) {
                subtab.set_index( pending_subtab_index );
                recalc = true;
                pending_subtab_index = -1;
            }

            ImGui::TableNextColumn();
            draw_status_header();

            ImGui::EndTable();
        }

        // Section 3: main content table (recipe list + info panels)
        float list_width = 28.f * char_w;
        float item_info_width = is_wide ? std::min( 40.f * char_w,
                                ( window_width - full_screen_width ) ) : 0.f;

        int num_columns = is_wide ? 3 : 2;
        ImGuiTableFlags main_flags = debug_layout
                                     ? ImGuiTableFlags_Borders : ImGuiTableFlags_None;
        if( ImGui::BeginTable( "##MAIN", num_columns, main_flags,
                               ImGui::GetContentRegionAvail() ) ) {
            ImGui::TableSetupColumn( "list", ImGuiTableColumnFlags_WidthFixed, list_width );
            ImGui::TableSetupColumn( "info", ImGuiTableColumnFlags_WidthStretch );
            if( is_wide ) {
                ImGui::TableSetupColumn( "item", ImGuiTableColumnFlags_WidthFixed, item_info_width );
            }
            ImGui::TableNextRow();

            ImGui::TableNextColumn();
            draw_recipe_list();

            ImGui::TableNextColumn();
            draw_recipe_info_panel();
            if( info_panel.info_nav_active && info_panel.info_nav_cursor >= info_nav_count ) {
                info_panel.info_nav_cursor = std::max( 0, info_nav_count - 1 );
            }

            if( is_wide ) {
                ImGui::TableNextColumn();
                draw_item_info_panel();
            }

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();

    // Footer
    draw_keybinding_footer();

    if( debug_layout ) {
        ImGui::PopStyleVar();
    }
}

// --- draw_category_tabs ---

void crafting_ui_impl::draw_category_tabs()
{
    if( batch ) {
        if( ImGui::BeginTabBar( "##BATCH_TAB" ) ) {
            if( cataimgui::BeginTabItem( _( "Batch" ), true ) ) {
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        return;
    }
    if( !filterstring.empty() ) {
        if( ImGui::BeginTabBar( "##FILTER_TAB" ) ) {
            std::string label = _( "Searched" );
            if( is_filtered_unread ) {
                label += " +";
            }
            if( cataimgui::BeginTabItem( label.c_str(), true ) ) {
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        return;
    }

    if( ImGui::BeginTabBar( "##CRAFT_CATS",
                            ImGuiTabBarFlags_FittingPolicyScroll ) ) {
        for( size_t i = 0; i < crafting_cats.size(); ++i ) {
            std::string label = _( get_cat_unprefixed( crafting_cats[i] ) );
            if( is_cat_unread[crafting_cats[i]] ) {
                label += " +";
            }
            // Stable tab ID so adding/removing " +" doesn't change identity
            label += "###cat_" + std::to_string( i );
            // Only force-select for one frame after programmatic tab change
            bool should_select = force_select_tab &&
                                 ( tab.cur_index() == static_cast<int>( i ) );
            if( cataimgui::BeginTabItem( label.c_str(), should_select ) ) {
                if( crafting_tab_selection_changed( tab.cur_index(), static_cast<int>( i ),
                                                    force_select_tab ) ) {
                    pending_tab_index = static_cast<int>( i );
                }
                ImGui::EndTabItem();
            }
        }
        force_select_tab = false;
        ImGui::EndTabBar();
    }
}

// --- draw_subcategory_tabs ---

void crafting_ui_impl::draw_subcategory_tabs()
{
    if( batch || !filterstring.empty() ) {
        return;
    }

    const crafting_category_id current_cat( tab.cur() );
    const auto &subcats = current_cat->subcategories;

    if( ImGui::BeginTabBar( "##CRAFT_SUBCATS",
                            ImGuiTabBarFlags_FittingPolicyScroll ) ) {
        for( size_t i = 0; i < subcats.size(); ++i ) {
            std::string label = _( get_subcat_unprefixed( tab.cur(), subcats[i] ) );
            bool is_empty = available_recipes->empty_category(
                                current_cat, subcats[i] != "CSC_ALL" ? subcats[i] : "",
                                crafter->world() );

            if( is_subcat_unread[tab.cur()][subcats[i]] ) {
                label += " +";
            }
            // Stable tab ID so adding/removing " +" doesn't change identity
            label += "###subcat_" + std::to_string( i );

            if( is_empty ) {
                ImGui::BeginDisabled();
            }
            bool should_select = force_select_subtab &&
                                 ( subtab.cur_index() == static_cast<int>( i ) );
            if( cataimgui::BeginTabItem( label.c_str(), should_select ) ) {
                if( crafting_tab_selection_changed( subtab.cur_index(), static_cast<int>( i ),
                                                    force_select_subtab ) ) {
                    pending_subtab_index = static_cast<int>( i );
                }
                ImGui::EndTabItem();
            }
            if( is_empty ) {
                ImGui::EndDisabled();
            }
        }
        force_select_subtab = false;
        ImGui::EndTabBar();
    }
}

// --- draw_recipe_list ---

void crafting_ui_impl::draw_recipe_list()
{
    if( current.empty() ) {
        return;
    }
    float avail_width = ImGui::GetContentRegionAvail().x;

    // Recipes / Batch toggle buttons
    {
        float spacing = ImGui::GetStyle().ItemSpacing.x;
        float btn_w = ( avail_width - spacing ) / 2.f;
        bool can_batch = !current.empty() && line >= 0 &&
                         line < static_cast<int>( current.size() ) &&
                         !current[line]->is_nested();

        if( !batch ) {
            ImGui::BeginDisabled();
            ImGui::Button( _( "Recipes" ), ImVec2( btn_w, 0 ) );
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled( !can_batch );
            if( ImGui::Button( _( "Batch" ), ImVec2( btn_w, 0 ) ) && can_batch ) {
                pending_enter_batch = true;
            }
            ImGui::EndDisabled();
        } else {
            if( ImGui::Button( _( "Recipes" ), ImVec2( btn_w, 0 ) ) ) {
                pending_exit_batch = true;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled();
            ImGui::Button( _( "Batch" ), ImVec2( btn_w, 0 ) );
            ImGui::EndDisabled();
        }
    }

    if( ImGui::BeginChild( "##RECIPES", ImVec2( avail_width,
                           ImGui::GetContentRegionAvail().y ),
                           ImGuiChildFlags_FrameStyle, ImGuiWindowFlags_NoNav ) ) {
        ImGuiListClipper clipper;
        clipper.Begin( static_cast<int>( current.size() ) );
        if( need_scroll_to_selected && line >= 0
            && line < static_cast<int>( current.size() ) ) {
            clipper.IncludeItemByIndex( line );
        }
        while( clipper.Step() ) {
            for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i ) {
                ImGui::PushID( i );

                float indent_px = static_cast<float>( indent_vec[i] ) *
                                  ImGui::CalcTextSize( " " ).x;
                if( indent_px > 0 ) {
                    ImGui::Indent( indent_px );
                }

                std::string name = current[i]->result_name( true, crafter->world() );
                if( batch ) {
                    name = string_format( _( "%2dx %s" ), i + 1, name );
                }

                nc_color col = ( i == line )
                               ? available[i].selected_color()
                               : available[i].color();

                ImGui::PushStyleColor( ImGuiCol_Text,
                                       cataimgui::imvec4_from_color( col ) );
                ImGui::Selectable( name.c_str(), i == line );
                ImGui::PopStyleColor();

                if( ImGui::IsItemClicked() ) {
                    pending_line_click = i;
                }
                if( i == line && need_scroll_to_selected ) {
                    ImGui::SetScrollHereY();
                    need_scroll_to_selected = false;
                }

                if( highlight_unread &&
                    !uistate.read_recipes.count( current[i]->ident() ) ) {
                    const char *new_label = pgettext( "crafting gui", "NEW!" );
                    float label_w = ImGui::CalcTextSize( new_label ).x;
                    ImGui::SameLine( avail_width - label_w -
                                     ImGui::GetStyle().ItemSpacing.x );
                    ImGui::TextColored(
                        cataimgui::imvec4_from_color( c_light_green ),
                        "%s", new_label );
                }

                if( indent_px > 0 ) {
                    ImGui::Unindent( indent_px );
                }
                ImGui::PopID();
            }
        }
    }
    ImGui::EndChild();
}

// --- draw_recipe_info_panel ---

// Wrapper: register a clickable_text with the info panel nav system.
// Returns true when activated (mouse or keyboard).
bool crafting_ui_impl::nav_clickable( const char *label, nc_color col )
{
    int idx = info_panel.info_nav_active ? info_nav_count : -1;
    info_nav_count++;
    if( need_scroll_to_selected_recipe_details && info_panel.info_nav_cursor == idx ) {
        ImGui::SetScrollHereY();
        need_scroll_to_selected_recipe_details = false;
    }
    return clickable_text( label, col, idx,
                           info_panel.info_nav_active ? info_panel.info_nav_cursor : -1,
                           info_panel.info_nav_active ? info_nav_activated : -1 );
}


void crafting_ui_impl::draw_item_info_panel()
{
    if( current.empty() || !is_wide ) {
        return;
    }
    const recipe *cur_recipe = current[line];
    const int batch_size = get_batch_size();

    if( ImGui::BeginChild( "##ITEM_INFO", ImGui::GetContentRegionAvail(), false,
                           ImGuiWindowFlags_NoNav ) ) {
        cataimgui::set_scroll( item_info_scroll );
        if( cur_recipe->is_nested() || cur_recipe->is_practice() ) {
            // Nested groups and practice recipes are shown in the middle column
        } else {
            // panel_width is only used for centering separator titles;
            // display_item_info handles pixel-based text wrapping.
            int panel_width = static_cast<int>( ImGui::GetContentRegionAvail().x /
                                                ImGui::CalcTextSize( "X" ).x );
            item_info_data data = result_info->get_result_data(
                                      cur_recipe, batch_size, embedded_item_scroll_dummy,
                                      panel_width, false );
            if( !data.get_item_name().empty() ) {
                cataimgui::TextColoredParagraph( c_light_gray, data.get_item_name() );
                ImGui::Spacing();
            }
            display_item_info( data.get_item_display(), data.get_item_compare() );
        }
    }
    ImGui::EndChild();
}

// --- draw_status_header ---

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

// --- draw_hidden_count ---

void crafting_ui_impl::draw_hidden_count()
{
    nc_color col;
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
        col = c_green;
        text = string_format( _( "* No hidden recipe - %d in category *" ), num_recipe );
    }

    if( cataimgui::BeginRightAlign( "##HIDDEN_COUNT" ) ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s", text.c_str() );
        cataimgui::EndRightAlign();
    }
}

// --- rebuild_keybinding_tips ---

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

// --- draw_keybinding_footer ---

void crafting_ui_impl::draw_keybinding_footer()
{
    ImGui::Separator();
    cataimgui::TextColoredParagraph( c_dark_gray, keybinding_tips );
}

// --- recalculate_recipes ---


} // namespace ccb::legacy_frontends::menus::crafting_detail

std::pair<Character *, const recipe *> select_crafter_and_crafting_recipe( int &batch_size_out,
        const recipe_id &goto_recipe, Character *crafter, std::string filterstring, bool camp_crafting,
        temp_crafting_inventory *inventory_override )
{
    if( crafter == nullptr ) {
        return { nullptr, nullptr };
    }

    ccb::legacy_frontends::menus::crafting_detail::crafting_ui_impl impl( crafter, goto_recipe,
            std::move( filterstring ),
            camp_crafting, inventory_override );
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
