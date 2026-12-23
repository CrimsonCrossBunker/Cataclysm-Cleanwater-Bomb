#include "legacy_frontends/menus/container_tidy_ui.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/game/worldfactory.h"
#include "domains/items/container_tidying.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/type_id.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

using ccb::domains::items::tidy_choices;
using ccb::domains::items::tidy_preferences;
using ccb::domains::items::tidy_report;
using ccb::domains::items::tidy_scope;
using ccb::domains::items::tidy_settings;

std::string scope_label( tidy_scope scope )
{
    switch( scope ) {
        case tidy_scope::carried:
            return _( "Carried containers only" );
        case tidy_scope::around:
            return _( "Surrounding 3x3 map squares only" );
        case tidy_scope::carried_and_around:
            return _( "Carried containers and surrounding 3x3 map squares" );
    }
    return _( "Carried containers only" );
}

tidy_scope next_scope( tidy_scope scope )
{
    switch( scope ) {
        case tidy_scope::carried:
            return tidy_scope::around;
        case tidy_scope::around:
            return tidy_scope::carried_and_around;
        case tidy_scope::carried_and_around:
            return tidy_scope::carried;
    }
    return tidy_scope::carried;
}

bool persist( const WORLD &world, const tidy_settings &settings )
{
    return ccb::domains::items::save_tidy_settings(
               ( world.folder_path() / "container_tidy.txt" ).get_unrelative_path(), settings );
}

std::vector<itype_id> sorted_names( const std::vector<itype_id> &ids )
{
    std::vector<itype_id> sorted = ids;
    std::sort( sorted.begin(), sorted.end(), []( const itype_id & lhs, const itype_id & rhs ) {
        return lhs->nname( 1 ) < rhs->nname( 1 );
    } );
    return sorted;
}

bool choose_type( const std::string &title, const std::vector<itype_id> &ids, itype_id &chosen )
{
    if( ids.empty() ) {
        return false;
    }
    uilist picker;
    picker.title = title;
    picker.desc_enabled = true;
    for( std::size_t index = 0; index < ids.size(); ++index ) {
        picker.addentry( static_cast<int>( index ), true, 0, ids[index]->nname( 1 ) );
    }
    picker.query();
    if( picker.ret < 0 || static_cast<std::size_t>( picker.ret ) >= ids.size() ) {
        return false;
    }
    chosen = ids[static_cast<std::size_t>( picker.ret )];
    return true;
}

void add_rule( Character &who, const tidy_choices &choices, tidy_settings &settings )
{
    itype_id item_type;
    if( !choose_type( _( "Choose an item to store by preference" ),
                      sorted_names( choices.items ), item_type ) ) {
        return;
    }
    itype_id container_type;
    if( !choose_type( _( "Choose its preferred container type" ),
                      sorted_names( choices.containers ), container_type ) ) {
        return;
    }
    settings.preferences.assign( item_type, container_type );
    if( WORLD *world = world_generator ? world_generator->current_world : nullptr ) {
        if( !persist( *world, settings ) ) {
            who.add_msg_if_player( m_bad, _( "Could not save container tidy preferences." ) );
        }
    }
}

void remove_rule( Character &who, const itype_id &item_type, tidy_settings &settings )
{
    settings.preferences.erase( item_type );
    if( WORLD *world = world_generator ? world_generator->current_world : nullptr ) {
        if( !persist( *world, settings ) ) {
            who.add_msg_if_player( m_bad, _( "Could not save container tidy preferences." ) );
        }
    }
}

} // namespace

void tidy_containers_interactive( Character &who, map &here )
{
    const tidy_settings defaults;
    const tidy_settings *settings = &defaults;
    if( WORLD *world = world_generator ? world_generator->current_world : nullptr ) {
        settings = &world->container_tidy;
    }
    const tidy_report report = ccb::domains::items::tidy_reachable_containers(
                                   who, here, settings->scope, settings->preferences );
    if( report.transfers == 0 ) {
        who.add_msg_if_player( m_info, _( "Nothing can be tidied." ) );
        return;
    }
    who.mod_moves( -report.moves_spent );
    who.add_msg_if_player( m_good,
                           _( "Tidied %1$d stacks (%2$d charges) and emptied %3$d containers." ),
                           report.transfers, report.transferred, report.emptied_containers );
}

void tidy_container_rules_interactive( Character &who, map &here )
{
    constexpr int scope_choice = 1;
    constexpr int add_choice = 2;
    constexpr int rule_choice_base = 100;
    WORLD *world = world_generator ? world_generator->current_world : nullptr;
    if( world == nullptr ) {
        who.add_msg_if_player( m_info, _( "Container tidy preferences need an active world." ) );
        return;
    }
    tidy_settings &settings = world->container_tidy;
    settings.preferences.discard_invalid();
    while( true ) {
        const tidy_choices choices = ccb::domains::items::reachable_tidy_choices(
                                         who, here, settings.scope );
        uilist menu;
        menu.title = _( "Container tidy preferences" );
        menu.desc_enabled = true;
        menu.addentry_desc( scope_choice, true, 's',
                            string_format( _( "Scope: %s" ), scope_label( settings.scope ) ),
                            _( "Choose which reachable containers one-key tidying may use." ) );
        menu.addentry_desc( add_choice, !choices.items.empty() && !choices.containers.empty(), 'a',
                            _( "Add or replace a container preference" ),
                            _( "Pick an item currently held in reachable containers and the container type that should hold it." ) );
        std::vector<itype_id> rules;
        for( const auto &rule : settings.preferences.preferred_container ) {
            rules.push_back( rule.first );
        }
        for( std::size_t index = 0; index < rules.size(); ++index ) {
            const itype_id &item_type = rules[index];
            const itype_id target = settings.preferences.target_for( item_type );
            menu.addentry_desc( rule_choice_base + static_cast<int>( index ), true, 0,
                                string_format( _( "%s -> %s" ), item_type->nname( 1 ), target->nname( 1 ) ),
                                _( "Select to remove this preference (confirmation required)." ) );
        }
        menu.addentry( 0, true, 'q', _( "Close" ) );
        menu.query();
        if( menu.ret == scope_choice ) {
            settings.scope = next_scope( settings.scope );
            if( !persist( *world, settings ) ) {
                who.add_msg_if_player( m_bad, _( "Could not save container tidy preferences." ) );
            }
        } else if( menu.ret == add_choice ) {
            add_rule( who, choices, settings );
        } else if( menu.ret >= rule_choice_base &&
                   static_cast<std::size_t>( menu.ret - rule_choice_base ) < rules.size() ) {
            const itype_id &item_type = rules[static_cast<std::size_t>( menu.ret - rule_choice_base )];
            const itype_id target = settings.preferences.target_for( item_type );
            if( query_yn( _( "Remove the container tidy preference %s -> %s?" ),
                          item_type->nname( 1 ), target->nname( 1 ) ) ) {
                remove_rule( who, item_type, settings );
            }
        } else {
            return;
        }
    }
}

} // namespace ccb::legacy_frontends::menus
