#include "legacy_frontends/menus/inventory_ui.h"

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/items/item_location.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include <chrono>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_set>

#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/items/contents_change_handler.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/input/input.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/localized_comparator.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/items/pickup.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "legacy_frontends/menus/trade_ui.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_pathfinding_ops.h"

#if defined(__ANDROID__)
    #include <SDL_keyboard.h>
#endif

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "legacy_frontends/menus/inventory_ui_internal.h"

using namespace ccb::legacy_frontends::menus::inv_ui_detail;

void inventory_column::collate()
{
    for( auto outer = entries.begin(); outer != entries.end(); ++outer ) {
        if( !outer->is_item() || outer->is_collated() || outer->chevron ) {
            continue;
        }
        for( auto e = std::next( outer ); e != entries.end(); ) {
            if( e->is_item() && e->get_category_ptr() == outer->get_category_ptr() &&
                e->any_item()->is_favorite == outer->any_item()->is_favorite &&
                e->any_item()->typeId() == outer->any_item()->typeId() &&
                std::min( 0, ccb::domains::items::link_length( *(e->any_item()) ) ) == std::min( 0, ccb::domains::items::link_length( *(outer->any_item()) ) ) &&
                ccb::domains::items::max_link_length( *(e->any_item()) ) == ccb::domains::items::max_link_length( *(outer->any_item()) ) &&
                ( !indent_entries() ||
                  e->any_item().parent_item() == outer->any_item().parent_item() ) &&
                ( e->is_collation_header() || !e->chevron ) &&
                ccb::domains::items::is_same_relic( *(e->any_item()),  *outer->any_item() ) ) {

                if( !outer->is_collated() ) {
                    outer->collation_meta = std::make_shared<collation_meta_t>(
                                                collation_meta_t{ outer->any_item(), true, outer->is_selectable() } );

                    entries_hidden.emplace_back( *outer );

                    outer->chevron = true;
                    set_collapsed( *outer, true );
                    outer->reset_entry_cell_cache(); // needed when switching UI modes
                }
                e->collation_meta = outer->collation_meta;
                std::copy( e->locations.begin(), e->locations.end(),
                           std::back_inserter( outer->locations ) );
                entries_hidden.emplace_back( std::move( *e ) );
                e = entries.erase( e );
            } else {
                ++e;
            }
        }
    }
    _collated = true;
}

void inventory_column::_reset_collation( entries_t &entries )
{
    for( auto iter = entries.begin(); iter != entries.end(); ) {
        if( iter->is_collation_header() ) {
            iter = entries.erase( iter );
        } else {
            iter->reset_collation();
            ++iter;
        }
    }
}

void inventory_column::uncollate()
{
    if( _collated ) {
        _reset_collation( entries );
        _reset_collation( entries_hidden );
        _collated = false;
    }
}

void inventory_column::prepare_paging( const std::string &filter )
{
    if( paging_is_valid ) {
        return;
    }

    const auto filter_fn = filter_from_string<inventory_entry>(
    filter, [this]( const std::string & filter ) {
        return preset.get_filter( filter );
    } );

    const auto is_visible = [&filter_fn, &filter, this]( inventory_entry const & it ) {
        return it.is_item() &&
               ( filter_fn( it ) &&
                 ( ( !filter.empty() && !it.is_collation_entry() ) || !it.is_hidden( hide_entries_override ) ) );
    };
    const auto is_not_visible = [&is_visible, this]( inventory_entry const & it ) {
        it.cache_denial( preset ); // do it here since we're looping over all visible entries anyway
        return !is_visible( it );
    };

    // restore entries revealed by SHOW_HIDE_CONTENTS or filter
    move_if( entries_hidden, entries, is_visible );
    // remove entries hidden by SHOW_HIDE_CONTENTS
    move_if( entries, entries_hidden, is_not_visible );

    // Then sort them with respect to categories
    std::stable_sort( entries.begin(), entries.end(),
    [this]( const inventory_entry & lhs, const inventory_entry & rhs ) {
        if( *lhs.get_category_ptr() == *rhs.get_category_ptr() ) {
            if( _collated ) {
                return collated_sort_compare( lhs, rhs );
            }
            if( indent_entries() ) {
                return indented_sort_compare( lhs, rhs );
            }

            return sort_compare( lhs, rhs );
        }
        return preset.cat_sort_compare( lhs, rhs );
    } );

    if( !_collated && collate_entries() ) {
        collate();
    }

    // Recover categories
    const item_category *current_category = nullptr;
    for( auto iter = entries.begin(); iter != entries.end(); ++iter ) {
        if( iter->get_category_ptr() == current_category ) {
            continue;
        }
        current_category = iter->get_category_ptr();
        iter = entries.insert( iter, inventory_entry( current_category ) );
    }
    // Determine the new height.
    entries_per_page = height;
    if( entries.size() > entries_per_page ) {
        entries_per_page -= 1;  // Make room for the page number.
        for( size_t i = entries_per_page - 1; i < entries.size(); i += entries_per_page ) {
            auto iter = std::next( entries.begin(), i );
            if( iter->is_category() ) {
                // The last item on the page must not be a category.
                entries.insert( iter, inventory_entry() );
            } else {
                // The first item on the next page must be a category.
                iter = std::next( iter );
                if( iter != entries.end() && iter->is_item() ) {
                    entries.insert( iter, inventory_entry( iter->get_category_ptr() ) );
                }
            }
        }
    }
    paging_is_valid = true;
    // Select the uppermost possible entry
    const size_t ind = highlighted_index >= entries.size() ? 0 : highlighted_index;
    highlight( ind, ind ? scroll_direction::BACKWARD : scroll_direction::FORWARD );
}

void inventory_column::clear()
{
    entries.clear();
    entries_hidden.clear();
    paging_is_valid = false;
}

bool inventory_column::highlight( const item_location &loc, bool front_only )
{
    for( size_t index = 0; index < entries.size(); ++index ) {
        inventory_entry &ent = entries[index];
        if( ent.is_item() &&
            ( ( !front_only && std::find( ent.locations.begin(), ent.locations.end(), loc ) !=
                ent.locations.end() ) ||
              ( !ent.is_collation_header() && ent.locations.front() == loc ) ) ) {
            highlight( index, scroll_direction::FORWARD );
            return true;
        }
    }
    return false;
}

size_t inventory_column::get_entry_indent( const inventory_entry &entry ) const
{
    if( !entry.is_item() ) {
        return 0;
    }

    size_t res = 2;
    if( get_option<bool>( "ITEM_SYMBOLS" ) ) {
        res += 2;
    }
    if( allows_selecting() && activatable() && multiselect ) {
        res += 2;
    }
    if( entry.is_item() ) {
        if( collate_entries() && entry.is_collation_entry() ) {
            res += 2;
        }
        if( indent_entries() ) {
            res += entry.indent;
        }
    }

    return res;
}

int inventory_column::reassign_custom_invlets( const Character &p, int min_invlet, int max_invlet )
{
    int cur_invlet = min_invlet;
    for( inventory_entry &elem : entries ) {
        // Only items on map/in vehicles: those that the player does not possess.
        if( elem.is_selectable() && !p.has_item( *elem.any_item() ) ) {
            elem.custom_invlet = cur_invlet <= max_invlet ? cur_invlet++ : '\0';
        }
    }
    return cur_invlet;
}

int inventory_column::reassign_custom_invlets( int cur_idx, std::string_view pickup_chars )
{
    for( inventory_entry &elem : entries ) {
        // Only items on map/in vehicles: those that the player does not possess.
        if( elem.is_selectable() && elem.any_item()->invlet <= '\0' ) {
            elem.custom_invlet =
                static_cast<uint8_t>(
                    cur_idx < static_cast<int>( pickup_chars.size() ) ?
                    pickup_chars[cur_idx] : '\0'
                );
            cur_idx++;
        }
    }
    return cur_idx;
}

static void draw_entry_denial_text( const catacurses::window &win, inventory_entry &entry,
                                    const std::string &denial, const point &p, int yy,
                                    size_t width, size_t first_cell_width, bool selected )
{
    if( denial.empty() ) {
        return;
    }
    const size_t max_denial_width = std::max( static_cast<int>( width - ( min_denial_gap +
                                    first_cell_width ) ), 0 );
    const size_t denial_width = std::min( max_denial_width, static_cast<size_t>( utf8_width( denial,
                                          true ) ) );
    if( denial_width == 0 ) {
        return;
    }
    std::string trimmed = trim_by_length( denial, denial_width );
    const int x = p.x + width - utf8_width( remove_color_tags( trimmed ) );
    nc_color temp = c_red;
    print_colored_text( win, point( x, yy ), temp, c_red,
                        selected ? hilite_string( colorize( trimmed, c_red ) ) : trimmed );
    entry.cached_denial_space = denial_width;
}

static void draw_entry_cell_text( const catacurses::window &win, inventory_entry &entry,
                                  const inventory_entry::entry_cell_cache_t &cache,
                                  const std::optional<bool> &hide_entries_override,
                                  size_t cell_index, int text_x, int yy, size_t text_width,
                                  bool selected )
{
    const std::string &text = cache.text[cell_index];
    const std::string &hl_option = get_option<std::string>( "INVENTORY_HIGHLIGHT" );
    if( cell_index == 0 && entry.chevron ) {
        bool const hide_override = hide_entries_override && entry.any_item()->is_container();
        nc_color const col = entry.is_collation_header() ? c_light_blue : hide_override ?
                             *hide_entries_override ? c_red : c_green : c_dark_gray;
        bool const stat = entry.is_collation_entry() ||
                          !hide_override ? entry.collapsed : *hide_entries_override;
        trim_and_print( win, point( text_x - 1, yy ), 1, col, stat ? "▶" : "▼" );
    }
    if( entry.is_item() && ( selected || !entry.is_selectable() ) ) {
        trim_and_print( win, point( text_x, yy ), text_width, selected ? h_white : c_dark_gray,
                        remove_color_tags( text ) );
    } else if( entry.is_item() && entry.highlight_as_parent ) {
        if( hl_option == "symbol" ) {
            trim_and_print( win, point( text_x - 1, yy ), 1, h_white, "<" );
            trim_and_print( win, point( text_x, yy ), text_width, cache.color, text );
        } else {
            trim_and_print( win, point( text_x, yy ), text_width, c_white_white,
                            remove_color_tags( text ) );
        }
        entry.highlight_as_parent = false;
    } else if( entry.is_item() && entry.highlight_as_child ) {
        if( hl_option == "symbol" ) {
            trim_and_print( win, point( text_x - 1, yy ), 1, h_white, ">" );
            trim_and_print( win, point( text_x, yy ), text_width, cache.color, text );
        } else {
            trim_and_print( win, point( text_x, yy ), text_width, c_black_white,
                            remove_color_tags( text ) );
        }
        entry.highlight_as_child = false;
    } else {
        trim_and_print( win, point( text_x, yy ), text_width, cache.color, text );
    }
}

static void draw_entry_item_badges( const catacurses::window &win, const inventory_entry &entry,
                                    int px, int yy, bool show_selection )
{
    if( !entry.is_item() ) {
        return;
    }
    int xx = px;
    if( entry.get_invlet() != '\0' ) {
        mvwputch( win, point( px, yy ), entry.get_invlet_color(), entry.get_invlet() );
    }
    xx += 2;
    if( get_option<bool>( "ITEM_SYMBOLS" ) ) {
        mvwputch( win, point( xx, yy ), entry.any_item()->color(), entry.any_item()->symbol() );
        xx += 2;
    }
    if( show_selection ) {
        if( entry.chosen_count == 0 ) {
            mvwputch( win, point( xx, yy ), c_dark_gray, '-' );
        } else if( entry.chosen_count >= entry.get_available_count() ) {
            mvwputch( win, point( xx, yy ), c_light_green, '+' );
        } else {
            mvwputch( win, point( xx, yy ), c_light_green, '#' );
        }
    }
}

void inventory_column::draw( const catacurses::window &win, const point &p,
                             std::vector<std::pair<inclusive_rectangle<point>, inventory_entry *>> &rect_entry_map )
{
    if( !visible() ) {
        return;
    }
    const auto available_cell_width = [ this ]( inventory_entry const & entry, size_t cell_index ) {
        const size_t displayed_width = cells[cell_index].current_width;
        const size_t real_width = get_entry_cell_width( entry, cell_index );
        return displayed_width > real_width ? displayed_width - real_width : 0;
    };

    for( size_t index = page_offset, line = 0; index < entries.size() &&
         line < entries_per_page; ++index, ++line ) {
        inventory_entry &entry = entries[index];
        if( !entry ) {
            continue;
        }
        const inventory_entry::entry_cell_cache_t &entry_cell_cache = entry.get_entry_cell_cache( preset );
        int x1 = p.x + get_entry_indent( entry );
        int x2 = p.x + std::max( static_cast<int>( reserved_width - get_cells_width() ), 0 );
        int yy = p.y + line;
        const bool selected = active && is_highlighted( entry );
        const int hx_max = p.x + get_width();
        rect_entry_map.emplace_back(
            inclusive_rectangle<point>( point( x1, yy ), point( hx_max - 1, yy ) ), &entry );
        if( selected && visible_cells() > 1 ) {
            mvwhline( win, point( x1, yy ), h_white, ' ', hx_max - x1 );
        }

        cata_assert( entry.denial.has_value() );
        const std::string &denial = *entry.denial;
        const size_t first_cell_width = std::min( get_entry_cell_width( entry, 0 ),
                                        x2 + cells[0].current_width - min_denial_gap );
        draw_entry_denial_text( win, entry, denial, p, yy, get_width(), first_cell_width, selected );

        size_t count = denial.empty() ? cells.size() : 1;
        for( size_t cell_index = 0; cell_index < count; ++cell_index ) {
            if( !cells[cell_index].visible() || ( line != 0 && cell_index != 0 && entry.is_category() ) ) {
                if( line != 0 && cell_index != 0 && entry.is_category() ) {
                    break;
                }
                continue;
            }
            x2 += cells[cell_index].current_width;
            size_t text_width = utf8_width( entry_cell_cache.text[cell_index], true );
            size_t text_gap = cell_index > 0 ? std::max( cells[cell_index].gap(), min_cell_gap ) : 0;
            size_t available_width = x2 - x1 - text_gap;
            if( text_width > available_width ) {
                if( cell_index == 0 && count >= 2 ) {
                    available_width += available_cell_width( entry, 1 );
                } else if( cell_index > 0 ) {
                    available_width += available_cell_width( entry, cell_index - 1 );
                }
                text_width = std::min( text_width, available_width );
            }
            if( text_width > 0 ) {
                const int text_x = cell_index == 0 ? x1 : x2 - text_width;
                draw_entry_cell_text( win, entry, entry_cell_cache, hide_entries_override,
                                      cell_index, text_x, yy, text_width, selected );
            }
            x1 = x2;
        }
        draw_entry_item_badges( win, entry, p.x, yy, allows_selecting() && activatable() && multiselect );
    }

    if( pages_count() > 1 ) {
        mvwprintw( win, p + point( 0, height - 1 ), _( "Page %d/%d" ), page_index() + 1, pages_count() );
    }
}

size_t inventory_column::visible_cells() const
{
    return std::count_if( cells.begin(), cells.end(), []( const cell_t &elem ) {
        return elem.visible();
    } );
}

selection_column::selection_column( const std::string &id, const std::string &name ) :
    inventory_column( get_selection_preset() ),
    selected_cat( id, no_translation( name ), translation(), 0 )
{
    hide_entries_override = { false };
}

selection_column::~selection_column() = default;

void selection_column::reset_width( const std::vector<inventory_column *> &all_columns )
{
    inventory_column::reset_width( all_columns );

    for( const inventory_column *const col : all_columns ) {
        if( col && !dynamic_cast<const selection_column *>( col ) ) {
            for( inventory_entry *const ent : col->get_entries( always_yes ) ) {
                if( ent ) {
                    expand_to_fit( *ent, false );
                }
            }
        }
    }
}

void selection_column::prepare_paging( const std::string & )
{
    // always show all selected items
    inventory_column::prepare_paging( std::string() );

    if( entries.empty() ) { // Category must always persist
        entries.emplace_back( &*selected_cat );
        expand_to_fit( entries.back(), false );
    }

    if( !last_changed.is_null() ) {
        const auto iter = std::find( entries.begin(), entries.end(), last_changed );
        if( iter != entries.end() ) {
            highlight( std::distance( entries.begin(), iter ), scroll_direction::FORWARD );
        }
        last_changed = inventory_entry();
    }
}

void selection_column::on_change( const inventory_entry &entry )
{
    inventory_entry my_entry( entry, &*selected_cat );

    auto iter = std::find( entries.begin(), entries.end(), my_entry );

    if( iter == entries.end() ) {
        if( my_entry.chosen_count == 0 ) {
            return; // Not interested.
        }
        add_entry( my_entry )->make_entry_cell_cache( preset );
        paging_is_valid = false;
        last_changed = my_entry;
    } else if( iter->chosen_count != my_entry.chosen_count ) {
        if( my_entry.chosen_count > 0 ) {
            iter->chosen_count = my_entry.chosen_count;
            iter->make_entry_cell_cache( preset );
        } else {
            iter = entries.erase( iter );
        }
        paging_is_valid = false;
        if( iter != entries.end() ) {
            last_changed = *iter;
        }
    }
}
const item_category *inventory_selector::naturalize_category( const item_category &category,
        const tripoint_bub_ms &pos )
{
    const auto find_cat_by_id = [ this ]( const item_category_id & id ) {
        const auto iter = std::find_if( categories.begin(),
        categories.end(), [ &id ]( const item_category & cat ) {
            return cat.get_id() == id;
        } );
        return iter != categories.end() ? &*iter : nullptr;
    };

    const int dist = rl_dist( u.pos_bub(), pos );

    if( dist != 0 ) {
        const std::string suffix = direction_suffix( u.pos_bub(), pos );
        const item_category_id id = item_category_id( string_format( "%s_%s", category.get_id().c_str(),
                                    suffix.c_str() ) );

        const auto *existing = find_cat_by_id( id );
        if( existing != nullptr ) {
            return existing;
        }

        const std::string name = string_format( "%s %s", category.name_header(), suffix.c_str() );
        const int sort_rank = category.sort_rank() + dist;
        const item_category new_category( id, no_translation( name ), translation(), sort_rank );

        categories.push_back( new_category );
    } else {
        const item_category *const existing = find_cat_by_id( category.get_id() );
        if( existing != nullptr ) {
            return existing;
        }

        categories.push_back( category );
    }

    return &categories.back();
}

