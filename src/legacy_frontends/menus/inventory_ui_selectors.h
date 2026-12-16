#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_SELECTORS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_SELECTORS_H

class inventory_pick_selector : public inventory_selector
{
    public:
        explicit inventory_pick_selector( Character &p,
                                          const inventory_selector_preset &preset = default_preset ) :
            inventory_selector( p, preset ) {
            drag_enabled = false;
            // Same direct-action keys as the pickup (g) interface: wield/wear the
            // highlighted item without leaving the menu.
            ctxt.register_action( "WEAR" );
            ctxt.register_action( "WIELD" );
        }
        bool drag_enabled;
        item_location execute();

    private:
        bool wield_highlighted();
        bool wear_highlighted();
        void refresh_after_use( const item_location &it );
};

class container_inventory_selector : public inventory_pick_selector
{
    public:
        explicit container_inventory_selector( Character &p, item_location &loc,
                                               const inventory_selector_preset &preset = default_preset ) :
            inventory_pick_selector( p, preset ), loc( loc ) {}

    protected:
        header_stats get_raw_stats() const override;

    private:
        item_location loc;
};

// One reload destination: either a MAGAZINE_WELL slot (kind::well) or an
// already-loaded magazine accepting loose ammo (kind::loaded_mag). owner is
// the gun/gunmod containing the well; ui_well_index groups entries in the UI.
struct reload_target {
    enum class kind {
        well,
        loaded_mag,
        // Integral MAGAZINE on a multimag host: target is the host item,
        // pocket_index points at the MAGAZINE pocket for direct deposit.
        integral_magazine,
    };

    item_location target;
    item_location owner;
    int pocket_index = -1;
    int ui_well_index = -1;
    kind kind = kind::well;
};

std::vector<reload_target> get_possible_reload_targets( const item_location &target );

// First reload_target accepting the given ammo, or nullptr.
const reload_target *find_matching_reload_target(
    const std::vector<reload_target> &targets, const item_location &ammo );

// Every reload_target accepting the given ammo. Used to detect ambiguous
// reloads (multiple matching wells / loaded mags) for disambiguation prompts.
std::vector<const reload_target *> find_all_matching_reload_targets(
    const std::vector<reload_target> &targets, const item_location &ammo );
class ammo_inventory_selector : public inventory_selector
{
    public:
        explicit ammo_inventory_selector( Character &you, const item_location &reload_loc,
                                          const inventory_selector_preset &preset = default_preset );

        drop_location execute();
        void set_all_entries_chosen_count();
        // True if the user changed the count for the entry returned by
        // the most recent execute().
        bool last_choice_count_player_adjusted() const {
            return last_player_adjusted;
        }
    private:
        void mod_chosen_count( inventory_entry &entry, int val );
        const item_location reload_loc;
        // Keyed on item_location so the signal survives column rebuilds
        // caused by filtering during the menu session.
        std::vector<item_location> player_adjusted_ammo_locs;
        bool last_player_adjusted = false;
        // Per-well synthetic categories. std::list keeps pointers stable for
        // inventory_entry::custom_category.
        std::list<item_category> reload_well_categories;
};

/**
 * Unlike `inventory_selector` select multiple items. Specify ammount of each item.
 */
class inventory_multiselector : public inventory_selector
{
    public:
        using GetStats = std::function<header_stats( const std::vector<std::pair<item_location, int>> )>;
        explicit inventory_multiselector( Character &p,
                                          const inventory_selector_preset &preset = default_preset,
                                          const std::string &selection_column_title = "",
                                          const GetStats & = {},
                                          bool allow_select_contained = false );
        drop_locations execute( bool allow_empty = false );
        void toggle_entry( inventory_entry &entry, size_t count );
    protected:
        void rearrange_columns( size_t client_width ) override;
        size_t max_chosen_count;
        void set_chosen_count( inventory_entry &entry, size_t count );
        void deselect_contained_items();
        void toggle_entries( int &count, toggle_mode mode = toggle_mode::SELECTED );
        std::vector<std::pair<item_location, int>> to_use;
        std::vector<item_location> usable_locs;
        bool allow_select_contained;
        virtual void on_toggle() {};
        void on_input( const inventory_input &input );
        int count = 0;
        header_stats get_raw_stats() const override;
        void toggle_categorize_contained();
    private:
        std::unique_ptr<inventory_column> selection_col;
        GetStats get_stats;
};

class inventory_haul_selector : public inventory_multiselector
{
    public:
        explicit inventory_haul_selector( Character &p );
        void apply_selection( std::vector<item_location> &items );
};

class haul_selector_preset : public inventory_selector_preset
{
    public:
        bool is_shown( const item_location &item ) const override;
        std::string get_denial( const item_location &item ) const override;
};

class inventory_compare_selector : public inventory_multiselector
{
    public:
        explicit inventory_compare_selector( Character &p );
        std::pair<const item *, const item *> execute();

    protected:
        /// The (up to 2) items to be compared.
        std::vector<const item *> compared;
        void toggle_entry( inventory_entry *entry );
};

class inventory_drop_selector : public inventory_multiselector
{
    public:
        explicit inventory_drop_selector(
            Character &p,
            const inventory_selector_preset &preset = default_preset,
            const std::string &selection_column_title = _( "ITEMS TO DROP" ),
            bool warn_liquid = true );
        drop_locations execute();
    protected:
        header_stats get_raw_stats() const override;

    private:
        bool warn_liquid;
};

class inventory_insert_selector : public inventory_drop_selector
{
    public:
        explicit inventory_insert_selector(
            Character &p,
            const inventory_holster_preset &preset,
            const std::string &selection_column_title = _( "ITEMS TO INSERT" ),
            bool warn_liquid = true );
    protected:
        header_stats get_raw_stats() const override;
};

class pickup_selector : public inventory_multiselector
{
    public:
        explicit pickup_selector( Character &p, const inventory_selector_preset &preset = default_preset,
                                  const std::string &selection_column_title = _( "ITEMS TO PICK UP" ),
                                  const std::set<tripoint_bub_ms> &where = {} );
        drop_locations execute();
        void apply_selection( std::vector<drop_location> selection );

        std::optional<units::volume> overriden_volume;
        std::optional<units::mass> overriden_mass;
    protected:
        header_stats get_raw_stats() const override;
        void reassign_custom_invlets() override;
    private:
        bool wield( int &count );
        bool wear();
        void remove_from_to_use( item_location &it );
        void reopen_menu( const item_location &next_item );
        const std::set<tripoint_bub_ms> where;
};

class unload_selector : public inventory_pick_selector
{
    public:
        explicit unload_selector( Character &p, const inventory_selector_preset &preset = default_preset );
        std::pair<item_location, bool> execute();
    private:
        std::string hint_string();
};

/**
 * Open a container and quickly examine the items contained within.
 *
 * List inventory entries in a pane on the left, and show the results of 'e'xamining the selected item on the right.
 * To use, construct this, add_contained_items(), then execute().
 * TODO: Ideally, add_contained_items could be done automatically on creation without duplicating
 * that code from inventory_selector.
 */
#define EXAMINED_CONTENTS_UNCHANGED 0
#define EXAMINED_CONTENTS_WITH_CHANGES 1
#define NO_CONTENTS_TO_EXAMINE 2
class inventory_examiner : public inventory_selector
{
    private:
        int examine_window_scroll;
        int scroll_item_info_lines;

        void force_max_window_size();

    protected:
        item_location parent_item;
        item_location selected_item;
        catacurses::window w_examine;
        bool changes_made;
        bool parent_was_collapsed;

    public:
        explicit inventory_examiner( Character &p,
                                     item_location item_to_look_inside,
                                     const inventory_selector_preset &preset = default_preset ) :
            inventory_selector( p, preset ) {
            force_max_window_size();
            examine_window_scroll = 0;
            selected_item = item_location::nowhere;
            parent_item = std::move( item_to_look_inside );
            changes_made = false;
            parent_was_collapsed = false;

            // Space in inventory isn't particularly relevant, so don't display it.
            set_display_stats( false );

            setup();
        }

        /**
         * Return false if parent_item has no contents or is otherwise unsuitable for inventory_examiner.
         * Otherwise, return true.
         */
        bool check_parent_item();

        /**
         * If the parent_item had items hidden, re-hide them. Determine the appropriate return value for execute().
         *
         * Called at the end of execute().
         * Check if anything was changed (e.g. show/hide contents), and select the appropriate return value.
         */
        int cleanup() const;

        /**
         * Draw the details of sitem in the w_examine window.
         */
        void draw_item_details( const item_location &sitem );

        /**
         * Display the inventory_examiner menu.
         *
         * Set up ui_adaptor callbacks for w_examine to draw the item detail pane and allow it to be resized.
         * Figure out which item is currently selected and call draw_item_details.
         * Pass essentially everything else back to inventory_selector for handling.
         * If the user changed something while looking through the item's contents (e.g. collapsing a
         * container), return EXAMINED_CONTENTS_WITH_CHANGES to inform the parent window.
         * If the parent_item has no contents to examine, return NO_CONTENTS_TO_EXAMINE, telling
         * the parent window to examine the item with action_examine().
         */
        int execute();

        /**
         * Do initial setup work prior to displaying the window.
         */
        void setup();
};

bool is_worn_ablative( item_location const &container, item_location const &child );


#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_INVENTORY_UI_SELECTORS_H
