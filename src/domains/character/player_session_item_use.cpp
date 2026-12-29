#include "domains/character/character.h"

#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "domains/items/flag.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "protocol/command.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/choice_session.h"

namespace
{
bool invoke_lua_item_use( Character &who, item *used, const tripoint_bub_ms &pt,
                          int pre_obtain_moves )
{
    const character_action_guard lifetime( who );
    if( !lifetime || used == nullptr ||
        !ccb::sim::scripting::domain_script_port( who.world() ).has_platform_item_use_handler(
            used->typeId().str() ) ) {
        return false;
    }
    if( used->is_broken() ) {
        who.add_msg_if_player( m_bad, _( "Your %s was broken and won't turn on." ), used->tname() );
        if( pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    if( !ccb::domains::items::ammo_sufficient( *used, &who ) ) {
        if( pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    map &here = who.active_map();
    const auto context = here.get_context_reference();
    const auto used_reference = used->get_safe_reference();
    const std::uint64_t activity_generation = who.mind().activity.identity_generation();
    const std::optional<int> result =
        ccb::sim::scripting::domain_script_port( who.world() ).invoke_platform_item_use_handler(
            &who, *used, &here, ccb::sim::scripting::to_domain_point3( pt ) );
    if( !lifetime || !context ) {
        return false;
    }
    if( !result ) {
        if( who.mind().activity.identity_generation() == activity_generation &&
            pre_obtain_moves >= 0 ) {
            who.set_moves( pre_obtain_moves );
        }
        return false;
    }
    item *actually_used = used_reference.get();
    if( result.value() <= 0 || actually_used == nullptr ) {
        return false;
    }
    ccb::domains::items::activation_consume( *actually_used, result.value(), pt, &who );
    actually_used = used_reference.get();
    if( actually_used != nullptr &&
        ( actually_used->has_flag( flag_SINGLE_USE ) ||
          ccb::domains::items::is_bionic( *actually_used ) ) ) {
        if( actually_used->count_by_charges() && actually_used->charges > 1 ) {
            actually_used->charges -= 1;
        } else {
            who.i_rem( actually_used );
        }
        return true;
    }
    return false;
}
} // namespace

bool Character::invoke_item( item *used )
{
    return invoke_item( used, pos_bub() );
}

bool Character::invoke_item( item *used, const tripoint_bub_ms &pt,
                             int pre_obtain_moves )
{
    if( used == nullptr ) {
        return false;
    }
    const std::map<std::string, use_function> &use_methods = used->type->use_methods;
    const int num_methods = use_methods.size();

    const bool has_relic = ccb::domains::items::has_relic_activation( *used ) &&
                           ccb::domains::items::can_use_relic( *used, *this );
    const bool has_lua_use =
        ccb::sim::scripting::domain_script_port( world() ).has_platform_item_use_handler(
            used->typeId().str() );
    const bool lua_only = use_methods.empty() && has_lua_use;
    if( use_methods.empty() && !has_relic && !has_lua_use ) {
        return false;
    } else if( lua_only && !has_relic ) {
        return invoke_lua_item_use( *this, used, pt, pre_obtain_moves );
    } else if( num_methods == 1 && !has_relic ) {
        return invoke_item( used, use_methods.begin()->first, pt, pre_obtain_moves );
    } else if( num_methods == 0 && has_relic ) {
        return ccb::domains::items::use_relic( *used, *this, pt );
    }
    if( mind_.player_session == nullptr ) {
        for( const auto &e : use_methods ) {
            if( e.second.can_call( *this, *used, pt ).success() ) {
                return invoke_item( used, e.first, pt, pre_obtain_moves );
            }
        }
        return false;
    }

    const std::string prompt_text = string_format( _( "What to do with your %s?" ), used->tname() );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( num_methods + ( lua_only ? 1 : 0 ) + ( has_relic ? 1 : 0 ) );
    for( const auto &e : use_methods ) {
        const auto res = e.second.can_call( *this, *used, pt );
        options.push_back( { e.first, e.second.get_name(), res.success(), res.str() } );
    }
    if( lua_only ) {
        options.push_back( {
            "lua_scripted", _( "Use scripted action" ), true,
            _( "Run the Lua action registered for this item." )
        } );
    }
    if( has_relic ) {
        options.push_back( {
            "use_relic", _( "Use relic" ), true,
            _( "Activate this relic." )
        } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "Character::invoke_item", prompt_text, std::move( options ), true ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ) {
        if( pre_obtain_moves >= 0 ) {
            set_moves( pre_obtain_moves );
        }
        return false;
    }
    const int choice = *ans->selected_index;
    if( has_relic && choice == num_methods + ( lua_only ? 1 : 0 ) ) {
        return ccb::domains::items::use_relic( *used, *this, pt );
    }
    if( lua_only && choice == num_methods ) {
        return invoke_lua_item_use( *this, used, pt, pre_obtain_moves );
    }
    if( choice >= num_methods ) {
        return false;
    }

    const std::string &method = std::next( use_methods.begin(), choice )->first;
    return invoke_item( used, method, pt, pre_obtain_moves );
}
