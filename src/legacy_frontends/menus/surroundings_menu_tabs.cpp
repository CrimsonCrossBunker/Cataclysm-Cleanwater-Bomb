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
#include "domains/creatures/monster.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "domains/npc/npc.h"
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

template<typename T>
static void move_selection( T &data, const int amount )
{
    if( amount == 0 ) {
        return;
    }

    if( data.filtered_list.empty() ) {
        data.selected_entry = nullptr;
        return;
    }

    auto it = std::find( data.filtered_list.begin(), data.filtered_list.end(), data.selected_entry );

    // NOLINTBEGIN (bugprone-branch-clone)
    // order of conditions is important
    if( amount > 0 && it == data.filtered_list.end() - 1 ) {
        data.selected_entry = *data.filtered_list.begin();
    } else if( ( amount < 0 && it == data.filtered_list.begin() ) || ( amount > 0 &&
            amount > std::distance( it, data.filtered_list.end() - 1 ) ) ) {
        data.selected_entry = *data.filtered_list.rbegin();
    } else if( amount < 0 && amount < std::distance( it, data.filtered_list.begin() ) ) {
        data.selected_entry = *data.filtered_list.begin();
    } else {
        std::advance( it, amount );
        data.selected_entry = *it;
    }
    // NOLINTEND (bugprone-branch-clone)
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

    for( const item *content : ccb::domains::items::all_known_contents( *(it) ) ) {
        add_item_recursive( item_order, content, relative_pos );
    }
}

void item_tab_data::find_nearby_items( const Character &you, map &m )
{
    std::vector<std::string> item_order;

    if( you.is_blind() ) {
        return;
    }

    tripoint_bub_ms pos = ccb::domains::maps::observer_position( m,  you );

    for( tripoint_bub_ms &points_p_it : closest_points_first( pos, radius ) ) {
        if( points_p_it.y() >= pos.y() - radius && points_p_it.y() <= pos.y() + radius &&
            you.sees( get_map(), points_p_it ) && ccb::domains::maps::sees_some_items( m,  points_p_it, you ) ) {

            for( item &elem : m.i_at( points_p_it ) ) {
                const tripoint_rel_ms relative_pos = points_p_it - pos;
                add_item_recursive( item_order, &elem, relative_pos );
            }
        }
    }

    for( const std::string &elem : item_order ) {
        // todo: remove this extra sorting when closest_points_first supports circular distances
        std::sort( items[elem].entities.begin(), items[elem].entities.end(),
        []( const auto & lhs, const auto & rhs ) {
            return rl_dist( tripoint_rel_ms(), lhs.pos ) < rl_dist( tripoint_rel_ms(), rhs.pos );
        } );
        item_list.push_back( &items[elem] );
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
    priority_minus_start = list_filter_low_priority( filtered_list, priority_plus_end + 1,
        uistate.list_item_downvote );
}

int item_tab_data::get_max_entity_width()
{
    int max_width = 0;
    for( auto &it : item_list ) {
        max_width = std::max( max_width, utf8_width( it->get_selected_name(), true ) );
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
    ::move_selection( *this, amount );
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

monster_tab_data::monster_tab_data( const std::string &title ) :
    tab_data( title )
{
    ctxt.register_action( "fire" );
    ctxt.register_action( "SAFEMODE_BLACKLIST_ADD" );
    ctxt.register_action( "SAFEMODE_BLACKLIST_REMOVE" );
    ctxt.register_action( "FILTER_MONSTERS" );

    filter_title = _( "Filter monsters" );
    filter_description = _( "Type part of a monster's name to filter it." );
    filter_identifier = "monster_filter";

    hotkey_groups = {
        { "fire", "TRAVEL_TO", "SAFEMODE_BLACKLIST_ADD", "SAFEMODE_BLACKLIST_REMOVE" },
        { "FILTER_MONSTERS", "RESET_FILTER" }
    };
}

void monster_tab_data::init( const Character &you )
{
    find_nearby_monsters( you );
    if( uistate.list_monster_filter_active ) {
        filter = uistate.monster_filter;
    }
    sort_flags = static_cast<surroundings_menu_sort_flags>( uistate.vmenu_monster_sort );
    apply_filter();
    if( !filtered_list.empty() ) {
        selected_entry = filtered_list.front();
    }
}

void monster_tab_data::find_nearby_monsters( const Character &you )
{
    std::vector<Creature *> mons = ccb::domains::character::get_visible_creatures( you,  radius );

    for( Creature *mon : mons ) {
        tripoint_rel_ms pos = mon->pos_bub() - ccb::domains::maps::observer_position( get_map(),  you );
        map_entity_stack<Creature> mstack( mon, pos );
        monsters.push_back( mstack );
    }
    for( map_entity_stack<Creature> &mon : monsters ) {
        // no stack internal sorting because monsters currently don't stack
        monster_list.push_back( &mon );
    }

    std::sort( monster_list.begin(), monster_list.end(), []( const map_entity_stack<Creature> *lhs,
    const map_entity_stack<Creature> *rhs ) {
        return lhs->compare( *rhs );
    } );
}

void monster_tab_data::reset_filter()
{
    filter = std::string();
    uistate.monster_filter = std::string();
    uistate.list_monster_filter_active = false;
    filtered_list = monster_list;
}

void monster_tab_data::apply_filter()
{
    filtered_list.clear();
    uistate.monster_filter = filter;
    uistate.vmenu_monster_sort = static_cast<int>( sort_flags );

    auto filter_function = creature_filter_from_string( uistate.monster_filter );

    // first apply regular filter
    std::copy_if( monster_list.begin(), monster_list.end(), std::back_inserter( filtered_list ),
    [filter_function]( const map_entity_stack<Creature> *monster_stack ) {
        return filter_function( *monster_stack->get_selected_entity() );
    } );

    // then apply regular sorting
    std::sort( filtered_list.begin(), filtered_list.end(),
    [&]( const map_entity_stack<Creature> *lhs, const map_entity_stack<Creature> *rhs ) {
        return lhs->compare( *rhs, sort_flags );
    } );
}

int monster_tab_data::get_max_entity_width()
{
    int max_width = 0;
    for( auto &it : monster_list ) {
        max_width = std::max( max_width,
                              utf8_width( remove_color_tags( it->get_selected_entity()->disp_name() ) ) );
    }
    return max_width;
}

std::optional<tripoint_rel_ms> monster_tab_data::get_selected_pos()
{
    if( !selected_entry ||
        std::find( filtered_list.begin(), filtered_list.end(), selected_entry ) == filtered_list.end() ) {
        return std::nullopt;
    }

    return selected_entry->get_selected_pos();
}

void monster_tab_data::select_prev_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_prev();
}

void monster_tab_data::select_next_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_next();
}

void monster_tab_data::move_selection( const int amount )
{
    ::move_selection( *this, amount );
}

void monster_tab_data::set_filter_active( bool active ) const
{
    uistate.list_monster_filter_active = active;
}

bool monster_tab_data::can_fire_at_selected( avatar &you, int max_gun_range ) const
{
    if( !selected_entry ) {
        return false;
    }
    const Creature *critter = selected_entry->get_selected_entity();

    return critter && rl_dist( you.pos_bub(), critter->pos_bub() ) <= max_gun_range;
}

bool monster_tab_data::fire_at_selected( avatar &you, int max_gun_range,
        const tripoint_rel_ms &stored_view_offset ) const
{
    if( !can_fire_at_selected( you, max_gun_range ) ) {
        return false;
    }

    you.mind().last_target = g->shared_from( *selected_entry->get_selected_entity() );
    you.body_state().recoil = MAX_RECOIL;
    you.mind().view_offset = stored_view_offset;
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        avatar_action::fire_wielded_weapon( you );
    } );

    return true;
}

terfurn_tab_data::terfurn_tab_data( const std::string &title ) :
    tab_data( title )
{
    ctxt.register_action( "LEFT", to_translation( "Previous terrain/furniture" ) );
    ctxt.register_action( "RIGHT", to_translation( "Next terrain/furniture" ) );
    ctxt.register_action( "FILTER" );

    filter_title = _( "Filter terrain and furniture" );
    filter_description = _( "Type part of a terrain's or furniture's name to filter it." );
    filter_identifier = "terfurn_filter";

    // only kept as a single group because of the low number
    hotkey_groups = {
        { "FILTER", "RESET_FILTER", "TRAVEL_TO" }
    };
}

void terfurn_tab_data::init( const Character &you, map &m )
{
    find_nearby_terfurn( you, m );
    if( uistate.list_terfurn_filter_active ) {
        filter = uistate.terfurn_filter;
    }
    sort_flags = static_cast<surroundings_menu_sort_flags>( uistate.vmenu_terfurn_sort );
    apply_filter();
    if( !filtered_list.empty() ) {
        selected_entry = filtered_list.front();
    }
}

void terfurn_tab_data::add_terfurn( std::vector<std::string> &item_order,
                                    const map_data_common_t *terfurn, const tripoint_rel_ms &relative_pos )
{
    const std::string name = terfurn->name();

    if( std::find( item_order.begin(), item_order.end(), name ) == item_order.end() ) {
        item_order.push_back( name );

        terfurns[name] = map_entity_stack<map_data_common_t>( terfurn, relative_pos );
    } else {
        terfurns[name].add_at_pos( terfurn, relative_pos );
    }
}

void terfurn_tab_data::find_nearby_terfurn( const Character &you, map &m )
{
    std::vector<std::string> item_order;

    if( you.is_blind() ) {
        return;
    }

    tripoint_bub_ms pos = ccb::domains::maps::observer_position( m,  you );

    for( tripoint_bub_ms &points_p_it : closest_points_first( pos, radius ) ) {
        if( points_p_it.y() >= pos.y() - radius && points_p_it.y() <= pos.y() + radius &&
            you.sees( get_map(), points_p_it ) ) {
            const tripoint_rel_ms relative_pos = points_p_it - pos;

            ter_id ter = m.ter( points_p_it );
            add_terfurn( item_order, &*ter, relative_pos );

            if( m.has_furn( points_p_it ) ) {
                furn_id furn = m.furn( points_p_it );
                add_terfurn( item_order, &*furn, relative_pos );
            }
        }
    }

    for( const std::string &elem : item_order ) {
        // todo: remove this extra sorting when closest_points_first supports circular distances
        std::sort( terfurns[elem].entities.begin(), terfurns[elem].entities.end(),
        []( const auto & lhs, const auto & rhs ) {
            return rl_dist( tripoint_rel_ms(), lhs.pos ) < rl_dist( tripoint_rel_ms(), rhs.pos );
        } );
        terfurn_list.push_back( &terfurns[elem] );
    }

    // todo: remove this extra sorting when closest_points_first supports circular distances
    std::sort( terfurn_list.begin(),
               terfurn_list.end(), []( const map_entity_stack<map_data_common_t> *lhs,
    const map_entity_stack<map_data_common_t> *rhs ) {
        return lhs->compare( *rhs );
    } );
}

void terfurn_tab_data::reset_filter()
{
    filter = std::string();
    uistate.terfurn_filter = std::string();
    uistate.list_terfurn_filter_active = false;
    filtered_list = terfurn_list;
}

void terfurn_tab_data::apply_filter()
{
    filtered_list.clear();
    uistate.terfurn_filter = filter;
    uistate.vmenu_terfurn_sort = static_cast<int>( sort_flags );

    auto filter_function = terfurn_filter_from_string( uistate.terfurn_filter );

    // first apply regular filter
    std::copy_if( terfurn_list.begin(), terfurn_list.end(), std::back_inserter( filtered_list ),
    [filter_function]( const map_entity_stack<map_data_common_t> *terfurn_stack ) {
        return filter_function( *terfurn_stack->get_selected_entity() );
    } );

    // then apply regular sorting
    std::sort( filtered_list.begin(), filtered_list.end(),
               [&]( const map_entity_stack<map_data_common_t> *lhs,
    const map_entity_stack<map_data_common_t> *rhs ) {
        return lhs->compare( *rhs, sort_flags );
    } );
}

int terfurn_tab_data::get_max_entity_width()
{
    int max_width = 0;
    for( auto &it : terfurn_list ) {
        max_width = std::max( max_width,
                              utf8_width( remove_color_tags( it->get_selected_entity()->name() ) ) );
    }
    return max_width;
}

std::optional<tripoint_rel_ms> terfurn_tab_data::get_selected_pos()
{
    if( !selected_entry ||
        std::find( filtered_list.begin(), filtered_list.end(), selected_entry ) == filtered_list.end() ) {
        return std::nullopt;
    }

    return selected_entry->get_selected_pos();
}

void terfurn_tab_data::select_prev_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_prev();
}

void terfurn_tab_data::select_next_internal()
{
    if( !selected_entry ) {
        return;
    }

    selected_entry->select_next();
}

void terfurn_tab_data::move_selection( const int amount )
{
    ::move_selection( *this, amount );
}

void terfurn_tab_data::set_filter_active( bool active ) const
{
    uistate.list_terfurn_filter_active = active;
}

