#pragma once
#ifndef CATA_SRC_NPCTRADE_H
#define CATA_SRC_NPCTRADE_H

#include <functional>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/dialogue/trade_types.h"
#include "domains/items/item_location.h"
#include "domains/systems/units.h"

constexpr char const *VAR_TRADE_IGNORE = "trade_ignore";

class Character;
class item;
class npc;

class item_pricing
{
    public:
        item_pricing( Character &c, item &it, double v, int count ) : loc( c, &it ), price( v ) {
            set_values( count );
        }

        item_pricing( item_location &&l, double v, int count ) : loc( std::move( l ) ), price( v ) {
            set_values( count );
        }
        void set_values( int ip_count );

        item_location loc;
        double price = 0;
        // Whether this is selected for trading
        bool selected = false;
        bool is_container = false;
        int count = 0;
        int charges = 0;
        int u_has = 0;
        int npc_has = 0;
        int u_charges = 0;
        int npc_charges = 0;
        units::mass weight = 0_gram;
        units::volume vol = 0_ml;
};
namespace npc_trading
{
// A remotely controlled player also has an npc body. Pricing and refusal
// rules apply only to the merchant side of a player trade.
const npc *merchant( const Character &who );

bool pay_npc( npc &np, int cost );
bool pay_npc( npc &np, Character &payer, int cost );

int bionic_install_price( Character &installer, Character &patient, item_location const &bionic );
int adjusted_price( item const *it, int amount, Character const &buyer, Character const &seller );
int trading_price( Character const &buyer, Character const &seller,
                   trade_entry_t const &it );
int trading_price_for_order( Character const &buyer, Character const &seller,
                             item const &it, int count );
int calc_npc_owes_you( const npc &np, int your_balance );
bool npc_will_accept_trade( npc const &np, int your_balance );
bool npc_can_fit_items( npc const &np, trade_select_t const &to_trade );
bool npc_passes_trade_filter( const npc &np, const item &it, const Character &seller );
bool is_item_shown_in_trade( const Character &owner, const Character &counterparty,
                             const item_location &loc );
std::string get_trade_item_denial( const Character &owner, const Character &counterparty,
                                   const item_location &loc );
trade_item_locations get_trade_item_locations( Character &you, npc &trader );
void update_npc_owed( npc &np, int your_balance, int your_sale_value );
int cash_to_favor( const npc &, int cash );

struct trade_terms {
    int balance = 0;
    int owed_after = 0;
    int bank_change = 0;
    int sale_value = 0;
    int purchase_value = 0;
    int owed_before = 0;
    int sold_before = 0;
    int cash_before = 0;
    bool free_exchange = false;

    bool operator==( const trade_terms &rhs ) const;
};

// Callers supply locations from the merchant's and player's current trade
// lists. The engine checks the exact quantities, prices and account.
std::optional<trade_terms> quote_trade( const Character &player, const npc &trader,
                                        const trade_select_t &sales,
                                        const trade_select_t &purchases,
                                        int service_cost, bool use_bank );
bool commit_trade( Character &player, npc &trader, const trade_select_t &sales,
                   const trade_select_t &purchases, int service_cost, bool use_bank,
                   const trade_terms &confirmed,
                   std::vector<tripoint_abs_ms> *changed_tiles = nullptr,
                   const std::function<void()> &after_settlement = {} );
double net_price_adjustment( const Character &buyer, const Character &seller );
bool trade( npc &p, int cost, const std::string &deal );
std::vector<item_pricing> init_selling( npc &p );
} // namespace npc_trading

#endif // CATA_SRC_NPCTRADE_H
