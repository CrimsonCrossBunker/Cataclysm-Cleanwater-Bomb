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

void inventory_multiselector::toggle_entries( int &count, const toggle_mode mode )
{
    std::vector<inventory_entry *> selected;
    switch( mode ) {
        case toggle_mode::SELECTED:
            selected = get_active_column().get_all_selected();
            break;
        case toggle_mode::NON_FAVORITE_NON_WORN: {
            const auto filter_to_nonfavorite_and_nonworn = [this]( const inventory_entry & entry ) {
                return entry.is_selectable() &&
                       !entry.any_item()->is_favorite &&
                       !u.is_worn( *entry.any_item() );
            };

            selected = get_active_column().get_entries( filter_to_nonfavorite_and_nonworn );
        }
    }

    // Deal with entries that can be highlighted but not selected (e.g. items too large to pick up)
    inventory_entry &highlighted_entry = get_active_column().get_highlighted();
    if( mode == toggle_mode::SELECTED
        && !highlighted_entry.is_selectable() && highlighted_entry.is_item() ) {
        cata_assert( highlighted_entry.denial.has_value() );
        const std::string &denial = *highlighted_entry.denial;

        if( !denial.empty() ) {
            const std::string assembled = highlighted_entry.any_item().get_item()->display_name() + ":\n"
                                          + colorize( denial, c_red );
            if( static_cast<size_t>( utf8_width( denial ) ) > highlighted_entry.cached_denial_space ) {
                popup( assembled, PF_GET_KEY );
            }
        }
        count = 0;
        return;
    }

    // Deal with anything else that can't be selected
    if( selected.empty() ) {
        count = 0;
        return;
    }

    // No amount entered, select all
    if( count == 0 ) {
        bool select_nonfav = true;
        bool select_fav = true;
        switch( mode ) {
            case toggle_mode::SELECTED: {
                count = INT_MAX;

                // Any non favorite item to select?
                select_nonfav = std::any_of( selected.begin(), selected.end(),
                []( const inventory_entry * elem ) {
                    return ( !elem->any_item()->is_favorite ) && elem->chosen_count == 0;
                } );

                // Otherwise, any favorite item to select?
                select_fav = !select_nonfav && std::any_of( selected.begin(), selected.end(),
                []( const inventory_entry * elem ) {
                    return elem->any_item()->is_favorite && elem->chosen_count == 0;
                } );
                break;
            }
            case toggle_mode::NON_FAVORITE_NON_WORN: {
                const bool clear = std::none_of( selected.begin(), selected.end(),
                []( const inventory_entry * elem ) {
                    return elem->chosen_count > 0;
                } );

                if( clear ) {
                    count = max_chosen_count;
                }
                break;
            }
        }

        for( inventory_entry *elem : selected ) {
            const bool is_favorite = elem->any_item()->is_favorite;
            if( ( select_nonfav && !is_favorite ) || ( select_fav && is_favorite ) ) {
                set_chosen_count( *elem, count );
            } else if( !select_nonfav && !select_fav ) {
                // Every element is selected, unselect all
                set_chosen_count( *elem, 0 );
            }
        }
        // Select the entered amount
    } else {
        for( inventory_entry *elem : selected ) {
            set_chosen_count( *elem, count );
        }
    }

    if( !allow_select_contained ) {
        deselect_contained_items();
    }

    selection_col->prepare_paging();
    count = 0;
    on_toggle();
}

drop_locations inventory_multiselector::execute( bool allow_empty )
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );
    while( true ) {
        ui_manager::redraw();

        const inventory_input input = get_input();

        if( input.action == "CONFIRM" ) {
            if( to_use.empty() && !allow_empty ) {
                popup_getkey( _( "No items were selected.  Use %s to select them." ),
                              ctxt.get_desc( "TOGGLE_ENTRY" ) );
                continue;
            }
            break;
        }

        if( input.action == "QUIT" ) {
            return drop_locations();
        }

        on_input( input );
    }
    drop_locations dropped_pos_and_qty;
    for( const std::pair<item_location, int> &drop_pair : to_use ) {
        dropped_pos_and_qty.push_back( drop_pair );
    }

    return dropped_pos_and_qty;
}

inventory_compare_selector::inventory_compare_selector( Character &p ) :
    inventory_multiselector( p, default_preset, _( "ITEMS TO COMPARE" ) ) {}

static void toggle_compare_selection( const std::vector<inventory_entry *> &selection,
                                      const std::function<void( inventory_entry * )> &toggle_fn,
                                      const std::function<size_t()> &compared_count_fn,
                                      inventory_entry *&just_selected )
{
    for( inventory_entry * const &elem : selection ) {
        if( elem->chosen_count == 0 || selection.size() == 1 ) {
            toggle_fn( elem );
            just_selected = elem;
            if( compared_count_fn() == 2 ) {
                break;
            }
        }
    }
}

std::pair<const item *, const item *> inventory_compare_selector::execute()
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );
    while( true ) {
        ui_manager::redraw();

        const inventory_input input = get_input();
        inventory_entry *just_selected = nullptr;

        if( input.entry != nullptr ) {
            highlight( input.entry->any_item() );
            if( input.action == "SELECT" || input.action == "ANY_INPUT" ) {
                toggle_entry( input.entry );
                just_selected = input.entry;
            } else if( input.action != "MOUSE_MOVE" ) {
                inventory_selector::on_input( input );
            }
        } else if( input.action == "TOGGLE_ENTRY" ) {
            const auto selection( get_active_column().get_all_selected() );
            toggle_compare_selection( selection, [this]( inventory_entry * e ) {
                toggle_entry( e );
            }, [this]() {
                return compared.size();
            }, just_selected );
        } else if( input.action == "CONFIRM" ) {
            popup_getkey( _( "You need two items for comparison.  Use %s to select them." ),
                          ctxt.get_desc( "TOGGLE_ENTRY" ) );
        } else if( input.action == "QUIT" ) {
            return std::make_pair( nullptr, nullptr );
        } else if( input.action != "TOGGLE_FAVORITE" ) {
            inventory_selector::on_input( input );
        }

        if( compared.size() == 2 ) {
            const auto res = std::make_pair( compared[0], compared[1] );
            if( just_selected ) {
                toggle_entry( just_selected );
            }
            return res;
        }
    }
}

void inventory_compare_selector::toggle_entry( inventory_entry *entry )
{
    const item *it = &*entry->any_item();
    const auto iter = std::find( compared.begin(), compared.end(), it );

    entry->chosen_count = iter == compared.end() ? 1 : 0;

    if( entry->chosen_count != 0 ) {
        compared.push_back( it );
    } else {
        compared.erase( iter );
    }

    on_change( *entry );
}

inventory_selector::header_stats inventory_multiselector::get_raw_stats() const
{
    if( get_stats ) {
        return get_stats( to_use );
    }
    return {};
}

inventory_drop_selector::inventory_drop_selector( Character &p,
        const inventory_selector_preset &preset,
        const std::string &selection_column_title,
        const bool warn_liquid ) :
    inventory_multiselector( p, preset, selection_column_title ),
    warn_liquid( warn_liquid )
{
#if defined(__ANDROID__)
    // allow user to type a drop number without dismissing virtual keyboard after each keypress
    ctxt.allow_text_entry = true;
#endif
}

inventory_insert_selector::inventory_insert_selector( Character &p,
        const inventory_holster_preset &preset,
        const std::string &selection_column_title,
        const bool warn_liquid ) :
    inventory_drop_selector( p, preset, selection_column_title, warn_liquid )
{
#if defined(__ANDROID__)
    // allow user to type a drop number without dismissing virtual keyboard after each keypress
    ctxt.allow_text_entry = true;
#endif
}

static bool entry_contains_any_item( const inventory_entry &entry,
                                     const std::vector<const item *> &contained )
{
    for( const item *item_contained : contained ) {
        for( const item_location &selected_loc : entry.locations ) {
            if( selected_loc.get_item() == item_contained ) {
                return true;
            }
        }
    }
    return false;
}

static bool is_uncrushable_frozen_selection( const inventory_entry &entry )
{
    if( !entry.is_item() || entry.chosen_count <= 0 ||
        !ccb::domains::items::is_frozen_liquid( *( entry.locations.front() ) ) ||
        entry.locations.front()->has_flag( flag_shredded() ) ) {
        return false;
    }
    const item_location &loc = entry.locations.front();
    return ( loc.where() == item_location::type::map &&
             !ccb::domains::character::can_crush_frozen_liquid( get_player_character(), loc ).success() ) ||
           ( loc.where() == item_location::type::character && !loc.has_parent() &&
             loc != get_player_character().used_weapon() ) ||
           ( loc.has_parent() && loc.where() == item_location::type::container &&
             !ccb::domains::character::can_crush_frozen_liquid( get_player_character(), loc ).success() );
}

void inventory_multiselector::deselect_contained_items()
{
    std::vector<item_location> inventory_items;
    for( std::pair<item_location, int> &drop : to_use ) {
        inventory_items.push_back( drop.first );
    }
    for( item_location loc_container : inventory_items ) {
        if( loc_container->empty() ) {
            continue;
        }
        const std::vector<const item *> contained = ccb::domains::items::all_items_ptr( *( loc_container ) );
        for( inventory_column *col : get_all_columns() ) {
            for( inventory_entry *selected : col->get_entries( []( const inventory_entry & entry ) {
            return entry.chosen_count > 0;
            } ) ) {
                if( selected->is_item() && entry_contains_any_item( *selected, contained ) ) {
                    set_chosen_count( *selected, 0 );
                }
            }
        }
    }
    for( inventory_column *col : get_all_columns() ) {
        for( inventory_entry *selected : col->get_entries( is_uncrushable_frozen_selection ) ) {
            set_chosen_count( *selected, 0 );
        }
    }
}

void inventory_multiselector::toggle_categorize_contained()
{
    selection_col->clear();
    inventory_selector::toggle_categorize_contained();

    for( inventory_column *col : get_all_columns() ) {
        for( inventory_entry *entry : col->get_entries( return_item, true ) ) {
            if( entry->chosen_count > 0 ) {
                toggle_entry( *entry, entry->chosen_count );
            }
        }
    }
}

void inventory_multiselector::on_input( const inventory_input &input )
{
    if( input.entry != nullptr ) { // Single Item from mouse
        highlight( input.entry->any_item() );
        if( input.action == "SELECT" || input.action == "ANY_INPUT" ) {
            toggle_entries( count );
        }
    }
    if( input.action == "TOGGLE_NON_FAVORITE" ) {
        toggle_entries( count, toggle_mode::NON_FAVORITE_NON_WORN );
    } else if( input.action == "MARK_WITH_COUNT" ) { // Set count and mark selected with specific key
        int query_result = query_count();
        if( query_result >= 0 ) {
            toggle_entries( query_result, toggle_mode::SELECTED );
        }
    } else if( !uistate.numpad_navigation && input.ch >= '0' && input.ch <= '9' ) {
        int query_result = query_count( input.ch, true );
        if( query_result >= 0 ) {
            toggle_entries( query_result, toggle_mode::SELECTED );
        }
    } else if( input.action == "TOGGLE_ENTRY" ) { // Mark selected
        toggle_entries( count, toggle_mode::SELECTED );
    } else if( input.action == "INCREASE_COUNT" || input.action == "DECREASE_COUNT" ) {
        inventory_entry &entry = get_active_column().get_highlighted();
        if( entry.is_selectable() ) {
            size_t const count = entry.chosen_count;
            size_t const max = entry.get_available_count();
            size_t const newcount = input.action == "INCREASE_COUNT"
                                    ? count < max ? count + 1 : max
                                    : count > 1 ? count - 1 : 0;
            toggle_entry( entry, newcount );
        }
    } else if( input.action == "VIEW_CATEGORY_MODE" ) {
        toggle_categorize_contained();
    } else {
        inventory_selector::on_input( input );
    }
}

static const haul_selector_preset haul_preset {};

inventory_haul_selector::inventory_haul_selector( Character &p ) :
    inventory_multiselector( p, haul_preset, _( "ITEMS TO HAUL" ) ) {}

void inventory_haul_selector::apply_selection( std::vector<item_location> &items )
{
    // Finding an entry is cheap, changing it is expensive, so find everything first then modify once
    std::unordered_map<inventory_entry *, int> counts;
    for( item_location &item : items ) {
        inventory_entry *entry = find_entry_by_location( item );
        if( counts.count( entry ) ) {
            counts.at( entry ) += 1;
        } else {
            counts.emplace( entry, 1 );
        }
    }
    for( std::pair<inventory_entry *, int> count : counts ) {
        // count_by_charges items will be moved all at once anyway, this is just to make it look a bit better
        if( count.first->locations.size() == 1 && count.first->locations[0]->count_by_charges() ) {
            set_chosen_count( *count.first, inventory_multiselector::max_chosen_count );
        } else {
            set_chosen_count( *count.first, count.second );
        }
    }
}

bool haul_selector_preset::is_shown( const item_location &item ) const
{
    if( item.where() == item_location::type::container ) {
        return false;
    }

    return true;
}

std::string haul_selector_preset::get_denial( const item_location &item ) const
{
    if( item.where() == item_location::type::container ) {
        return _( "Cannot haul contents of containers" );
    }
    return "";
}

drop_locations inventory_drop_selector::execute()
{
    shared_ptr_fast<ui_adaptor> ui = create_or_get_ui_adaptor();
    debug_print_timer( tp_start() );
    while( true ) {
        ui_manager::redraw();

        const inventory_input input = get_input();
        if( input.action == "CONFIRM" ) {
            for( drop_location &stuff : to_use ) {
                if( !avatar_action::check_stealing( get_player_character(), *stuff.first ) ) {
                    return drop_locations();
                }
            }

            if( to_use.empty() ) {
                popup_getkey( _( "No items were selected.  Use %s to select them." ),
                              ctxt.get_desc( "TOGGLE_ENTRY" ) );
                continue;
            }
            break;
        }

        if( input.action == "QUIT" ) {
            return drop_locations();
        }

        on_input( input );
    }

    drop_locations dropped_pos_and_qty;

    enum class drop_liquid {
        ask, no, yes
    } should_drop_liquid = drop_liquid::ask;

    for( const std::pair<item_location, int> &drop_pair : to_use ) {
        bool should_drop = true;
        if( drop_pair.first->made_of_from_type( phase_id::LIQUID ) &&
            !ccb::domains::items::is_frozen_liquid( *(drop_pair.first) ) ) {
            if( should_drop_liquid == drop_liquid::ask ) {
                if( !warn_liquid || query_yn(
                        _( "You are dropping liquid from its container.  You might not be able to pick it back up.  Really do so?" ) ) ) {
                    should_drop_liquid = drop_liquid::yes;
                } else {
                    should_drop_liquid = drop_liquid::no;
                }
            }
            if( should_drop_liquid == drop_liquid::no ) {
                should_drop = false;
            }
        }
        if( should_drop ) {
            dropped_pos_and_qty.push_back( drop_pair );
        }
    }

    return dropped_pos_and_qty;
}

inventory_selector::header_stats inventory_drop_selector::get_raw_stats() const
{
    units::mass weight;
    units::volume volume;

    // sum selected items; this assumes that you can't have an item selected at the same time as its ancestor
    for( const drop_location &loc : to_use ) {
        if( loc.first->count_by_charges() ) {
            item copy( *loc.first.get_item() );
            copy.charges = loc.second;
            weight += copy.weight();
            volume += copy.volume();
        } else {
            weight += loc.first->weight() * loc.second;
            volume += loc.first->volume() * loc.second;
        }
    }

    // NOLINTNEXTLINE(bugprone-parent-virtual-call): yes, we do actually want the grandparent class' version of the func
    header_stats stats = inventory_selector::get_raw_stats();
    stats.push_back( build_selection_stats_line( volume, weight ) );
    return stats;
}

inventory_selector::header_stats inventory_insert_selector::get_raw_stats() const
{
    units::mass weight;
    units::volume volume;
    const item_location &loc = static_cast<const inventory_holster_preset &>( preset ).get_holster();
    // sum selected items; this assumes that you can't have an item selected at the same time as its ancestor
    for( const drop_location &loc : to_use ) {
        if( loc.first->count_by_charges() ) {
            item copy( *loc.first.get_item() );
            copy.charges = loc.second;
            weight += copy.weight();
            volume += copy.volume();
        } else {
            weight += loc.first->weight() * loc.second;
            volume += loc.first->volume() * loc.second;
        }
    }

    pocket_constraint container_constraints = loc.get_pocket_constraints_recursive();
    std::vector<pocket_with_constraint> pockets;
    units::volume rigid_capacity = 0_ml;
    units::volume flex_capacity = 0_ml;
    units::volume flex_contents = 0_ml;
    for( const item_pocket *p : ccb::domains::items::get_container_pockets( *(loc) ) ) {
        pocket_constraint pc( p );
        pc.constrain_by( container_constraints );
        pockets.emplace_back( p, pc );
        if( p->rigid() ) {
            rigid_capacity += p->volume_capacity();
        } else {
            flex_capacity += p->volume_capacity();
            flex_contents += p->contents_volume();
        }
    }

    std::string weight_label_override = _( "Contents Weight:" );
    header_stats stats = get_pocket_summary_header_stats(
                             ccb::domains::items::get_total_contained_weight( *(loc) ),
                             std::min( ccb::domains::items::get_total_weight_capacity( *(loc) ), container_constraints.weight_capacity ),
                             ccb::domains::items::get_contents_volume( *(loc) ),
                             rigid_capacity + std::min( container_constraints.remaining_volume + flex_contents, flex_capacity ),
                             pockets,
                             true,
                             &weight_label_override,
                             nullptr
                         );

    stats.push_back( build_selection_stats_line( volume, weight ) );
    return stats;

}

pickup_selector::pickup_selector( Character &p, const inventory_selector_preset &preset,
                                  const std::string &selection_column_title, const std::set<tripoint_bub_ms> &where ) :
    inventory_multiselector( p, preset, selection_column_title ), where( where )
{
    ctxt.register_action( "WEAR" );
    ctxt.register_action( "WIELD" );
#if defined(__ANDROID__)
    // allow user to type a drop number without dismissing virtual keyboard after each keypress
    ctxt.allow_text_entry = true;
#endif

    set_hint( string_format(
                  _( "<color_yellow>%s</color> Wield  <color_yellow>%s</color> Wear  <color_yellow>%s</color> Expand  <color_yellow>%s</color> All  <color_yellow>%s</color> Examine\n"
                     "Quantity: <color_yellow>%s</color> to mark selected  <color_yellow>%s</color>/<color_yellow>%s</color> to offset  type number then <color_yellow>%s</color> to set" ),
                  ctxt.get_desc( "WIELD" ),
                  ctxt.get_desc( "WEAR" ),
                  ctxt.get_desc( "SHOW_HIDE_CONTENTS" ),
                  ctxt.get_desc( "SHOW_HIDE_CONTENTS_ALL" ),
                  ctxt.get_desc( "EXAMINE" ),
                  ctxt.get_desc( "MARK_WITH_COUNT" ),
                  ctxt.get_desc( "INCREASE_COUNT" ),
                  ctxt.get_desc( "DECREASE_COUNT" ),
                  ctxt.get_desc( "TOGGLE_ENTRY" ) ) );
}

