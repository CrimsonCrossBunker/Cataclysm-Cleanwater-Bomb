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

std::optional<game_handle_error> validate_commit_settlement_request(
    const trade_quote_token::state &snapshot,
    const sol::table &requested_settlement )
{
    const trade_commit_settlement requested = read_trade_commit_settlement(
            requested_settlement );
    if( requested.settlement_strategy != "npc_debt" &&
        requested.settlement_strategy != "npc_allowance" ) {
        return game_handle_error{
            "unsupported_settlement",
            "trade commit supports explicit npc_debt or npc_allowance settlement"
        };
    }
    if( requested.currency != "cash" || snapshot.currency != "cash" ) {
        return game_handle_error{
            "unsupported_currency",
            "trade commit currently supports only explicit currency cash"
        };
    }
    if( snapshot.settlement_strategy != requested.settlement_strategy ||
        requested.currency != snapshot.currency ) {
        return game_handle_error{
            "settlement_changed",
            "The requested settlement does not match the quoted debt settlement"
        };
    }
    return std::nullopt;
}

std::optional<game_handle_error> build_trade_item_requests(
    const trade_quote_token::state &snapshot,
    std::vector<platform_trade_item_request> &requests )
{
    requests.reserve( snapshot.lines.size() );
    for( const trade_quote_token::state::line &line : snapshot.lines ) {
        if( line.destination_slot != "inventory" ||
            ( line.source_slot != "inventory" &&
              line.source_slot != "worn" &&
              line.source_slot != "wielded" &&
              line.source_slot != "contained" ) ) {
            return game_handle_error{
                "unsupported_holder",
                "trade commit supports explicit Character inventory, worn, wielded or contained sources and inventory destinations only"
            };
        }
        platform_trade_item_request request;
        request.item_handle = line.item;
        request.transfer_ownership = snapshot.settlement_strategy == "npc_allowance";
        request.source_holder.character = line.source_holder;
        request.source_holder.slot = line.source_slot;
        request.source_holder.container = line.source_container;
        request.source_holder.pocket_index = line.source_pocket_index;
        request.destination_holder.character = line.destination_holder;
        request.destination_holder.slot = line.destination_slot;
        request.quantity = line.quantity;
        requests.push_back( std::move( request ) );
    }
    return std::nullopt;
}

sol::table rollback_after_item_stage(
    sol::state_view state, const trade_quote_token::state *snapshot,
    platform_item_transaction &item_transaction, const game_handle_error &error )
{
    const bool restored = item_transaction.rollback_now();
    if( !restored ) {
        retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
        return make_game_error_result( state, {
            "rollback_failed",
            "trade settlement validation failed and Item rollback failed"
        } );
    }
    if( is_trade_commit_stale_error( error.code ) ) {
        retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
    }
    return make_game_error_result( state, error );
}

std::optional<game_handle_error> verify_post_stage_trade_state(
    const trade_quote_token::state &snapshot,
    const trade_quote_options &options,
    const Character *seller, const Character *buyer,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    trade_settlement_plan &post_settlement, npc *&account )
{
    if( item_holder_mutation_generation() !=
        snapshot.holder_mutation_generation + 1 ) {
        return game_handle_error{
            "stale_holder", "An Item holder mutation changed after trade staging"
        };
    }

    Character *post_seller = nullptr;
    npc *post_seller_npc = nullptr;
    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot.seller, runtime, world_generation, post_seller, &post_seller_npc ) ) {
        return error;
    }
    Character *post_buyer = nullptr;
    npc *post_buyer_npc = nullptr;
    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot.buyer, runtime, world_generation, post_buyer, &post_buyer_npc ) ) {
        return error;
    }
    if( post_seller == nullptr || post_buyer == nullptr ||
        post_seller != seller || post_buyer != buyer ||
        post_seller->getID().get_value() != snapshot.seller.locator().stable_id ||
        post_buyer->getID().get_value() != snapshot.buyer.locator().stable_id ||
        post_seller->is_dead_state() || post_buyer->is_dead_state() ||
        ( post_seller_npc != nullptr && post_seller_npc->is_dead() ) ||
        ( post_buyer_npc != nullptr && post_buyer_npc->is_dead() ) ) {
        return game_handle_error{
            "stale_participant", "A trade participant changed during Item commit"
        };
    }
    if( trade_faction_generation( *post_seller, *post_buyer ) !=
        snapshot.faction_generation ) {
        return game_handle_error{
            "faction_changed", "The quoted faction pricing inputs changed"
        };
    }
    if( trade_debt_generation( post_seller_npc, post_buyer_npc ) !=
        snapshot.debt_generation ) {
        return game_handle_error{
            "debt_changed", "The quoted debt inputs changed during Item commit"
        };
    }
    if( trade_opinion_generation( post_seller_npc, post_buyer_npc ) !=
        snapshot.opinion_generation ) {
        return game_handle_error{
            "opinion_changed", "The quoted NPC opinion inputs changed during Item commit"
        };
    }

    if( const std::optional<game_handle_error> error = prepare_trade_settlement(
            options, *post_seller, *post_buyer, post_seller_npc, post_buyer_npc,
            snapshot.seller_to_buyer_total,
            snapshot.buyer_to_seller_total, snapshot.net, post_settlement ) ) {
        return error;
    }
    if( !trade_settlement_matches_snapshot( snapshot, post_settlement ) ) {
        return game_handle_error{
            "settlement_changed", "The quoted debt settlement changed during Item commit"
        };
    }

    account = post_seller_npc != nullptr ? post_seller_npc : post_buyer_npc;
    if( account == nullptr || account->op_of_u.owed != post_settlement.debt_before ||
        account->op_of_u.sold != post_settlement.sold_before ) {
        return game_handle_error{
            "debt_changed", "The NPC debt account changed before settlement publish"
        };
    }
    if( post_settlement.debt_after < std::numeric_limits<int>::min() ||
        post_settlement.debt_after > std::numeric_limits<int>::max() ||
        ( options.settlement_strategy == "npc_debt" &&
          ( !npc_trading::npc_will_accept_trade(
                *account, static_cast<int>( post_settlement.debt_after ) ) ||
            npc_trading::calc_npc_owes_you(
                *account, static_cast<int>( post_settlement.debt_after ) ) !=
            post_settlement.debt_after ) ) ) {
        return game_handle_error{
            "credit_limit", "The authoritative NPC debt rule rejected the new owed value"
        };
    }
    return std::nullopt;
}

sol::table publish_committed_trade(
    sol::state_view state, const trade_quote_token::state *snapshot,
    const trade_settlement_plan &post_settlement,
    const std::vector<platform_trade_item_result> &transfers,
    npc *account, platform_item_transaction &item_transaction )
{
    if( snapshot->commit_generation == std::numeric_limits<std::uint64_t>::max() ) {
        return rollback_after_item_stage( state, snapshot, item_transaction, {
            "rollback_failed", "The trade commit generation would overflow"
        } );
    }

    const std::uint64_t next_commit_generation = snapshot->commit_generation + 1;
    sol::table committed_value;
    try {
        committed_value = trade_commit_result(
                              state, *snapshot, post_settlement, transfers,
                              next_commit_generation );
    } catch( const std::exception &exception ) {
        return rollback_after_item_stage( state, snapshot, item_transaction, {
            "rollback_failed", std::string( "The trade commit result could not be prepared: " ) +
            exception.what()
        } );
    }

    const npc_opinion previous_opinion = account->op_of_u;
    account->op_of_u.owed = static_cast<int>( post_settlement.debt_after );
    account->op_of_u.sold = static_cast<int>( post_settlement.sold_after );
    if( account->op_of_u.owed != post_settlement.debt_after ||
        account->op_of_u.sold != post_settlement.sold_after ) {
        account->op_of_u = previous_opinion;
        return rollback_after_item_stage( state, snapshot, item_transaction, {
            "settlement_publish_failed", "The NPC debt settlement could not be published"
        } );
    }

    item_transaction.commit();
    retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ), true );
    return make_game_value_result(
               state, sol::make_object( state, std::move( committed_value ) ) );
}

std::optional<game_handle_error> populate_quote_lines(
    const std::vector<trade_line_input> &input_lines,
    const trade_quote_options &options,
    const trade_resolved_parties &parties,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    trade_quote_token::state &snapshot,
    std::optional<std::size_t> &error_line_index )
{
    Character &seller = parties.seller;
    Character &buyer = parties.buyer;
    std::set<std::int64_t> seen_uids;
    std::set<std::int64_t> ancestor_uids;
    std::uint64_t pricing_generation = 1469598103934665603ULL;
    hash_trade_npc_inputs( pricing_generation, seller, parties.seller_npc );
    hash_trade_npc_inputs( pricing_generation, buyer, parties.buyer_npc );
    for( std::size_t index = 0; index < input_lines.size(); ++index ) {
        const trade_line_input &input = input_lines[index];
        item *entry = nullptr;
        if( const std::optional<game_handle_error> line_error = validate_trade_item_line(
                input, seller, buyer, runtime, world_generation, entry ) ) {
            error_line_index = index + 1;
            return line_error;
        }
        if( !seen_uids.insert( entry->uid().get_value() ).second ) {
            error_line_index = index + 1;
            return game_handle_error{
                "duplicate_item", "trade quote lines cannot overlap the same Item UID"
            };
        }
        Character *pricing_buyer = input.direction == "seller_to_buyer" ? &buyer : &seller;
        Character *pricing_seller = input.direction == "seller_to_buyer" ? &seller : &buyer;
        Character &source = input.direction == "seller_to_buyer" ? seller : buyer;
        for( const item *parent : source.parents( *entry ) ) {
            ancestor_uids.insert( parent->uid().get_value() );
        }
        // Gifts use the bound native selling offer, not a second barter permission/price.
        const bool allowance = options.settlement_strategy == "npc_allowance";
        const int unit_price = allowance ? 0 : authoritative_trade_price(
                                   *pricing_buyer, *pricing_seller, source, *entry, 1 );
        const int total_price = allowance ? 0 : authoritative_trade_price(
                                    *pricing_buyer, *pricing_seller, source, *entry,
                                    static_cast<int>( input.quantity ) );
        if( !allowance && ( unit_price <= 0 || total_price <= 0 ) ) {
            error_line_index = index + 1;
            return game_handle_error{
                "trade_refused",
                "The authoritative NPC permission or price rule rejected this Item"
            };
        }
        trade_quote_token::state::line line;
        line.direction = input.direction;
        line.item = input.item;
        line.item_uid = entry->uid().get_value();
        line.item_identity_generation = input.item.identity_generation();
        line.quantity = input.quantity;
        line.charges = entry->count_by_charges() ? entry->charges : 1;
        line.source_holder = input.source.character;
        line.source_slot = input.source.slot;
        line.source_container = input.source.container;
        line.source_pocket_index = input.source.pocket_index;
        line.source_holder_locator = input.source.character.locator();
        line.destination_holder = input.destination.character;
        line.destination_slot = input.destination.slot;
        line.destination_holder_locator = input.destination.character.locator();
        line.source_holder_generation = snapshot.holder_mutation_generation;
        line.destination_holder_generation = snapshot.holder_mutation_generation;
        line.unit_price = unit_price;
        line.total = total_price;
        snapshot.lines.push_back( std::move( line ) );
        hash_trade_part( pricing_generation, input.direction );
        hash_trade_integer( pricing_generation, input.quantity );
        hash_trade_integer( pricing_generation, unit_price );
        hash_trade_integer( pricing_generation, total_price );
        hash_trade_item_inputs( pricing_generation, *entry,
                                *pricing_buyer, *pricing_seller );
        if( input.direction == "seller_to_buyer" ) {
            snapshot.seller_to_buyer_total += total_price;
        } else {
            snapshot.buyer_to_seller_total += total_price;
        }
    }
    for( const std::int64_t uid : seen_uids ) {
        if( ancestor_uids.count( uid ) != 0 ) {
            return game_handle_error{
                "overlapping_holder", "A quote cannot transfer a container and its contents"
            };
        }
    }
    snapshot.net = snapshot.seller_to_buyer_total - snapshot.buyer_to_seller_total;
    snapshot.pricing_generation = pricing_generation;
    snapshot.faction_generation = trade_faction_generation( seller, buyer );
    snapshot.debt_generation =
        trade_debt_generation( parties.seller_npc, parties.buyer_npc );
    snapshot.opinion_generation =
        trade_opinion_generation( parties.seller_npc, parties.buyer_npc );
    return std::nullopt;
}

} // namespace

sol::table commit_trade(
    sol::this_state lua, const trade_quote_token &token,
    const sol::table &requested_settlement,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const std::shared_ptr<const trade_quote_token::state> snapshot_owner = token.shared_state();
    const trade_quote_token::state *snapshot = snapshot_owner.get();
    if( snapshot == nullptr ) {
        return make_game_error_result( state, {
            "invalid_quote", "The TradeQuoteToken is empty"
        } );
    }
    if( snapshot->consumed ) {
        return make_game_error_result( state, {
            "consumed_quote", "The TradeQuoteToken has already been committed"
        } );
    }
    if( const std::optional<game_handle_error> request_error =
            validate_commit_settlement_request( *snapshot, requested_settlement ) ) {
        return make_game_error_result( state, *request_error );
    }

    const auto validation_failure = [&state, snapshot](
    const game_handle_error & error ) {
        if( is_trade_commit_stale_error( error.code ) ) {
            retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
        }
        return make_game_error_result( state, error );
    };
    if( const std::optional<game_handle_error> error = validate_trade_quote(
            *snapshot, runtime, world_generation ) ) {
        return validation_failure( *error );
    }

    Character *seller = nullptr;
    npc *seller_npc = nullptr;
    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot->seller, runtime, world_generation, seller, &seller_npc ) ) {
        return validation_failure( *error );
    }
    Character *buyer = nullptr;
    npc *buyer_npc = nullptr;
    if( const std::optional<game_handle_error> error = resolve_trade_participant(
            snapshot->buyer, runtime, world_generation, buyer, &buyer_npc ) ) {
        return validation_failure( *error );
    }
    if( ( seller_npc == nullptr ) == ( buyer_npc == nullptr ) ||
        ( seller_npc == nullptr && seller->script_actor_kind() != "avatar" ) ||
        ( buyer_npc == nullptr && buyer->script_actor_kind() != "avatar" ) ) {
        return make_game_error_result( state, {
            "unsupported_participants",
            "npc_debt requires exactly one explicit avatar and one explicit NPC"
        } );
    }

    trade_quote_options options;
    options.settlement_strategy = snapshot->settlement_strategy;
    options.currency = snapshot->currency;
    options.allowance = snapshot->allowance;
    options.allowance_offer_price = snapshot->allowance_offer_price;
    trade_settlement_plan settlement;
    if( const std::optional<game_handle_error> error = prepare_trade_settlement(
            options, *seller, *buyer, seller_npc, buyer_npc,
            snapshot->seller_to_buyer_total,
            snapshot->buyer_to_seller_total, snapshot->net, settlement ) ) {
        return validation_failure( *error );
    }
    if( !trade_settlement_matches_snapshot( *snapshot, settlement ) ) {
        return validation_failure( {
            "settlement_changed", "The quoted debt settlement inputs changed"
        } );
    }

    std::vector<platform_trade_item_request> requests;
    if( const std::optional<game_handle_error> request_error =
            build_trade_item_requests( *snapshot, requests ) ) {
        return make_game_error_result( state, *request_error );
    }

    std::vector<platform_trade_item_result> transfers;
    platform_item_transaction item_transaction;
    if( const std::optional<game_handle_error> error = stage_platform_trade_items(
            requests, runtime, world_generation,
            snapshot->holder_mutation_generation, transfers,
            item_transaction ) ) {
        if( is_trade_commit_stale_error( error->code ) ||
            item_holder_mutation_generation() != snapshot->holder_mutation_generation ) {
            retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
        }
        return make_game_error_result( state, *error );
    }
    if( transfers.size() != snapshot->lines.size() ) {
        const bool restored = item_transaction.rollback_now();
        retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
        return make_game_error_result( state, {
            "rollback_failed",
            restored ? "trade transaction produced an incomplete transfer result"
            : "trade transaction produced an incomplete result and rollback failed"
        } );
    }
    if( item_holder_mutation_generation() !=
        snapshot->holder_mutation_generation + 1 ) {
        const bool restored = item_transaction.rollback_now();
        retire_trade_quote( *const_cast<trade_quote_token::state *>( snapshot ) );
        return make_game_error_result( state, {
            restored ? "stale_holder" : "rollback_failed",
            restored ? "An Item holder mutation changed during trade staging"
            : "trade Item staging changed the holder epoch and rollback failed"
        } );
    }

    trade_settlement_plan post_settlement;
    npc *account = nullptr;
    if( const std::optional<game_handle_error> verify_error = verify_post_stage_trade_state(
            *snapshot, options, seller, buyer, runtime, world_generation,
            post_settlement, account ) ) {
        return rollback_after_item_stage( state, snapshot, item_transaction, *verify_error );
    }
    return publish_committed_trade(
               state, snapshot, post_settlement, transfers, account, item_transaction );
}

sol::table quote_trade(
    sol::this_state lua, const game_handle &seller_handle,
    const game_handle &buyer_handle, const sol::table &requested_lines,
    const sol::table &requested_options,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    trade_quote_options options = read_trade_quote_options( requested_options );
    Character *seller = nullptr;
    npc *seller_npc = nullptr;
    Character *buyer = nullptr;
    npc *buyer_npc = nullptr;
    if( const std::optional<game_handle_error> participant_error =
            resolve_trade_participant( seller_handle, runtime, world_generation, seller, &seller_npc ) ) {
        return make_game_error_result( state, *participant_error );
    }
    if( const std::optional<game_handle_error> participant_error =
            resolve_trade_participant( buyer_handle, runtime, world_generation, buyer, &buyer_npc ) ) {
        return make_game_error_result( state, *participant_error );
    }
    if( seller == buyer ) {
        return trade_error_result( state, {
            "same_participant", "trade quote seller and buyer must differ"
        } );
    }
    if( seller_npc == nullptr && buyer_npc == nullptr ) {
        return trade_error_result( state, {
            "unsupported_pricing",
            "authoritative NPC pricing requires an explicit NPC participant"
        } );
    }
    const std::vector<trade_line_input> input_lines = read_trade_lines( requested_lines );
    if( options.settlement_strategy == "npc_allowance" ) {
        if( input_lines.size() != 1 ) {
            return make_game_error_result( state, {
                "unsupported_lines", "npc_allowance requires exactly one offered item"
            } );
        }
        double price = 0;
        const trade_line_input &line = input_lines.front();
        if( const auto offer_error = bind_allowance_offer( seller_npc, *buyer, line.item, line.direction,
            line.quantity, runtime, world_generation, price ) ) {
            return make_game_error_result( state, *offer_error );
        }
        options.allowance_offer_price = price;
    }

    auto snapshot = std::make_shared<trade_quote_token::state>();
    snapshot->runtime = runtime;
    snapshot->world_generation = world_generation;
    snapshot->world_runtime = buyer->world() != nullptr ? buyer->world() : seller->world();
    snapshot->seller = seller_handle;
    snapshot->buyer = buyer_handle;
    snapshot->seller_identity_generation = seller_handle.identity_generation();
    snapshot->buyer_identity_generation = buyer_handle.identity_generation();
    snapshot->holder_mutation_generation = item_holder_mutation_generation();
    snapshot->settlement_strategy = options.settlement_strategy;
    snapshot->currency = options.currency;
    snapshot->allowance = options.allowance;
    snapshot->allowance_offer_price = options.allowance_offer_price;
    snapshot->issued_turn = to_turn<std::int64_t>( calendar::now( snapshot->world_runtime ) );
    snapshot->expires_turn = snapshot->issued_turn + options.expiry_turns;
    snapshot->tax = 0;
    snapshot->available_settlement_modes.emplace_back( "cash" );
    if( options.settlement_strategy == "npc_allowance" ) {
        snapshot->available_settlement_modes.emplace_back( "npc_allowance" );
    }
    if( ( seller_npc == nullptr ) != ( buyer_npc == nullptr ) &&
        ( seller->script_actor_kind() == "avatar" || buyer->script_actor_kind() == "avatar" ) ) {
        snapshot->available_settlement_modes.emplace_back( "npc_debt" );
    }

    std::optional<std::size_t> error_line_index;
    if( const std::optional<game_handle_error> line_error = populate_quote_lines(
            input_lines, options,
            trade_resolved_parties{ *seller, *buyer, seller_npc, buyer_npc },
            runtime, world_generation,
            *snapshot, error_line_index ) ) {
        return error_line_index ? trade_error_result( state, *line_error, *error_line_index )
               : make_game_error_result( state, *line_error );
    }

    trade_settlement_plan settlement;
    if( const std::optional<game_handle_error> settlement_error = prepare_trade_settlement(
            options, *seller, *buyer, seller_npc, buyer_npc,
            snapshot->seller_to_buyer_total, snapshot->buyer_to_seller_total,
            snapshot->net, settlement ) ) {
        return make_game_error_result( state, *settlement_error );
    }
    snapshot->settlement_amount = settlement.amount;
    snapshot->buyer_cash_before = settlement.buyer_cash_before;
    snapshot->seller_cash_before = settlement.seller_cash_before;
    snapshot->buyer_cash_after = settlement.buyer_cash_after;
    snapshot->seller_cash_after = settlement.seller_cash_after;
    snapshot->debt_before = settlement.debt_before;
    snapshot->debt_after = settlement.debt_after;
    snapshot->sold_before = settlement.sold_before;
    snapshot->sold_after = settlement.sold_after;
    snapshot->debt_account_is_seller = settlement.debt_account_is_seller;
    snapshot->has_debt_account = settlement.has_debt_account;
    snapshot->free_exchange = settlement.free_exchange;

    if( next_trade_quote_id == 0 ) {
        return trade_error_result( state, {
            "quote_registry_exhausted", "The trade quote registry is exhausted"
        } );
    }
    prune_expired_trade_quotes();
    snapshot->quote_id = next_trade_quote_id++;
    trade_quote_registry.emplace( snapshot->quote_id, snapshot );
    const trade_quote_token token( std::move( snapshot ) );
    return make_game_value_result(
               state, sol::make_object( state, trade_quote_snapshot( state, token ) ) );
}

sol::table get_trade_quote(
    sol::this_state lua, const trade_quote_token &token,
    const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    const std::shared_ptr<const trade_quote_token::state> snapshot_owner = token.shared_state();
    const trade_quote_token::state *snapshot = snapshot_owner.get();
    if( snapshot == nullptr ) {
        return make_game_error_result( state, {
            "invalid_quote", "The TradeQuoteToken is empty"
        } );
    }
    if( const std::optional<game_handle_error> error = validate_trade_quote(
            *snapshot, runtime, world_generation ) ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, trade_quote_snapshot( state, token ) ) );
}

sol::table interactive_trade( sol::this_state lua, const game_handle &seller_handle,
                              const game_handle &buyer_handle, const int cost, const std::string &title,
                              const bool payment, const game_handle_runtime &runtime,
                              const std::size_t world_generation, const bool use_delegate )
{
    if( cost < 0 || title.size() > 4096 || title.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "interactive trade requires a nonnegative cost and bounded title" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *seller = resolve_exact_npc( seller_handle, runtime, world_generation, error );
    if( seller == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *buyer = resolve_exact_avatar( buyer_handle, runtime, world_generation, error );
    if( buyer == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( buyer->world() == nullptr || buyer->world()->primary_avatar() == nullptr ||
        buyer != &buyer->world()->u() ) {
        return make_game_error_result( state, {
            "unsupported_participants", "The native trade UI requires the active avatar as buyer"
        } );
    }
    const bool accepted = payment ? npc_trading::pay_npc( *seller, cost ) :
                          npc_trading::trade( use_delegate ? seller->get_trade_delegate() : *seller, cost, title );
    return make_game_value_result( state, sol::make_object( state, accepted ) );
}

sol::table selling_offers( sol::this_state lua, const game_handle &seller_handle,
                           const game_handle_runtime &runtime, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *seller = resolve_exact_npc( seller_handle, runtime, world_generation, error );
    if( seller == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::vector<item_pricing> offers = npc_trading::init_selling( *seller );
    sol::table items = state.create_table();
    std::size_t index = 0;
    for( item_pricing &offer : offers ) {
        item *entry = offer.loc.get_item();
        if( entry == nullptr ) {
            return make_game_error_result( state, {
                "stale_item", "A native selling offer no longer references an item"
            } );
        }
        sol::table row = state.create_table();
        row["item"] = game_handle::from_item( *entry,
        { "character_inventory", entry->uid().get_value(), 0, 0, 0, {} },
        runtime, world_generation );
        sol::table holder = state.create_table();
        holder["kind"] = "character";
        holder["character"] = seller_handle;
        const auto parents = seller->parents( *entry );
        if( parents.empty() ) {
            holder["slot"] = seller->is_wielding( *entry ) ? "wielded" :
                             seller->is_worn( *entry ) ? "worn" : "inventory";
        } else {
            item &parent = *parents.front();
            const auto pockets = parent.get_contents().get_pockets( []( const item_pocket & ) {
                return true;
            } );
            int pocket_index = -1;
            for( std::size_t i = 0; i < pockets.size(); ++i ) {
                if( pockets[i] == nullptr ) {
                    continue;
                }
                const auto direct = pockets[i]->all_items_top();
                if( std::find( direct.begin(), direct.end(), entry ) != direct.end() ) {
                    pocket_index = static_cast<int>( i );
                    break;
                }
            }
            if( pocket_index < 0 ) {
                return make_game_error_result( state, {
                    "wrong_holder", "A native offer has no exact containing pocket"
                } );
            }
            holder["slot"] = "contained";
            holder["container"] = game_handle::from_item( parent,
            { "character_container", parent.uid().get_value(), 0, 0, 0, {} }, runtime, world_generation );
            holder["pocket_index"] = pocket_index;
        }
        row["source_holder"] = std::move( holder );
        row["item_name"] = entry->tname();
        row["quantity"] = entry->count_by_charges() ? entry->charges : 1;
        row["price"] = offer.price;
        row["count"] = offer.count;
        row["charges"] = offer.charges;
        items[++index] = std::move( row );
    }
    return make_game_value_result( state, sol::make_object( state, std::move( items ) ) );
}

sol::table order_price( sol::this_state lua, const game_handle &seller_handle,
                        const game_handle &buyer_handle, const script_game_id &id, const int count,
                        const game_handle_runtime &runtime, const std::size_t world_generation )
{
    if( id.kind() != "item" || !id.is_valid() || count < 1 || count > 1000000 ) {
        throw std::invalid_argument( "order_price requires a valid item ID and count within 1..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    npc *seller = resolve_exact_npc( seller_handle, runtime, world_generation, error );
    if( seller == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *buyer = resolve_exact_character( buyer_handle, runtime, world_generation, error );
    if( buyer == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( buyer == seller ) {
        return make_game_error_result( state, {
            "same_participant", "Order buyer and seller must be different Characters"
        } );
    }
    const item prototype( itype_id( id.value() ),
                          calendar::now( buyer->world() != nullptr ? buyer->world() : seller->world() ) );
    const int price = npc_trading::trading_price_for_order( *buyer, *seller, prototype, count );
    if( price <= 0 || price == std::numeric_limits<int>::max() ) {
        return make_game_error_result( state, {
            "invalid_price", "The requested order has no bounded positive native trading price"
        } );
    }
    sol::table value = state.create_table();
    value["item"] = id;
    value["item_name"] = prototype.tname();
    value["count"] = count;
    value["cost_cents"] = price;
    value["count_by_charges"] = prototype.count_by_charges();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::trade_detail

#endif // CATA_ENABLE_LUA_PLATFORM
