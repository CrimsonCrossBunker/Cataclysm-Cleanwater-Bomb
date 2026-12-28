#include "legacy_frontends/menus/surroundings_menu.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/creature.h"
#include "domains/items/item_search.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_entity_stack.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/output_text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/uistate.h"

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
    std::vector<Creature *> mons = ccb::domains::character::get_visible_creatures( you, radius );

    for( Creature *mon : mons ) {
        tripoint_rel_ms pos = mon->pos_bub() - ccb::domains::maps::observer_position( get_map(), you );
        map_entity_stack<Creature> mstack( mon, pos );
        monsters.push_back( mstack );
    }
    for( map_entity_stack<Creature> &mon : monsters ) {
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

    std::copy_if( monster_list.begin(), monster_list.end(), std::back_inserter( filtered_list ),
    [filter_function]( const map_entity_stack<Creature> *monster_stack ) {
        return filter_function( *monster_stack->get_selected_entity() );
    } );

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
    if( selected_entry ) {
        selected_entry->select_prev();
    }
}

void monster_tab_data::select_next_internal()
{
    if( selected_entry ) {
        selected_entry->select_next();
    }
}

void monster_tab_data::move_selection( const int amount )
{
    surroundings_move_selection( *this, amount );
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
                                    const map_data_common_t *terfurn,
                                    const tripoint_rel_ms &relative_pos )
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

    tripoint_bub_ms pos = ccb::domains::maps::observer_position( m, you );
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
        std::sort( terfurns[elem].entities.begin(), terfurns[elem].entities.end(),
        []( const auto & lhs, const auto & rhs ) {
            return rl_dist( tripoint_rel_ms(), lhs.pos ) < rl_dist( tripoint_rel_ms(), rhs.pos );
        } );
        terfurn_list.push_back( &terfurns[elem] );
    }

    std::sort( terfurn_list.begin(), terfurn_list.end(),
               []( const map_entity_stack<map_data_common_t> *lhs,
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
    std::copy_if( terfurn_list.begin(), terfurn_list.end(), std::back_inserter( filtered_list ),
    [filter_function]( const map_entity_stack<map_data_common_t> *terfurn_stack ) {
        return filter_function( *terfurn_stack->get_selected_entity() );
    } );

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
    if( selected_entry ) {
        selected_entry->select_prev();
    }
}

void terfurn_tab_data::select_next_internal()
{
    if( selected_entry ) {
        selected_entry->select_next();
    }
}

void terfurn_tab_data::move_selection( const int amount )
{
    surroundings_move_selection( *this, amount );
}

void terfurn_tab_data::set_filter_active( bool active ) const
{
    uistate.list_terfurn_filter_active = active;
}
