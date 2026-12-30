#include "legacy_frontends/menus/surroundings_menu.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include "domains/game/view_action.h"
#include <algorithm>
#include <cfloat>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#include "domains/game/action.h"
#if defined(TILES)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif
#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/explored_item_memory.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_search.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_entity_stack.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/sling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"


static std::string list_items_filter_history_help()
{
    return colorize( _( "UP: history, CTRL-U: clear line, ESC: abort, ENTER: save" ), c_green );
}

tab_data::tab_data( const std::string &title ) : title( title )
{
    ctxt = input_context( "LIST_SURROUNDINGS" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "UP", to_translation( "Move cursor up" ) );
    ctxt.register_action( "DOWN", to_translation( "Move cursor down" ) );
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "look" );
    ctxt.register_action( "zoom_in" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "SCROLL_ITEM_INFO_UP" );
    ctxt.register_action( "SCROLL_ITEM_INFO_DOWN" );
    ctxt.register_action( "RESET_FILTER" );
    ctxt.register_action( "SORT" );
    ctxt.register_action( "TRAVEL_TO" );

    // arbitrary timeout to fix imgui input weirdness
    ctxt.set_timeout( 10 );
}

void tab_data::filter_popup()
{
    string_input_popup_imgui popup( 70, filter, filter_title );
    popup.set_description( filter_description, c_white, true );
    popup.set_label( filter_label );
    popup.set_identifier( filter_identifier );

    filter = popup.query();
    set_filter_active( !filter.empty() );
}

bool tab_data::has_filter() const
{
    return !filter.empty();
}

item_tab_data::item_tab_data( const std::string &title ) : tab_data( title )
{
    ctxt.register_action( "EXAMINE" );
    ctxt.register_action( "COMPARE" );
    ctxt.register_action( "PRIORITY_INCREASE" );
    ctxt.register_action( "PRIORITY_DECREASE" );
    ctxt.register_action( "LEFT", to_translation( "Previous item" ) );
    ctxt.register_action( "RIGHT", to_translation( "Next item" ) );
    ctxt.register_action( "FILTER" );

    filter_title = _( "Filter items" );
    filter_description = item_filter_rule_string( item_filter_type::FILTER ) + "\n\n" +
                         list_items_filter_history_help();
    filter_identifier = "item_filter";

    hotkey_groups = {
        { "EXAMINE", "COMPARE", "TRAVEL_TO" },
        { "FILTER", "RESET_FILTER", "PRIORITY_INCREASE", "PRIORITY_DECREASE" }
    };
}

void item_tab_data::init( const Character &you, map &m )
{
    viewer = &you;
    find_nearby_items( you, m );
    if( uistate.list_item_filter_active ) {
        filter = uistate.list_item_filter;
    }
    if( uistate.list_item_priority_active ) {
        filter_priority_plus = uistate.list_item_priority;
    }
    if( uistate.list_item_downvote_active ) {
        filter_priority_minus = uistate.list_item_downvote;
    }
    sort_flags = static_cast<surroundings_menu_sort_flags>( uistate.vmenu_item_sort );
    apply_filter();
    if( !filtered_list.empty() ) {
        selected_entry = filtered_list.front();
    }
}

void item_tab_data::add_item_recursive( std::vector<std::string> &item_order, const item *it,
                                        const tripoint_rel_ms &relative_pos )
{
    const std::string name = it->tname();

    if( std::find( item_order.begin(), item_order.end(), name ) == item_order.end() ) {
        item_order.push_back( name );

        items[name] = map_entity_stack<item>( it, relative_pos, it->count() );
    } else {
        items[name].add_at_pos( it, relative_pos, it->count() );
    }

    for( const item *content : ccb::domains::items::all_known_contents( *( it ) ) ) {
        add_item_recursive( item_order, content, relative_pos );
    }
}

const item *item_tab_data::get_or_create_remembered_prototype( const itype_id &tid )
{
    const auto found = remembered_proto_by_type_.find( tid );
    if( found != remembered_proto_by_type_.end() ) {
        return found->second;
    }
    remembered_prototypes_.emplace_back( tid, calendar::turn_zero );
    const item *ptr = &remembered_prototypes_.back();
    remembered_proto_by_type_.emplace( tid, ptr );
    return ptr;
}

void item_tab_data::find_nearby_items( const Character &you, map &m )
{
    std::vector<std::string> item_order;
    std::unordered_set<std::string> remembered_keys;
    std::unordered_set<tripoint_abs_ms> visible_item_tiles;
    remembered_stacks.clear();
    remembered_proto_by_type_.clear();
    remembered_prototypes_.clear();

    if( you.is_blind() ) {
        return;
    }

    const tripoint_bub_ms pos = ccb::domains::maps::observer_position( m, you );

    for( const tripoint_bub_ms &points_p_it : closest_points_first( pos, radius ) ) {
        if( points_p_it.y() >= pos.y() - radius && points_p_it.y() <= pos.y() + radius &&
            you.sees( m, points_p_it ) &&
            ccb::domains::maps::sees_some_items( m, points_p_it, you ) ) {
            visible_item_tiles.insert( m.get_abs( points_p_it ) );
            for( item &elem : m.i_at( points_p_it ) ) {
                const tripoint_rel_ms relative_pos = points_p_it - pos;
                add_item_recursive( item_order, &elem, relative_pos );
            }
        }
    }

    if( ccb::domains::items::is_explored_item_search_enabled( you ) ) {
        const std::vector<ccb::domains::items::remembered_tile_entry> explored =
            ccb::domains::items::query_explored_items_in_radius( you, m.get_abs( pos ), radius );
        for( const ccb::domains::items::remembered_tile_entry &tile_entry : explored ) {
            if( visible_item_tiles.count( tile_entry.pos ) > 0 ) {
                continue;
            }
            const tripoint_bub_ms bub_p = m.get_bub( tile_entry.pos );
            if( !m.inbounds( bub_p ) || bub_p.y() < pos.y() - radius ||
                bub_p.y() > pos.y() + radius ) {
                continue;
            }
            if( you.sees( m, bub_p ) && ccb::domains::maps::could_see_items( m, bub_p, you ) ) {
                continue;
            }
            const tripoint_rel_ms relative_pos = bub_p - pos;
            for( const ccb::domains::items::remembered_item_count &rem : tile_entry.items ) {
                const item *proto = get_or_create_remembered_prototype( rem.type );
                const std::string key = "remembered:" + proto->tname();
                if( remembered_keys.insert( key ).second ) {
                    item_order.push_back( key );
                    items[key] = map_entity_stack<item>( proto, relative_pos, rem.count );
                } else {
                    items[key].add_at_pos( proto, relative_pos, rem.count );
                }
            }
        }
    }

    for( const std::string &elem : item_order ) {
        // todo: remove this extra sorting when closest_points_first supports circular distances
        std::sort( items[elem].entities.begin(), items[elem].entities.end(),
        []( const auto & lhs, const auto & rhs ) {
            return rl_dist( tripoint_rel_ms(), lhs.pos ) < rl_dist( tripoint_rel_ms(), rhs.pos );
        } );
        map_entity_stack<item> *stack_ptr = &items[elem];
        item_list.push_back( stack_ptr );
        if( remembered_keys.count( elem ) > 0 ) {
            remembered_stacks.insert( stack_ptr );
        }
    }

    // todo: remove this extra sorting when closest_points_first supports circular distances
    std::sort( item_list.begin(), item_list.end(), []( const map_entity_stack<item> *lhs,
    const map_entity_stack<item> *rhs ) {
        return lhs->compare( *rhs );
    } );
}

void item_tab_data::reset_filter()
{
    filter = std::string();
    uistate.list_item_filter = std::string();
    uistate.list_item_filter_active = false;
    filtered_list = item_list;
}

void item_tab_data::apply_filter()
{
    filtered_list.clear();

    uistate.list_item_filter = filter;
    uistate.list_item_priority = filter_priority_plus;
    uistate.list_item_downvote = filter_priority_minus;
    uistate.vmenu_item_sort = static_cast<int>( sort_flags );

    auto filter_function = item_filter_from_string( uistate.list_item_filter );

    // first apply regular filter
    std::copy_if( item_list.begin(), item_list.end(),
    std::back_inserter( filtered_list ), [filter_function]( const map_entity_stack<item> *item_stack ) {
        return filter_function( *item_stack->get_selected_entity() );
    } );

    // then apply regular sorting
    std::sort( filtered_list.begin(), filtered_list.end(),
    [&]( const map_entity_stack<item> *lhs, const map_entity_stack<item> *rhs ) {
        return lhs->compare( *rhs, sort_flags );
    } );

    // then apply priorities
    priority_plus_end = list_filter_high_priority( filtered_list, uistate.list_item_priority );
    tracked_stacks.clear();
    if( viewer != nullptr && ccb::domains::crafting::has_tracked_recipes( *viewer ) ) {
        temp_crafting_inventory carried_inv;
        carried_inv.add_all_ref( *viewer );
        for( const map_entity_stack<item> *st : filtered_list ) {
            const item *ent = st != nullptr ? st->get_selected_entity() : nullptr;
            if( ent != nullptr &&
                ccb::domains::crafting::item_matches_tracked_recipes( *viewer, carried_inv,
                        *ent ) ) {
                tracked_stacks.insert( st );
            }
        }
        if( !tracked_stacks.empty() && !filtered_list.empty() ) {
            const auto rest_begin = filtered_list.begin() + ( priority_plus_end + 1 );
            const auto new_end = std::stable_partition(
            rest_begin, filtered_list.end(), [&]( const map_entity_stack<item> *st ) {
                return tracked_stacks.count( st ) > 0;
            } );
            priority_plus_end =
                static_cast<int>( std::distance( filtered_list.begin(), new_end ) ) - 1;
        }
    }
    priority_minus_start = list_filter_low_priority( filtered_list, priority_plus_end + 1,
                           uistate.list_item_downvote );
}

int item_tab_data::get_max_entity_width()
{
    int max_width = 0;
    const int tracked_prefix_w = utf8_width( pgettext( "surroundings menu", "[TRACKED]" ) ) + 1;
    const int seen_prefix_w = utf8_width( pgettext( "surroundings menu", "[SEEN]" ) ) + 1;
    for( auto &it : item_list ) {
        int extra = tracked_stacks.count( it ) > 0 ? tracked_prefix_w : 0;
        if( remembered_stacks.count( it ) > 0 ) {
            extra += seen_prefix_w;
        }
        max_width = std::max( max_width, utf8_width( it->get_selected_name(), true ) + extra );
    }
    return max_width;
}

std::optional<tripoint_rel_ms> item_tab_data::get_selected_pos()
{
    if( !selected_entry ||
        std::find( filtered_list.begin(), filtered_list.end(), selected_entry ) == filtered_list.end() ) {
        return std::nullopt;
    }

    return selected_entry->get_selected_pos();
}

void item_tab_data::select_prev_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_prev();
}

void item_tab_data::select_next_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_next();
}

void item_tab_data::move_selection( const int amount )
{
    surroundings_move_selection( *this, amount );
}

void item_tab_data::priority_popup( bool high )
{
    std::string &prio_filter = high ? filter_priority_plus : filter_priority_minus;
    std::string prio_title = high ? _( "High priority" ) : _( "Low priority" );
    item_filter_type prio_type = high ? item_filter_type::HIGH_PRIORITY :
                                 item_filter_type::LOW_PRIORITY;
    std::string prio_description = item_filter_rule_string( prio_type ) + "\n\n" +
                                   list_items_filter_history_help();
    std::string prio_id = high ? "list_item_priority" : "list_item_downvote";

    string_input_popup_imgui popup( 70, prio_filter, prio_title );
    popup.set_description( prio_description, c_white, true );
    popup.set_label( _( "Filter: " ) );
    popup.set_identifier( prio_id );

    prio_filter = popup.query();

    if( high ) {
        uistate.list_item_priority_active = !prio_filter.empty();
    } else {
        uistate.list_item_downvote_active = !prio_filter.empty();
    }
}

void item_tab_data::set_filter_active( bool active ) const
{
    uistate.list_item_filter_active = active;
}

