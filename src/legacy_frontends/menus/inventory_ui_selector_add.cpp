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

inventory_entry *inventory_selector::add_entry( inventory_column &target_column,
        std::vector<item_location> &&locations,
        const item_category *custom_category,
        const size_t chosen_count, item_location const &topmost_parent,
        bool chevron )
{
    if( !preset.is_shown( locations.front() ) ) {
        return nullptr;
    }
    return add_shown_entry( target_column, std::move( locations ), custom_category, chosen_count,
                            topmost_parent, chevron );
}

inventory_entry *inventory_selector::add_shown_entry( inventory_column &target_column,
        std::vector<item_location> &&locations,
        const item_category *custom_category,
        const size_t chosen_count, item_location const &topmost_parent,
        bool chevron )
{
    is_empty = false;
    inventory_entry entry( locations, custom_category,
                           true, chosen_count,
                           entry_generation_number++, topmost_parent, chevron );

    entry.collapsed = ccb::domains::items::is_collapsed( *(locations.front()) );
    inventory_entry *const ret = target_column.add_entry( entry );

    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( current_ui ) {
        current_ui->mark_resize();
    }

    return ret;
}

bool inventory_selector::add_entry_rec( inventory_column &entry_column,
                                        inventory_column &children_column, item_location &loc,
                                        item_category const *entry_category,
                                        item_category const *children_category,
                                        item_location const &topmost_parent, int indent, bool add_efiles )
{
    // is_shown can be costly, so ask once per item
    const bool shown = preset.is_shown( loc );
    inventory_column temp_children( preset );
    bool vis_contents;
    if( add_efiles && ccb::domains::items::is_estorage( *(loc) ) ) {
        vis_contents = add_contained_efiles( loc );
    } else {
        vis_contents =
            add_contained_items( loc, temp_children, children_category,
                                 get_topmost_parent( topmost_parent, loc, shown ),
                                 shown ? indent + 2 : indent, add_efiles );
    }
    inventory_entry *const nentry = shown
                                    ? add_shown_entry( entry_column, std::vector<item_location>( 1, loc ),
                                            entry_category, 0, topmost_parent )
                                    : nullptr;
    if( nentry != nullptr ) {
        nentry->chevron = vis_contents;
        nentry->indent = indent;
        vis_contents = true;
    }
    temp_children.move_entries_to( children_column );

    return vis_contents;
}

bool inventory_selector::drag_drop_item( item *sourceItem, item *destItem )
{
    if( sourceItem == destItem ) {
        return false;
    }
    auto pockets = ccb::domains::items::get_container_pockets( *(destItem) );
    if( pockets.empty() ) {
        popup( _( "Destination has no pockets." ) );
        return false;
    }
    int base_move_cost = 0;
    auto parentContainers = u.parents( *sourceItem );
    for( item *parent : parentContainers ) {
        base_move_cost += ccb::domains::items::obtain_cost( *(parent),  *sourceItem );
    }
    std::vector<item_pocket *> containable_pockets;
    uilist action_menu;
    action_menu.text = _( "Select pocket" );
    int index = 0;
    bool any_containable = false;
    for( item_pocket *pocket : pockets ) {
        std::string pocket_text = string_format( _( "%s - %s/%s | %d moves" ),
                                  pocket->get_description().translated(), vol_to_info( "", "", pocket->contents_volume() ).sValue,
                                  vol_to_info( "", "", pocket->volume_capacity() ).sValue, pocket->moves() + base_move_cost );
        action_menu.addentry( index++, true, std::optional<input_event>(), pocket_text );
        ret_val<item_pocket::contain_code> contain = pocket->can_contain( *sourceItem );
        if( contain.success() ) {
            any_containable = true;
        } else {
            action_menu.entries.back().enabled = false;
        }
    }
    if( !any_containable ) {
        tname::segment_bitset segs( tname::unprefixed_tname );
        segs.set( tname::segments::CONTENTS, false );
        popup( string_format( _( "%s contains no pockets that can contain item." ),
                              destItem->tname( 1, segs ) ) );
        return false;
    }
    action_menu.query();
    if( action_menu.ret >= 0 && static_cast<size_t>( action_menu.ret ) < pockets.size() ) {
        ret_val<item_pocket::contain_code> contain = pockets[action_menu.ret]->can_contain( *sourceItem );
        if( contain.success() ) {
            // storage should mimick character inserting
            u.store( pockets[action_menu.ret], *sourceItem, true, base_move_cost );
            return true;
        } else {
            popup( _( "Cannot put item in pocket: %s" ), contain.str() );
            return false;
        }
    }

    return false;
}

bool inventory_selector::add_contained_items( item_location &container )
{
    return add_contained_items( container, own_inv_column );
}

bool inventory_selector::add_contained_items( item_location &container, inventory_column &column,
        const item_category *const custom_category, item_location const &topmost_parent, int indent,
        bool add_efiles )
{
    if( container->has_flag( flag_no_unload() ) ) {
        return false;
    }

    std::list<item *> items;
    if( preset.get_pocket_type().size() == 1 && preset.has_pocket_type( pocket_type::LAST ) ) {
        items = container->all_items_top();
    } else {
        for( const pocket_type pt : preset.get_pocket_type() ) {
            items.splice( items.begin(), container->all_items_top( pt ) );
        }
    }

    bool vis_top = false;
    inventory_column temp( preset );
    for( item *it : items ) {
        item_location child( container, it );
        item_category const *hacked_cat = custom_category;
        inventory_column *hacked_col = &column;
        if( is_worn_ablative( container, child ) ) {
            hacked_cat = &cat_items_worn().obj();
            hacked_col = &own_gear_column;
        }
        vis_top |= add_entry_rec( *hacked_col, temp, child, hacked_cat, custom_category,
                                  topmost_parent, indent, add_efiles );
    }
    temp.move_entries_to( column );
    return vis_top;
}

void inventory_selector::add_contained_gunmods( Character &you, item &gun )
{
    auto filter_irremovable = []( std::vector<item *> &gunmods ) {
        gunmods.erase(
            std::remove_if(
        gunmods.begin(), gunmods.end(), []( const item * i ) {
            return ccb::domains::items::is_irremovable( *(i) );
        } ),
        gunmods.end() );
    };

    std::vector<item *> mods = ccb::domains::items::gunmods( gun );
    item_location gun_item_location( you, &gun );

    filter_irremovable( mods );

    for( item *mod : mods ) {
        item_location gunmod_item_location( gun_item_location, mod );
        add_entry( own_inv_column, std::vector<item_location>( 1, gunmod_item_location ) );
    }
}

bool inventory_selector::add_contained_ebooks( item_location &container )
{
    bool ret = false;
    if( !ccb::domains::items::is_estorage( *(container) ) ) {
        return ret;
    }

    for( item *it : container->get_contents().ebooks() ) {
        item_location child( container, it );
        add_entry( own_inv_column, std::vector<item_location>( 1, child ) );
        ret = true;
    }
    return ret;
}

bool inventory_selector::add_contained_efiles( item_location &container )
{
    bool ret = false;
    if( !ccb::domains::items::is_estorage( *(container) ) ) {
        return ret;
    }

    for( item *it : ccb::domains::items::efiles( *(container) ) ) {
        item_location child( container, it );
        add_entry( own_inv_column, std::vector<item_location>( 1, child ) );
        ret = true;
    }
    return ret;
}

void inventory_selector::add_character_items( Character &character, bool add_efiles )
{
    item_location weapon = character.get_wielded_item();
    bool const hierarchy = _uimode == uimode::hierarchy;
    if( weapon ) {
        add_entry_rec( own_gear_column, hierarchy ? own_gear_column : own_inv_column, weapon,
                       &cat_weapon_held().obj(),
                       hierarchy ? &cat_weapon_held().obj() : nullptr, {}, 0, add_efiles );
    }
    for( item_location &worn_item : ccb::domains::character::top_items_loc( character ) ) {
        item_category const *const custom_cat = wielded_worn_category( worn_item, u );
        add_entry_rec( own_gear_column, hierarchy ? own_gear_column : own_inv_column, worn_item,
                       custom_cat, hierarchy ? custom_cat : nullptr, {}, 0, add_efiles );
    }
    if( !hierarchy ) {
        own_inv_column.set_indent_entries_override( false );
    }
}

void inventory_selector::add_character_ebooks( Character &character )
{
    for( item_location &ereader : character.all_items_loc() ) {
        add_contained_ebooks( ereader );
    }
}

void inventory_selector::add_map_items( const tripoint_bub_ms &target, bool add_efiles )
{
    map &here = get_map();
    if( ccb::domains::maps::accessible_items( here,  target ) ) {
        map_stack items = here.i_at( target );
        const std::string name = to_upper_case( here.name( target ) );
        const item_category map_cat( name, no_translation( name ), translation(), 100 );
        _add_map_items( target, map_cat, items, [&here, target]( item & it ) {
            return item_location( map_cursor( here, tripoint_bub_ms( target ) ), &it );
        }, add_efiles );
    }
}

void inventory_selector::add_inaccessible_map_items( const tripoint_bub_ms &target,
        bool add_efiles )
{
    map &here = get_map();
    if( !ccb::domains::maps::accessible_items( here,  target ) ) {
        map_stack items = here.i_at( target );
        const std::string name = to_upper_case( here.name( target ) );
        const item_category map_cat( name, no_translation( name ), translation(), 100 );
        _add_map_items( target, map_cat, items, [&here, target]( item & it ) {
            return item_location( map_cursor( here, tripoint_bub_ms( target ) ), &it );
        }, add_efiles );
    }
}


void inventory_selector::_add_map_items( tripoint_bub_ms const &target, item_category const &cat,
        item_stack &items, std::function<item_location( item & )> const &floc, bool add_efiles )
{
    bool const hierarchy = _uimode == uimode::hierarchy;
    item_category const *const custom_cat = hierarchy ? naturalize_category( cat, target ) : nullptr;
    inventory_column *const col = _categorize_map_items ? &own_inv_column : &map_column;

    inventory_column temp( preset );
    inventory_column temp_cont( preset );
    for( item &it : items ) {
        item_location loc = floc( it );
        add_entry_rec( temp, temp_cont, loc, custom_cat, custom_cat, {}, 0, add_efiles );
    }

    temp.move_entries_to( *col );
    temp_cont.move_entries_to( *col );

    if( !hierarchy ) {
        col->set_indent_entries_override( false );
    }
}


void inventory_selector::add_remote_map_items( tinymap *remote_map, const tripoint_omt_ms &target )
{
    map_stack items = remote_map->i_at( target );
    const std::string name = to_upper_case( remote_map->name( target ) );
    const item_category map_cat( name, no_translation( name ), translation(), 100 );
    _add_map_items( rebase_bub( target ), map_cat, items, [target]( item & it ) {
        return item_location( map_cursor( get_map(), rebase_bub( target ) ), &it );
    } );
}

void inventory_selector::add_basecamp_items( const basecamp &camp )
{
    std::unordered_set<tripoint_abs_ms> tiles = camp.get_storage_tiles();
    map &here = get_map();
    for( tripoint_abs_ms tile : tiles ) {
        add_map_items( here.get_bub( tile ) );
    }
}

void inventory_selector::clear_items()
{
    is_empty = true;
    for( inventory_column *&column : columns ) {
        column->clear();
    }
    own_inv_column.clear();
    own_gear_column.clear();
    map_column.clear();
}

bool inventory_selector::highlight( const item_location &loc, bool hidden, bool front_only )
{
    bool res = false;

    for( size_t i = 0; i < columns.size(); ++i ) {
        inventory_column *elem = columns[i];
        if( !elem->visible() ) {
            continue;
        }
        bool found = false;
        if( hidden ) {
            if( inventory_entry *ent = elem->find_by_location( loc, true ) ) {
                item_location const &parent = ent->is_collation_entry() ? ent->collation_meta->tip :
                                              ent->topmost_parent;
                if( !parent ) {
                    continue;
                }
                inventory_entry *pent = elem->find_by_location( parent );
                if( elem != nullptr ) {
                    elem->set_collapsed( *pent, false );
                    prepare_layout();
                    found = elem->highlight( loc, true );
                }
            }
        } else {
            found = elem->highlight( loc, front_only );
        }
        if( found && !res && elem->activatable() ) {
            set_active_column( i );
            res = true;
        }
    }

    return res;
}

item_location inventory_selector::get_collation_next() const
{
    inventory_column &col = get_active_column();
    inventory_entry &ent = col.get_highlighted();
    if( !ent.is_collated() ) {
        return {};
    }
    if( ent.is_collation_header() ) {
        return ent.locations.front();
    }

    item_location const &loc_cur = ent.locations.front();
    inventory_entry const &p_ent = *col.find_by_location( ent.collation_meta->tip );
    auto iter = std::find( p_ent.locations.begin(), p_ent.locations.end(), loc_cur );
    if( iter == --p_ent.locations.end() ) {
        return *--iter;
    }

    return *++iter;
}

bool inventory_selector::highlight_one_of( const std::vector<item_location> &locations,
        bool hidden )
{
    prepare_layout();
    for( const item_location &loc : locations ) {
        if( loc && highlight( loc, hidden ) ) {
            return true;
        }
    }
    return false;
}

inventory_entry *inventory_selector::find_entry_by_invlet( int invlet ) const
{
    for( const inventory_column *elem : columns ) {
        inventory_entry *const res = elem->find_by_invlet( invlet );
        if( res != nullptr ) {
            return res;
        }
    }
    return nullptr;
}

inventory_entry *inventory_selector::find_entry_by_coordinate( const point &coordinate ) const
{
    for( auto pair : rect_entry_map ) {
        if( pair.first.contains( coordinate ) ) {
            return pair.second;
        }
    }
    return nullptr;
}

inventory_entry *inventory_selector::find_entry_by_location( item_location &loc ) const
{
    for( const inventory_column *elem : columns ) {
        if( elem->allows_selecting() ) {
            inventory_entry *const res = elem->find_by_location( loc );
            if( res != nullptr ) {
                return res;
            }
        }
    }
    return nullptr;
}

// FIXME: if columns are merged due to low screen width, they will not be splitted
// once screen width becomes enough for the columns.
void inventory_selector::rearrange_columns( size_t client_width )
{
    const inventory_entry &prev_entry = get_highlighted();
    const item_location prev_selection = prev_entry.is_item() ?
                                         prev_entry.any_item() : item_location::nowhere;
    bool const front_only = prev_entry.is_collation_entry();
    if( ( is_overflown( client_width ) || force_single_column ) && !own_gear_column.empty() ) {
        if( own_inv_column.empty() ) {
            own_inv_column.set_indent_entries_override( own_gear_column.indent_entries() );
        }
        own_gear_column.move_entries_to( own_inv_column );
        own_inv_column.reset_width( {} );
    }
    if( ( is_overflown( client_width ) || force_single_column ) && !map_column.empty() ) {
        if( own_inv_column.empty() ) {
            own_inv_column.set_indent_entries_override( map_column.indent_entries() );
        }
        map_column.move_entries_to( own_inv_column );
        own_inv_column.reset_width( {} );
    }
    if( prev_selection ) {
        highlight( prev_selection, false, front_only );
    }
}

void inventory_selector::prepare_layout( size_t client_width, size_t client_height )
{
    // This block adds categories and should go before any width evaluations
    const bool initial = get_active_column().get_highlighted_index() == static_cast<size_t>( -1 );
    for( inventory_column *&elem : columns ) {
        elem->set_height( client_height );
        elem->prepare_paging( filter );
        elem->reset_width( columns );
    }

    // Handle screen overflow
    rearrange_columns( client_width );
    if( initial ) {
        get_active_column().highlight( 0, scroll_direction::FORWARD );
    }
    // If we have a single column and it occupies more than a half of
    // the available with -> expand it
    auto visible_columns = get_visible_columns();
    if( visible_columns.size() == 1 && are_columns_centered( client_width ) ) {
        visible_columns.front()->set_width( client_width );
    }

    reassign_custom_invlets();

    refresh_active_column();
}

void inventory_selector::reassign_custom_invlets()
{
    if( invlet_type_ == SELECTOR_INVLET_DEFAULT || invlet_type_ == SELECTOR_INVLET_NUMERIC ) {
        bool use_num_invlet = uistate.numpad_navigation ? false : use_invlet;
        int min_invlet = static_cast<uint8_t>( use_num_invlet ? '0' : '\0' );
        for( inventory_column *elem : columns ) {
            elem->prepare_paging();
            min_invlet = elem->reassign_custom_invlets( u, min_invlet, use_num_invlet ? '9' : '\0' );
        }
    } else if( invlet_type_ == SELECTOR_INVLET_ALPHA ) {
        const std::string all_pickup_chars = use_invlet ?
                                             "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ:;" : "";
        std::string pickup_chars = ctxt.get_available_single_char_hotkeys( all_pickup_chars );
        int cur_idx = 0;
        auto elemfilter = []( const inventory_entry & e ) {
            return e.is_item() && e.any_item()->invlet > '\0';
        };
        // First pass -> remove letters taken by user-set invlets
        for( inventory_column *elem : columns ) {
            for( inventory_entry *e : elem->get_entries( elemfilter ) ) {
                const char c = e->any_item()->invlet;
                if( pickup_chars.find_first_of( c ) != std::string::npos ) {
                    pickup_chars.erase( std::remove( pickup_chars.begin(), pickup_chars.end(), c ),
                                        pickup_chars.end() );
                }
            }
        }
        for( inventory_column *elem : columns ) {
            elem->prepare_paging();
            cur_idx = elem->reassign_custom_invlets( cur_idx, pickup_chars );
        }
    }
}

void inventory_selector::prepare_layout()
{
    startup_timer const tp_prep =
        std::chrono::time_point_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() );

    const auto snap = []( size_t cur_dim, size_t max_dim ) {
        return cur_dim + 2 * max_win_snap_distance >= max_dim ? max_dim : cur_dim;
    };

    const int nc_width = 2 * ( 1 + border );
    const int nc_height = get_header_height() + 1 + 2 * border;

    prepare_layout( TERMX - nc_width, TERMY - nc_height );

    int const win_width =
        _fixed_size.x < 0 ? snap( get_layout_width() + nc_width, TERMX ) : _fixed_size.x;
    int const win_height =
        _fixed_size.y < 0
        ? snap( std::max<int>( get_layout_height() + nc_height, FULL_SCREEN_HEIGHT ), TERMY )
        : _fixed_size.y;

    prepare_layout( win_width - nc_width, win_height - nc_height );

    resize_window( win_width, win_height );

    debug_print_timer( tp_prep, "prepare_layout took" );
}

shared_ptr_fast<ui_adaptor> inventory_selector::create_or_get_ui_adaptor()
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [this]( ui_adaptor & ) {
            prepare_layout();
        } );
        current_ui->mark_resize();

        current_ui->on_redraw( [this]( const ui_adaptor & ) {
            refresh_window();
        } );
    }
    return current_ui;
}

size_t inventory_selector::get_layout_width() const
{
    const size_t min_hud_width = std::max( get_header_min_width(), get_footer_min_width() );
    const auto visible_columns = get_visible_columns();
    const size_t gaps = visible_columns.size() > 1 ? normal_column_gap * ( visible_columns.size() - 1 )
                        : 0;

    return std::max( get_columns_width( visible_columns ) + gaps, min_hud_width );
}

size_t inventory_selector::get_layout_height() const
{
    const auto visible_columns = get_visible_columns();
    // Find and return the highest column's height.
    const auto iter = std::max_element( visible_columns.begin(), visible_columns.end(),
    []( const inventory_column * lhs, const inventory_column * rhs ) {
        return lhs->get_height() < rhs->get_height();
    } );

    return iter != visible_columns.end() ? ( *iter )->get_height() : 1;
}

size_t inventory_selector::get_header_height() const
{
    return std::max<size_t>( { 1,
                               display_stats ? get_stats().size() : 0,
                               !hint.empty() ? 2 + static_cast<size_t>( std::count( hint.begin(), hint.end(), '\n' ) ) : 0 }
                           );
}

size_t inventory_selector::get_header_min_width() const
{
    const size_t titles_width = std::max( utf8_width( title, true ),
                                          utf8_width( hint, true ) );
    if( !display_stats ) {
        return titles_width;
    }

    size_t stats_width = 0;
    for( const std::string &elem : get_stats() ) {
        stats_width = std::max( static_cast<size_t>( utf8_width( elem, true ) ), stats_width );
    }

    return titles_width + stats_width + ( stats_width != 0 ? 3 : 0 );
}

size_t inventory_selector::get_footer_min_width() const
{
    size_t result = 0;
    navigation_mode m = mode;

    do {
        result = std::max( static_cast<size_t>( utf8_width( get_footer( m ).first, true ) ) + 2 + 4,
                           result );
        m = get_navigation_data( m ).next_mode;
    } while( m != mode );

    return result;
}

void inventory_selector::draw_header( const catacurses::window &w ) const
{
    trim_and_print( w, point( border + 1, border ), getmaxx( w ) - 2 * ( border + 1 ), c_white, title );
    fold_and_print( w, point( border + 1, border + 1 ), getmaxx( w ) - 2 * ( border + 1 ), c_dark_gray,
                    hint );

    int const bottom = border + get_header_height();
    mvwhline( w, point( border, bottom ), BORDER_COLOR, LINE_OXOX, getmaxx( w ) - 2 * border );

    if( display_stats ) {
        size_t y = border;
        for( const std::string &elem : get_stats() ) {
            right_print( w, y++, border + 1, c_dark_gray, elem );
        }
    }
    if( uistate.numpad_navigation ) {
        right_print( w, bottom, border + 1, c_dark_gray, _( "Numpad ON" ) );
    }
}

