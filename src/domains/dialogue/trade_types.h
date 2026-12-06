#pragma once
#ifndef CATA_SRC_DOMAINS_DIALOGUE_TRADE_TYPES_H
#define CATA_SRC_DOMAINS_DIALOGUE_TRADE_TYPES_H

#include <utility>
#include <vector>

#include "domains/items/item_location.h"

using trade_entry_t = std::pair<item_location, int>;
using trade_select_t = std::vector<trade_entry_t>;

struct trade_item_locations {
    std::vector<item_location> you;
    std::vector<item_location> trader;
};

struct trade_run_result {
    bool traded = false;
    int balance = 0;
    int delta_bank = 0;
    int value_you = 0;
    int value_trader = 0;
    trade_select_t items_you;
    trade_select_t items_trader;
};

#endif // CATA_SRC_DOMAINS_DIALOGUE_TRADE_TYPES_H
