#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_trade.h"

#include "domains/character/character_id.h"
#include "domains/items/item_uid.h"

extern "C" {
#include <lua.h>
}
#include "domains/npc/npc_opinion.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/npc/faction.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/trade/trade_internal.h"

namespace cata::lua_platform::trade_detail
{
std::unordered_map<std::uint64_t, std::weak_ptr<trade_quote_token::state>>
        trade_quote_registry;
std::uint64_t next_trade_quote_id = 1;
std::size_t trade_quote_prune_countdown = trade_quote_prune_min_interval;
void prune_expired_trade_quotes() noexcept
{
    if( trade_quote_prune_countdown > 1 ) {
        --trade_quote_prune_countdown;
        return;
    }
    for( auto it = trade_quote_registry.begin(); it != trade_quote_registry.end(); ) {
        if( it->second.expired() ) {
            it = trade_quote_registry.erase( it );
        } else {
            ++it;
        }
    }
    trade_quote_prune_countdown = std::max(
                                      trade_quote_prune_min_interval,
                                      trade_quote_registry.size() );
}
} // namespace cata::lua_platform::trade_detail

namespace cata::lua_platform
{
using namespace trade_detail;

trade_quote_token::trade_quote_token( std::shared_ptr<state> value ) :
    state_( std::move( value ) )
{
}

std::uint64_t trade_quote_token::quote_id() const noexcept
{
    return state_ ? state_->quote_id : 0;
}

std::size_t trade_quote_token::runtime_generation() const noexcept
{
    return state_ ? state_->runtime.generation() : 0;
}

std::size_t trade_quote_token::world_generation() const noexcept
{
    return state_ ? state_->world_generation : 0;
}

std::int64_t trade_quote_token::seller_stable_id() const noexcept
{
    return state_ ? state_->seller.locator().stable_id : 0;
}

std::int64_t trade_quote_token::buyer_stable_id() const noexcept
{
    return state_ ? state_->buyer.locator().stable_id : 0;
}

std::size_t trade_quote_token::seller_identity_generation() const noexcept
{
    return state_ ? state_->seller_identity_generation : 0;
}

std::size_t trade_quote_token::buyer_identity_generation() const noexcept
{
    return state_ ? state_->buyer_identity_generation : 0;
}

std::uint64_t trade_quote_token::holder_mutation_generation() const noexcept
{
    return state_ ? state_->holder_mutation_generation : 0;
}

std::uint64_t trade_quote_token::pricing_generation() const noexcept
{
    return state_ ? state_->pricing_generation : 0;
}

std::uint64_t trade_quote_token::faction_generation() const noexcept
{
    return state_ ? state_->faction_generation : 0;
}

std::uint64_t trade_quote_token::debt_generation() const noexcept
{
    return state_ ? state_->debt_generation : 0;
}

std::uint64_t trade_quote_token::opinion_generation() const noexcept
{
    return state_ ? state_->opinion_generation : 0;
}

std::int64_t trade_quote_token::issued_turn() const noexcept
{
    return state_ ? state_->issued_turn : 0;
}

std::int64_t trade_quote_token::expires_turn() const noexcept
{
    return state_ ? state_->expires_turn : 0;
}

bool trade_quote_token::registered() const noexcept
{
    if( !state_ || !state_->active ) {
        return false;
    }
    const auto found = trade_quote_registry.find( state_->quote_id );
    if( found == trade_quote_registry.end() ) {
        return false;
    }
    const std::shared_ptr<state> registered_state = found->second.lock();
    return registered_state && registered_state.get() == state_.get();
}

std::string trade_quote_token::to_string() const
{
    return "TradeQuoteToken<" + std::to_string( quote_id() ) + ">";
}

std::shared_ptr<const trade_quote_token::state> trade_quote_token::shared_state() const noexcept
{
    return state_;
}

bool operator==( const trade_quote_token &lhs,
                 const trade_quote_token &rhs ) noexcept
{
    return lhs.state_ == rhs.state_;
}

void retire_trade_quote_registry() noexcept
{
    for( const auto &entry : trade_quote_registry ) {
        if( const std::shared_ptr<trade_quote_token::state> state = entry.second.lock() ) {
            state->active = false;
        }
    }
    trade_quote_registry.clear();
    trade_quote_prune_countdown = trade_quote_prune_min_interval;
}

void install_trade_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    lua.new_usertype<trade_quote_token>(
        "TradeQuoteToken", sol::no_constructor,
        "quote_id", sol::property( &trade_quote_token::quote_id ),
        "runtime_generation",
        sol::property( &trade_quote_token::runtime_generation ),
        "world_generation",
        sol::property( &trade_quote_token::world_generation ),
        "seller_stable_id",
        sol::property( &trade_quote_token::seller_stable_id ),
        "buyer_stable_id",
        sol::property( &trade_quote_token::buyer_stable_id ),
        "seller_identity_generation",
        sol::property( &trade_quote_token::seller_identity_generation ),
        "buyer_identity_generation",
        sol::property( &trade_quote_token::buyer_identity_generation ),
        "holder_mutation_generation",
        sol::property( &trade_quote_token::holder_mutation_generation ),
        "pricing_generation",
        sol::property( &trade_quote_token::pricing_generation ),
        "faction_generation",
        sol::property( &trade_quote_token::faction_generation ),
        "debt_generation",
        sol::property( &trade_quote_token::debt_generation ),
        "opinion_generation",
        sol::property( &trade_quote_token::opinion_generation ),
        "issued_turn", sol::property( &trade_quote_token::issued_turn ),
        "expires_turn", sol::property( &trade_quote_token::expires_turn ),
        "registered", sol::property( &trade_quote_token::registered ),
        "is_valid",
        [current_runtime_generation, current_world_generation, require_read](
    const trade_quote_token & token ) {
        require_read();
        const std::shared_ptr<const trade_quote_token::state> snapshot_owner = token.shared_state();
        const trade_quote_token::state *snapshot = snapshot_owner.get();
        return snapshot != nullptr &&
               !validate_trade_quote( *snapshot, current_runtime_generation(),
                                      current_world_generation() );
    },
    sol::meta_function::to_string,
    &trade_quote_token::to_string,
    sol::meta_function::equal_to,
    []( const trade_quote_token & lhs, const trade_quote_token & rhs ) {
        return lhs == rhs;
    } );
    sol::table trade = lua.create_table();
    trade.set_function( "open", [current_runtime_generation, current_world_generation,
                                                             require_write]( sol::this_state state, const game_handle & seller,
                                         const game_handle & buyer, const int cost, const std::string & title,
    sol::optional<bool> use_delegate ) {
        require_write();
        return interactive_trade( state, seller, buyer, cost, title, false,
                                  current_runtime_generation(), current_world_generation(), use_delegate.value_or( false ) );
    } );
    trade.set_function( "pay", [current_runtime_generation, current_world_generation,
                                                            require_write]( sol::this_state state, const game_handle & seller,
    const game_handle & buyer, const int cost ) {
        require_write();
        return interactive_trade( state, seller, buyer, cost, std::string(), true,
                                  current_runtime_generation(), current_world_generation() );
    } );
    trade.set_function( "selling_offers", [current_runtime_generation, current_world_generation,
                                require_read]( sol::this_state state, const game_handle & seller ) {
        require_read();
        return selling_offers( state, seller, current_runtime_generation(), current_world_generation() );
    } );
    trade.set_function( "order_price", [current_runtime_generation, current_world_generation,
                                                                    require_read]( sol::this_state state, const game_handle & seller,
    const game_handle & buyer, const script_game_id & id, const int count ) {
        require_read();
        return order_price( state, seller, buyer, id, count,
                            current_runtime_generation(), current_world_generation() );
    } );
    trade.set_function(
        "quote",
        [current_runtime_generation,
         current_world_generation, require_read](
            sol::this_state state,
            const game_handle & seller,
            const game_handle & buyer,
            const sol::table & lines,
    const sol::table & options ) {
        require_read();
        return quote_trade(
                   state, seller, buyer, lines, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    trade.set_function(
        "get",
        [current_runtime_generation,
         current_world_generation, require_read](
            sol::this_state state,
    const trade_quote_token & token ) {
        require_read();
        return get_trade_quote(
                   state, token, current_runtime_generation(),
                   current_world_generation() );
    } );
    trade.set_function(
        "commit",
        [current_runtime_generation,
         current_world_generation, require_write](
            sol::this_state state,
            const trade_quote_token & token,
    const sol::table & settlement ) {
        require_write();
        return commit_trade(
                   state, token, settlement,
                   current_runtime_generation(), current_world_generation() );
    } );
    services["trade"] = std::move( trade );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
