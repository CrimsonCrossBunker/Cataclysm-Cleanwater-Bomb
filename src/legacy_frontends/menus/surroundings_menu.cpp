#include "legacy_frontends/menus/surroundings_menu.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <view_action.h>
#include <algorithm>
#include <cfloat>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#include "action.h"
#if defined(TILES)
    #include "adaptive_imgui_dialog.h"
#endif
#if defined(__ANDROID__)
    #include "android_ui_mode.h"
#endif
#include "avatar.h"
#include "avatar_action.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enum_traits.h"
#include "enums.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "game_ui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_search.h"
#include "map.h"
#include "map_entity_stack.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif
#include "npc.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "point.h"
#include "legacy_frontends/menus/popup.h"
#if defined(TILES)
    #include "render3d.h"
#endif
#include "safemode_ui.h"
#include "sling.h"
#include "string_formatter.h"
#include "text.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "uistate.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"

static const trait_id trait_INATTENTIVE( "INATTENTIVE" );

static surroundings_menu_tab_enum &operator++( surroundings_menu_tab_enum &c )
{
    c = static_cast<surroundings_menu_tab_enum>( static_cast<int>( c ) + 1 );
    if( c == surroundings_menu_tab_enum::num_tabs ) {
        c = static_cast<surroundings_menu_tab_enum>( 0 );
    }
    return c;
}

static surroundings_menu_tab_enum &operator--( surroundings_menu_tab_enum &c )
{
    if( c == static_cast<surroundings_menu_tab_enum>( 0 ) ) {
        c = surroundings_menu_tab_enum::num_tabs;
    }
    c = static_cast<surroundings_menu_tab_enum>( static_cast<int>( c ) - 1 );
    return c;
}

template<>
std::string io::enum_to_string<surroundings_menu_tab_enum>( surroundings_menu_tab_enum data )
{
    switch( data ) {
        case surroundings_menu_tab_enum::num_tabs:
        case surroundings_menu_tab_enum::items:
            return "items";
        case surroundings_menu_tab_enum::monsters:
            return "monsters";
        case surroundings_menu_tab_enum::terfurn:
            return "terfurn";
    }
    cata_fatal( "Invalid surroundings menu tab" );
}

static std::string list_items_filter_history_help()
{
    return colorize( _( "UP: history, CTRL-U: clear line, ESC: abort, ENTER: save" ), c_green );
}

static void center_selection( const tripoint_rel_ms &active_item_position, int ui_width )
{
    Character &u = get_avatar();
    const auto selected_from_actor = active_item_position +
                                     ( ccb::domains::maps::observer_position( get_map(),  u ) - u.pos_bub() );
    if( get_option<std::string>( "SHIFT_LIST_ITEM_VIEW" ) != "false" ) {
        u.mind().view_offset.z() = selected_from_actor.z();
        if( get_option<std::string>( "SHIFT_LIST_ITEM_VIEW" ) == "centered" ) {
            u.mind().view_offset.x() = selected_from_actor.x();
            u.mind().view_offset.y() = selected_from_actor.y();
        } else {
            point_rel_ms pos( selected_from_actor.xy() + point( POSX, POSY ) );

            // item/monster list UI is on the right, so get the difference between its width
            // and the width of the sidebar on the right (if any)
            int sidebar_right_adjusted = ui_width - panel_manager::get_manager().get_width_right();
            // if and only if that difference is greater than zero, use that as offset
            int right_offset = sidebar_right_adjusted > 0 ? sidebar_right_adjusted : 0;

            // Convert offset to tile counts, calculate adjusted terrain window width
            // This lets us account for possible differences in terrain width between
            // the normal sidebar and the list-all-whatever display.
            to_map_font_dim_width( right_offset );
            int terrain_width = TERRAIN_WINDOW_WIDTH - right_offset;

            if( pos.x() < 0 ) {
                u.mind().view_offset.x() = pos.x();
            } else if( pos.x() >= terrain_width ) {
                u.mind().view_offset.x() = pos.x() - ( terrain_width - 1 );
            } else {
                u.mind().view_offset.x() = 0;
            }

            if( pos.y() < 0 ) {
                u.mind().view_offset.y() = pos.y();
            } else if( pos.y() >= TERRAIN_WINDOW_HEIGHT ) {
                u.mind().view_offset.y() = pos.y() - ( TERRAIN_WINDOW_HEIGHT - 1 );
            } else {
                u.mind().view_offset.y() = 0;
            }
        }
    }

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
    avatar_action::fire_wielded_weapon( you );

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

surroundings_menu::surroundings_menu( avatar &you, map &m, std::optional<tripoint_bub_ms> &path_end,
                                      int min_width ) :
    cataimgui::window( "SURROUNDINGS", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNavInputs ),
    you( you ),
    path_end( path_end ),
    stored_view_offset( you.mind().view_offset ),
    observation_origin( ccb::domains::maps::observer_position( m,  you ) ),
    real_origin( you.pos_abs() ),
    map_context( m.get_context_reference() ),
    min_width( min_width )
{
    item_data.init( you, m );
    monster_data.init( you );
    terfurn_data.init( you, m );

    highlight_new = get_option<bool>( "HIGHLIGHT_UNREAD_ITEMS" );
    switch_tab = uistate.vmenu_tab;
    if( you.get_wielded_item() ) {
        max_gun_range = ccb::domains::items::gun_range( *(you.get_wielded_item()),  &you );
    }
}

cataimgui::bounds surroundings_menu::get_bounds()
{
    // todo: calculate correct creature text width
    int wanted_width = dist_width + std::max( { item_data.get_max_entity_width(),
        monster_data.get_max_entity_width(),
        terfurn_data.get_max_entity_width() } );
    width = clamp( wanted_width, min_width, TERMX / 3 );
    // hide info panel on small displays
    info_height = TERMY > 30 ? std::min( 25, TERMY / 2 ) : 0;
    return {
        static_cast<float>( ImGui::GetMainViewport()->Size.x - str_width_to_pixels( width ) ),
        0.f,
        static_cast<float>( str_width_to_pixels( width ) ),
        static_cast<float>( str_height_to_pixels( TERMY ) )
    };
}

void surroundings_menu::draw_controls()
{
    hide_if_hidden();
    if( ImGui::BeginTabBar( "surroundings tabs" ) ) {
        draw_item_tab();
        draw_monster_tab();
        draw_terfurn_tab();
        ImGui::EndTabBar();
    }
}

// todo: get ImGui::SeparatorText to draw on the entire row of a table
void surroundings_menu::draw_category_separator( const std::string &category,
        std::string &last_category, int target_col )
{
    if( !category.empty() && ( category != last_category ) ) {
        last_category = category;
        do {
            ImGui::TableNextColumn();
            target_col--;
        } while( target_col >= 0 );
        cataimgui::draw_colored_text( category, c_magenta );

    }
    ImGui::TableNextRow();
}

// return content_newness based on if item is known and nested items are known
static content_newness check_items_newness( const item *itm )
{
    if( !uistate.read_items.count( itm->typeId() ) ) {
        return content_newness::NEW;
    }
    return itm->get_contents().get_content_newness( uistate.read_items );
}

// add item and all visible nested items inside to known items
static void mark_items_read_rec( const item *itm )
{
    uistate.read_items.insert( itm->typeId() );
    for( const item *child : ccb::domains::items::all_known_contents( *(itm) ) ) {
        mark_items_read_rec( child );
    }
}

static float total_cell_padding( int num_cols )
{
    return ImGui::GetStyle().CellPadding.x * ( num_cols - 1 ) * 2;
}

static float total_menu_padding( bool has_info )
{
    return ImGui::GetStyle().ItemSpacing.y * ( has_info ? 2 : 1 );
}

void surroundings_menu::draw_item_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::items ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", item_data.title, item_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::items;

        // list of nearby items
        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &item_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 2;
        if( ImGui::BeginTable( "items", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f, list_height ) ) ) {
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - dir_col_width -
                                   total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "it_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "it_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( item_data.item_list.empty() ) {
                item_data.selected_entry = nullptr;
                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( _( "You don't see any items around you!" ), c_white );
            } else {
                if( item_data.filtered_list.empty() ) {
                    item_data.selected_entry = nullptr;
                } else if( !item_data.selected_entry ||
                           std::find( item_data.filtered_list.begin(), item_data.filtered_list.end(),
                                      item_data.selected_entry ) == item_data.filtered_list.end() ) {
                    item_data.selected_entry = item_data.filtered_list.front();
                }
                std::string last_category;
                int entry_no = 0;
                for( map_entity_stack<item> *it : item_data.filtered_list ) {
                    bool prio_plus = entry_no <= item_data.priority_plus_end;
                    bool prio_minus = entry_no >= item_data.priority_minus_start;
                    if( item_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
                        std::string cat = prio_plus ? _( "HIGH PRIORITY" ) : prio_minus ? _( "LOW PRIORITY" ) :
                                          it->get_category();
                        draw_category_separator( cat, last_category, 0 );
                    }
                    bool is_selected = it == item_data.selected_entry;
                    const item *itm = it->get_selected_entity();

                    ImGui::TableNextColumn();
                    ImGui::PushID( entry_no++ );
                    ImGui::Selectable( "", &is_selected,
                                       ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
                    if( is_selected ) {
                        if( auto_scroll || item_data.selected_entry != it ) {
                            // auto_scroll marks keyboard selected items
                            // the other condition marks mouse selected items
                            mark_items_read_rec( itm );
                        }
                        if( auto_scroll ) {
                            ImGui::SetScrollHereY();
                            auto_scroll = false;
                        }
                        item_data.selected_entry = it;
                        center_selection( *item_data.get_selected_pos(), width );
                    }
                    ImGui::SameLine( 0, 0 );
                    ImGui::PopID();
                    nc_color color = prio_plus ? c_yellow : prio_minus ? c_red : it->get_selected_color();
                    std::string newness_str;
                    nc_color newness_color;
                    if( highlight_new ) {
                        switch( check_items_newness( itm ) ) {
                            case content_newness::NEW:
                                newness_str = item_new_str;
                                newness_color = item_new_col;
                                break;
                            case content_newness::MIGHT_BE_HIDDEN:
                                newness_str = item_maybe_new_str;
                                newness_color = item_maybe_new_col;
                                break;
                            default:
                                break;
                        }
                    }

                    // FIXME: these width calculations somehow work for variable-width but not for fixed-width fonts
                    ImFont *font = ImGui::GetFont();
                    float newness_str_width = font->CalcTextSizeA( ImGui::GetFontSize(), FLT_MAX, 0.f,
                        newness_str.c_str() ).x + ImGui::GetStyle().ItemSpacing.x;
                    float wrap_width_subtrahend = ImGui::GetStyle().ItemSpacing.x;
                    if( highlight_new && !newness_str.empty() ) {
                        wrap_width_subtrahend += newness_str_width;
                    }

                    cataimgui::TextColoredTrimmed( it->get_selected_name(), color,
                                                   name_col_width - wrap_width_subtrahend );

                    if( highlight_new && !newness_str.empty() ) {
                        ImGui::SameLine( name_col_width - newness_str_width, -1.0f );
                        cataimgui::draw_colored_text( newness_str, newness_color );
                    }

                    ImGui::TableNextColumn();
                    cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
                }
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &item_data );

        if( info_height > 0 ) {
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
                if( item_data.selected_entry ) {
                    const item *selected_it = item_data.selected_entry->get_selected_entity();
                    // using table so we get a (pre-styled) header
                    if( ImGui::BeginTable( "iteminfo", 1, ImGuiTableFlags_None, ImVec2( 0.0f, 0.0f ) ) ) {
                        ImGui::TableSetupColumn( remove_color_tags( selected_it->display_name() ).c_str() );
                        ImGui::TableHeadersRow();
                        ImGui::TableNextColumn();
                        // embedded info for selected item
                        auto cached = item_info_cache.try_emplace( selected_it );
                        if( cached.second ) {
                            ccb::domains::items::info( *(selected_it),  true, cached.first->second );
                        }
                        const std::vector<iteminfo> &selected_info = cached.first->second;
                        std::vector<iteminfo> dummy_info;
                        item_info_data dummy( "", "", selected_info, dummy_info );
                        dummy.without_getch = true;
                        dummy.without_border = true;
                        cataimgui::set_scroll( info_scroll );
                        display_item_info( dummy.get_item_display(), dummy.get_item_compare() );
                        ImGui::EndTable();
                    }
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }
}

void surroundings_menu::draw_monster_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::monsters ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", monster_data.title,
                                       monster_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::monsters;

        // list of nearby monsters
        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &monster_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 5;
        if( ImGui::BeginTable( "monsters", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f,
                list_height ) ) ) {
            float sees_col_width = str_width_to_pixels( 1 );
            float health_col_width = str_width_to_pixels( 5 );
            float att_col_width = str_width_to_pixels( 12 );
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - sees_col_width - health_col_width -
                                   att_col_width - dir_col_width - total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "mon_sees",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, sees_col_width );
            ImGui::TableSetupColumn( "mon_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "mon_health",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, health_col_width );
            ImGui::TableSetupColumn( "mon_attitude",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, att_col_width );
            ImGui::TableSetupColumn( "mon_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( monster_data.filtered_list.empty() ) {
                monster_data.selected_entry = nullptr;
            } else if( !monster_data.selected_entry ||
                       std::find( monster_data.filtered_list.begin(), monster_data.filtered_list.end(),
                                  monster_data.selected_entry ) == monster_data.filtered_list.end() ) {
                monster_data.selected_entry = monster_data.filtered_list.front();
            }
            std::string last_category;
            int entry_no = 0;
            for( map_entity_stack<Creature> *it : monster_data.filtered_list ) {
                if( monster_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
                    draw_category_separator( it->get_category(), last_category, 1 );
                }
                bool is_selected = it == monster_data.selected_entry;
                ImGui::TableNextColumn();
                ImGui::PushID( entry_no++ );
                ImGui::Selectable( "", &is_selected,
                                   ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
                if( is_selected ) {
                    if( auto_scroll ) {
                        ImGui::SetScrollHereY();
                        auto_scroll = false;
                    }
                    monster_data.selected_entry = it;
                    center_selection( *monster_data.get_selected_pos(), width );
                }
                ImGui::SameLine( 0, 0 );
                ImGui::PopID();
                const Creature *mon = it->get_selected_entity();
                const Character &you = get_player_character();
                const bool inattentive = you.has_trait( trait_INATTENTIVE );
                bool sees = mon->sees( get_map(), you ) && !inattentive;
                cataimgui::draw_colored_text( sees ? "!" : " ", c_yellow );

                ImGui::TableNextColumn();
                nc_color mon_color = it->get_selected_color();
                cataimgui::TextColoredTrimmed( it->get_selected_name(), mon_color );

                ImGui::TableNextColumn();
                nc_color hp_color = c_white;
                std::string hp_text;

                if( mon->is_monster() ) {
                    mon->as_monster()->get_HP_Bar( hp_color, hp_text );
                } else {
                    std::tie( hp_text, hp_color ) = get_hp_bar( mon->as_npc()->hp_percentage(), 100 );
                }
                const int bar_max_width = 5;
                const int bar_width = utf8_width( hp_text );
                if( bar_width < bar_max_width ) {
                    hp_text += "<color_c_white>";
                    for( int i = bar_max_width - bar_width; i > 0; i-- ) {
                        hp_text += ".";
                    }
                    hp_text += "</color>";
                }
                cataimgui::draw_colored_text( hp_text, hp_color );

                ImGui::TableNextColumn();
                nc_color att_color;
                std::string att_text;

                if( inattentive ) {
                    att_text = _( "Unknown" );
                    att_color = c_yellow;
                } else if( mon->is_monster() ) {
                    const std::pair<std::string, nc_color> att = mon->as_monster()->get_attitude();
                    att_text = att.first;
                    att_color = att.second;
                } else if( mon->is_npc() ) {
                    att_text = npc_attitude_name( mon->as_npc()->get_attitude() );
                    att_color = mon->symbol_color();
                }
                cataimgui::TextColoredTrimmed( att_text, att_color );

                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &monster_data );

        // embedded info for selected monster
        if( info_height > 0 ) {
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
                if( monster_data.selected_entry ) {
                    draw_extended_description(
                        monster_data.selected_entry->get_selected_entity()->extended_description(), info_scroll );
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }
}

void surroundings_menu::draw_terfurn_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_tab == surroundings_menu_tab_enum::terfurn ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_tab = surroundings_menu_tab_enum::num_tabs;
    }

    std::string title = string_format( "%s (%d)", terfurn_data.title,
                                       terfurn_data.filtered_list.size() );

    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        selected_tab = surroundings_menu_tab_enum::terfurn;

        float list_height = ImGui::GetContentRegionAvail().y - str_height_to_pixels( info_height ) -
                            get_hotkey_buttons_height( &terfurn_data ) - total_menu_padding( info_height > 0 );
        const int num_cols = 2;
        if( ImGui::BeginTable( "terfurn", num_cols, ImGuiTableFlags_ScrollY, ImVec2( 0.0f,
                list_height ) ) ) {
            float dir_col_width = str_width_to_pixels( dist_width );
            float name_col_width = ImGui::GetContentRegionAvail().x - dir_col_width -
                                   total_cell_padding( num_cols );
            ImGui::TableSetupColumn( "tf_name",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, name_col_width );
            ImGui::TableSetupColumn( "tf_distance",
                                     ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, dir_col_width );
            if( terfurn_data.filtered_list.empty() ) {
                terfurn_data.selected_entry = nullptr;
            } else if( !terfurn_data.selected_entry ||
                       std::find( terfurn_data.filtered_list.begin(), terfurn_data.filtered_list.end(),
                                  terfurn_data.selected_entry ) == terfurn_data.filtered_list.end() ) {
                terfurn_data.selected_entry = terfurn_data.filtered_list.front();
            }
            std::string last_category;
            int entry_no = 0;
            for( map_entity_stack<map_data_common_t> *it : terfurn_data.filtered_list ) {
                if( terfurn_data.sort_flags & surroundings_menu_sort_flags::CATEGORY ) {
                    draw_category_separator( it->get_category(), last_category, 0 );
                }
                bool is_selected = it == terfurn_data.selected_entry;
                ImGui::TableNextColumn();
                ImGui::PushID( entry_no++ );
                ImGui::Selectable( "", &is_selected,
                                   ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, ImVec2( 0, 0 ) );
                if( is_selected ) {
                    if( auto_scroll ) {
                        ImGui::SetScrollHereY();
                        auto_scroll = false;
                    }
                    terfurn_data.selected_entry = it;
                    center_selection( *terfurn_data.get_selected_pos(), width );
                }
                ImGui::SameLine( 0, 0 );
                ImGui::PopID();
                nc_color color = it->get_selected_color();
                cataimgui::TextColoredTrimmed( it->get_selected_name(), color );

                ImGui::TableNextColumn();
                cataimgui::draw_colored_text( it->get_selected_distance_string(), c_light_gray );
            }
            ImGui::EndTable();
        }

        draw_hotkey_buttons( &terfurn_data );

        // embedded info for selected terrain/furniture
        if( info_height > 0 ) {
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, str_height_to_pixels( info_height ) ) ) ) {
                if( terfurn_data.selected_entry ) {
                    draw_extended_description(
                        terfurn_data.selected_entry->get_selected_entity()->extended_description(), info_scroll );
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndTabItem();
    }
}

void surroundings_menu::draw_examine_info()
{
    switch( selected_tab ) {
        case surroundings_menu_tab_enum::items: {
            if( !item_data.selected_entry ) {
                break;
            }
            std::vector<iteminfo> selected_info;
            std::vector<iteminfo> dummy_info;
            const item *selected_item = item_data.selected_entry->get_selected_entity();
            ccb::domains::items::info( *(selected_item),  true, selected_info );
            item_info_data dummy( selected_item->tname(), selected_item->type_name(), selected_info,
                                  dummy_info );
            dummy.handle_scrolling = true;
            dummy.arrow_scrolling = true;
            iteminfo_window info( dummy, point::zero, width - 5, TERMY );
            info.execute();
        }
        break;
        case surroundings_menu_tab_enum::monsters:
        case surroundings_menu_tab_enum::terfurn:
            break;
        default:
            debugmsg( "invalid tab selected" );
            break;
    }
}

std::optional<view_action> surroundings_menu::execute( bool defer_action )
{
    std::optional<view_action> selection;
    while( true ) {
        if( !map_context || you.pos_abs() != real_origin ) {
            break;
        }
        update_path_end();
        g->invalidate_main_ui_adaptor();

        ui_manager::redraw();

        std::string action;
        if( has_button_action() ) {
            action = get_button_action();
        } else {
            action = get_selected_data()->ctxt.handle_input();
        }

        if( action == "UP" ) {
            select_prev();
        } else if( action == "DOWN" ) {
            select_next();
        } else if( action == "PAGE_UP" ) {
            select_page_up();
        } else if( action == "PAGE_DOWN" ) {
            select_page_down();
        } else if( action == "SCROLL_ITEM_INFO_UP" ) {
            info_scroll = cataimgui::scroll::page_up;
        } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
            info_scroll = cataimgui::scroll::page_down;
        } else if( action == "NEXT_TAB" ) {
            switch_tab = selected_tab;
            ++switch_tab;
        } else if( action == "PREV_TAB" ) {
            switch_tab = selected_tab;
            --switch_tab;
        } else if( action == "fire" ) {
            tab_data *data = get_selected_data();
            if( defer_action && data->can_fire_at_selected( you, max_gun_range ) &&
                monster_data.selected_entry ) {
                const Creature *selected = monster_data.selected_entry->get_selected_entity();
                Creature *subject = selected ? get_creature_tracker().creature_at(
                                        selected->pos_bub(), true ) : nullptr;
                if( !subject || subject != selected ) {
                    continue;
                }
                selection = select_view_action( view_action::kind::fire, you, *map_context,
                                                subject->pos_bub( *map_context ), subject );
                break;
            }
            if( !defer_action && data->fire_at_selected( you, max_gun_range, stored_view_offset ) ) {
                break;
            }
        } else if( action == "QUIT" ) {
            you.mind().view_offset = stored_view_offset;
            break;
        } else if( action == "TRAVEL_TO" && path_end ) {
            you.mind().view_offset = stored_view_offset;
            if( !you.sees( get_map(), *path_end ) ) {
                add_msg( _( "You can't see that destination." ) );
                continue;
            }
            if( defer_action ) {
                selection = select_view_action( view_action::kind::travel, you, *map_context, *path_end );
                selection->distance = 1;
                break;
            }
            // try finding route to the tile, or one tile away from it
            const std::optional<std::vector<tripoint_bub_ms>> try_route =
            g->safe_route_to( you, *path_end, 1, []( const std::string & msg ) {
                popup( msg );
            } );
            if( try_route.has_value() ) {
                ccb::domains::character::set_destination( you,  *try_route );
                break;
            }
        } else if( action == "look" && defer_action ) {
            tripoint_bub_ms center = observation_origin;
            const look_around_result result =
                g->look_around( { true, center, center, false, false, true, true } );
            selection = result.selection;
            if( result.peek_action && ( *result.peek_action == PA_BLIND_THROW ||
                                        *result.peek_action == PA_BLIND_THROW_WIELDED ) ) {
                selection = select_view_action( *result.peek_action == PA_BLIND_THROW ?
                                                view_action::kind::blind_throw : view_action::kind::blind_throw_wielded,
                                                you, *map_context, observation_origin );
            }
            // The nested look can process network updates. Do not reuse the
            // outer list's borrowed item/creature pointers after it closes.
            break;
        } else if( action == "EXAMINE" ) {
            draw_examine_info();
        } else if( action == "COMPARE" ) {
            hide_ui = true;
            std::optional<tripoint_rel_ms> rel_pos;
            if( path_end ) {
                rel_pos = ( *path_end - you.pos_bub() );
            }
            game_menus::inv::compare( rel_pos );
            hide_ui = false;
        } else if( action == "SORT" ) {
            change_selected_tab_sorting();
        } else if( action == "FILTER" || action == "FILTER_MONSTERS" ) {
            get_filter();
        } else if( action == "RESET_FILTER" ) {
            reset_filter();
        } else if( action == "PRIORITY_INCREASE" ) {
            get_filter_priority( true );
        } else if( action == "PRIORITY_DECREASE" ) {
            get_filter_priority( false );
        } else {
            handle_list_input( action );
        }
    }

    uistate.vmenu_tab = selected_tab;
    you.mind().view_offset = stored_view_offset;
    return selection;
}

void surroundings_menu::get_filter()
{
    tab_data *data = get_selected_data();
    data->filter_popup();
    data->apply_filter();
    // FIXME: hack to prevent tab switching after filtering
    switch_tab = selected_tab;
}

void surroundings_menu::reset_filter()
{
    tab_data *data = get_selected_data();
    data->reset_filter();
    data->apply_filter();
    // FIXME: hack to prevent tab switching after filtering
    switch_tab = selected_tab;
}

void surroundings_menu::get_filter_priority( bool high )
{
    switch( selected_tab ) {
        case surroundings_menu_tab_enum::items: {
            tab_data *data = get_selected_data();
            data->priority_popup( high );
            data->apply_filter();
            break;
        }
        default:
            //priority only implemented for items
            break;
    }
}

void surroundings_menu::update_path_end()
{
    std::optional<tripoint_rel_ms> p = get_selected_pos();

    if( p ) {
        path_end = observation_origin + *p;
        // The 3D view centers on the selected entry (SHIFT_LIST_ITEM_VIEW) and
        // the camera follows the view center, so the raw mouse hover would
        // sweep across the map while the list pans. Push the selection as a
        // game cursor: the renderer draws it on the selected tile and skips
        // the stale hover marker.
#if defined(TILES)
        render3d::push_cursor( *path_end, true );
#endif
    } else {
        path_end = std::nullopt;
    }
}

std::optional<tripoint_rel_ms> surroundings_menu::get_selected_pos()
{
    tab_data *data = get_selected_data();
    return data->get_selected_pos();
}

static void toggle_safemode_entry( const map_entity_stack<Creature> *mstack, bool add )
{
    safemode &sm = get_safemode();
    if( !mstack || sm.empty() ) {
        return;
    }
    const Creature *mon = mstack->get_selected_entity();
    if( !mon ) {
        return;
    }
    std::string mon_name = "human";
    if( mon->is_monster() ) {
        mon_name = mon->as_monster()->name();
    }

    if( add ) {
        sm.add_rule( mon_name, Creature::Attitude::ANY, get_option<int>( "SAFEMODEPROXIMITY" ),
                     rule_state::BLACKLISTED );
    } else if( get_safemode().has_rule( mon_name, Creature::Attitude::ANY ) ) {
        get_safemode().remove_rule( mon_name, Creature::Attitude::ANY );
    }
}

void surroundings_menu::handle_list_input( const std::string &action )
{
    if( action == "LEFT" ) {
        select_prev_internal();
    } else if( action == "RIGHT" ) {
        select_next_internal();
    } else if( action == "look" ) {
        hide_ui = true;
        g->look_around();
        hide_ui = false;
    } else if( action == "zoom_in" ) {
        g->zoom_in();
        g->mark_main_ui_adaptor_resize();
    } else if( action == "zoom_out" ) {
        g->zoom_out();
        g->mark_main_ui_adaptor_resize();
    } else if( action == "SAFEMODE_BLACKLIST_ADD" &&
               selected_tab == surroundings_menu_tab_enum::monsters ) {
        toggle_safemode_entry( monster_data.selected_entry, true );
    } else if( action == "SAFEMODE_BLACKLIST_REMOVE" &&
               selected_tab == surroundings_menu_tab_enum::monsters ) {
        toggle_safemode_entry( monster_data.selected_entry, false );
    }
}

tab_data *surroundings_menu::get_tab_data( surroundings_menu_tab_enum tab )
{
    switch( tab ) {
        case surroundings_menu_tab_enum::items:
            return &item_data;
        case surroundings_menu_tab_enum::monsters:
            return &monster_data;
        case surroundings_menu_tab_enum::terfurn:
            return &terfurn_data;
        default:
            debugmsg( "invalid tab selected, defaulting to items" );
            return &item_data;
    }
}

tab_data *surroundings_menu::get_selected_data()
{
    return get_tab_data( selected_tab );
}

void surroundings_menu::select_prev()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( -1 );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_next()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( 1 );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_page_up()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( -page_scroll );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_page_down()
{
    auto_scroll = true;
    tab_data *selected = get_selected_data();
    selected->move_selection( page_scroll );
    info_scroll = cataimgui::scroll::begin;
}

void surroundings_menu::select_prev_internal()
{
    tab_data *selected = get_selected_data();
    selected->select_prev_internal();
}

void surroundings_menu::select_next_internal()
{
    tab_data *selected = get_selected_data();
    selected->select_next_internal();
}

void surroundings_menu::change_selected_tab_sorting()
{
    auto_scroll = true;
    tab_data *data = get_selected_data();
    ++data->sort_flags;
    data->apply_filter();
}

// todo: better solution for this
std::vector<std::unordered_set<std::string>> surroundings_menu::get_shown_hotkeys(
    const tab_data *tab )
{
    std::vector<std::unordered_set<std::string>> ret;
    for( const std::unordered_set<std::string> &group : tab->hotkey_groups ) {
        std::unordered_set<std::string> shown_group;
        for( const std::string &button : group ) {
            if( button == "RESET_FILTER" && !tab->has_filter() ) {
                continue;
            }
            if( tab->is_monster_tab() ) {
                const monster_tab_data *mdata = static_cast<const monster_tab_data *>( tab );
                map_entity_stack<Creature> *mstack = mdata->selected_entry;
                if( mstack ) {
                    const Creature *critter = mstack->get_selected_entity();
                    if( critter && critter->is_monster() ) {
                        std::string mon_name = critter->as_monster()->name();
                        safemode sm = get_safemode();
                        if( get_safemode().has_rule( mon_name, Creature::Attitude::ANY ) ) {
                            if( button == "SAFEMODE_BLACKLIST_ADD" ) {
                                continue;
                            }
                        } else if( button == "SAFEMODE_BLACKLIST_REMOVE" ) {
                            continue;
                        }
                    }
                    if( button == "fire" && !tab->can_fire_at_selected( you, max_gun_range ) ) {
                        continue;
                    }
                }
            }
            shown_group.emplace( button );
        }
        if( !shown_group.empty() ) {
            ret.emplace_back( shown_group );
        }
    }

    return ret;
}

void surroundings_menu::draw_hotkey_buttons( const tab_data *tab )
{
    float pos = ImGui::GetStyle().WindowPadding.x;
    float button_inner_padding = ImGui::GetStyle().FramePadding.x;
    float posy = ImGui::GetCursorPosY();
    float line_height = str_height_to_pixels( 1 ) + ImGui::GetStyle().FramePadding.y +
                        ImGui::GetStyle().ItemSpacing.y;
    for( const std::unordered_set<std::string> &group : get_shown_hotkeys( tab ) ) {
        for( const std::string &button : group ) {
            std::string buttontxt = tab->ctxt.get_button_text( button );
            float next_pos = get_text_width( buttontxt ) + button_inner_padding +
                             ImGui::GetStyle().ItemSpacing.x;

            if( pos + next_pos > str_width_to_pixels( width ) ) {
                posy += line_height;
                pos = ImGui::GetStyle().WindowPadding.x;
            }

            ImGui::SetCursorPosX( pos );
            ImGui::SetCursorPosY( posy );
            action_button( button, buttontxt );

            pos += next_pos;
        }
        pos = ImGui::GetStyle().WindowPadding.x;
        posy += line_height;
    }
}

float surroundings_menu::get_hotkey_buttons_height( const tab_data *tab )
{
    if( tab->hotkey_groups.empty() ) {
        return 0;
    }

    int lines = 0;
    for( const std::unordered_set<std::string> &group : get_shown_hotkeys( tab ) ) {
        int pos = 0;
        for( const std::string &button : group ) {
            pos += ImGui::GetStyle().FramePadding.x;

            std::string buttontxt = tab->ctxt.get_button_text( button );
            float next_pos = get_text_width( buttontxt ) + ImGui::GetStyle().FramePadding.x +
                             ImGui::GetStyle().ItemSpacing.x;

            if( pos + next_pos > str_width_to_pixels( width ) ) {
                lines++;
                pos = ImGui::GetStyle().FramePadding.x;
            }

            pos += next_pos;
        }
        lines++;
    }

    float line_height = str_height_to_pixels( 1 ) + ImGui::GetStyle().FramePadding.y +
                        ImGui::GetStyle().ItemSpacing.y;

    return lines * line_height;
}

action_id get_movement_action_from_delta( const tripoint_rel_ms &d, const iso_rotate rot )
{
    point_rel_ms xy = d.xy();
    bool iso_mode = rot == iso_rotate::yes && g->is_tileset_isometric();
#if defined(TILES)
    if( rot == iso_rotate::yes ) {
        if( render3d::camera_map_to_screen_delta( xy.x(), xy.y() ) ) {
            iso_mode = false;
        }
    }
#endif
    if( xy == point_rel_ms::north ) {
        return iso_mode ? ACTION_MOVE_FORTH_LEFT : ACTION_MOVE_FORTH;
    } else if( xy == point_rel_ms::north_east ) {
        return iso_mode ? ACTION_MOVE_FORTH : ACTION_MOVE_FORTH_RIGHT;
    } else if( xy == point_rel_ms::east ) {
        return iso_mode ? ACTION_MOVE_FORTH_RIGHT : ACTION_MOVE_RIGHT;
    } else if( xy == point_rel_ms::south_east ) {
        return iso_mode ? ACTION_MOVE_RIGHT : ACTION_MOVE_BACK_RIGHT;
    } else if( xy == point_rel_ms::south ) {
        return iso_mode ? ACTION_MOVE_BACK_RIGHT : ACTION_MOVE_BACK;
    } else if( xy == point_rel_ms::south_west ) {
        return iso_mode ? ACTION_MOVE_BACK : ACTION_MOVE_BACK_LEFT;
    } else if( xy == point_rel_ms::west ) {
        return iso_mode ? ACTION_MOVE_BACK_LEFT : ACTION_MOVE_LEFT;
    } else if( xy == point_rel_ms::north_west ) {
        return iso_mode ? ACTION_MOVE_LEFT : ACTION_MOVE_FORTH_LEFT;
    }

    if( d.z() == -1 ) {
        return ACTION_MOVE_DOWN;
    } else if( d.z() == 1 ) {
        return ACTION_MOVE_UP;
    }

    return ACTION_NULL;
}

point_rel_ms get_delta_from_movement_action( const action_id act, const iso_rotate rot )
{
    point_rel_ms delta;
    switch( act ) {
        case ACTION_MOVE_FORTH:
            delta = point_rel_ms::north;
            break;
        case ACTION_MOVE_FORTH_RIGHT:
            delta = point_rel_ms::north_east;
            break;
        case ACTION_MOVE_RIGHT:
            delta = point_rel_ms::east;
            break;
        case ACTION_MOVE_BACK_RIGHT:
            delta = point_rel_ms::south_east;
            break;
        case ACTION_MOVE_BACK:
            delta = point_rel_ms::south;
            break;
        case ACTION_MOVE_BACK_LEFT:
            delta = point_rel_ms::south_west;
            break;
        case ACTION_MOVE_LEFT:
            delta = point_rel_ms::west;
            break;
        case ACTION_MOVE_FORTH_LEFT:
            delta = point_rel_ms::north_west;
            break;
        default:
            return point_rel_ms::zero;
    }
    if( rot == iso_rotate::yes ) {
#if defined(TILES)
        if( render3d::camera_screen_to_map_delta( delta.x(), delta.y() ) ) {
            return delta;
        }
#endif
        if( g->is_tileset_isometric() ) {
            switch( act ) {
                case ACTION_MOVE_FORTH:
                    return point_rel_ms::north_east;
                case ACTION_MOVE_FORTH_RIGHT:
                    return point_rel_ms::east;
                case ACTION_MOVE_RIGHT:
                    return point_rel_ms::south_east;
                case ACTION_MOVE_BACK_RIGHT:
                    return point_rel_ms::south;
                case ACTION_MOVE_BACK:
                    return point_rel_ms::south_west;
                case ACTION_MOVE_BACK_LEFT:
                    return point_rel_ms::west;
                case ACTION_MOVE_LEFT:
                    return point_rel_ms::north_west;
                case ACTION_MOVE_FORTH_LEFT:
                    return point_rel_ms::north;
                default:
                    break;
            }
        }
    }
    return delta;
}

#if defined(__ANDROID__)
static bool dangerous_menu_action( const int action )
{
    return action == ACTION_QUICKLOAD || action == ACTION_QUIT_TO_SNAPSHOT ||
           action == ACTION_SUICIDE;
}
#endif

static int query_action_menu_entries( const std::string &title,
                                      const std::vector<uilist_entry> &entries,
                                      const std::string &hud_scene_id = std::string(),
                                      const std::string &hud_scene_title = std::string() )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> imgui_entries;
        imgui_entries.reserve( entries.size() );
        for( const uilist_entry &entry : entries ) {
            imgui_entries.push_back( { entry.txt, entry.desc, entry.enabled,
                                       dangerous_menu_action( entry.retval ) } );
        }
        const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                title, imgui_entries, std::string(), 0,
                                                hud_scene_id, hud_scene_title );
        return selected ? entries[*selected].retval : -1;
    }
#endif
    ( void )hud_scene_id;
    ( void )hud_scene_title;
    uilist menu;
    menu.settext( title );
    menu.entries = entries;
    menu.query();
    return menu.ret;
}

action_id handle_interact( map &here, const tripoint_bub_ms &pos )
{
    const input_context ctxt = get_default_mode_input_context();

    std::vector<action_id> valid_actions;
    static const std::vector<action_id> check_actions = {
        ACTION_EXAMINE,
        ACTION_PICKUP,
        ACTION_OPEN,
        ACTION_CLOSE,
        ACTION_BUTCHER,
        ACTION_CHAT,
        ACTION_MOVE_UP,
        ACTION_MOVE_DOWN
    };

    for( action_id act : check_actions ) {
        if( can_interact_at( act, here, pos ) ) {
            valid_actions.push_back( act );
        }
    }

    if( valid_actions.empty() ) {
        return ACTION_NULL;
    }

    if( valid_actions.size() == 1 ) {
        return valid_actions.front();
    }

    std::vector<uilist_entry> entries;
    entries.reserve( valid_actions.size() );
    for( action_id act : valid_actions ) {
        entries.emplace_back( act, true, hotkey_for_action( act, 1 ),
                              ctxt.get_action_name( action_ident( act ) ) );
    }

    const int selected = query_action_menu_entries(
                             _( "Actions for this tile" ), entries,
                             "gameplay.interact", _( "Actions for this tile" ) );
    if( selected < 0 ) {
        return ACTION_NULL;
    }

    return static_cast<action_id>( selected );
}

action_id handle_action_menu( map &here )
{
    const input_context ctxt = get_default_mode_input_context();
    std::string catgname;
    const auto category_name = []( const std::string & category_id ) -> std::string {
        if( category_id == "look" )
        {
            return _( "Look" );
        }
        if( category_id == "interact" )
        {
            return _( "Interact" );
        }
        if( category_id == "inventory" )
        {
            return _( "Inventory" );
        }
        if( category_id == "combat" )
        {
            return _( "Combat" );
        }
        if( category_id == "craft" )
        {
            return _( "Craft" );
        }
        if( category_id == "info" )
        {
            return _( "Info" );
        }
        if( category_id == "misc" )
        {
            return _( "Misc" );
        }
        if( category_id == "debug" )
        {
            return _( "Debug" );
        }
        return category_id;
    };

#define REGISTER_ACTION( name ) entries.emplace_back( name, true, hotkey_for_action( name, 1 ), \
        ctxt.get_action_name( action_ident( name ) ) );
#define REGISTER_CATEGORY( id )  categories_by_int[last_category] = id; \
    catgname = category_name( id ); \
    catgname += "…"; \
    entries.emplace_back( last_category, true, -1, catgname ); \
    last_category++;

    std::map<action_id, int> action_weightings;

    Character &player_character = get_player_character();
    if( !ccb::domains::character::get_hostile_creatures( player_character,  MAX_VIEW_DISTANCE ).empty() ) {
        if( !player_character.body_state().controlling_vehicle ) {
            action_weightings[ACTION_CYCLE_MOVE] = 400;
            action_weightings[ACTION_CYCLE_MOVE_REVERSE] = 400;
        }
        const item_location weapon = player_character.get_wielded_item();
        if( weapon && ( weapon->is_gun() || is_sling_launcher( *weapon ) ||
                        weapon->has_flag( flag_REACH_ATTACK ) ) ) {
            action_weightings[ACTION_FIRE] = 350;
        }
    }

    if( player_character.is_running() ) {
        action_weightings[ACTION_TOGGLE_RUN] = 300;
    }
    if( player_character.is_crouching() ) {
        action_weightings[ACTION_TOGGLE_CROUCH] = 300;
    }
    if( player_character.is_prone() ) {
        action_weightings[ACTION_TOGGLE_PRONE] = 300;
    }

    if( here.veh_at( player_character.pos_bub() ) ) {
        action_weightings[ACTION_CONTROL_VEHICLE] = 300;
    }

    for( const tripoint_bub_ms &pos : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
        if( pos != player_character.pos_bub() ) {
            if( can_interact_at( ACTION_OPEN, here, pos ) ) {
                action_weightings[ACTION_OPEN] = 200;
            }
            if( can_interact_at( ACTION_CLOSE, here, pos ) ) {
                action_weightings[ACTION_CLOSE] = 200;
            }
            if( can_interact_at( ACTION_EXAMINE, here, pos ) ) {
                action_weightings[ACTION_EXAMINE] = 200;
            }
        } else {
            if( can_interact_at( ACTION_BUTCHER, here, pos ) ) {
                action_weightings[ACTION_BUTCHER] = 200;
            }
            if( can_interact_at( ACTION_MOVE_UP, here, pos ) ) {
                action_weightings[ACTION_MOVE_UP] = 200;
            }
            if( can_interact_at( ACTION_MOVE_DOWN, here, pos ) ) {
                action_weightings[ACTION_MOVE_DOWN] = 200;
            }
        }
    }

    if( player_character.inventory_state().hauling ) {
        action_weightings[ACTION_HAUL_TOGGLE] = 300;
    }

    std::vector<std::pair<action_id, int>> sorted_pairs;
    std::copy( action_weightings.begin(), action_weightings.end(),
               std::back_inserter<std::vector<std::pair<action_id, int>>>( sorted_pairs ) );
    std::reverse( sorted_pairs.begin(), sorted_pairs.end() );

    std::string category = "back";

    while( true ) {
        std::vector<uilist_entry> entries;
        uilist_entry *entry;
        std::map<int, std::string> categories_by_int;
        int last_category = NUM_ACTIONS + 1;

        if( category == "back" ) {
            for( auto it = sorted_pairs.begin(); it != sorted_pairs.end(); ++it ) {
                if( it->second >= 200 ) {
                    REGISTER_ACTION( it->first );
                }
            }

            std::set<std::string> registered_categories;
            const auto register_category = [&]( const std::string & category_id ) {
                if( registered_categories.insert( category_id ).second ) {
                    REGISTER_CATEGORY( category_id );
                }
            };
            register_category( "look" );
            register_category( "interact" );
            register_category( "inventory" );
            register_category( "combat" );
            register_category( "craft" );
            register_category( "info" );
            register_category( "misc" );
            if( hotkey_for_action( ACTION_QUICKSAVE, 1 ).has_value() ) {
                REGISTER_ACTION( ACTION_QUICKSAVE );
            }
            REGISTER_ACTION( ACTION_SAVE );
            if( hotkey_for_action( ACTION_QUICKLOAD, 1 ).has_value() ) {
                REGISTER_ACTION( ACTION_QUICKLOAD );
            }
            if( hotkey_for_action( ACTION_SUICIDE, 1 ).has_value() ) {
                REGISTER_ACTION( ACTION_SUICIDE );
            }
            REGISTER_ACTION( ACTION_HELP );
            if( ( entry = &entries.back() ) ) {
                entry->txt += "…";
            }
            if( hotkey_for_action( ACTION_DEBUG, 1 ).has_value() ) {
                register_category( "debug" );
                if( ( entry = &entries.back() ) ) {
                    entry->hotkey = hotkey_for_action( ACTION_DEBUG, 1 );
                }
            }
        } else if( category == "look" ) {
            REGISTER_ACTION( ACTION_LOOK );
            REGISTER_ACTION( ACTION_PEEK );
            REGISTER_ACTION( ACTION_LIST_ITEMS );
            REGISTER_ACTION( ACTION_ZONES );
            REGISTER_ACTION( ACTION_MAP );
            REGISTER_ACTION( ACTION_SKY );
        } else if( category == "inventory" ) {
            REGISTER_ACTION( ACTION_INVENTORY );
            REGISTER_ACTION( ACTION_ADVANCEDINV );
            REGISTER_ACTION( ACTION_SORT_ARMOR );
            REGISTER_ACTION( ACTION_DIR_DROP );
            REGISTER_ACTION( ACTION_INSERT_ITEM );
            REGISTER_ACTION( ACTION_UNLOAD_CONTAINER );
            REGISTER_ACTION( ACTION_DROP );
            REGISTER_ACTION( ACTION_COMPARE );
            REGISTER_ACTION( ACTION_ORGANIZE );
            REGISTER_ACTION( ACTION_USE );
            REGISTER_ACTION( ACTION_WEAR );
            REGISTER_ACTION( ACTION_TAKE_OFF );
            REGISTER_ACTION( ACTION_EAT );
            REGISTER_ACTION( ACTION_OPEN_CONSUME );
            REGISTER_ACTION( ACTION_READ );
            REGISTER_ACTION( ACTION_WIELD );
            REGISTER_ACTION( ACTION_UNLOAD );
        } else if( category == "debug" ) {
            REGISTER_ACTION( ACTION_DEBUG );
            if( ( entry = &entries.back() ) ) {
                entry->txt += "…";
            }
#if !defined(TILES)
            REGISTER_ACTION( ACTION_TOGGLE_FULLSCREEN );
#endif
#if defined(TILES)
            REGISTER_ACTION( ACTION_TOGGLE_PIXEL_MINIMAP );
            REGISTER_ACTION( ACTION_RELOAD_TILESET );
            REGISTER_ACTION( ACTION_TOGGLE_PREVENT_OCCLUSION );
#endif // TILES
            REGISTER_ACTION( ACTION_TOGGLE_PANEL_ADM );
            REGISTER_ACTION( ACTION_DISPLAY_SCENT );
            REGISTER_ACTION( ACTION_DISPLAY_SCENT_TYPE );
            REGISTER_ACTION( ACTION_DISPLAY_TEMPERATURE );
            REGISTER_ACTION( ACTION_DISPLAY_SNOW_DEPTH );
            REGISTER_ACTION( ACTION_DISPLAY_VEHICLE_AI );
            REGISTER_ACTION( ACTION_DISPLAY_VISIBILITY );
            REGISTER_ACTION( ACTION_DISPLAY_LIGHTING );
            REGISTER_ACTION( ACTION_DISPLAY_TRANSPARENCY );
            REGISTER_ACTION( ACTION_DISPLAY_RADIATION );
            REGISTER_ACTION( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL );
            REGISTER_ACTION( ACTION_TOGGLE_DEBUG_MODE );
        } else if( category == "interact" ) {
            REGISTER_ACTION( ACTION_EXAMINE );
            REGISTER_ACTION( ACTION_EXAMINE_AND_PICKUP );
            REGISTER_ACTION( ACTION_SMASH );
            REGISTER_ACTION( ACTION_MOVE_DOWN );
            REGISTER_ACTION( ACTION_MOVE_UP );
            REGISTER_ACTION( ACTION_OPEN );
            REGISTER_ACTION( ACTION_CLOSE );
            REGISTER_ACTION( ACTION_CHAT );
            REGISTER_ACTION( ACTION_PICKUP );
            REGISTER_ACTION( ACTION_PICKUP_ALL );
            REGISTER_ACTION( ACTION_GRAB );
            REGISTER_ACTION( ACTION_HAUL );
            REGISTER_ACTION( ACTION_HAUL_TOGGLE );
            REGISTER_ACTION( ACTION_BUTCHER );
            REGISTER_ACTION( ACTION_LOOT );
        } else if( category == "combat" ) {
            REGISTER_ACTION( ACTION_CYCLE_MOVE );
            REGISTER_ACTION( ACTION_RESET_MOVE );
            REGISTER_ACTION( ACTION_TOGGLE_RUN );
            REGISTER_ACTION( ACTION_TOGGLE_CROUCH );
            REGISTER_ACTION( ACTION_TOGGLE_PRONE );
            REGISTER_ACTION( ACTION_OPEN_MOVEMENT );
            REGISTER_ACTION( ACTION_FIRE );
            REGISTER_ACTION( ACTION_RELOAD_ITEM );
            REGISTER_ACTION( ACTION_RELOAD_WEAPON );
            REGISTER_ACTION( ACTION_RELOAD_WIELDED );
            REGISTER_ACTION( ACTION_CAST_SPELL );
            REGISTER_ACTION( ACTION_RECAST_SPELL );
            REGISTER_ACTION( ACTION_SELECT_FIRE_MODE );
            REGISTER_ACTION( ACTION_SELECT_DEFAULT_AMMO );
            REGISTER_ACTION( ACTION_THROW );
            REGISTER_ACTION( ACTION_THROW_WIELDED );
            REGISTER_ACTION( ACTION_FIRE_BURST );
            REGISTER_ACTION( ACTION_FIRE_SWEEP );
            REGISTER_ACTION( ACTION_PICK_STYLE );
            REGISTER_ACTION( ACTION_ACTIVE_TECHNIQUE );
            REGISTER_ACTION( ACTION_TOGGLE_AUTO_TRAVEL_MODE );
            REGISTER_ACTION( ACTION_TOGGLE_SAFEMODE );
            REGISTER_ACTION( ACTION_TOGGLE_AUTOSAFE );
            REGISTER_ACTION( ACTION_IGNORE_ENEMY );
            REGISTER_ACTION( ACTION_TOGGLE_AUTO_FEATURES );
            REGISTER_ACTION( ACTION_TOGGLE_AUTO_PULP_BUTCHER );
            REGISTER_ACTION( ACTION_TOGGLE_AUTO_MINING );
            REGISTER_ACTION( ACTION_TOGGLE_AUTO_FORAGING );
        } else if( category == "craft" ) {
            REGISTER_ACTION( ACTION_CRAFT );
            REGISTER_ACTION( ACTION_RECRAFT );
            REGISTER_ACTION( ACTION_LONGCRAFT );
            REGISTER_ACTION( ACTION_CONSTRUCT );
            REGISTER_ACTION( ACTION_DISASSEMBLE );
        } else if( category == "info" ) {
            REGISTER_ACTION( ACTION_PL_INFO );
            REGISTER_ACTION( ACTION_MISSIONS );
            REGISTER_ACTION( ACTION_FACTIONS );
            REGISTER_ACTION( ACTION_MORALE );
            REGISTER_ACTION( ACTION_MEDICAL );
            REGISTER_ACTION( ACTION_BODYSTATUS );
            REGISTER_ACTION( ACTION_MESSAGES );
            REGISTER_ACTION( ACTION_DIARY );
        } else if( category == "misc" ) {
            REGISTER_ACTION( ACTION_WAIT );
            REGISTER_ACTION( ACTION_SLEEP );
            REGISTER_ACTION( ACTION_WORKOUT );
            REGISTER_ACTION( ACTION_BIONICS );
            REGISTER_ACTION( ACTION_MUTATIONS );
            REGISTER_ACTION( ACTION_CONTROL_VEHICLE );
            REGISTER_ACTION( ACTION_VEHICLE_TURNING_ASSIST );
            REGISTER_ACTION( ACTION_VEHICLE_GUIDANCE );
            REGISTER_ACTION( ACTION_ITEMACTION );
            REGISTER_ACTION( ACTION_TOGGLE_THIEF_MODE );
#if defined(TILES)
            if( use_tiles ) {
                REGISTER_ACTION( ACTION_ZOOM_OUT );
                REGISTER_ACTION( ACTION_ZOOM_IN );
            }
#endif
        }

        if( category != "back" ) {
            std::string msg = _( "Back" );
            msg += "…";
            entries.emplace_back( 2 * NUM_ACTIONS, true,
                                  hotkey_for_action( ACTION_ACTIONMENU, 1 ), msg );
        }

        std::string title = _( "Actions" );
        if( category != "back" ) {
            catgname = uppercase_first_letter( category_name( category ) );
            title += ": " + catgname;
        }

        const int selection = query_action_menu_entries(
                                  title, entries, "gameplay.action_menu", _( "Actions" ) );

        if( selection < 0 || selection == NUM_ACTIONS ) {
            return ACTION_NULL;
        } else if( selection == 2 * NUM_ACTIONS ) {
            if( category != "back" ) {
                category = "back";
            } else {
                return ACTION_NULL;
            }
        } else if( selection > NUM_ACTIONS ) {
            category = categories_by_int[selection];
        } else {
            return static_cast<action_id>( selection );
        }
    }

#undef REGISTER_ACTION
#undef REGISTER_CATEGORY
}

action_id handle_main_menu()
{
    const input_context ctxt = get_default_mode_input_context();
    std::vector<uilist_entry> entries;

    const auto REGISTER_ACTION = [&]( action_id name, std::optional<char> kb = std::nullopt ) {
        std::optional<input_event> hotkey = hotkey_for_action( name, 1 );
        if( hotkey.has_value() || !kb.has_value() ) {
            entries.emplace_back( name, true, hotkey, ctxt.get_action_name( action_ident( name ) ) );
        } else {
            entries.emplace_back( name, true, kb.value(), ctxt.get_action_name( action_ident( name ) ) );
        }
    };

    REGISTER_ACTION( ACTION_HELP );

    entries.emplace_back( ACTION_KEYBINDINGS, true, std::nullopt,
                          ctxt.get_action_name( action_ident( ACTION_KEYBINDINGS ) ) );

    REGISTER_ACTION( ACTION_OPTIONS );
    REGISTER_ACTION( ACTION_TOGGLE_PANEL_ADM );
    REGISTER_ACTION( ACTION_AUTOPICKUP );
    REGISTER_ACTION( ACTION_AUTONOTES );
    REGISTER_ACTION( ACTION_SAFEMODE );
    REGISTER_ACTION( ACTION_DISTRACTION_MANAGER );
    REGISTER_ACTION( ACTION_COLOR );
    REGISTER_ACTION( ACTION_WORLD_MODS );
#ifdef MP_ENABLED
    if( !cata_mp::is_client_mode() && !cata_mp::is_server_mode() ) {
        REGISTER_ACTION( ACTION_COOP_SESSION );
    }
#endif
    REGISTER_ACTION( ACTION_ACTIONMENU );
#if defined(__ANDROID__)
    entries.emplace_back( ACTION_MANAGE_ANDROID_EXTRA_BUTTONS, true, std::nullopt,
                          android_ui_mode::is_new_ui_build() ?
                          _( "Customize Android HUD" ) : _( "Manage extra buttons" ) );
#endif
    REGISTER_ACTION( ACTION_QUICKSAVE );
    REGISTER_ACTION( ACTION_SAVE );
    REGISTER_ACTION( ACTION_SNAPSHOT_MENU );
    REGISTER_ACTION( ACTION_QUIT_TO_SNAPSHOT );
    if( hotkey_for_action( ACTION_DEBUG, 1, false ).has_value() ) {
        REGISTER_ACTION( ACTION_DEBUG, 'D' );
    }
    REGISTER_ACTION( ACTION_QUICKLOAD );

    entries.emplace_back( ACTION_EXPORT_BUG_REPORT_ARCHIVE, true, 'd',
                          _( "Export save archive for github bug report" ) );

    const int selection = query_action_menu_entries(
                              _( "MAIN MENU" ), entries,
                              "gameplay.main_menu", _( "MAIN MENU" ) );

    if( selection < 0 || selection >= NUM_ACTIONS ) {
        return ACTION_NULL;
    } else {
        return static_cast<action_id>( selection );
    }
}

std::optional<tripoint_rel_ms> choose_direction( const std::string &message,
        const bool allow_vertical, const bool allow_mouse, const int timeout,
        const std::function<std::pair<bool, std::optional<tripoint_rel_ms>>(
            const input_context &ctxt, const std::string &action )> &action_cb )
{
    input_context ctxt( "DEFAULTMODE", keyboard_mode::keycode );
    if( timeout >= 0 ) {
        ctxt.set_timeout( timeout );
    }
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "pause" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( allow_vertical ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    if( allow_mouse ) {
        ctxt.register_action( "COORDINATE" );
        ctxt.register_action( "MOUSE_MOVE" );
        ctxt.register_action( "SELECT" );
    }

    static_popup popup;
    popup.message( allow_mouse
                   ? _( "%s (Direction button or mouse)" )
                   : _( "%s (Direction button)" ), message ).on_top( true );

    temp_hide_advanced_inv();
    std::string action;
    bool done = false;
    do {
        ui_manager::redraw();
        action = ctxt.handle_input();
        if( std::optional<tripoint_rel_ms> vec = ctxt.get_direction_rel_ms( action ) ) {
            FacingDirection &facing = get_player_character().facing;
            if( vec->x() > 0 ) {
                facing = FacingDirection::RIGHT;
            } else if( vec->x() < 0 ) {
                facing = FacingDirection::LEFT;
            }
            return vec;
        } else if( action == "pause" ) {
            return tripoint_rel_ms::zero;
        } else if( action == "LEVEL_UP" ) {
            return tripoint_rel_ms::above;
        } else if( action == "LEVEL_DOWN" ) {
            return tripoint_rel_ms::below;
        } else if( action == "QUIT" ) {
            done = true;
        }
        if( !done && action_cb ) {
            const std::pair<bool, std::optional<tripoint_rel_ms>> ret = action_cb( ctxt, action );
            done = ret.first;
            if( done && ret.second.has_value()
                && ret.second->x() <= 1 && ret.second->x() >= -1
                && ret.second->y() <= 1 && ret.second->y() >= -1 && ( allow_vertical
                        ? ret.second->z() <= 1 && ret.second->z() >= -1 : ret.second->z() == 0 ) ) {
                return ret.second;
            }
        }
    } while( !done );

    add_msg( _( "Never mind." ) );
    return std::nullopt;
}

std::optional<tripoint_bub_ms> choose_adjacent( const std::string &message,
        const bool allow_vertical )
{
    return choose_adjacent( get_player_character().pos_bub(), message, allow_vertical );
}

std::optional<tripoint_bub_ms> choose_adjacent( const tripoint_bub_ms &pos,
        const std::string &message, bool allow_vertical, int timeout,
        const std::function<std::pair<bool, std::optional<tripoint_bub_ms>>(
            const input_context &ctxt, const std::string &action )> &action_cb )
{
    const std::optional<tripoint_rel_ms> dir = choose_direction(
            message, allow_vertical, true, timeout,
    [&]( const input_context & ctxt, const std::string & action ) {
        if( action == "SELECT" ) {
            const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates(
                    game_windows( *g ).w_terrain, g->ter_view_p.raw().xy(), true );
            if( mouse_pos ) {
                const tripoint_rel_ms vec = *mouse_pos - pos;
                if( vec.x() >= -1 && vec.x() <= 1
                    && vec.y() >= -1 && vec.y() <= 1
                    && ( allow_vertical ? vec.z() >= -1 && vec.y() <= 1 : vec.z() == 0 ) ) {
                    return std::pair<bool, std::optional<tripoint_rel_ms>>( true, vec );
                }
            }
        }
        if( action_cb ) {
            const std::pair<bool, std::optional<tripoint_bub_ms>> ret = action_cb( ctxt, action );
            if( ret.second.has_value() ) {
                return std::pair<bool, std::optional<tripoint_rel_ms>>( ret.first, *ret.second - pos );
            } else {
                return std::pair<bool, std::optional<tripoint_rel_ms>>( ret.first, std::nullopt );
            }
        }
        return std::pair<bool, std::optional<tripoint_rel_ms>>( false, std::nullopt );
    } );
    if( dir ) {
        return pos + *dir;
    } else {
        return std::nullopt;
    }
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const std::string &message,
        const std::string &failure_message, const action_id action,
        const bool allow_vertical, const bool allow_autoselect )
{
    const std::function<bool( const tripoint_bub_ms & )> f = [&action,
        &here]( const tripoint_bub_ms & p ) {
        return can_interact_at( action, here, p );
    };
    return choose_adjacent_highlight( here, message, failure_message, f, allow_vertical,
                                      allow_autoselect );
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const std::string &message,
        const std::string &failure_message, const std::function<bool( const tripoint_bub_ms & )> &allowed,
        const bool allow_vertical, const bool allow_autoselect )
{
    return choose_adjacent_highlight( here, get_avatar().pos_bub( here ), message, failure_message,
                                      allowed,
                                      allow_vertical, allow_autoselect );
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const tripoint_bub_ms &pos,
        const std::string &message,
        const std::string &failure_message, const std::function<bool( const tripoint_bub_ms & )> &allowed,
        bool allow_vertical, bool allow_autoselect )
{
    std::vector<tripoint_bub_ms> valid;
    if( allowed ) {
        for( const tripoint_bub_ms &pos : here.points_in_radius( pos, 1 ) ) {
            if( allowed( pos ) ) {
                valid.emplace_back( pos );
            }
        }
    }

    const bool auto_select = allow_autoselect && get_option<bool>( "AUTOSELECT_SINGLE_VALID_TARGET" );
    if( valid.empty() && auto_select ) {
        add_msg( failure_message );
        return std::nullopt;
    } else if( valid.size() == 1 && auto_select ) {
        return valid.back();
    }

    shared_ptr_fast<game::draw_callback_t> hilite_cb;
    if( !valid.empty() ) {
        hilite_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            for( const tripoint_bub_ms &pos : valid ) {
                map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, pos, drawsq_params().highlight( true ) );
            }
        } );
        g->add_draw_callback( hilite_cb );
    }

    const std::optional<tripoint_bub_ms> chosen = choose_adjacent( pos, message, allow_vertical );
    if( std::find( valid.begin(), valid.end(), chosen ) != valid.end() ) {
        return chosen;
    }

    return std::nullopt;
}
