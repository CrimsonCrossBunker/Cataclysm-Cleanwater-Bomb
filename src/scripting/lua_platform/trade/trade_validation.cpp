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
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/trade/trade_internal.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::trade_detail
{

namespace
{

std::optional<game_handle_error> prepare_allowance_settlement(
    const trade_quote_options &options, const Character &buyer,
    const npc *seller_npc, trade_settlement_plan &result )
{
    if( seller_npc == nullptr || buyer.world() == nullptr ||
        buyer.world()->primary_avatar() == nullptr || &buyer != &buyer.world()->u() ||
        !options.allowance || !options.allowance_offer_price ) {
        return game_handle_error{
            "invalid_allowance", "An allowance settlement requires a bound native offer"
        };
    }
    const double price = *options.allowance_offer_price;
    const double budget = static_cast<double>( result.debt_before ) + *options.allowance;
    if( !std::isfinite( price ) || !( price < budget ) ) {
        return game_handle_error{
            "allowance_exceeded", "The offer must cost strictly less than debt plus allowance"
        };
    }
    const double remainder = std::trunc( static_cast<double>( *options.allowance ) - price );
    if( !std::isfinite( remainder ) || remainder < std::numeric_limits<int>::min() ||
        remainder > std::numeric_limits<int>::max() ) {
        return game_handle_error{
            "numeric_overflow", "The allowance remainder exceeds native integer storage"
        };
    }
    // Native int allowance -= double price truncates toward zero before debt adjustment.
    const int native_remainder = static_cast<int>( remainder );
    const std::int64_t debt = result.debt_before + ( native_remainder < 0 ? native_remainder : 0 );
    if( debt < std::numeric_limits<int>::min() || debt > std::numeric_limits<int>::max() ) {
        return game_handle_error{
            "numeric_overflow", "The allowance debt exceeds native integer storage"
        };
    }
    result.debt_after = debt;
    result.amount = result.debt_before - debt;
    result.free_exchange = false;
    return std::nullopt;
}

std::optional<game_handle_error> prepare_cash_or_debt_settlement(
    const trade_quote_options &options, npc *seller_npc, npc *buyer_npc,
    const std::int64_t seller_to_buyer_total,
    const std::int64_t buyer_to_seller_total,
    trade_settlement_plan &result )
{
    if( options.settlement_strategy == "cash" ) {
        if( result.amount > 0 ) {
            if( result.buyer_cash_before < result.amount ) {
                return game_handle_error{
                    "insufficient_funds", "The explicit buyer lacks enough cash"
                };
            }
            result.buyer_cash_after -= result.amount;
            result.seller_cash_after += result.amount;
        } else if( result.amount < 0 ) {
            const std::int64_t due = -result.amount;
            if( result.seller_cash_before < due ) {
                return game_handle_error{
                    "insufficient_funds", "The explicit seller lacks enough cash"
                };
            }
            result.seller_cash_after -= due;
            result.buyer_cash_after += due;
        }
        return std::nullopt;
    }

    npc *account = seller_npc != nullptr ? seller_npc : buyer_npc;
    const std::int64_t desired = result.debt_before +
                                 ( account == buyer_npc ? result.amount : -result.amount );
    if( desired < std::numeric_limits<int>::min() ||
        desired > std::numeric_limits<int>::max() ) {
        return game_handle_error{
            "numeric_overflow", "The explicit NPC debt would overflow native storage"
        };
    }
    if( !npc_trading::npc_will_accept_trade( *account, static_cast<int>( desired ) ) ) {
        return game_handle_error{
            "credit_limit", "The authoritative NPC credit rule rejects this trade"
        };
    }
    const int accepted_debt = npc_trading::calc_npc_owes_you(
                                  *account, static_cast<int>( desired ) );
    if( accepted_debt != desired ) {
        return game_handle_error{
            "debt_limit", "The authoritative NPC debt rule cannot retain this quote"
        };
    }
    result.debt_after = accepted_debt;
    const std::int64_t sold_delta = account == buyer_npc ?
                                    seller_to_buyer_total : buyer_to_seller_total;
    if( sold_delta < 0 ||
        result.sold_before > std::numeric_limits<int>::max() - sold_delta ) {
        return game_handle_error{
            "numeric_overflow", "The NPC opinion sold value would overflow native storage"
        };
    }
    result.sold_after += sold_delta;
    return std::nullopt;
}

} // namespace

std::optional<game_handle_error> prepare_trade_settlement(
    const trade_quote_options &options, Character &seller, Character &buyer,
    npc *seller_npc, npc *buyer_npc, const std::int64_t seller_to_buyer_total,
    const std::int64_t buyer_to_seller_total, const std::int64_t net,
    trade_settlement_plan &result )
{
    result = {};
    result.amount = net;
    result.buyer_cash_before = buyer.identity().cash;
    result.seller_cash_before = seller.identity().cash;
    result.buyer_cash_after = buyer.identity().cash;
    result.seller_cash_after = seller.identity().cash;
    if( seller_npc != nullptr && seller_npc->will_exchange_items_freely() ) {
        result.free_exchange = true;
    }
    if( buyer_npc != nullptr && buyer_npc->will_exchange_items_freely() ) {
        result.free_exchange = true;
    }
    if( options.currency != "cash" ) {
        return game_handle_error{
            "unsupported_currency",
            "trade quote currently supports only explicit currency 'cash'"
        };
    }
    if( options.settlement_strategy != "cash" &&
        options.settlement_strategy != "npc_debt" && options.settlement_strategy != "npc_allowance" ) {
        return game_handle_error{
            "unsupported_settlement",
            "trade quote settlement strategy is unsupported; choose cash, npc_debt or npc_allowance"
        };
    }
    if( options.settlement_strategy == "npc_debt" &&
        ( ( seller_npc == nullptr ) == ( buyer_npc == nullptr ) ||
          ( seller_npc == nullptr && seller.script_actor_kind() != "avatar" ) ||
          ( buyer_npc == nullptr && buyer.script_actor_kind() != "avatar" ) ) ) {
        return game_handle_error{
            "unsupported_settlement",
            "npc_debt requires exactly one explicit NPC and one explicit avatar"
        };
    }

    if( seller_npc != nullptr ) {
        result.has_debt_account = true;
        result.debt_account_is_seller = true;
        result.debt_before = seller_npc->op_of_u.owed;
        result.debt_after = result.debt_before;
        result.sold_before = seller_npc->op_of_u.sold;
        result.sold_after = result.sold_before;
    } else if( buyer_npc != nullptr ) {
        result.has_debt_account = true;
        result.debt_account_is_seller = false;
        result.debt_before = buyer_npc->op_of_u.owed;
        result.debt_after = result.debt_before;
        result.sold_before = buyer_npc->op_of_u.sold;
        result.sold_after = result.sold_before;
    }

    if( options.settlement_strategy == "npc_allowance" ) {
        return prepare_allowance_settlement( options, buyer, seller_npc, result );
    }
    if( result.free_exchange ) {
        result.amount = 0;
        return std::nullopt;
    }
    if( const std::optional<game_handle_error> settlement_error =
            prepare_cash_or_debt_settlement(
                options, seller_npc, buyer_npc,
                seller_to_buyer_total, buyer_to_seller_total, result ) ) {
        return settlement_error;
    }
    if( result.buyer_cash_after < std::numeric_limits<int>::min() ||
        result.buyer_cash_after > std::numeric_limits<int>::max() ||
        result.seller_cash_after < std::numeric_limits<int>::min() ||
        result.seller_cash_after > std::numeric_limits<int>::max() ) {
        return game_handle_error{
            "numeric_overflow", "The explicit cash settlement would overflow native storage"
        };
    }
    return std::nullopt;
}

int authoritative_trade_price( Character &pricing_buyer,
                               Character &pricing_seller, Character &source,
                               const item &entry, const int quantity )
{
    if( quantity <= 0 ||
        ( !entry.count_by_charges() && quantity != 1 ) ||
        ( entry.count_by_charges() && quantity > entry.charges ) ) {
        return 0;
    }
    // Price the exact requested quantity through a detached copy.  The live
    // source Item is never changed by a read-only quote.
    item priced_item = entry;
    priced_item.set_owner( source );
    if( priced_item.count_by_charges() ) {
        priced_item.charges = quantity;
    }
    item_location location( source, &priced_item );
    return npc_trading::trading_price(
               pricing_buyer, pricing_seller,
    { location, priced_item.count_by_charges() ? quantity : 1 } );
}

sol::table trade_error_result( sol::state_view lua,
                               const game_handle_error &error,
                               const std::optional<std::size_t> line_index )
{
    sol::table result = make_game_error_result( std::move( lua ), error );
    if( line_index ) {
        result["error"]["line_index"] = *line_index;
    }
    return result;
}

void retire_trade_quote( trade_quote_token::state &snapshot,
                         const bool consumed ) noexcept
{
    snapshot.active = false;
    if( consumed ) {
        snapshot.consumed = true;
        ++snapshot.commit_generation;
    }
    const auto registered = trade_quote_registry.find( snapshot.quote_id );
    if( registered != trade_quote_registry.end() ) {
        const std::shared_ptr<trade_quote_token::state> owner = registered->second.lock();
        if( owner && owner.get() == &snapshot ) {
            trade_quote_registry.erase( registered );
        }
    }
}

bool is_trade_commit_stale_error( const std::string_view code )
{
    return code == "stale_quote" || code == "stale_runtime" ||
           code == "stale_world" || code == "expired_quote" ||
           code == "stale_holder" || code == "stale_identity" ||
           code == "stale_participant" || code == "stale_item" ||
           code == "wrong_holder" || code == "wrong_subtype" ||
           code == "destroyed_creature" || code == "dead_creature" ||
           code == "pricing_changed" || code == "price_changed" ||
           code == "offer_unavailable" || code == "stale_avatar_identity" ||
           code == "faction_changed" ||
           code == "debt_changed" || code == "opinion_changed" ||
           code == "settlement_changed" || code == "source_changed" ||
           code == "rollback_failed";
}

bool trade_settlement_matches_snapshot(
    const trade_quote_token::state &snapshot,
    const trade_settlement_plan &settlement )
{
    return settlement.amount == snapshot.settlement_amount &&
           settlement.buyer_cash_before == snapshot.buyer_cash_before &&
           settlement.seller_cash_before == snapshot.seller_cash_before &&
           settlement.buyer_cash_after == snapshot.buyer_cash_after &&
           settlement.seller_cash_after == snapshot.seller_cash_after &&
           settlement.debt_before == snapshot.debt_before &&
           settlement.debt_after == snapshot.debt_after &&
           settlement.sold_before == snapshot.sold_before &&
           settlement.sold_after == snapshot.sold_after &&
           settlement.has_debt_account == snapshot.has_debt_account &&
           settlement.debt_account_is_seller == snapshot.debt_account_is_seller &&
           settlement.free_exchange == snapshot.free_exchange;
}

sol::table trade_commit_result(
    sol::state_view lua, const trade_quote_token::state &snapshot,
    const trade_settlement_plan &settlement,
    const std::vector<platform_trade_item_result> &transfers,
    const std::uint64_t commit_generation )
{
    sol::table value = lua.create_table();
    value["committed"] = true;
    value["consumed"] = true;
    value["quote_id"] = static_cast<lua_Integer>( snapshot.quote_id );
    value["commit_generation"] = static_cast<lua_Integer>( commit_generation );
    value["settlement_strategy"] = snapshot.settlement_strategy;
    value["currency"] = snapshot.currency;
    if( snapshot.allowance ) {
        value["allowance"] = *snapshot.allowance;
        value["allowance_offer_price"] = *snapshot.allowance_offer_price;
    }

    value["settlement_amount"] = settlement.amount;
    value["debt_before"] = settlement.debt_before;
    value["debt_after"] = settlement.debt_after;
    value["sold_before"] = settlement.sold_before;
    value["sold_after"] = settlement.sold_after;
    value["buyer_cash_before"] = settlement.buyer_cash_before;
    value["seller_cash_before"] = settlement.seller_cash_before;
    value["buyer_cash_after"] = settlement.buyer_cash_after;
    value["seller_cash_after"] = settlement.seller_cash_after;

    sol::table lines = lua.create_table(
                           static_cast<int>( transfers.size() ), 0 );
    for( std::size_t index = 0; index < transfers.size(); ++index ) {
        const trade_quote_token::state::line &quoted = snapshot.lines[index];
        const platform_trade_item_result &transfer = transfers[index];
        sol::table line = lua.create_table();
        line["direction"] = quoted.direction;
        line["item_uid"] = transfer.source_uid;
        line["transferred_item_uid"] = transfer.destination_uid;
        line["quantity"] = transfer.quantity;
        line["total"] = quoted.total;
        lines[index + 1] = std::move( line );
    }
    value["lines"] = std::move( lines );
    return value;
}

sol::table trade_locator_to_lua( sol::state_view lua,
                                 const game_handle_locator &locator )
{
    sol::table result = lua.create_table();
    result["scope"] = locator.scope;
    result["stable_id"] = locator.stable_id;
    sol::table position = lua.create_table();
    position["x"] = locator.x;
    position["y"] = locator.y;
    position["z"] = locator.z;
    result["position"] = std::move( position );
    sol::table path = lua.create_table();
    for( std::size_t index = 0; index < locator.path.size(); ++index ) {
        path[index + 1] = locator.path[index];
    }
    result["path"] = std::move( path );
    return result;
}

sol::table trade_holder_to_lua( sol::state_view lua,
                                const game_handle &character,
                                const std::string &slot,
                                const game_handle_locator &locator,
                                const std::uint64_t generation,
                                const std::optional<game_handle> &container,
                                const int pocket_index )
{
    sol::table result = lua.create_table();
    result["kind"] = "character";
    result["character"] = character;
    result["slot"] = slot;
    if( container ) {
        result["container"] = *container;
        result["pocket_index"] = pocket_index;
    }
    result["locator"] = trade_locator_to_lua( lua, locator );
    result["mutation_generation"] = static_cast<lua_Integer>( generation );
    return result;
}

sol::table trade_quote_snapshot( sol::state_view lua,
                                 const trade_quote_token &token )
{
    sol::table value = lua.create_table();
    const std::shared_ptr<const trade_quote_token::state> snapshot_owner = token.shared_state();
    const trade_quote_token::state *snapshot_ptr = snapshot_owner.get();
    if( snapshot_ptr == nullptr ) {
        return value;
    }
    const trade_quote_token::state &snapshot = *snapshot_ptr;
    value["token"] = token;
    value["seller"] = snapshot.seller;
    value["buyer"] = snapshot.buyer;
    value["seller_stable_id"] = snapshot.seller.locator().stable_id;
    value["buyer_stable_id"] = snapshot.buyer.locator().stable_id;
    value["seller_identity_generation"] = static_cast<lua_Integer>(
            snapshot.seller_identity_generation );
    value["buyer_identity_generation"] = static_cast<lua_Integer>(
            snapshot.buyer_identity_generation );
    value["holder_mutation_generation"] = static_cast<lua_Integer>(
            snapshot.holder_mutation_generation );
    value["pricing_generation"] = static_cast<lua_Integer>( snapshot.pricing_generation );
    value["faction_generation"] = static_cast<lua_Integer>( snapshot.faction_generation );
    value["debt_generation"] = static_cast<lua_Integer>( snapshot.debt_generation );
    value["opinion_generation"] = static_cast<lua_Integer>( snapshot.opinion_generation );
    value["settlement_strategy"] = snapshot.settlement_strategy;
    value["currency"] = snapshot.currency;
    if( snapshot.allowance ) {
        value["allowance"] = *snapshot.allowance;
        value["allowance_offer_price"] = *snapshot.allowance_offer_price;
    }

    value["seller_to_buyer_total"] = snapshot.seller_to_buyer_total;
    value["buyer_to_seller_total"] = snapshot.buyer_to_seller_total;
    value["net"] = snapshot.net;
    value["tax"] = snapshot.tax;
    value["settlement_amount"] = snapshot.settlement_amount;
    value["debt_before"] = snapshot.has_debt_account ?
                           sol::make_object( lua, snapshot.debt_before ) :
                           sol::make_object( lua, sol::nil );
    value["debt_after"] = snapshot.has_debt_account ?
                          sol::make_object( lua, snapshot.debt_after ) :
                          sol::make_object( lua, sol::nil );
    value["sold_before"] = snapshot.has_debt_account ?
                           sol::make_object( lua, snapshot.sold_before ) :
                           sol::make_object( lua, sol::nil );
    value["sold_after"] = snapshot.has_debt_account ?
                          sol::make_object( lua, snapshot.sold_after ) :
                          sol::make_object( lua, sol::nil );
    value["buyer_cash_before"] = snapshot.buyer_cash_before;
    value["seller_cash_before"] = snapshot.seller_cash_before;
    value["buyer_cash_after"] = snapshot.buyer_cash_after;
    value["seller_cash_after"] = snapshot.seller_cash_after;
    value["free_exchange"] = snapshot.free_exchange;
    value["issued_turn"] = snapshot.issued_turn;
    value["expires_turn"] = snapshot.expires_turn;

    sol::table modes = lua.create_table();
    for( std::size_t index = 0; index < snapshot.available_settlement_modes.size();
         ++index ) {
        modes[index + 1] = snapshot.available_settlement_modes[index];
    }
    value["available_settlement_modes"] = std::move( modes );

    sol::table lines = lua.create_table(
                           static_cast<int>( snapshot.lines.size() ), 0 );
    for( std::size_t index = 0; index < snapshot.lines.size(); ++index ) {
        const trade_quote_token::state::line &line = snapshot.lines[index];
        sol::table entry = lua.create_table();
        entry["direction"] = line.direction;
        entry["item"] = line.item;
        entry["item_uid"] = line.item_uid;
        entry["item_identity_generation"] = static_cast<lua_Integer>(
                                                line.item_identity_generation );
        entry["quantity"] = line.quantity;
        entry["charges_at_quote"] = line.charges;
        entry["source_holder"] = trade_holder_to_lua(
                                     lua, line.source_holder, line.source_slot,
                                     line.source_holder_locator,
                                     line.source_holder_generation, line.source_container, line.source_pocket_index );
        entry["destination_holder"] = trade_holder_to_lua(
                                          lua, line.destination_holder,
                                          line.destination_slot,
                                          line.destination_holder_locator,
                                          line.destination_holder_generation );
        entry["source_holder_mutation_generation"] = static_cast<lua_Integer>(
                line.source_holder_generation );
        entry["destination_holder_mutation_generation"] = static_cast<lua_Integer>(
                line.destination_holder_generation );
        entry["unit_price"] = line.unit_price;
        entry["total"] = line.total;
        entry["tax"] = 0;
        entry["accepted"] = true;
        entry["rejection_reason"] = sol::nil;
        lines[index + 1] = std::move( entry );
    }
    value["lines"] = std::move( lines );
    value["rejection_reasons"] = lua.create_table();
    return value;
}

namespace
{

std::optional<game_handle_error> validate_quote_header_and_participants(
    const trade_quote_token::state &snapshot,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    Character *&seller, npc *&seller_npc, Character *&buyer, npc *&buyer_npc )
{
    const auto registered = trade_quote_registry.find( snapshot.quote_id );
    const std::shared_ptr<trade_quote_token::state> registered_state =
        registered == trade_quote_registry.end() ? nullptr : registered->second.lock();
    if( !snapshot.active || !registered_state ||
        registered_state.get() != &snapshot ) {
        return game_handle_error{
            "stale_quote", "The TradeQuoteToken is no longer registered"
        };
    }
    if( !snapshot.runtime.is_active_match( runtime ) ) {
        return game_handle_error{
            "stale_runtime", "The TradeQuoteToken belongs to another runtime"
        };
    }
    if( snapshot.world_generation != world_generation ) {
        return game_handle_error{
            "stale_world", "The TradeQuoteToken belongs to another world"
        };
    }
    if( to_turn<std::int64_t>( calendar::now( snapshot.world_runtime ) ) >= snapshot.expires_turn ) {
        return game_handle_error{
            "expired_quote", "The TradeQuoteToken has passed its expiry turn"
        };
    }
    if( item_holder_mutation_generation() != snapshot.holder_mutation_generation ) {
        return game_handle_error{
            "stale_holder", "An Item holder mutation invalidated the quote"
        };
    }

    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot.seller, runtime, world_generation, seller, &seller_npc ) ) {
        return error;
    }
    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot.buyer, runtime, world_generation, buyer, &buyer_npc ) ) {
        return error;
    }
    if( seller == buyer ||
        seller->getID().get_value() != snapshot.seller.locator().stable_id ||
        buyer->getID().get_value() != snapshot.buyer.locator().stable_id ||
        snapshot.seller.identity_generation() != snapshot.seller_identity_generation ||
        snapshot.buyer.identity_generation() != snapshot.buyer_identity_generation ||
        seller->is_dead_state() || buyer->is_dead_state() ||
        ( seller_npc != nullptr && seller_npc->is_dead() ) ||
        ( buyer_npc != nullptr && buyer_npc->is_dead() ) ) {
        return game_handle_error{
            "stale_participant", "A quoted trade participant changed identity"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_single_quote_line(
    const trade_quote_token::state &snapshot,
    const trade_quote_token::state::line &line,
    Character &seller, Character &buyer,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    std::set<std::int64_t> &seen_uids, std::set<std::int64_t> &ancestor_uids,
    std::uint64_t &pricing_generation,
    std::int64_t &seller_to_buyer_total, std::int64_t &buyer_to_seller_total )
{
    const game_handle &expected_source =
        line.direction == "seller_to_buyer" ? snapshot.seller : snapshot.buyer;
    const game_handle &expected_destination =
        line.direction == "seller_to_buyer" ? snapshot.buyer : snapshot.seller;
    if( line.source_holder_generation != snapshot.holder_mutation_generation ||
        line.destination_holder_generation != snapshot.holder_mutation_generation ||
        !same_trade_locator( line.source_holder.locator(), expected_source.locator() ) ||
        !same_trade_locator( line.destination_holder.locator(), expected_destination.locator() ) ||
        line.source_holder.identity_generation() != expected_source.identity_generation() ||
        line.destination_holder.identity_generation() != expected_destination.identity_generation() ||
        ( line.source_slot != "inventory" &&
          line.source_slot != "worn" &&
          line.source_slot != "wielded" &&
          line.source_slot != "contained" ) ||
        line.destination_slot != "inventory" ) {
        return game_handle_error{
            "stale_holder", "A quoted trade holder is not the canonical participant holder"
        };
    }
    if( !same_trade_locator( line.source_holder.locator(), line.source_holder_locator ) ||
        !same_trade_locator( line.destination_holder.locator(), line.destination_holder_locator ) ) {
        return game_handle_error{
            "stale_holder", "A quoted holder locator changed"
        };
    }
    const native_handle_result<item> resolved = line.item.resolve_item(
            runtime, world_generation );
    if( !resolved ) {
        return resolved.error;
    }
    if( resolved.value == nullptr ||
        resolved.value->uid().get_value() != line.item_uid ||
        line.item.identity_generation() != line.item_identity_generation ||
        ( resolved.value->count_by_charges() ? resolved.value->charges : 1 ) != line.charges ||
        !seen_uids.insert( line.item_uid ).second ) {
        return game_handle_error{
            "stale_item", "A quoted Item UID, generation, or charges changed"
        };
    }
    trade_line_input input;
    input.direction = line.direction;
    input.item = line.item;
    input.source.character = line.source_holder;
    input.source.slot = line.source_slot;
    input.source.container = line.source_container;
    input.source.pocket_index = line.source_pocket_index;
    input.destination.character = line.destination_holder;
    input.destination.slot = line.destination_slot;
    input.quantity = line.quantity;
    if( input.quantity <= 0 ) {
        return game_handle_error{
            "invalid_quote", "The quoted line has no exact quantity"
        };
    }
    item *resolved_item = resolved.value;
    if( const std::optional<game_handle_error> error = validate_trade_item_line(
            input, seller, buyer, runtime, world_generation, resolved_item ) ) {
        return error;
    }
    Character &source = line.direction == "seller_to_buyer" ? seller : buyer;
    for( const item *parent : source.parents( *resolved_item ) ) {
        ancestor_uids.insert( parent->uid().get_value() );
    }
    Character &pricing_buyer = line.direction == "seller_to_buyer" ? buyer : seller;
    Character &pricing_seller = line.direction == "seller_to_buyer" ? seller : buyer;
    const bool allowance = snapshot.settlement_strategy == "npc_allowance";
    const int unit_price = allowance ? 0 : authoritative_trade_price(
                               pricing_buyer, pricing_seller, source, *resolved_item, 1 );
    const int total_price = allowance ? 0 : authoritative_trade_price(
                                pricing_buyer, pricing_seller, source, *resolved_item,
                                static_cast<int>( input.quantity ) );
    if( unit_price != line.unit_price || total_price != line.total ||
        ( !allowance && ( unit_price <= 0 || total_price <= 0 ) ) ) {
        return game_handle_error{
            "price_changed", "The authoritative trade price or permission changed"
        };
    }
    hash_trade_part( pricing_generation, line.direction );
    hash_trade_integer( pricing_generation, input.quantity );
    hash_trade_integer( pricing_generation, unit_price );
    hash_trade_integer( pricing_generation, total_price );
    hash_trade_item_inputs( pricing_generation, *resolved_item, pricing_buyer, pricing_seller );
    if( line.direction == "seller_to_buyer" ) {
        seller_to_buyer_total += total_price;
    } else {
        buyer_to_seller_total += total_price;
    }
    return std::nullopt;
}

std::optional<game_handle_error> validate_quote_settlement(
    const trade_quote_token::state &snapshot,
    Character &seller, Character &buyer, npc *seller_npc, npc *buyer_npc,
    const std::int64_t seller_to_buyer_total,
    const std::int64_t buyer_to_seller_total,
    const std::uint64_t pricing_generation,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    const std::int64_t net = seller_to_buyer_total - buyer_to_seller_total;
    if( pricing_generation != snapshot.pricing_generation ) {
        return game_handle_error{
            "pricing_changed", "The quoted pricing inputs changed"
        };
    }
    if( trade_faction_generation( seller, buyer ) != snapshot.faction_generation ) {
        return game_handle_error{
            "faction_changed", "The quoted faction pricing inputs changed"
        };
    }
    if( trade_debt_generation( seller_npc, buyer_npc ) != snapshot.debt_generation ) {
        return game_handle_error{
            "debt_changed", "The quoted debt inputs changed"
        };
    }
    if( trade_opinion_generation( seller_npc, buyer_npc ) != snapshot.opinion_generation ) {
        return game_handle_error{
            "opinion_changed", "The quoted NPC opinion inputs changed"
        };
    }

    trade_quote_options options;
    options.settlement_strategy = snapshot.settlement_strategy;
    options.currency = snapshot.currency;
    options.allowance = snapshot.allowance;
    options.allowance_offer_price = snapshot.allowance_offer_price;
    if( options.settlement_strategy == "npc_allowance" ) {
        if( snapshot.lines.size() != 1 || !snapshot.allowance_offer_price ) {
            return game_handle_error{
                "invalid_quote", "The allowance quote has no single native offer"
            };
        }
        const auto &line = snapshot.lines.front();
        double price = 0;
        if( const auto error = bind_allowance_offer( seller_npc, buyer, line.item, line.direction,
            line.quantity, runtime, world_generation, price ) ) {
            return error;
        }
        if( price != *snapshot.allowance_offer_price ) {
            return game_handle_error{
                "price_changed", "The native allowance offer price changed"
            };
        }
        options.allowance_offer_price = price;
    }

    trade_settlement_plan settlement;
    if( const std::optional<game_handle_error> error = prepare_trade_settlement(
            options, seller, buyer, seller_npc, buyer_npc,
            seller_to_buyer_total, buyer_to_seller_total, net, settlement ) ) {
        return error;
    }
    if( !trade_settlement_matches_snapshot( snapshot, settlement ) ) {
        return game_handle_error{
            "settlement_changed", "The quoted settlement inputs changed"
        };
    }
    return std::nullopt;
}

} // namespace

std::optional<game_handle_error> validate_trade_quote(
    const trade_quote_token::state &snapshot,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    Character *seller = nullptr;
    npc *seller_npc = nullptr;
    Character *buyer = nullptr;
    npc *buyer_npc = nullptr;
    if( const std::optional<game_handle_error> header_error =
            validate_quote_header_and_participants(
                snapshot, runtime, world_generation,
                seller, seller_npc, buyer, buyer_npc ) ) {
        return header_error;
    }

    std::set<std::int64_t> seen_uids;
    std::set<std::int64_t> ancestor_uids;
    std::int64_t seller_to_buyer_total = 0;
    std::int64_t buyer_to_seller_total = 0;
    std::uint64_t pricing_generation = 1469598103934665603ULL;
    hash_trade_npc_inputs( pricing_generation, *seller, seller_npc );
    hash_trade_npc_inputs( pricing_generation, *buyer, buyer_npc );
    for( const trade_quote_token::state::line &line : snapshot.lines ) {
        if( const std::optional<game_handle_error> line_error =
                validate_single_quote_line(
                    snapshot, line, *seller, *buyer, runtime, world_generation,
                    seen_uids, ancestor_uids, pricing_generation,
                    seller_to_buyer_total, buyer_to_seller_total ) ) {
            return line_error;
        }
    }
    for( const std::int64_t uid : seen_uids ) {
        if( ancestor_uids.count( uid ) != 0 ) {
            return game_handle_error{
                "overlapping_holder", "A quote cannot transfer a container and its contents"
            };
        }
    }
    return validate_quote_settlement(
               snapshot, *seller, *buyer, seller_npc, buyer_npc,
               seller_to_buyer_total, buyer_to_seller_total, pricing_generation,
               runtime, world_generation );
}

} // namespace cata::lua_platform::trade_detail

#endif // CATA_ENABLE_LUA_PLATFORM
