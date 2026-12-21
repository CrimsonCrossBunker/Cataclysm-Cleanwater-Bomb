#include "legacy_frontends/menus/pet_transfer_ui.h"

#include <algorithm>
#include <cstddef>
#include <list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/player_activity.h"
#include "avatar.h"
#include "domains/creatures/monster.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/enums.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "item.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/pet_inventory_ui.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/creatures/monster_pet_ops.h"

namespace pet_inventory_ui
{
namespace ui_detail
{
namespace
{
void append_character_item_location( Character &who, item_location location,
                                     std::vector<item_location> &result,
                                     std::set<const item *> &seen )
{
    if( !location ) {
        return;
    }
    for( item *contained : location->all_items_top( pocket_type::CONTAINER ) ) {
        append_character_item_location( who, item_location( location, contained ), result, seen );
    }
    item *candidate = location.get_item();
    if( candidate == nullptr || candidate->typeId().is_empty() ||
        candidate->typeId().is_null() || !seen.insert( candidate ).second ||
        candidate->has_flag( flag_INTEGRATED ) || candidate->made_of( phase_id::LIQUID ) ||
        !who.can_drop( *candidate ).success() ) {
        return;
    }
    result.push_back( location );
}
} // namespace

void menu_layout::resize( ui_adaptor &adaptor )
{
    const int width = TERMX;
    const int height = TERMY;
    const int content_width = std::max( 2, width - 2 );
    const int left_width = content_width / 2;
    const int right_width = content_width - left_width;
    body_height = std::max( 4, height - 11 );

    root = catacurses::newwin( height, width, point::zero );
    left = catacurses::newwin( body_height, left_width, point( 1, 2 ) );
    right = catacurses::newwin( body_height, right_width, point( 1 + left_width, 2 ) );
    details = catacurses::newwin( 4, content_width, point( 1, 2 + body_height ) );
    controls = catacurses::newwin( 4, content_width, point( 1, height - 5 ) );
    adaptor.position_from_window( root );
}

int pane_visible_lines( const catacurses::window &window )
{
    return std::max( 1, getmaxy( window ) - 3 );
}

void draw_table_pane( const catacurses::window &window, const std::string &title,
                      const std::string &name_heading, const std::string &status_heading,
                      const std::vector<pane_row> &rows, pane_cursor &cursor, bool active,
                      const std::string &empty_message )
{
    werase( window );
    draw_border( window, active ? c_light_green : c_dark_gray );
    center_print( window, 0, active ? c_yellow : c_light_gray, title );

    const int width = getmaxx( window );
    const int status_width = std::clamp( width / 3, 10, std::max( 10, width - 8 ) );
    const int name_width = std::max( 1, width - status_width - 5 );
    trim_and_print( window, point( 3, 1 ), name_width, c_dark_gray, name_heading );
    right_print( window, 1, 2, c_dark_gray, status_heading );

    const int visible_lines = pane_visible_lines( window );
    cursor.normalize( static_cast<int>( rows.size() ), visible_lines );
    if( rows.empty() ) {
        trim_and_print( window, point( 2, 2 ), width - 4, c_dark_gray, empty_message );
    } else {
        const int last = std::min( static_cast<int>( rows.size() ), cursor.offset + visible_lines );
        for( int index = cursor.offset; index < last; ++index ) {
            const bool selected = index == cursor.selected;
            const int line = index - cursor.offset + 2;
            const nc_color row_color = selected ?
                                       ( active ? c_yellow : c_light_gray ) : rows[index].color;
            if( selected ) {
                mvwprintz( window, point( 1, line ), row_color, ">" );
            }
            trim_and_print( window, point( 3, line ), name_width, row_color, rows[index].name );
            right_print( window, line, 2, row_color, rows[index].status );
        }
    }
    wnoutrefresh( window );
}

void draw_detail_box( const catacurses::window &window, const std::string &left_title,
                      const std::string &left_text, const std::string &right_title,
                      const std::string &right_text )
{
    werase( window );
    draw_border( window, c_dark_gray );
    const int width = getmaxx( window );
    const int split = width / 2;
    trim_and_print( window, point( 2, 1 ), split - 4, c_light_blue, left_title );
    trim_and_print( window, point( 2, 2 ), split - 4, c_light_gray, left_text );
    trim_and_print( window, point( split + 1, 1 ), width - split - 3, c_light_blue, right_title );
    trim_and_print( window, point( split + 1, 2 ), width - split - 3, c_light_gray, right_text );
    wnoutrefresh( window );
}

input_context pet_inventory_context( const std::string &id )
{
    input_context context( id );
    context.register_action( "UP" );
    context.register_action( "DOWN" );
    context.register_action( "LEFT" );
    context.register_action( "RIGHT" );
    context.register_action( "PREV_TAB" );
    context.register_action( "NEXT_TAB" );
    context.register_action( "CONFIRM" );
    context.register_action( "EXAMINE" );
    context.register_action( "MOVE_ALL_ITEMS" );
    context.register_action( "PAGE_UP" );
    context.register_action( "PAGE_DOWN" );
    context.register_action( "QUIT" );
    return context;
}

std::vector<item_location> character_transfer_items( Character &who )
{
    std::vector<item_location> result;
    std::set<const item *> seen;
    for( item_location location : who.all_items_loc() ) {
        if( !location ) {
            continue;
        }
        item *candidate = location.get_item();
        if( candidate != nullptr && !candidate->typeId().is_empty() &&
            !candidate->typeId().is_null() && seen.insert( candidate ).second &&
            !candidate->has_flag( flag_INTEGRATED ) &&
            !candidate->made_of( phase_id::LIQUID ) &&
            who.can_drop( *candidate ).success() ) {
            result.push_back( location );
        }
    }
    for( std::list<item> *stack : who.inventory_state().inv->slice() ) {
        if( stack == nullptr ) {
            continue;
        }
        for( item &entry : *stack ) {
            append_character_item_location( who, item_location( who, &entry ), result, seen );
        }
    }
    return result;
}

std::string pet_pocket_name( const item_pocket &pocket, const std::size_t index )
{
    std::string name = pocket.get_name().translated();
    if( name.empty() ) {
        name = string_format( _( "Pocket %d" ), index + 1 );
    }
    return name;
}

units::volume pet_cargo_volume( const std::vector<pet_cargo_entry> &cargo )
{
    units::volume result = 0_ml;
    for( const pet_cargo_entry &entry : cargo ) {
        if( entry.value != nullptr ) {
            result += entry.value->volume();
        }
    }
    return result;
}

bool can_pet_carry( const monster &pet, const item &candidate, std::string &reason,
                    const item *source )
{
    const item *storage = ccb::domains::creatures::get_pet_storage( pet );
    if( storage == nullptr ) {
        reason = _( "Equip a storage item first." );
        return false;
    }
    if( ( pet.mounted_player == nullptr ||
          !pet.mounted_player->has_item( source != nullptr ? *source : candidate ) ) &&
        candidate.weight() > pet.weight_capacity() - ccb::domains::creatures::get_load_weight( pet ) ) {
        reason = _( "The animal cannot carry that much additional weight." );
        return false;
    }
    if( ccb::domains::creatures::find_pet_storage( pet,  candidate ) == nullptr ) {
        reason = _( "No equipped storage pocket can hold this item." );
        return false;
    }
    return true;
}
} // namespace ui_detail

namespace
{
using ui_detail::can_pet_carry;
using ui_detail::draw_detail_box;
using ui_detail::draw_table_pane;
using ui_detail::menu_layout;
using ui_detail::pane_cursor;
using ui_detail::pane_row;
using ui_detail::pane_side;
using ui_detail::pane_visible_lines;
using ui_detail::pet_cargo_volume;
using ui_detail::pet_inventory_context;
using ui_detail::pet_pocket_name;

void select_transfer_item( std::map<const item *, int> &selected, const item &entry, int quantity )
{
    if( quantity <= 0 ) {
        selected.erase( &entry );
        return;
    }
    for( auto pending = selected.begin(); pending != selected.end(); ) {
        if( pending->first != &entry &&
            ( pending->first->has_item( entry ) || entry.has_item( *pending->first ) ) ) {
            pending = selected.erase( pending );
        } else {
            ++pending;
        }
    }
    selected[&entry] = quantity;
}

void draw_transfer_panes( const menu_layout &layout, const monster &pet,
                          const std::vector<item_location> &player_items,
                          const std::vector<pet_cargo_entry> &pet_items,
                          const std::map<const item *, int> &selected,
                          pane_cursor &player_cursor, pane_cursor &pet_cursor, pane_side active )
{
    std::vector<pane_row> player_rows;
    player_rows.reserve( player_items.size() );
    for( const item_location &entry : player_items ) {
        const auto pending = selected.find( entry.get_item() );
        const std::string marked = pending == selected.end() ? " " : std::to_string( pending->second );
        player_rows.push_back( {
            string_format( "[%s] %s%s", marked, entry->is_favorite ? "* " : "", entry->display_name() ),
            string_format( _( "%1$d g  %2$s %3$s" ), units::to_gram( entry->weight() ),
                           format_volume( entry->volume() ), volume_units_abbr() ),
            pending == selected.end() ? c_white : c_light_green
        } );
    }

    std::vector<pane_row> pet_rows;
    pet_rows.reserve( pet_items.size() );
    for( const pet_cargo_entry &cargo : pet_items ) {
        if( cargo.value == nullptr ) {
            continue;
        }
        const item &entry = *cargo.value;
        const auto pending = selected.find( &entry );
        const std::string marked = pending == selected.end() ? " " : std::to_string( pending->second );
        const std::string location = cargo.legacy_inventory ? _( "Legacy cargo" ) :
                                     pet_pocket_name( *cargo.pocket, cargo.pocket_index );
        pet_rows.push_back( {
            string_format( "[%s] %s: %s", marked, location, entry.display_name() ),
            string_format( _( "%1$s / %2$d g" ), format_volume( entry.volume() ),
                           units::to_gram( entry.weight() ) ),
            pending == selected.end() ? c_white : c_light_green
        } );
    }

    draw_table_pane( layout.left, _( "Your inventory" ), _( "Item" ), _( "Weight / volume" ),
                     player_rows, player_cursor, active == pane_side::left, _( "Your inventory is empty." ) );
    draw_table_pane( layout.right, string_format( _( "%s storage pockets" ), pet.get_name() ),
                     _( "Pocket / item" ), _( "Volume / weight" ), pet_rows, pet_cursor,
                     active == pane_side::right, _( "The animal is carrying no cargo." ) );

    std::string left_title = _( "Selected inventory item" );
    std::string left_text = _( "No inventory item selected." );
    if( !player_items.empty() ) {
        const item_location &entry = player_items[player_cursor.selected];
        left_title = entry->display_name();
        std::string reason;
        left_text = can_pet_carry( pet, *entry, reason ) ? _( "Can be moved to the animal." ) : reason;
    }

    std::string right_title = _( "Selected animal cargo" );
    std::string right_text = _( "No cargo selected." );
    if( !pet_items.empty() ) {
        const pet_cargo_entry &cargo = pet_items[pet_cursor.selected];
        if( cargo.value != nullptr ) {
            right_title = cargo.value->display_name();
            right_text = cargo.legacy_inventory
                         ? _( "Legacy cargo awaiting migration to a real pocket." )
                         : string_format( _( "%1$s: %2$s / %3$s %4$s" ),
                                          pet_pocket_name( *cargo.pocket, cargo.pocket_index ),
                                          format_volume( cargo.pocket->contents_volume() ),
                                          format_volume( cargo.pocket->volume_capacity() ),
                                          volume_units_abbr() );
        }
    }
    draw_detail_box( layout.details, left_title, left_text, right_title, right_text );
}

void draw_transfer_controls( const menu_layout &layout, const input_context &context,
                             const avatar &player, const monster &pet,
                             const std::vector<item_location> &all_player_items,
                             const std::vector<pet_cargo_entry> &all_pet_items,
                             const std::map<const item *, int> &selected,
                             const std::string &filter )
{
    units::volume total_capacity = 0_ml;
    for( const item *storage : ccb::domains::creatures::get_pet_storages( pet ) ) {
        total_capacity += ccb::domains::items::get_volume_capacity( *storage );
    }
    units::mass weight_delta = 0_gram;
    units::volume volume_delta = 0_ml;
    for( const item_location &entry : all_player_items ) {
        const auto pending = selected.find( entry.get_item() );
        if( pending != selected.end() ) {
            item payload( *entry );
            if( payload.count_by_charges() ) {
                payload.charges = pending->second;
            }
            weight_delta += payload.weight();
            volume_delta += payload.volume();
        }
    }
    for( const pet_cargo_entry &entry : all_pet_items ) {
        const auto pending = selected.find( entry.value );
        if( pending != selected.end() ) {
            item payload( *entry.value );
            if( payload.count_by_charges() ) {
                payload.charges = pending->second;
            }
            weight_delta -= payload.weight();
            volume_delta -= payload.volume();
        }
    }
    const units::mass projected = ccb::domains::creatures::get_load_weight( pet ) +
                                  ( pet.mounted_player == &player ? 0_gram : weight_delta );
    werase( layout.controls );
    trim_and_print( layout.controls, point::zero, getmaxx( layout.controls ),
                    projected > pet.weight_capacity() ? c_light_red : c_light_gray,
                    string_format( _( "After transfer: load %.1f / %.1f %s; free %.1f %s" ),
                                   convert_weight( projected ), convert_weight( pet.weight_capacity() ),
                                   weight_units(), convert_weight( pet.weight_capacity() - projected ),
                                   weight_units() ) );
    trim_and_print( layout.controls, point::south, getmaxx( layout.controls ), c_light_gray,
                    string_format( _( "Cargo: %s / %s %s; selected: %d; filter: %s" ),
                                   format_volume( pet_cargo_volume( all_pet_items ) + volume_delta ),
                                   format_volume( total_capacity ), volume_units_abbr(),
                                   static_cast<int>( selected.size() ), filter ) );
    center_print( layout.controls, 2, c_light_gray,
                  string_format( _( "[%s] select  [%s] quantity  [%s] confirm  [%s] filter" ),
                                 context.get_desc( "SELECT_ITEM" ), context.get_desc( "SELECT_QUANTITY" ),
                                 context.get_desc( "CONFIRM" ), context.get_desc( "FILTER" ) ) );
    center_print( layout.controls, 3, c_light_gray,
                  string_format( _( "[%s] switch  [%s] select all  [%s] details  [%s] cancel" ),
                                 context.get_desc( "NEXT_TAB" ), context.get_desc( "MOVE_ALL_ITEMS" ),
                                 context.get_desc( "EXAMINE" ), context.get_desc( "QUIT" ) ) );
    wnoutrefresh( layout.controls );
}

std::vector<transfer_request> build_transfer_requests(
    const std::vector<item_location> &all_player_items,
    const std::vector<pet_cargo_entry> &all_pet_items,
    const std::map<const item *, int> &selected )
{
    std::vector<transfer_request> requests;
    for( const pet_cargo_entry &entry : all_pet_items ) {
        const auto pending = selected.find( entry.value );
        if( pending != selected.end() ) {
            requests.push_back( { false, item_location(), entry.value->uid().get_value(), pending->second } );
        }
    }
    for( const item_location &entry : all_player_items ) {
        const auto pending = selected.find( entry.get_item() );
        if( pending != selected.end() ) {
            requests.push_back( { true, entry, 0, pending->second } );
        }
    }
    return requests;
}

void handle_transfer_select_item( const std::string &action, const item &entry,
                                  std::map<const item *, int> &selected )
{
    const auto pending = selected.find( &entry );
    int quantity = pending == selected.end() ? entry.count() : 0;
    if( action == "SELECT_QUANTITY" && entry.count_by_charges() ) {
        quantity = pending == selected.end() ? entry.count() : pending->second;
        if( !query_int( quantity, false, _( "Select quantity (0-%d):" ), entry.count() ) ||
            quantity < 0 || quantity > entry.count() ) {
            return;
        }
    }
    select_transfer_item( selected, entry, quantity );
}

void handle_transfer_select_all( pane_side active, const std::vector<item_location> &player_items,
                                 const std::vector<pet_cargo_entry> &pet_items,
                                 std::map<const item *, int> &selected )
{
    if( active == pane_side::left ) {
        for( const item_location &entry : player_items ) {
            const bool contained = std::any_of( player_items.begin(), player_items.end(),
            [&entry]( const item_location & other ) {
                return other != entry && other->has_item( *entry );
            } );
            if( !contained ) {
                select_transfer_item( selected, *entry, entry->count() );
            }
        }
        return;
    }
    for( const pet_cargo_entry &entry : pet_items ) {
        select_transfer_item( selected, *entry.value, entry.value->count() );
    }
}
} // namespace

void show_transfer( monster &pet )
{
    avatar &player = get_avatar();
    if( ccb::domains::creatures::get_pet_storage( pet ) == nullptr ) {
        popup( _( "Equip the animal with a storage item before transferring cargo." ) );
        return;
    }
    pane_side active = pane_side::left;
    pane_cursor player_cursor;
    pane_cursor pet_cursor;
    std::vector<item_location> player_items;
    std::vector<pet_cargo_entry> pet_items;
    migrate_legacy_pet_cargo( pet );
    const std::vector<item_location> all_player_items = ui_detail::character_transfer_items( player );
    const std::vector<pet_cargo_entry> all_pet_items = transferable_pet_items( pet );
    std::map<const item *, int> selected;
    std::string filter;

    const auto rebuild = [&]() {
        player_items.clear();
        pet_items.clear();
        for( const item_location &entry : all_player_items ) {
            if( lcmatch( entry->display_name(), filter ) ) {
                player_items.push_back( entry );
            }
        }
        for( const pet_cargo_entry &entry : all_pet_items ) {
            if( lcmatch( entry.value->display_name(), filter ) ) {
                pet_items.push_back( entry );
            }
        }
        player_cursor.normalize( static_cast<int>( player_items.size() ), 1 );
        pet_cursor.normalize( static_cast<int>( pet_items.size() ), 1 );
    };
    rebuild();

    menu_layout layout;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        layout.resize( adaptor );
    } );
    ui.mark_resize();

    input_context context = pet_inventory_context( "PET_ITEM_TRANSFER" );
    context.register_action( "SELECT_ITEM" );
    context.register_action( "SELECT_QUANTITY" );
    context.register_action( "FILTER" );
    ui.on_redraw( [&]( ui_adaptor & ) {
        werase( layout.root );
        draw_border( layout.root );
        center_print( layout.root, 0, c_white,
                      string_format( _( "Transfer items with %s" ), pet.get_name() ) );
        wnoutrefresh( layout.root );
        draw_transfer_panes( layout, pet, player_items, pet_items, selected,
                             player_cursor, pet_cursor, active );
        draw_transfer_controls( layout, context, player, pet, all_player_items,
                                all_pet_items, selected, filter );
    } );

    while( true ) {
        ui_manager::redraw();
        const std::string action = context.handle_input();
        pane_cursor &cursor = active == pane_side::left ? player_cursor : pet_cursor;
        const int count = active == pane_side::left ? static_cast<int>( player_items.size() ) :
                          static_cast<int>( pet_items.size() );
        const int visible = active == pane_side::left ? pane_visible_lines( layout.left ) :
                            pane_visible_lines( layout.right );

        if( action == "QUIT" ) {
            return;
        } else if( action == "UP" ) {
            cursor.move( -1, count );
        } else if( action == "DOWN" ) {
            cursor.move( 1, count );
        } else if( action == "PAGE_UP" ) {
            cursor.page( -1, count, visible );
        } else if( action == "PAGE_DOWN" ) {
            cursor.page( 1, count, visible );
        } else if( action == "LEFT" || action == "PREV_TAB" ||
                   action == "RIGHT" || action == "NEXT_TAB" ) {
            active = active == pane_side::left ? pane_side::right : pane_side::left;
        } else if( action == "FILTER" ) {
            filter = string_input_popup().title( _( "Filter items" ) ).text( filter ).query_string();
            rebuild();
        } else if( action == "EXAMINE" && count > 0 ) {
            const item &entry = active == pane_side::left ?
                                *player_items[player_cursor.selected] : *pet_items[pet_cursor.selected].value;
            full_screen_popup( "%s", ccb::domains::items::info( entry, true, player.world() ) );
        } else if( ( action == "SELECT_ITEM" || action == "SELECT_QUANTITY" ) && count > 0 ) {
            const item &entry = active == pane_side::left ?
                                *player_items[player_cursor.selected] : *pet_items[pet_cursor.selected].value;
            handle_transfer_select_item( action, entry, selected );
        } else if( action == "MOVE_ALL_ITEMS" ) {
            handle_transfer_select_all( active, player_items, pet_items, selected );
        } else if( action == "CONFIRM" ) {
            std::vector<transfer_request> requests = build_transfer_requests(
                        all_player_items, all_pet_items, selected );
            if( !requests.empty() ) {
                pet.ensure_uid();
                player.assign_activity( transfer_activity_actor( pet.uid().get_value(), player.getID(),
                                        std::move( requests ) ) );
                return;
            }
        }
        ui.invalidate_ui();
    }
}
} // namespace pet_inventory_ui
