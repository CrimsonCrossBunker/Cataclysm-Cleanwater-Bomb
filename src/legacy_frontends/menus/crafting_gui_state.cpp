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

bool clickable_text( const char *label, nc_color col,
                     int nav_idx, int nav_cursor, int nav_activated )
{
    bool focused = nav_idx >= 0 && nav_idx == nav_cursor;
    if( focused ) {
        // Draw highlight background
        ImVec2 cursor = ImGui::GetCursorScreenPos();
        float w = ImGui::CalcTextSize( label ).x;
        float h = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddRectFilled(
            cursor, ImVec2( cursor.x + w, cursor.y + h ),
            ImGui::GetColorU32( ImVec4( 0.3f, 0.3f, 0.5f, 0.5f ) ) );
    }
    ImGui::PushStyleColor( ImGuiCol_Text, cataimgui::imvec4_from_color( col ) );
    ImGui::TextUnformatted( label );
    ImGui::PopStyleColor();
    bool hovered = ImGui::IsItemHovered();
    if( hovered ) {
        ImVec2 rmin = ImGui::GetItemRectMin();
        ImVec2 rmax = ImGui::GetItemRectMax();
        ImGui::GetForegroundDrawList()->AddLine(
            ImVec2( rmin.x, rmax.y ), rmax,
            ImGui::GetColorU32( cataimgui::imvec4_from_color( col ) ) );
    }
    bool mouse_click = hovered && ImGui::IsMouseClicked( ImGuiMouseButton_Left );
    bool kb_activate = nav_idx >= 0 && nav_idx == nav_activated;
    return mouse_click || kb_activate;
}

std::string get_cat_unprefixed( std::string_view prefixed_name )
{
    return std::string( prefixed_name.substr( 3, prefixed_name.size() - 3 ) );
}

std::string get_subcat_unprefixed( std::string_view cat,
                                   const std::string &prefixed_name )
{
    std::string prefix = "CSC_" + get_cat_unprefixed( cat ) + "_";

    if( prefixed_name.find( prefix ) == 0 ) {
        return prefixed_name.substr( prefix.size(), prefixed_name.size() - prefix.size() );
    }

    return prefixed_name == "CSC_ALL" ? translate_marker( "ALL" ) : translate_marker( "NONCRAFT" );
}


input_context make_crafting_context( bool highlight_unread_recipes )
{
    input_context ctxt( "CRAFTING" );
    ctxt.register_cardinal();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "SCROLL_RECIPE_INFO_UP" );
    ctxt.register_action( "SCROLL_RECIPE_INFO_DOWN" );
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "HOME" );
    ctxt.register_action( "END" );
    ctxt.register_action( "SCROLL_ITEM_INFO_UP" );
    ctxt.register_action( "SCROLL_ITEM_INFO_DOWN" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "FILTER" );
    ctxt.register_action( "RESET_FILTER" );
    ctxt.register_action( "TOGGLE_FAVORITE" );
    ctxt.register_action( "HELP_RECIPE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CYCLE_BATCH" );
    ctxt.register_action( "BATCH_SIZE_UP" );
    ctxt.register_action( "BATCH_SIZE_DOWN" );
    ctxt.register_action( "SET_BATCH_SIZE" );
    ctxt.register_action( "CHOOSE_CRAFTER" );
    ctxt.register_action( "RELATED_RECIPES" );
    ctxt.register_action( "HIDE_SHOW_RECIPE" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "TOGGLE_INFO_NAV" );
    ctxt.register_action( "SCROLL_UP" );
    ctxt.register_action( "SCROLL_DOWN" );
    ctxt.register_action( "COMPARE" );
    ctxt.register_action( "PRIORITIZE_MISSING_COMPONENTS" );
    ctxt.register_action( "DEPRIORITIZE_COMPONENTS" );
    if( highlight_unread_recipes ) {
        ctxt.register_action( "TOGGLE_RECIPE_UNREAD" );
        ctxt.register_action( "MARK_ALL_RECIPES_READ" );
        ctxt.register_action( "TOGGLE_UNREAD_RECIPES_FIRST" );
    }
    return ctxt;
}

void sync_crafter_ui_to_world( const Character *crafter )
{
    if( crafter != nullptr && crafter->world() != nullptr ) {
        sync_crafting_ui_to_world_runtime( *crafter->world() );
    }
}

void nested_toggle( recipe_id rec, bool &recalc, bool &keepline, const Character *crafter )
{
    auto loc = uistate.expanded_recipes.find( rec );
    if( loc != uistate.expanded_recipes.end() ) {
        uistate.expanded_recipes.erase( rec );
    } else {
        uistate.expanded_recipes.insert( rec );
    }
    sync_crafter_ui_to_world( crafter );
    recalc = true;
    keepline = true;
}

bool selection_ok( const std::vector<const recipe *> &list, const int current_line,
                   const bool nested_acceptable )
{
    if( list.empty() || current_line < 0
        || current_line >= static_cast<int>( list.size() ) ) {
        popup( _( "Nothing selected!" ) );
    } else if( list[current_line]->is_nested() && !nested_acceptable ) {
        popup( _( "Select a recipe within this group" ) );
    } else {
        return true;
    }
    return false;
}

// returns false if the popup was cancelled
bool filter_crafting_recipes( std::string &filterstring )
{
    int max_example_length = 0;
    for( const SearchPrefix &prefix : prefixes ) {
        max_example_length = std::max( max_example_length, utf8_width( prefix.example.translated() ) );
    }
    std::string spaces( max_example_length, ' ' );

    std::string description = filter_help_start.translated();

    {
        std::string example_name = _( "shirt" );
        int padding = max_example_length - utf8_width( example_name );
        description += string_format(
                           _( "  <color_white>%s</color>%.*s    %s\n" ),
                           example_name, padding, spaces,
                           _( "<color_cyan>name</color> of resulting item" ) );

        std::string example_exclude = _( "clean" );
        padding = max_example_length - utf8_width( example_exclude );
        description += string_format(
                           _( "  <color_yellow>-</color><color_white>%s</color>%.*s   %s\n" ),
                           example_exclude, padding, spaces,
                           _( "<color_cyan>names</color> to exclude" ) );
    }

    for( const SearchPrefix &prefix : prefixes ) {
        int padding = max_example_length - utf8_width( prefix.example.translated() );
        description += string_format(
                           _( "  <color_yellow>%c</color><color_white>:%s</color>%.*s  %s\n" ),
                           prefix.key, prefix.example, padding, spaces, prefix.description );
    }

    description +=
        _( "\nUse <color_red>up/down arrow</color> to go through your search history." );

    string_input_popup_imgui popup( 85, filterstring );
    popup.set_label( _( "Search:" ) );
    popup.set_description( description, c_light_gray, /*monofont=*/ true );
    popup.set_identifier( "craft_recipe_filter" );
    popup.use_uilist_history( false );
    filterstring = popup.query();

    return !popup.cancelled();
}

int choose_crafter( const std::vector<Character *> &crafting_group, int crafter_i,
                    const recipe *rec, bool rec_valid )
{
    std::vector<std::string> header = { _( "Crafter" ) };
    if( rec_valid ) {
        header.emplace_back( rec->is_practice() ? _( "Can practice" ) : _( "Can craft" ) );
        header.emplace_back( _( "Missing" ) );
    }
    header.emplace_back( _( "Status" ) );
    uimenu choose_char_menu( static_cast<int>( header.size() ) );
    choose_char_menu.set_title( _( "Choose the crafter" ) );
    choose_char_menu.addentry( -1, false, header );

    int i = 0;
    for( Character *chara : crafting_group ) {
        std::vector<std::string> entry = { chara->name_and_maybe_activity() };
        if( rec_valid ) {
            availability avail = availability( *chara, rec );
            std::vector<std::string> reasons;

            bool has_stuff = rec->deduped_requirements().can_make_with_inventory(
                                 chara, chara->crafting_inventory(), rec->get_component_filter( recipe_filter_flags::none ), 1,
                                 craft_flags::start_only );
            if( !has_stuff ) {
                reasons.emplace_back( _( "stuff" ) );
            }
            if( !avail.crafter_has_primary_skill ) {
                reasons.emplace_back( _( "skill" ) );
            }
            if( !avail.has_proficiencies ) {  // this is required proficiency
                reasons.emplace_back( _( "proficiency" ) );
            }
            if( ccb::domains::character::lighting_craft_speed_multiplier( *( chara ),  *rec ) <= 0.0f ) {
                reasons.emplace_back( _( "light" ) );
            }
            std::string dummy;
            if( chara->is_npc() && !rec->npc_can_craft( dummy ) ) {
                reasons.emplace_back( _( "is NPC" ) );
            }

            entry.emplace_back(
                // *INDENT-OFF* readable ternary operator
                rec->is_nested()
                    ? colorize( "-", c_yellow )
                    : reasons.empty()
                        ? colorize( _( "yes" ), c_green )
                        : colorize( _( "no" ), c_red ) );
                // *INDENT-ON* readable ternary operator
            entry.emplace_back( colorize( string_join( reasons, ", " ), c_red ) );
        }
        entry.emplace_back( chara->in_sleep_state()
                            ? colorize( _( "asleep" ), c_red )
                            : colorize( _( "awake" ), c_green ) );
        choose_char_menu.addentry( i, !chara->in_sleep_state(), entry );
        ++i;
    }

    choose_char_menu.set_selected( crafter_i + 1 );  // +1 for header entry
    return choose_char_menu.query();
}

std::string peek_related_recipe( const recipe *current, const recipe_subset &available,
                                 Character &crafter )
{
    auto compare_second =
        []( const std::pair<itype_id, std::string> &a,
    const std::pair<itype_id, std::string> &b ) {
        return localized_compare( a.second, b.second );
    };

    // current recipe components
    std::vector<std::pair<itype_id, std::string>> related_components;
    const requirement_data &req = current->simple_requirements();
    for( const std::vector<item_comp> &comp_list : req.get_components() ) {
        for( const item_comp &a : comp_list ) {
            related_components.emplace_back( a.type, item::nname( a.type, 1 ) );
        }
    }
    std::sort( related_components.begin(), related_components.end(), compare_second );
    // current recipe result
    std::vector<std::pair<itype_id, std::string>> related_results;
    item tmp( current->result() );
    // use this item
    const itype_id tid = tmp.typeId();
    const std::set<const recipe *> &known_recipes =
        ccb::domains::character::get_learned_recipes( crafter ).of_component( tid );
    for( const recipe * const &b : known_recipes ) {
        if( available.contains( b ) ) {
            related_results.emplace_back( b->result(), b->result_name( /*decorated=*/true, crafter.world() ) );
        }
    }
    std::stable_sort( related_results.begin(), related_results.end(), compare_second );

    if( related_components.empty() && related_results.empty() ) {
        return "";
    }

    uilist rel_menu;
    int np_last = -1;
    if( !related_components.empty() ) {
        rel_menu.addentry( ++np_last, false, -1, _( "COMPONENTS" ) );
    }
    np_last = related_menu_fill( rel_menu, related_components, available, crafter.world() );
    if( !related_results.empty() ) {
        rel_menu.addentry( ++np_last, false, -1, _( "RESULTS" ) );
    }

    related_menu_fill( rel_menu, related_results, available, crafter.world() );

    rel_menu.settext( _( "Related recipes:" ) );
    rel_menu.query();
    if( rel_menu.ret != UILIST_CANCEL ) {

        // Grab the recipe name without our bullet point.
        std::string recipe = rel_menu.entries[rel_menu.ret].txt.substr( strlen( "─ " ) );

        // If the string is decorated as a favourite, return it without the star
        if( recipe.rfind( "* ", 0 ) == 0 ) {
            return recipe.substr( strlen( "* " ) );
        }

        return recipe;
    }

    return "";
}

int related_menu_fill( uilist &rmenu,
                       const std::vector<std::pair<itype_id, std::string>> &related_recipes,
                       const recipe_subset &available,
                       const ccb::sim::WorldRuntime *wr )
{
    const std::vector<uilist_entry> &entries = rmenu.entries;
    int np_last = entries.empty() ? -1 : entries.back().retval;

    if( related_recipes.empty() ) {
        return np_last;
    }

    std::string recipe_name_prev;
    for( const std::pair<itype_id, std::string> &p : related_recipes ) {

        // we have different recipes with the same names
        // list only one of them as we show and filter by name only
        std::string recipe_name = p.second;
        if( recipe_name == recipe_name_prev ) {
            continue;
        }
        recipe_name_prev = recipe_name;

        std::vector<const recipe *> current_part = available.recipes_that_produce( p.first );
        if( current_part.empty() ) {
            continue;
        }

        bool different_recipes = false;

        // 1st pass: check if we need to add group
        for( size_t recipe_n = 0; recipe_n < current_part.size(); recipe_n++ ) {
            if( current_part[recipe_n]->result_name( /*decorated=*/true, wr ) != recipe_name ) {
                // add group
                rmenu.addentry( ++np_last, false, -1, recipe_name );
                different_recipes = true;
                break;
            } else if( recipe_n == current_part.size() - 1 ) {
                // only one result
                rmenu.addentry( ++np_last, true, -1, "─ " + recipe_name );
            }
        }
        if( !different_recipes ) {
            continue;
        }
        std::string prev_item_name;
        // 2nd pass: add different recipes
        for( size_t recipe_n = 0; recipe_n < current_part.size(); recipe_n++ ) {
            std::string cur_item_name = current_part[recipe_n]->result_name( /*decorated=*/true, wr );
            if( cur_item_name != prev_item_name ) {
                std::string sym = recipe_n == current_part.size() - 1 ? "└ " : "├ ";
                rmenu.addentry( ++np_last, true, -1, sym + cur_item_name );
            }
            prev_item_name = cur_item_name;
        }
    }

    return np_last;
}

void compare_recipe_with_item( const item &recipe_item, Character &crafter )
{
    inventory_pick_selector inv_s( crafter );

    inv_s.add_character_items( crafter );
    inv_s.set_title( _( "Compare" ) );
    inv_s.set_hint( _( "Select item to compare with." ) );

    if( inv_s.empty() ) {
        popup( std::string( _( "There are no items to compare." ) ), PF_GET_KEY );
        return;
    }

    do {
        const item_location to_compare = inv_s.execute();
        if( !to_compare ) {
            break;
        }
        game_menus::inv::confirm_compare_items( recipe_item, *to_compare );
    } while( true );
}

void prioritize_components( const recipe &recipe, Character &crafter )
{
    int new_filters_count = 0;
    std::string added_filters;
    const requirement_data &req = recipe.simple_requirements();
    const temp_crafting_inventory &crafting_inv = crafter.crafting_inventory();
    for( const std::vector<item_comp> &comp_list : req.get_components() ) {
        for( const item_comp &i_comp : comp_list ) {
            std::string nname = item::nname( i_comp.type, 1 );
            int filter_pos = uistate.list_item_priority.find( nname );
            bool enough_materials = req.check_enough_materials(
                                        &crafter, i_comp, crafting_inv, recipe.get_component_filter(), 1
                                    );
            if( filter_pos == -1 && !enough_materials ) {
                new_filters_count++;
                added_filters += nname;
                added_filters += ",";
            }
        }
    }

    if( new_filters_count > 0 ) {
        if( !uistate.list_item_priority.empty()
            && !string_ends_with( uistate.list_item_priority, "," ) ) {
            uistate.list_item_priority += ",";
        }
        uistate.list_item_priority += added_filters;
        uistate.list_item_priority_active = true;
        std::vector<std::string> &hist = uistate.gethistory( "list_item_priority" );
        if( hist.empty() || hist[hist.size() - 1] != uistate.list_item_priority ) {
            hist.push_back( uistate.list_item_priority );
        }

        popup( string_format( _( "Added %d components to the priority filter.\nAdded: %s\nNew Filter: %s" ),
                              new_filters_count, added_filters, uistate.list_item_priority ) );
    } else {
        popup( string_format( _( "Did not find anything to add to the priority filter.\n\nFilter: %s" ),
                              uistate.list_item_priority ) );
    }
}

void deprioritize_components( const recipe &recipe )
{
    int removed_filters_count = 0;
    std::string removed_filters;
    const requirement_data &req = recipe.simple_requirements();
    for( const std::vector<item_comp> &comp_list : req.get_components() ) {
        for( const item_comp &i_comp : comp_list ) {
            std::string nname = item::nname( i_comp.type, 1 );
            nname += ",";
            if( string_starts_with( uistate.list_item_priority, nname ) ) {
                removed_filters_count++;
                removed_filters += nname;
                uistate.list_item_priority.erase( 0, nname.length() );
            } else {
                std::string find_string = "," + nname;
                int filter_pos = uistate.list_item_priority.find( find_string );
                if( filter_pos > -1 ) {
                    removed_filters_count++;
                    removed_filters += nname;
                    uistate.list_item_priority.replace( filter_pos, find_string.length(), "," );
                }
            }
        }
    }

    if( !uistate.list_item_priority.empty() ) {
        uistate.list_item_priority_active = true;

        std::vector<std::string> &hist = uistate.gethistory( "list_item_priority" );
        if( hist.empty() || hist[hist.size() - 1] != uistate.list_item_priority ) {
            hist.push_back( uistate.list_item_priority );
        }
    } else {
        uistate.list_item_priority_active = false;
    }

    if( removed_filters_count > 0 ) {
        popup( string_format(
                   _( "Removed %d components from the priority filter.\nRemoved: %s\nNew Filter: %s" ),
                   removed_filters_count, removed_filters, uistate.list_item_priority ) );
    } else {
        popup( string_format( _( "Did not find anything to remove from the priority filter.\nFilter: %s" ),
                              uistate.list_item_priority ) );
    }
}

void crafting_ui_impl::reset_quality_cache()
{
    quality_cache.reset();
    inventory_cache.reset();
    inventory_cache = std::make_unique<scoped_crafting_inventory_cache>(
                          inventory_override ? *inventory_override : crafter->crafting_inventory() );
    quality_cache = std::make_unique<scoped_provider_quality_cache>(
                        inventory_override ? *inventory_override : crafter->crafting_inventory() );
}

int64_t crafting_ui_impl::expected_time( const recipe &rec, int batch_size )
{
    const auto key = std::make_pair( &rec, batch_size );
    auto found = expected_time_cache.find( key );
    if( found == expected_time_cache.end() ) {
        found = expected_time_cache.emplace( key,
                                             ccb::domains::character::expected_time_to_craft( *( crafter ), rec, batch_size ) ).first;
    }
    return found->second;
}

} // namespace ccb::legacy_frontends::menus::crafting_detail
