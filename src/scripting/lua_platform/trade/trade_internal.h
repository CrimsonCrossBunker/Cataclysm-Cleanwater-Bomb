#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_TRADE_TRADE_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_TRADE_TRADE_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_sol.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_trade.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class Character;
class item;
class npc;

namespace cata::lua_platform
{
struct trade_quote_token::state {
    struct line {
        std::string direction;
        game_handle item;
        std::int64_t item_uid = 0;
        std::size_t item_identity_generation = 0;
        std::int64_t quantity = 0;
        std::int64_t charges = 0;
        game_handle source_holder;
        std::string source_slot;
        std::optional<game_handle> source_container;
        int source_pocket_index = -1;
        game_handle_locator source_holder_locator;
        game_handle destination_holder;
        std::string destination_slot;
        game_handle_locator destination_holder_locator;
        std::uint64_t source_holder_generation = 0;
        std::uint64_t destination_holder_generation = 0;
        std::int64_t unit_price = 0;
        std::int64_t total = 0;
    };

    std::uint64_t quote_id = 0;
    game_handle_runtime runtime;
    std::size_t world_generation = 0;
    const ccb::sim::WorldRuntime *world_runtime = nullptr;
    game_handle seller;
    game_handle buyer;
    std::size_t seller_identity_generation = 0;
    std::size_t buyer_identity_generation = 0;
    std::uint64_t holder_mutation_generation = 0;
    std::uint64_t pricing_generation = 0;
    std::uint64_t faction_generation = 0;
    std::uint64_t debt_generation = 0;
    std::uint64_t opinion_generation = 0;
    std::int64_t issued_turn = 0;
    std::int64_t expires_turn = 0;
    std::string settlement_strategy;
    std::string currency;
    std::optional<int> allowance;
    std::optional<double> allowance_offer_price;
    std::vector<std::string> available_settlement_modes;
    std::int64_t seller_to_buyer_total = 0;
    std::int64_t buyer_to_seller_total = 0;
    std::int64_t net = 0;
    std::int64_t tax = 0;
    std::int64_t settlement_amount = 0;
    std::int64_t buyer_cash_before = 0;
    std::int64_t seller_cash_before = 0;
    std::int64_t buyer_cash_after = 0;
    std::int64_t seller_cash_after = 0;
    std::int64_t debt_before = 0;
    std::int64_t debt_after = 0;
    std::int64_t sold_before = 0;
    std::int64_t sold_after = 0;
    bool debt_account_is_seller = false;
    bool has_debt_account = false;
    bool free_exchange = false;
    bool active = true;
    bool consumed = false;
    std::uint64_t commit_generation = 0;
    std::vector<line> lines;
};

namespace trade_detail
{
#if CATA_ENABLE_LUA_PLATFORM
constexpr std::int64_t maximum_trade_quantity = 1000000000;

constexpr std::size_t maximum_trade_quote_lines = 256;

constexpr std::int64_t default_trade_quote_expiry_turns = 10;

constexpr std::int64_t maximum_trade_quote_expiry_turns = 10000;

using trade_holder_input = platform_trade_item_holder;

struct trade_line_input {
    std::string direction;
    game_handle item;
    trade_holder_input source;
    trade_holder_input destination;
    std::int64_t quantity = 0;
};

struct trade_quote_options {
    std::string settlement_strategy;
    std::string currency;
    std::optional<int> allowance;
    std::optional<double> allowance_offer_price;
    std::int64_t expiry_turns = default_trade_quote_expiry_turns;
};

struct trade_commit_settlement {
    std::string settlement_strategy;
    std::string currency;
};

struct trade_resolved_parties {
    Character &seller;
    Character &buyer;
    const npc *seller_npc = nullptr;
    const npc *buyer_npc = nullptr;
};

struct trade_settlement_plan {
    std::int64_t amount = 0;
    std::int64_t buyer_cash_before = 0;
    std::int64_t seller_cash_before = 0;
    std::int64_t buyer_cash_after = 0;
    std::int64_t seller_cash_after = 0;
    std::int64_t debt_before = 0;
    std::int64_t debt_after = 0;
    std::int64_t sold_before = 0;
    std::int64_t sold_after = 0;
    bool has_debt_account = false;
    bool debt_account_is_seller = false;
    bool free_exchange = false;
};

extern std::unordered_map<std::uint64_t, std::weak_ptr<trade_quote_token::state>>
trade_quote_registry;
extern std::uint64_t next_trade_quote_id;
constexpr std::size_t trade_quote_prune_min_interval = 64;
extern std::size_t trade_quote_prune_countdown;
void hash_trade_part( std::uint64_t &value, const std::string_view part );
template<typename T>
void hash_trade_integer( std::uint64_t &value, const T part )
{
    hash_trade_part( value, std::to_string( part ) );
}


void prune_expired_trade_quotes() noexcept;
bool present( const sol::object &value );
void hash_trade_optional_double( std::uint64_t &value,
                                 const std::optional<double> &part );
void hash_trade_optional_int( std::uint64_t &value,
                              const std::optional<int> &part );
void hash_trade_faction_inputs( std::uint64_t &value, const Character &party );
void hash_trade_npc_inputs( std::uint64_t &value, const Character &party,
                            const npc *entry );
void hash_trade_opinion_inputs( std::uint64_t &value, const npc *entry );
void hash_trade_debt_inputs( std::uint64_t &value, const npc *entry );
void hash_trade_item_inputs( std::uint64_t &value, const item &entry,
                             const Character &pricing_buyer,
                             const Character &pricing_seller );
std::uint64_t trade_faction_generation( const Character &seller,
                                        const Character &buyer );
std::uint64_t trade_debt_generation( const npc *seller_npc,
                                     const npc *buyer_npc );
std::uint64_t trade_opinion_generation( const npc *seller_npc,
                                        const npc *buyer_npc );
std::optional<game_handle_error> read_trade_holder(
    const sol::table &requested, const std::string_view api_name,
    trade_holder_input &result );
std::optional<game_handle_error> resolve_trade_participant(
    const game_handle &handle, const game_handle_runtime &runtime,
    const std::size_t world_generation, Character *&result, npc **out_npc = nullptr );
std::optional<game_handle_error> resolve_trade_holder(
    const trade_holder_input &holder, const game_handle_runtime &runtime,
    const std::size_t world_generation, Character *&character );
bool trade_holder_contains_item( const Character &character, const item &entry,
                                 const std::string &slot );
bool same_trade_locator( const game_handle_locator &lhs,
                         const game_handle_locator &rhs );
std::optional<game_handle_error> validate_trade_item_line(
    const trade_line_input &line, Character &seller, Character &buyer,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    item *&resolved_item );
std::vector<trade_line_input> read_trade_lines( const sol::table &requested );
trade_quote_options read_trade_quote_options( const sol::table &requested );
trade_commit_settlement read_trade_commit_settlement( const sol::table &requested );
std::optional<game_handle_error> bind_allowance_offer(
    npc *provider, Character &buyer, const game_handle &item_handle,
    const std::string &direction, std::int64_t quantity,
    const game_handle_runtime &runtime, std::size_t world_generation,
    double &price );
std::optional<game_handle_error> prepare_trade_settlement(
    const trade_quote_options &options, Character &seller, Character &buyer,
    npc *seller_npc, npc *buyer_npc, const std::int64_t seller_to_buyer_total,
    const std::int64_t buyer_to_seller_total, const std::int64_t net,
    trade_settlement_plan &result );
int authoritative_trade_price( Character &pricing_buyer,
                               Character &pricing_seller, Character &source,
                               const item &entry, const int quantity );
sol::table trade_error_result( sol::state_view lua,
                               const game_handle_error &error,
                               const std::optional<std::size_t> line_index = std::nullopt );
void retire_trade_quote( trade_quote_token::state &snapshot,
                         const bool consumed = false ) noexcept;
bool is_trade_commit_stale_error( const std::string_view code );
bool trade_settlement_matches_snapshot(
    const trade_quote_token::state &snapshot,
    const trade_settlement_plan &settlement );
sol::table trade_commit_result(
    sol::state_view lua, const trade_quote_token::state &snapshot,
    const trade_settlement_plan &settlement,
    const std::vector<platform_trade_item_result> &transfers,
    const std::uint64_t commit_generation );
sol::table trade_locator_to_lua( sol::state_view lua,
                                 const game_handle_locator &locator );
sol::table trade_holder_to_lua( sol::state_view lua,
                                const game_handle &character,
                                const std::string &slot,
                                const game_handle_locator &locator,
                                const std::uint64_t generation,
                                const std::optional<game_handle> &container = std::nullopt,
                                const int pocket_index = -1 );
sol::table trade_quote_snapshot( sol::state_view lua,
                                 const trade_quote_token &token );
std::optional<game_handle_error> validate_trade_quote(
    const trade_quote_token::state &snapshot,
    const game_handle_runtime &runtime, const std::size_t world_generation );
sol::table commit_trade(
    sol::this_state lua, const trade_quote_token &token,
    const sol::table &requested_settlement,
    const game_handle_runtime &runtime, const std::size_t world_generation );
sol::table quote_trade(
    sol::this_state lua, const game_handle &seller_handle,
    const game_handle &buyer_handle, const sol::table &requested_lines,
    const sol::table &requested_options,
    const game_handle_runtime &runtime, const std::size_t world_generation );
sol::table get_trade_quote(
    sol::this_state lua, const trade_quote_token &token,
    const game_handle_runtime &runtime, const std::size_t world_generation );
sol::table interactive_trade( sol::this_state lua, const game_handle &seller_handle,
                              const game_handle &buyer_handle, const int cost, const std::string &title,
                              const bool payment, const game_handle_runtime &runtime,
                              const std::size_t world_generation, const bool use_delegate = false );
sol::table selling_offers( sol::this_state lua, const game_handle &seller_handle,
                           const game_handle_runtime &runtime, const std::size_t world_generation );
sol::table order_price( sol::this_state lua, const game_handle &seller_handle,
                        const game_handle &buyer_handle, const script_game_id &id, const int count,
                        const game_handle_runtime &runtime, const std::size_t world_generation );
#endif
} // namespace trade_detail
} // namespace cata::lua_platform

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_TRADE_TRADE_INTERNAL_H
