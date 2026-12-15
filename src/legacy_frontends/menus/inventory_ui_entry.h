#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_ENTRY_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_ENTRY_H

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/input/input_context.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "legacy_frontends/legacy_world_globals.h"

class vehicle;
class Character;
class JsonObject;
class JsonOut;
class basecamp;
class inventory_selector_preset;
class item_stack;
class string_input_popup;
class tinymap;
class ui_adaptor;
template <typename E> struct enum_traits;

enum class navigation_mode : int {
    ITEM = 0,
    CATEGORY
};

enum class scroll_direction : int {
    FORWARD = 1,
    BACKWARD = -1
};

enum class toggle_mode : int {
    SELECTED = 0,
    NON_FAVORITE_NON_WORN
};

struct inventory_input;
struct navigation_mode_data;

struct collation_meta_t {
    item_location tip;
    bool collapsed = true;
    bool enabled = true;
};

/**
 * A selectable entry in an inventory_selector.
 */
class inventory_entry
{
    public:
        std::vector<item_location> locations;

        size_t chosen_count = 0;
        int custom_invlet = INT_MIN;
        std::string *cached_name = nullptr;
        std::string *cached_name_full = nullptr;
        unsigned int contents_count = 0;
        size_t cached_denial_space = 0;

        inventory_entry() = default;

        explicit inventory_entry( const item_category *custom_category ) :
            custom_category( custom_category )
        {}

        /**
         * Copy with a new category.
         * Used to copy entries into the "selected" category when they are selected.
         */
        inventory_entry( const inventory_entry &entry, const item_category *custom_category ) :
            inventory_entry( entry ) {
            this->custom_category = custom_category;
            this->cached_category_ptr = nullptr;
        }

        explicit inventory_entry( const std::vector<item_location> &locations,
                                  const item_category *custom_category = nullptr,
                                  bool enabled = true,
                                  const size_t chosen_count = 0,
                                  size_t generation_number = 0,
                                  item_location topmost_parent = {}, bool chevron = false ) :
            locations( locations ),
            chosen_count( chosen_count ),
            topmost_parent( std::move( topmost_parent ) ),
            generation( generation_number ),
            chevron( chevron ),
            enabled( enabled ),
            custom_category( custom_category ) {
        }

        bool operator==( const inventory_entry &other ) const;
        bool operator!=( const inventory_entry &other ) const {
            return !( *this == other );
        }

        explicit operator bool() const {
            return !is_null();
        }
        /** Whether the entry is null (dummy). */
        bool is_null() const {
            return get_category_ptr() == nullptr;
        }
        /** Whether the entry is an item. */
        bool is_item() const {
            return !locations.empty();
        }
        /** Whether the entry is a category. */
        bool is_category() const {
            return !is_null() && !is_item();
        }
        /** Whether it is hidden in inventory screen. */
        bool is_hidden( std::optional<bool> const &hide_entries_override ) const;

        /** Whether the entry can be selected. */
        bool is_selectable() const {
            return is_item() && enabled;
        }

        bool is_highlightable( bool skip_unselectable ) const {
            return is_item() && ( enabled || !skip_unselectable );
        }

        bool is_collated() const {
            return static_cast<bool>( collation_meta );
        }

        bool is_collation_header() const {
            return is_collated() && chevron;
        }

        bool is_collation_entry() const {
            return is_collated() && !chevron;
        }

        const item_location &any_item() const {
            if( locations.empty() ) {
                debugmsg( "inventory_entry::any_item called on a non-item entry.  "
                          "Test inventory_entry::is_item before calling this function." );
                return item_location::nowhere;
            } else {
                return locations.front();
            }
        }

        size_t get_stack_size() const {
            return locations.size();
        }

        int get_total_charges() const;
        int get_selected_charges() const;

        size_t get_available_count() const;
        const item_category *get_category_ptr() const;
        int get_invlet() const;
        nc_color get_invlet_color() const;
        void update_cache();
        bool highlight_as_parent = false;
        bool highlight_as_child = false;
        bool collapsed = false;
        /// Topmost visible parent, used for visibility checks.
        item_location topmost_parent;
        std::shared_ptr<collation_meta_t> collation_meta;
        size_t generation = 0;
        /// For collation: true = header, false = entry.
        bool chevron = false;
        int indent = 0;
        /// Whether this entry is selectable, highlightable.
        mutable bool enabled = true;
        void cache_denial( inventory_selector_preset const &preset ) const;
        mutable std::optional<std::string> denial;

        void set_custom_category( const item_category *category ) {
            custom_category = category;
            cached_category_ptr = nullptr;
        }

        void reset_collation() {
            if( is_collation_header() ) {
                chevron = false;
            }
            collation_meta.reset();
        }
        struct entry_cell_cache_t {
            nc_color color = c_unset;
            std::vector<std::string> text;
            int lang_version = 0;
        };

        const entry_cell_cache_t &get_entry_cell_cache( inventory_selector_preset const &preset ) const;
        void make_entry_cell_cache( inventory_selector_preset const &preset,
                                    bool update_only = true ) const;
        void reset_entry_cell_cache() const;

    private:
        mutable item_category const *custom_category = nullptr;
        mutable item_category const *cached_category_ptr = nullptr;
    protected:
        /// Indent the entry if it is contained in an item.
        bool _indent = true;
        mutable std::optional<entry_cell_cache_t> entry_cell_cache;

};

struct inventory_selector_save_state;

/**
 * Handle how inventory_entry are displayed and selected in an inventory_selector.
 */
class inventory_selector_preset
{
    public:
        inventory_selector_preset();
        virtual ~inventory_selector_preset() = default;

        /** Does this entry satisfy the basic preset conditions? */
        virtual bool is_shown( const item_location &loc ) const;


        /**
         * The reason why this entry cannot be selected.
         * @return Either the reason of denial or empty string if it's accepted.
         */
        virtual std::string get_denial( const item_location & ) const {
            return std::string();
        }
        /** Whether the first item is considered to go before the second. */
        virtual bool sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const;
        virtual bool cat_sort_compare( const inventory_entry &lhs, const inventory_entry &rhs ) const;
        /** Color that will be used to display the entry string. */
        virtual nc_color get_color( const inventory_entry &entry ) const;

        std::string get_denial( const inventory_entry &entry ) const;
        /** Text in the cell. */
        std::string get_cell_text( const inventory_entry &entry, size_t cell_index ) const;
        /** @return Whether the cell is a stub. */
        bool is_stub_cell( const inventory_entry &entry, size_t cell_index ) const;
        /** Number of cells in the preset. */
        size_t get_cells_count() const {
            return cells.size();
        }
        /** Whether items should make new stacks if components differ. */
        bool get_checking_components() const {
            return check_components;
        }

        std::vector<pocket_type> get_pocket_type() const {
            return _pk_type;
        }

        bool has_pocket_type( pocket_type pt ) const {
            return std::find( _pk_type.begin(), _pk_type.end(), pt ) != _pk_type.end();
        }

        virtual std::function<bool( const inventory_entry & )> get_filter( const std::string &filter )
        const;

        bool indent_entries() const {
            return _indent_entries;
        }

        bool collate_entries() const {
            return _collate_entries;
        }

        inventory_selector_save_state *save_state = nullptr;

    protected:
        /** Text of the first column (default: item name). */
        virtual std::string get_caption( const inventory_entry &entry ) const;
        /**
         * Append a new cell to the preset.
         * @param func The function that returns text for the cell.
         * @param title Title of the cell.
         * @param stub The cell won't be "revealed" if it contains only this value
         */
        void append_cell( const std::function<std::string( const item_location & )> &func,
                          const std::string &title = std::string(),
                          const std::string &stub = std::string() );
        void append_cell( const std::function<std::string( const inventory_entry & )> &func,
                          const std::string &title = std::string(),
                          const std::string &stub = std::string() );
        bool check_components = false;

        /// Whether to indent contained entries in the menu.
        bool _indent_entries = true;
        bool _collate_entries = false;

        std::vector<pocket_type> _pk_type = { pocket_type::CONTAINER };

    private:
        class cell_t
        {
            public:
                cell_t( const std::function<std::string( const inventory_entry & )> &func,
                        const std::string &title, const std::string &stub ) :
                    title( title ),
                    stub( stub ),
                    func( func ) {}

                std::string get_text( const inventory_entry &entry ) const;

                std::string title;
                std::string stub;

            private:
                std::function<std::string( const inventory_entry & )> func;
        };

        std::vector<cell_t> cells;
};

/**
 * Preset for putting items inside valid containers.
 */
class inventory_holster_preset : public inventory_selector_preset
{
    public:
        explicit inventory_holster_preset( item_location holster, Character *c )
            : holster( std::move( holster ) ), who( c ) {
        }
        const item_location &get_holster() const;
        /** Does this entry satisfy the basic preset conditions? */
        bool is_shown( const item_location &contained ) const override;
        std::string get_denial( const item_location &it ) const override;
    private:
        /// The item that we are putting something into.
        item_location holster;
        Character *who = nullptr;
};

const inventory_selector_preset default_preset;


#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_ENTRY_H
