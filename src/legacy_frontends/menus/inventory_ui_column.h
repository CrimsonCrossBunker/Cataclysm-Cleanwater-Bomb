#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_COLUMN_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_COLUMN_H

#include "legacy_frontends/menus/inventory_ui_entry.h"

/**
 * Collection of inventory_entry.
 */
class inventory_column
{
    public:
        explicit inventory_column( const inventory_selector_preset &preset = default_preset );

        virtual ~inventory_column() = default;

        bool empty() const {
            return entries.empty();
        }
        /**
         * Can this column be activated?
         * @return Whether the column contains selectable entries.
         * Note: independent from 'allows_selecting'.
         */
        virtual bool activatable() const;
        /** Is this column visible? */
        bool visible() const {
            return !empty() && visibility && preset.get_cells_count() > 0;
        }
        /**
         * Does this column allow selecting?
         * "Cosmetic" columns (list of selected items) can explicitly prohibit selecting.
         * Note: independent from 'activatable'.
         */
        virtual bool allows_selecting() const {
            return true;
        }

        size_t page_index() const {
            return page_of( page_offset );
        }

        size_t pages_count() const {
            return page_of( entries.size() + entries_per_page - 1 );
        }

        bool has_available_choices() const;
        bool is_selected( const inventory_entry &entry ) const;
        bool is_highlighted( const inventory_entry &entry ) const;

        /**
         * Does this entry belong to the selected category?
         * When @ref navigation_mode::ITEM is used it's equivalent to @ref is_selected().
         */
        bool is_selected_by_category( const inventory_entry &entry ) const;

        const inventory_entry &get_highlighted() const;
        inventory_entry &get_highlighted();
        std::vector<inventory_entry *> get_all_selected() const;
        using get_entries_t = std::vector<inventory_entry *>;
        using ffilter_t = std::function<bool( const inventory_entry &entry )>;
        get_entries_t get_entries( const ffilter_t &filter_func,
                                   bool include_hidden = false ) const;

        inventory_entry *find_by_invlet( int invlet ) const;
        inventory_entry *find_by_location( item_location const &loc, bool hidden = false ) const;

        void draw( const catacurses::window &win, const point &p,
                   std::vector< std::pair<inclusive_rectangle<point>, inventory_entry *>> &rect_entry_map );

        inventory_entry *add_entry( const inventory_entry &entry );
        void move_entries_to( inventory_column &dest );
        void clear();
        void set_stack_favorite( inventory_entry &entry, bool favorite );

        void set_collapsed( inventory_entry &entry, bool collapse );

        /** Highlight the specified location. */
        bool highlight( const item_location &loc, bool front_only = false );

        /**
         * Change the highlight.
         * @param new_index Index of the entry to highlight.
         * @param dir If the entry is not highlightable, move in the specified direction.
         */
        void highlight( size_t new_index, scroll_direction dir );

        size_t get_highlighted_index() const {
            return highlighted_index;
        }

        void set_multiselect( bool multiselect ) {
            this->multiselect = multiselect;
        }

        void set_visibility( bool visibility ) {
            this->visibility = visibility;
        }

        void set_width( size_t new_width );
        void set_height( size_t new_height );
        size_t get_width() const;
        size_t get_height() const;
        /** Expand the column to fit the new entry. */
        void expand_to_fit( inventory_entry &entry, bool with_denial = true );
        /** Reset width to the original (unchanged). */
        virtual void reset_width( const std::vector<inventory_column *> &all_columns );
        /** Return the next custom inventory letter. */
        int reassign_custom_invlets( const Character &p, int min_invlet, int max_invlet );
        int reassign_custom_invlets( int cur_idx, std::string_view pickup_chars );
        /** Reorder entries, repopulate titles, adjust to the new height. */
        virtual void prepare_paging( const std::string &filter = "" );

        // EVENT HANDLERS
        virtual void on_input( const inventory_input &input );
        /** The entry has been changed. */
        virtual void on_change( const inventory_entry &entry );
        /** The column has been activated. */
        virtual void on_activate() {
            active = true;
        }
        /** The column has been deactivated. */
        virtual void on_deactivate() {
            active = false;
        }
        /** The selection mode has been changed. */
        virtual void on_mode_change( navigation_mode mode ) {
            this->mode = mode;
        }

        virtual void set_filter( const std::string &filter );

        /// Whether or not to indent contained entries.
        bool indent_entries() const {
            if( indent_entries_override ) {
                return *indent_entries_override;
            } else {
                return preset.indent_entries();
            }
        }

        bool collate_entries() const {
            return preset.collate_entries();
        }

        void set_indent_entries_override( bool entry_override ) {
            indent_entries_override = entry_override;
        }

        void clear_indent_entries_override() {
            indent_entries_override = std::nullopt;
        }

        void invalidate_paging() {
            paging_is_valid = false;
        }

        /** Toggle the ability to highlight unselectable entries. */
        void toggle_skip_unselectable( bool skip );
        void collate();
        void uncollate();
        virtual void cycle_hide_override();

        /**
         * Call after items are added to reduce entries to a std::set of single itype_ids.
         * @param include_variants - if true, treat variants as itype_ids -- so two identical variants will
         * still be removed but different variants of the same itype_id will not.
         */
        void remove_duplicate_itypes( bool include_variants );

    protected:
        /**
         * Move the selection.
         */
        void move_selection( scroll_direction dir );
        void move_selection_page( scroll_direction dir );
        void scroll_selection_page( scroll_direction dir );

        size_t next_highlightable_index( size_t index, scroll_direction dir ) const;

        size_t page_of( size_t index ) const;
        size_t page_of( const inventory_entry &entry ) const;

        bool sort_compare( inventory_entry const &lhs, inventory_entry const &rhs );
        bool indented_sort_compare( inventory_entry const &lhs, inventory_entry const &rhs );
        bool collated_sort_compare( inventory_entry const &lhs, inventory_entry const &rhs );

        /**
         * Indentation of the entry.
         * @param entry The entry to check.
         * @returns Either left indent when it's zero, or a gap between cells.
         */
        size_t get_entry_indent( const inventory_entry &entry ) const;
        /**
         *  Overall cell width.
         *  If corresponding cell is not empty (its width is greater than zero),
         *  then a value returned by inventory_column::get_entry_indent() is added to the result.
         */
        size_t get_entry_cell_width( const inventory_entry &entry, size_t cell_index ) const;
        /** Sum of the cell widths. */
        size_t get_cells_width() const;

        const inventory_selector_preset &preset;

        using entries_t = std::vector<inventory_entry>;
        entries_t entries;
        entries_t entries_hidden;
        navigation_mode mode = navigation_mode::ITEM;
        bool active = false;
        bool multiselect = false;
        bool paging_is_valid = false;
        bool visibility = true;

        size_t highlighted_index = std::numeric_limits<size_t>::max();
        size_t page_offset = 0;
        size_t entries_per_page = std::numeric_limits<size_t>::max();
        size_t height = std::numeric_limits<size_t>::max();
        size_t reserved_width = 0;
        std::optional<bool> hide_entries_override = std::nullopt;

    private:
        struct cell_t {
            /// Current cell widths. Can be affected by set_width().
            size_t current_width = 0;
            /// Minimal cell widths. To embrace all the entries nicely.
            size_t real_width = 0;

            bool visible() const {
                return current_width > 0;
            }
            /** @return Gap before the cell. Negative value means the cell is shrunk. */
            int gap() const {
                return current_width - real_width;
            }
        };

        std::vector<cell_t> cells;

        std::optional<bool> indent_entries_override = std::nullopt;
        /** @return Number of visible cells. */
        size_t visible_cells() const;
        void _get_entries( get_entries_t *res, entries_t const &ent,
                           const ffilter_t &filter_func ) const;
        static void _move_entries_to( entries_t const &ent, inventory_column &dest );
        static void _reset_collation( entries_t &ent );

        bool skip_unselectable = false;
        bool _collated = false;
};

class selection_column : public inventory_column
{
    public:
        selection_column( const std::string &id, const std::string &name );
        ~selection_column() override;

        bool activatable() const override {
            return inventory_column::activatable() && pages_count() > 1;
        }

        bool allows_selecting() const override {
            return false;
        }

        void reset_width( const std::vector<inventory_column *> &all_columns ) override;

        void prepare_paging( const std::string &filter = "" ) override;

        void on_change( const inventory_entry &entry ) override;
        void on_mode_change( navigation_mode ) override {
            // Intentionally ignore mode change.
        }

        void set_filter( const std::string &filter ) override;
        void cycle_hide_override() override;

    private:
        const pimpl<item_category> selected_cat;
        inventory_entry last_changed;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_COLUMN_H
