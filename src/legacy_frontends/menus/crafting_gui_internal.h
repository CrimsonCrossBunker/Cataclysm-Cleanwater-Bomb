#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_GUI_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_GUI_INTERNAL_H

#include <imgui/imgui.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/char_crafting_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/color.h"
#include "domains/systems/output_text.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/crafting_gui.h"
#include "legacy_frontends/menus/crafting_gui_helpers.h"
#include "legacy_frontends/output.h"

class item;
class uilist;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::legacy_frontends::menus::crafting_detail
{

// Batch size limits for the crafting UI.
// Quick batch mode shows a scrollable list of 1..50 entries.
// Direct numeric input allows entering a larger amount without expanding the list.
inline constexpr int crafting_batch_quick_max = 50;

bool clickable_text( const char *label, nc_color col,
                     int nav_idx = -1, int nav_cursor = -1, int nav_activated = -1 );
std::string get_cat_unprefixed( std::string_view prefixed_name );
std::string get_subcat_unprefixed( std::string_view cat, const std::string &prefixed_name );
input_context make_crafting_context( bool highlight_unread_recipes );
void sync_crafter_ui_to_world( const Character *crafter );
void nested_toggle( recipe_id rec, bool &recalc, bool &keepline, const Character *crafter );
bool selection_ok( const std::vector<const recipe *> &list, int current_line,
                   bool nested_acceptable );
bool filter_crafting_recipes( std::string &filterstring );
int choose_crafter( const std::vector<Character *> &crafting_group, int crafter_i,
                    const recipe *rec, bool rec_valid );
std::string peek_related_recipe( const recipe *current, const recipe_subset &available,
                                 Character &crafter );
int related_menu_fill( uilist &rmenu,
                       const std::vector<std::pair<itype_id, std::string>> &related_recipes,
                       const recipe_subset &available,
                       const ccb::sim::WorldRuntime *wr = nullptr );
void compare_recipe_with_item( const item &recipe_item, Character &crafter );
void prioritize_components( const recipe &recipe, Character &crafter );
void deprioritize_components( const recipe &recipe );

class recipe_result_info_cache
{
        Character &crafter;
        std::vector<iteminfo> info;
        const recipe *last_recipe = nullptr;
        int last_panel_width = 0;
        int cached_batch_size = 0;
        bool cached_full_info = true;
        int lang_version = 0;
    public:
        explicit recipe_result_info_cache( Character &c ) : crafter( c ) {}
        item_info_data get_result_data( const recipe *rec, int batch_size,
                                        int &scroll_pos, int panel_width,
                                        bool full_info = true ) {
            if( lang_version == ::detail::get_current_language_version()
                && rec == last_recipe && rec != nullptr
                && panel_width == last_panel_width
                && batch_size == cached_batch_size
                && full_info == cached_full_info ) {
                return item_info_data( "", "", info, {}, scroll_pos );
            }
            lang_version = ::detail::get_current_language_version();
            last_recipe = rec;
            last_panel_width = panel_width;
            cached_batch_size = batch_size;
            cached_full_info = full_info;
            scroll_pos = 0;
            info = recipe_result_info( *rec, crafter, batch_size, panel_width, full_info );
            return item_info_data( "", "", info, {}, scroll_pos );
        }
};

class crafting_ui_impl : public cataimgui::window
{
    public:
        crafting_ui_impl( Character *crafter, const recipe_id &goto_recipe,
                          std::string filterstring, bool camp_crafting,
                          temp_crafting_inventory *inventory_override );

        void process_action( const std::string &action_in, input_context &ctxt );
        void set_input_context( const input_context *ctxt ) {
            ctxt_ptr = ctxt;
        }

        bool is_done() const {
            return done;
        }
        bool is_info_nav() const {
            return info_panel.info_nav_active;
        }
        Character *get_crafter() const {
            return crafter;
        }
        const recipe *get_chosen() const {
            return chosen;
        }
        int get_batch_size() const {
            return manual_batch;
        }

    protected:
        void draw_controls() override;
        cataimgui::bounds get_bounds() override;

    private:
        // --- Core state ---
        Character *crafter;
        const recipe *chosen = nullptr;
        bool done = false;
        bool camp_crafting;
        temp_crafting_inventory *inventory_override;
        const recipe_subset *available_recipes;
        std::vector<Character *> crafting_group;
        int crafter_i;

        // --- Recipe list ---
        std::vector<const recipe *> current;
        std::vector<int> indent_vec;
        std::vector<availability> available;
        int line = 0;
        int num_recipe = 0;
        size_t num_hidden = 0;

        // --- Tab state ---
        std::vector<std::string> crafting_cats;
        tab_list tab;
        tab_list subtab;
        std::string filterstring;

        // --- Mode flags ---
        bool recalc = true;
        bool keepline = false;
        bool batch = false;
        int batch_line = 0;
        int manual_batch = 1;
        bool show_hidden = false;
        bool is_wide = false;

        // --- Scroll state ---
        int line_item_info_popup = 0;
        int embedded_item_scroll_dummy = 0;
        cataimgui::scroll recipe_info_scroll = cataimgui::scroll::none;
        cataimgui::scroll item_info_scroll = cataimgui::scroll::none;

        // --- Pending UI intents ---
        int pending_tab_index = -1;
        int pending_subtab_index = -1;
        int pending_line_click = -1;
        int pending_batch_delta = 0;
        bool pending_enter_batch = false;
        bool pending_exit_batch = false;
        std::vector<quality_requirement> pending_quality_providers;
        bool need_scroll_to_selected = false;
        bool need_scroll_to_selected_recipe_details = false;

        // One-frame flags: force ImGui to select a specific tab, then clear.
        bool force_select_tab = true;
        bool force_select_subtab = true;

        // --- Input context ---
        const input_context *ctxt_ptr = nullptr;

        // --- Keybinding footer ---
        std::string keybinding_tips;

        // --- Unread tracking ---
        bool highlight_unread;
        bool unread_recipes_first = false;
        bool recalc_unread;
        bool user_moved_line = false;
        int last_line = -1;
        bool just_toggled_unread = false;
        std::map<std::string, bool> is_cat_unread;
        std::map<std::string, std::map<std::string, bool>> is_subcat_unread;
        bool is_filtered_unread = false;

        // --- Caches ---
        std::map<character_id, std::map<const recipe *, availability>> guy_availability_cache;
        std::map<const recipe *, availability> *availability_cache;
        std::unique_ptr<recipe_result_info_cache> result_info;
        std::unique_ptr<scoped_provider_quality_cache> quality_cache;
        std::unique_ptr<scoped_crafting_inventory_cache> inventory_cache;
        void reset_quality_cache() {
            quality_cache.reset();
            inventory_cache.reset();
            inventory_cache = std::make_unique<scoped_crafting_inventory_cache>(
                                  inventory_override ? *inventory_override : crafter->crafting_inventory() );
            quality_cache = std::make_unique<scoped_provider_quality_cache>(
                                inventory_override ? *inventory_override : crafter->crafting_inventory() );
        }
        std::map<std::pair<const recipe *, int>, crafting_component_groups> component_cache;
        std::map<std::pair<const recipe *, int>, int64_t> expected_time_cache;
        int64_t expected_time( const recipe &rec, int batch_size ) {
            const auto key = std::make_pair( &rec, batch_size );
            auto found = expected_time_cache.find( key );
            if( found == expected_time_cache.end() ) {
                found = expected_time_cache.emplace( key,
                                                     ccb::domains::character::expected_time_to_craft( *( crafter ), rec, batch_size ) ).first;
            }
            return found->second;
        }

        // --- Info panel expansion & keyboard navigation state ---
        crafting_info_panel_state info_panel;

        // Cached because get_byproducts() randomizes via item_group each call
        const recipe *cached_byproduct_recipe = nullptr;
        std::map<itype_id, int> cached_byproducts;

        // --- Info panel per-frame navigation counters ---
        int info_nav_count = 0;
        int info_nav_activated = -1;

        // --- Rendering helpers ---
        void draw_category_tabs();
        void draw_subcategory_tabs();
        void draw_recipe_list();
        void draw_recipe_info_panel();
        bool nav_clickable( const char *label, nc_color col );
        void draw_recipe_header_name( const recipe &recp );
        void draw_recipe_source_attribution( const recipe &recp, const availability &avail,
                                             float region_w );
        void draw_recipe_flavor_text( const recipe &recp, float region_w );
        void draw_recipe_summary_stats( const recipe &recp, int batch_size, float region_w );
        void draw_recipe_warnings( const recipe &recp, const availability &avail );
        void draw_practice_details( const recipe &recp );
        void draw_recipe_steps_section( const recipe &recp,
                                        const temp_crafting_inventory &crafting_inv,
                                        int batch_size );
        void draw_recipe_helpers_and_nested( const recipe &recp );
        void draw_modifier_table( const recipe &recp, const availability &avail, int batch_size );
        void draw_modifier_skills( const recipe &recp, float row_indent );
        void draw_modifier_proficiencies( const recipe &recp, const availability &avail,
                                          float row_indent );
        void draw_modifier_conditions( const recipe &recp, float row_indent );
        void draw_modifier_totals( const recipe &recp, int batch_size );
        void draw_requirement_tools( const requirement_data &req, const temp_crafting_inventory &inv,
                                     int batch_size, int group_offset );
        void draw_quality_requirement_row( const std::vector<quality_requirement> &qual_alts,
                                           const temp_crafting_inventory &crafting_inv );
        void draw_tool_requirement_group( const std::vector<tool_comp> &alts,
                                          const temp_crafting_inventory &crafting_inv,
                                          int batch_size, int global_gi );
        void draw_components( const recipe &rec, const temp_crafting_inventory &inv,
                              int batch_size, bool need_full_magazine );
        void draw_character_resources( const recipe &recp, int batch_size ) const;
        void draw_item_info_panel();
        void draw_status_header();
        void draw_hidden_count();
        void draw_keybinding_footer();
        void rebuild_keybinding_tips();

        // --- State management ---
        const recipe *selected_recipe() const {
            return ( !current.empty() && line >= 0 && static_cast<size_t>( line ) < current.size() )
                   ? current[line] : nullptr;
        }
        void recalculate_recipes();
        void recalculate_unread();
        void recalculate_category_unread( const std::string &cat );
        void invalidate_info_panels( const recipe *next_recipe );
        void apply_pending_ui_intents( std::string &action, bool previously_toggled_unread );
        bool handle_info_nav_action( const std::string &action );
        bool handle_list_navigation_action( const std::string &action,
                                            bool previously_toggled_unread,
                                            int scroll_rate, int recmax );
        void handle_confirm_action();
        void handle_choose_crafter_action();
        void handle_toggle_favorite_action();
        void handle_mark_all_recipes_read_action( input_context &ctxt );
        void handle_set_batch_size_action();
        void handle_crafting_command_action( const std::string &action, input_context &ctxt );
};

} // namespace ccb::legacy_frontends::menus::crafting_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_GUI_INTERNAL_H
