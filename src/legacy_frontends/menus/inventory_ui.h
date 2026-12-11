#pragma once
#ifndef CATA_SRC_INVENTORY_UI_H
#define CATA_SRC_INVENTORY_UI_H

#include "legacy_frontends/menus/inventory_ui_hdr_entry.h"
#include "legacy_frontends/menus/inventory_ui_hdr_column.h"

/**
 * Select an item from one or more inventory_column.
 *
 * Make and hold the item list to select from. Filter it using inventory_selector_preset.
 * Draw the menu including header and hint. Agregate items by category.
 * Handle input and invlets.
 * Select or examine an item.
 */
class inventory_selector
{
    public:
        explicit inventory_selector( Character &u,
                                     const inventory_selector_preset &preset = default_preset );
        virtual ~inventory_selector();
        /** These functions add items from map / vehicles. */
        bool add_contained_items( item_location &container );
        bool add_contained_items( item_location &container, inventory_column &column,
                                  const item_category *custom_category = nullptr, item_location const &topmost_parent = {},
                                  int indent = 0, bool add_efiles = false );
        void add_contained_gunmods( Character &you, item &gun );
        bool add_contained_ebooks( item_location &container );
        bool add_contained_efiles( item_location &container );
        void add_character_items( Character &character, bool add_efiles = false );
        void add_character_ebooks( Character &character );
        void add_map_items( const tripoint_bub_ms &target, bool add_efiles = false );
        void add_inaccessible_map_items( const tripoint_bub_ms &target, bool add_efiles = false );
        void add_vehicle_items( const tripoint_bub_ms &target, bool add_efiles = false,
                                std::set<std::pair<const vehicle *, int>> *seen_parts = nullptr );
        void add_vehicle_tank_items();
        void add_nearby_items( int radius = 1, bool add_efiles = false );
        void add_remote_map_items( tinymap *remote_map, const tripoint_omt_ms &target );
        void add_basecamp_items( const basecamp &camp );
        /** Remove all items. */
        void clear_items();
        /** Assign a title. Shown on top of the menu. */
        void set_title( const std::string &title ) {
            this->title = title;
        }
        /** Assign a hint. */
        void set_hint( const std::string &hint ) {
            this->hint = hint;
        }
        /** Specify whether the header should show stats (weight and volume). */
        void set_display_stats( bool display_stats ) {
            this->display_stats = display_stats;
        }
        /** @return true when the selector is empty. */
        bool empty() const;
        /** @return true when there are enabled entries to select. */
        bool has_available_choices() const;
        uint64_t item_entry_count() const;
        drop_location get_only_choice() const;

        /** Apply filter string to all columns. */
        void set_filter( const std::string &str );
        /** Get the last filter string set by set_filter or entered by the player. */
        std::string get_filter() const;

        /** Key description for an action registered in this selector's input context. */
        std::string key_desc( const std::string &action ) const;

        enum selector_invlet_type {
            SELECTOR_INVLET_DEFAULT,
            SELECTOR_INVLET_NUMERIC,
            SELECTOR_INVLET_ALPHA
        };
        /** Set the letter group to use for automatic inventory letters. */
        void set_invlet_type( selector_invlet_type type ) {
            this->invlet_type_ = type;
        }
        /** @return the letter group to use for automatic inventory letters. */
        selector_invlet_type invlet_type() {
            return this->invlet_type_;
        }
        /** Set whether to show inventory letters. */
        void show_invlet( bool show ) {
            this->use_invlet = show;
        }
        /** @return true if invlets should be used on this menu. */
        bool showing_invlet() const {
            return this->use_invlet;
        }

        void categorize_map_items( bool toggle );

        void remove_duplicate_itypes( bool include_variants );

        /// An array of cells for the stat lines. Example: ["Weight (kg)", "10", "/", "20"].
        using stat = std::array<std::string, 4>;
        using stats = std::array<stat, 3>; // legacy
        using header_stats_line = std::vector<std::string>;
        using header_stats = std::vector<header_stats_line>;
        static header_stats convert_stats_to_header_stats( const stats &old_stats );

    protected:
        Character &u;
        const inventory_selector_preset &preset;

        /**
         * The input context for navigation, already contains some actions for movement.
         */
        input_context ctxt;

        const item_category *naturalize_category( const item_category &category,
                const tripoint_bub_ms &pos );

        inventory_entry *add_entry( inventory_column &target_column,
                                    std::vector<item_location> &&locations,
                                    const item_category *custom_category = nullptr,
                                    size_t chosen_count = 0, item_location const &topmost_parent = {},
                                    bool chevron = false );
        /** Like add_entry, for locations the preset already agreed to show. */
        inventory_entry *add_shown_entry( inventory_column &target_column,
                                          std::vector<item_location> &&locations,
                                          const item_category *custom_category = nullptr,
                                          size_t chosen_count = 0, item_location const &topmost_parent = {},
                                          bool chevron = false );
        /**
         * Recursively add containers (and contents) as entries.
         */
        bool add_entry_rec( inventory_column &entry_column, inventory_column &children_column,
                            item_location &loc, item_category const *entry_category = nullptr,
                            item_category const *children_category = nullptr,
                            item_location const &topmost_parent = {}, int indent = 0, bool add_efiles = false );

        bool drag_drop_item( item *sourceItem, item *destItem );

        inventory_input get_input();
        inventory_input process_input( const std::string &action, int ch );

        /**
         * Act according to an action from the input_context.
         * Handle all actions standard to derived classes.
         */
        void on_input( const inventory_input &input );
        /** Entry has been changed. */
        void on_change( const inventory_entry &entry );

        shared_ptr_fast<ui_adaptor> create_or_get_ui_adaptor();

        size_t get_layout_width() const;
        size_t get_layout_height() const;

        /**
         * Query user for a string and return it.
         * @param val The default value to have set in the query prompt.
         * @return A tuple of a bool and string, bool is true if user confirmed.
         */
        std::pair< bool, std::string > query_string( const std::string &val, bool end_with_toggle = false,
                bool live_filter = false );
        /** Query the user for a filter and apply it. */
        void query_set_filter();
        /** Query the user for a count and return it. */
        int query_count( char init = 0, bool end_with_toggle = false );

        /** Tackle screen overflow. */
        virtual void rearrange_columns( size_t client_width );

        static header_stats_line build_weight_and_volume_stats_line(
            units::mass weight_carried, units::mass weight_capacity, const std::string &weight_label,
            const units::volume &volume_in_pockets, const units::volume &volume_of_pockets,
            const std::string &volume_label
        );
        static header_stats_line build_selection_stats_line(
            units::volume volume, units::mass weight
        );
        static header_stats_line build_pocket_stats_line(
            const std::string &prefix,
            const item_pocket *free_pocket,
            units::volume free_pocket_volume,
            units::length free_pocket_length,
            int free_pocket_copies
        );
        static header_stats_line build_pocket_stats_line(
            const std::string &prefix,
            const item_pocket *free_pocket,
            units::volume free_pocket_volume,
            units::length free_pocket_length,
            int free_pocket_copies,
            const item_pocket *max_pocket,
            units::volume max_pocket_volume,
            units::length max_pocket_length
        );
    public:
        using pocket_with_constraint = std::pair<const item_pocket *, pocket_constraint>;
        static bool pockets_match( const pocket_with_constraint &a, const pocket_with_constraint &b );
        // returns strings describing the volume and length of a given space (volume)
        static std::tuple<std::string, std::string> build_space_stats( units::volume size,
                units::length min_length, units::length max_length, bool is_restricted );
        // returns build_space_stats to use when such a space doesn't exist
        static std::tuple<std::string, std::string> build_invalid_space_stats();
    protected:
        /** returns a multiline block with an overview of space available in the given pockets.
        * Total volume and weight are given explicitly, as the desired value might not be a simple sum of contents/capacities of all pockets.
        * @param pockets pockets, with their corresponding constrainsts from outer pockets, to consider for summary
        * @param show_unconstrained_max_space if set, the "max size" summary will show the "true" max and not apply constraints from outer pockets.
        *   this is useful when reporting on a particular item rather than the inventory as a whole.
        */
        static header_stats get_pocket_summary_header_stats(
            const units::mass &weight_carried, const units::mass &weight_capacity,
            const units::volume &volume_in_pockets, const units::volume &volume_of_pockets,
            std::vector<pocket_with_constraint> pockets, bool show_unconstrained_max_space,
            const std::string *weight_label_override = nullptr,
            const std::string *volume_label_override = nullptr
        );
        // this string is detected to indicate text rows must be aligned at this point.
        // NOLINTNEXTLINE(cata-text-style): the tab is not printed.
        static constexpr const char *header_stats_tab_stop = "\t";


        /**
         * Get stats to display in the top right.
         *
         * By default, compute volume/weight numbers for the u Character.
         */
        virtual header_stats get_raw_stats() const;

        std::vector<std::string> get_stats() const;
        std::pair<std::string, nc_color> get_footer( navigation_mode m ) const;

        size_t get_header_height() const;
        size_t get_header_min_width() const;
        size_t get_footer_min_width() const;

        /** @return an entry from all entries by its invlet. */
        inventory_entry *find_entry_by_invlet( int invlet ) const;

        inventory_entry *find_entry_by_coordinate( const point &coordinate ) const;
        inventory_entry *find_entry_by_location( item_location &loc ) const;

        const std::vector<inventory_column *> &get_all_columns() const {
            return columns;
        }
        std::vector<inventory_column *> get_visible_columns() const;

        std::vector< std::pair<inclusive_rectangle<point>, inventory_entry *>> rect_entry_map;
        /** Highlight the parent and contents of the highlighted item. */
        void highlight();

        /**
         * Show detailed item information for the selected item.
         *
         * Called from on_input() after user input of EXAMINE action.
         * Also called from on_input() on action EXAMINE_CONTENTS if sitem has no contents
         *
         * @param sitem the item to examine.
         */
        void action_examine( const item_location &sitem );

        virtual void reassign_custom_invlets();
        std::vector<inventory_column *> columns;

        // NOLINTNEXTLINE(cata-use-named-point-constants)
        point _fixed_origin{ -1, -1 }, _fixed_size{ -1, -1 };
        bool _categorize_map_items = false;
        bool force_single_column = false;

    private:
        // These functions are called from resizing/redraw callbacks of ui_adaptor
        // and should not be made protected or public.
        void prepare_layout( size_t client_width, size_t client_height );
        void prepare_layout();

        void resize_window( int width, int height );
        void refresh_window();

        void draw_header( const catacurses::window &w ) const;
        void draw_footer( const catacurses::window &w ) const;
        void draw_columns( const catacurses::window &w );
        void draw_frame( const catacurses::window &w ) const;
        void _add_map_items( tripoint_bub_ms const &target, item_category const &cat, item_stack &items,
                             std::function<item_location( item & )> const &floc, bool add_efiles = false );

    public:
        /**
         * Highlight a location.
         * @param loc Location to highlight.
         * @return true on success.
         */
        bool highlight( const item_location &loc, bool hidden = false, bool front_only = false );

        const inventory_entry &get_highlighted() const {
            return get_active_column().get_highlighted();
        }

        item_location get_collation_next() const;

        void highlight_position( std::pair<size_t, size_t> position ) {
            prepare_layout();
            set_active_column( position.first );
            get_active_column().highlight( position.second, scroll_direction::BACKWARD );
        }

        bool highlight_one_of( const std::vector<item_location> &locations, bool hidden = false );

        std::pair<size_t, size_t> get_highlighted_position() const {
            std::pair<size_t, size_t> position;
            position.first = active_column_index;
            position.second = get_active_column().get_highlighted_index();
            return position;
        }

        inventory_column &get_column( size_t index ) const;
        inventory_column &get_active_column() const {
            return get_column( active_column_index );
        }

        void toggle_categorize_contained();
        void set_active_column( size_t index );
        void toggle_skip_unselectable();

        using uimode = inventory_uimode;

    protected:
        size_t get_columns_width( const std::vector<inventory_column *> &columns ) const;
        /** @return Percentage of the window occupied by columns. */
        double get_columns_occupancy_ratio( size_t client_width ) const;
        /** @return Do the visible columns need to be center-aligned? */
        bool are_columns_centered( size_t client_width ) const;
        /** @return Are visible columns wider than available width? */
        bool is_overflown( size_t client_width ) const;

        bool is_active_column( const inventory_column &column ) const {
            return &column == &get_active_column();
        }

        void append_column( inventory_column &column );

        /**
         * Activate either previous or next column.
         * @param dir Forward - next column, backward - previous.
         */
        void toggle_active_column( scroll_direction dir );

        void refresh_active_column() {
            if( !get_active_column().activatable() ) {
                toggle_active_column( scroll_direction::FORWARD );
            }
        }
        void toggle_navigation_mode();

        const navigation_mode_data &get_navigation_data( navigation_mode m ) const;

    private:
        catacurses::window w_inv;

        weak_ptr_fast<ui_adaptor> ui;

        std::unique_ptr<string_input_popup> spopup;

        std::string title;
        std::string hint;
        size_t active_column_index;
        std::list<item_category> categories;
        navigation_mode mode;

        /// Column for own inventory items.
        inventory_column own_inv_column;
        /// Column for own gear (weapon, armor) items.
        inventory_column own_gear_column;
        /// Column for map and vehicle items.
        inventory_column map_column;

        /// Width of the window border.
        const int border = 1;
        std::string filter;

        bool is_empty = true;
        bool display_stats = true;
        bool use_invlet = true;
        selector_invlet_type invlet_type_ = SELECTOR_INVLET_DEFAULT;
        size_t entry_generation_number = 0;

        static bool skip_unselectable;

        uimode _uimode = uimode::categories;

        void _categorize( inventory_column &col );
        void _uncategorize( inventory_column &col );

    public:
        std::string action_bound_to_key( char key ) const;
};

inventory_selector::stat display_stat( const std::string &caption, int cur_value, int max_value,
                                       const std::function<std::string( int )> &disp_func );

#include "legacy_frontends/menus/inventory_ui_hdr_selectors.h"

#endif // CATA_SRC_INVENTORY_UI_H
