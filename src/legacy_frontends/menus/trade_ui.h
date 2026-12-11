#pragma once
#ifndef CATA_SRC_TRADE_UI_H
#define CATA_SRC_TRADE_UI_H

#include <array>
#include <cstddef>
#include <memory>
#include <queue>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/creatures/creature.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/dialogue/trade_types.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "domains/items/item_location.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/units.h"

class npc;
class trade_ui;

class trade_selector : public inventory_drop_selector
{
    public:
        explicit trade_selector( trade_ui *parent, Character &u,
                                 inventory_selector_preset const &preset = default_preset,
                                 std::string const &selection_column_title = _( "TRADE OFFER" ),
                                 // NOLINTNEXTLINE(cata-use-named-point-constants)
                                 point const &size = { -1, -1 }, point const &origin = { -1, -1 } );
        using entry_t = trade_entry_t;
        using select_t = trade_select_t;
        void execute();
        void on_toggle() override;
        select_t to_trade() const;
        std::vector<item_location> get_item_locations() const;
        void resize( point const &size, point const &origin );
        shared_ptr_fast<ui_adaptor> get_ui() const;
        input_context const *get_ctxt() const;

        static constexpr char const *ACTION_AUTOBALANCE = "AUTO_BALANCE";
        static constexpr char const *ACTION_BANKBALANCE = "BANK_BALANCE";
        static constexpr char const *ACTION_SWITCH_PANES = "SWITCH_LISTS";
        static constexpr char const *ACTION_TRADE_OK = "CONFIRM";
        static constexpr char const *ACTION_TRADE_CANCEL = "QUIT";

    private:
        trade_ui *_parent;
        shared_ptr_fast<ui_adaptor> _ui;
        input_context _ctxt_trade;
};

class trade_preset : public inventory_selector_preset
{
    public:
        explicit trade_preset( Character const &you, Character const &trader );

        bool is_shown( item_location const &loc ) const override;
        std::string get_denial( const item_location &loc ) const override;
        bool cat_sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const override;

    private:
        Character const &_u, &_trader;
};

class trade_ui
{
    public:
        using pane_t = trade_selector;
        using party_t = Character;
        using entry_t = trade_selector::entry_t;
        using select_t = trade_selector::select_t;
        using currency_t = int;
        using trade_result_t = trade_run_result;
        using item_locations_t = trade_item_locations;

        enum class event { TRADECANCEL = 0, TRADEOK = 1, SWITCH = 2, NEVENTS = 3 };

        trade_ui( party_t &you, npc &trader, currency_t cost = 0, std::string title = _( "Trade" ) );

        /**
         * Collect the exact items shown as selectable in each side of the normal trade UI.
         * This intentionally shares the trade panes' source and denial logic.
         */
        static item_locations_t get_item_locations( party_t &you, npc &trader );

        void pushevent( event const &ev );

        trade_result_t perform_trade();
        void recalc_values_cpane();
        void autobalance();
        void bank_balance();
        void resize();

        constexpr static int header_size = 5;

    private:
        constexpr static std::size_t npanes = 2;
        using panecont_t = std::array<std::unique_ptr<pane_t>, npanes>;
        using values_t = std::array<currency_t, npanes>;
        using parties_t = std::array<party_t *, npanes>;

        constexpr static panecont_t::size_type _trader = 0;
        constexpr static panecont_t::size_type _you = 1;

        trade_preset _upreset, _tpreset;
        panecont_t _panes;
        values_t _trade_values{};
        parties_t _parties;
        std::queue<event> _queue;
        panecont_t::size_type _cpane = 0;
        bool _exit = true;
        bool _traded = false;
        currency_t _cost = 0;
        currency_t _balance = 0;
        currency_t _bank = 0;
        currency_t _delta_bank = 0;
        std::string const _title;
        catacurses::window _header_w;
        ui_adaptor _header_ui;

        void _process( event const &ev );
        bool _confirm_trade() const;
        void _draw_header();
};

#endif // CATA_SRC_TRADE_UI_H
