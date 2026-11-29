#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "sim/prompts/prompt_port_registry.h"

class Character {};
class item {};
class vehicle {};
struct computer_terminal_window {};

namespace
{

using namespace ccb::sim::prompts;
using ccb::protocol::world_coord;

void check_impl( const bool cond, const char *expr, const int line )
{
    if( !cond ) {
        std::fprintf( stderr, "sim_prompts_test failed at line %d: %s\n", line, expr );
        std::abort();
    }
}

#define CHECK( expr ) check_impl( ( expr ), #expr, __LINE__ )

class MockCombatPromptPort final : public ICombatPromptPort
{
    public:
        int confirm_calls = 0;
        int choose_calls = 0;
        int redraw_calls = 0;

        bool confirm_combat_yn( const char * /*source*/, const std::string & /*msg*/ ) override {
            ++confirm_calls;
            return true;
        }
        void notify_combat_popup( const char * /*source*/, const std::string & /*msg*/ ) override {}
        int choose_combat_menu( const char * /*source*/, const PromptMenuConfig & /*config*/,
                                const std::vector<PromptMenuOption> & /*options*/ ) override {
            ++choose_calls;
            return 42;
        }
        int choose_combat_label( const char * /*source*/, const std::string & /*title*/,
                                 const std::vector<std::string> & /*labels*/,
                                 const bool /*allow_cancel*/ ) override {
            return 1;
        }
        std::string prompt_combat_filter_text(
            const char * /*source*/, const int /*width*/, const std::string & /*default_val*/,
            const std::string & /*label*/, const std::string & /*identifier*/ ) override {
            return "mock_filter";
        }
        std::string prompt_slow_weapon_warning(
            const char * /*source*/, const std::string & /*msg*/ ) override {
            return "QUIT";
        }
        void open_debug_mode_menu() override {}
        void redraw_combat_ui() override {
            ++redraw_calls;
        }
};

class MockStatusPopupHandle final : public IScopedStatusPopupHandle
{
    public:
        explicit MockStatusPopupHandle( std::vector<std::string> &updates_out ) :
            updates_( updates_out ) {}

        void update( const std::string &msg, const bool /*pump_events*/ ) override {
            updates_.push_back( msg );
        }

    private:
        std::vector<std::string> &updates_;
};

class MockUiGuardHandle final : public IScopedUiGuardHandle
{
    public:
        explicit MockUiGuardHandle( int &active_count ) :
            active_count_( active_count ) {
            ++active_count_;
        }
        ~MockUiGuardHandle() override {
            --active_count_;
        }

    private:
        int &active_count_;
};

class MockGameplayPromptPort final : public IGameplayPromptPort
{
    public:
        int static_popup_calls = 0;
        int guard_balance = 0;
        std::vector<std::string> status_updates;

        bool confirm_gameplay_yn( const char * /*source*/, const std::string & /*msg*/ ) override {
            return true;
        }
        int confirm_gameplay_ynq( const char * /*source*/, const std::string & /*msg*/ ) override {
            return 0;
        }
        bool notify_gameplay_popup(
            const char * /*source*/, const std::string & /*msg*/, const int /*flags*/ ) override {
            return true;
        }
        bool notify_gameplay_popup_getkey(
            const char * /*source*/, const std::string & /*msg*/ ) override {
            return true;
        }
        bool notify_gameplay_popup_ontop(
            const char * /*source*/, const std::string & /*msg*/ ) override {
            return true;
        }
        int choose_gameplay_menu(
            const char * /*source*/, const PromptMenuConfig & /*config*/,
            const std::vector<PromptMenuOption> & /*options*/,
            int *const out_selected, std::string *const out_ret_act ) override {
            if( out_selected != nullptr ) {
                *out_selected = 1;
            }
            if( out_ret_act != nullptr ) {
                *out_ret_act = "CONFIRM";
            }
            return 7;
        }
        int choose_gameplay_label(
            const char * /*source*/, const std::string & /*title*/,
            const std::vector<std::string> & /*labels*/,
            const std::vector<std::string> & /*ids*/, const bool /*allow_cancel*/ ) override {
            return 0;
        }
        int choose_gameplay_point_menu(
            const char * /*source*/, const std::string & /*title*/,
            const std::vector<std::string> & /*labels*/,
            const std::vector<world_coord> & /*locations*/ ) override {
            return 0;
        }
        int choose_gameplay_point_menu(
            const char * /*source*/, const PromptMenuConfig & /*config*/,
            const std::vector<PromptMenuOption> & /*options*/,
            const std::vector<world_coord> & /*locations*/ ) override {
            return 0;
        }
        std::optional<int> prompt_gameplay_int(
            const char * /*source*/, const std::string & /*title*/, const int default_val,
            const int /*width*/, const std::string & /*desc*/ ) override {
            return default_val;
        }
        std::optional<int> prompt_gameplay_int_labeled(
            const char * /*source*/, const int /*width*/, const int default_val,
            const std::string & /*label*/, const std::string & /*desc*/ ) override {
            return default_val;
        }
        std::optional<int> prompt_gameplay_query_int(
            const char * /*source*/, const std::string & /*msg*/,
            const bool /*show_default*/, const int default_val ) override {
            return default_val;
        }
        std::optional<std::string> prompt_gameplay_text(
            const char * /*source*/, const PromptTextInputConfig &config ) override {
            return config.default_value;
        }
        int prompt_gameplay_getkey( const char * /*source*/, const std::string & /*msg*/ ) override {
            return 'y';
        }
        int prompt_terminal_ynq(
            const char * /*source*/, const std::string & /*formatted_text*/,
            const std::function<void( const std::string & )> & /*print_prompt*/,
            const std::function<void()> & /*redraw_terminal*/ ) override {
            return 0;
        }
        bool wait_terminal_any_key(
            const char * /*source*/, const std::string & /*msg*/,
            const std::function<void()> & /*redraw_terminal*/ ) override {
            return true;
        }
        std::optional<world_coord> prompt_gameplay_omt_point(
            const std::string & /*message*/, const int /*z_level*/ ) override {
            return world_coord{ 1, 2, 0 };
        }
        void wait_gameplay_any_key() override {}
        bool navigate_gameplay_list(
            const std::string & /*action*/, int & /*val*/, const int /*page_delta*/,
            const int /*size*/, const bool /*wrap*/ ) override {
            return false;
        }
        std::string prompt_cancel_activity_or_ignore(
            const std::string & /*text*/, const std::string & /*stop_phrase*/ ) override {
            return "IGNORE";
        }
        void prompt_portal_storm_ack( const std::string & /*text*/ ) override {}
        void with_gameplay_static_popup(
            const std::string & /*msg*/, const std::function<void()> &fn,
            const bool /*on_top*/, const bool /*wait_msg*/ ) override {
            ++static_popup_calls;
            if( fn ) {
                fn();
            }
        }
        void show_gameplay_wait_spinner( const std::string & /*msg*/ ) override {}
        void show_gameplay_scrollable_text(
            const std::string & /*title*/, const std::string & /*text*/ ) override {}
        void copy_text_to_clipboard( const std::string & /*text*/ ) override {}
        void redraw_gameplay_ui() override {}
        void redraw_invalidated_gameplay_ui() override {}
        int gameplay_ui_stack_depth() override {
            return 3;
        }
        void show_messages_dialog_view(
            const std::vector<GameplayMessageView> & /*history_newest_first*/,
            const std::vector<std::pair<int, const char *>> & /*msg_types*/,
            const bool /*log_from_top*/ ) override {}
        std::unique_ptr<IScopedStatusPopupHandle> make_status_popup() override {
            return std::make_unique<MockStatusPopupHandle>( status_updates );
        }
        std::unique_ptr<IScopedUiGuardHandle> make_deathcam_popup(
            const std::string & /*msg*/ ) override {
            return std::make_unique<MockUiGuardHandle>( guard_balance );
        }
        std::unique_ptr<IScopedUiGuardHandle> make_world_gen_wait(
            const std::string & /*msg*/ ) override {
            return std::make_unique<MockUiGuardHandle>( guard_balance );
        }
};

class MockGameplayBridgePort final : public IGameplayBridgePort
{
    public:
        int guard_balance = 0;
        int autodrive_calls = 0;
        int dims_calls = 0;

        void show_gameplay_progress_popup( game & /*g*/, const std::string & /*msg*/ ) override {}
        void reset_gameplay_wait_popup( game & /*g*/ ) override {}
        void show_gameplay_wait_overlay( game & /*g*/, const std::string & /*msg*/ ) override {}
        bool is_imgui_clear_pending() override {
            return false;
        }
        ScreenDims2D gameplay_terrain_window_dims() override {
            ++dims_calls;
            return ScreenDims2D{ 120, 40 };
        }
        bool has_gameplay_pixel_minimap() override {
            return true;
        }
        void refresh_gameplay_pixel_minimap( const bool /*clear*/ ) override {}
        void init_curses_interface_bridge() override {}
        void shutdown_curses_interface_bridge() override {}
        void set_curses_cursor_visibility_bridge( const int /*visibility*/ ) override {}
        void refresh_frontend_invalidated_bridge() override {}
        void initialize_imgui_frontend_bridge() override {}
        bool has_curses_screen_bridge() override {
            return true;
        }
        bool supports_256_colors_bridge() override {
            return true;
        }
        void init_curses_color_pairs_bridge() override {}
        void set_imgui_alloced_pair_count_bridge( const int /*count*/ ) override {}
        void reset_imgui_client_bridge() override {}
        void prime_imgui_frame_bridge() override {}
        bool show_debug_error_prompt_ui(
            const std::string & /*rep*/, const std::string & /*err*/,
            const std::string & /*ins*/ ) override {
            return true;
        }
        int autodrive_overlay_color_code( const AutodriveOverlayColor c ) override {
            ++autodrive_calls;
            return static_cast<int>( c ) + 1;
        }
        void show_blood_test_results(
            const std::vector<std::string> & /*desc*/,
            const std::vector<ColorAttrView> & /*cols*/ ) override {}
        void show_auto_pickup_rule_matches_ui(
            const std::string & /*rule*/,
            const std::vector<std::string> & /*items*/ ) override {}
        std::unique_ptr<IScopedUiGuardHandle> make_main_ui_bridge() override {
            return std::make_unique<MockUiGuardHandle>( guard_balance );
        }
        std::unique_ptr<IScopedUiGuardHandle> make_computer_terminal_ui(
            computer_terminal_window & /*win*/, std::function<void()> on_redraw ) override {
            if( on_redraw ) {
                on_redraw();
            }
            return std::make_unique<MockUiGuardHandle>( guard_balance );
        }
        game_frontend_windows *create_game_frontend_windows() override {
            return nullptr;
        }
        void destroy_game_frontend_windows( game_frontend_windows * /*win*/ ) override {}
        void draw_scent_map_on_terrain(
            game & /*g*/, const scent_map & /*s*/, const int /*div*/,
            const world_coord & /*c*/ ) override {}
        void draw_terrain_printz(
            game & /*g*/, const ScreenPos2D & /*p*/, const ColorAttrView & /*fg*/,
            const std::string & /*t*/ ) override {}
        void draw_terrain_putch(
            game & /*g*/, const ScreenPos2D & /*p*/, const ColorAttrView & /*fg*/,
            const int /*ch*/ ) override {}
        void draw_terrain_putch(
            game & /*g*/, const ScreenPos2D & /*p*/, const ColorAttrView & /*fg*/,
            const std::string & /*ch*/ ) override {}
        void draw_terrain_creature_2d(
            game & /*g*/, const Creature & /*c*/, const ScreenPos2D & /*o*/,
            const bool /*inv*/ ) override {}
        void draw_terrain_creature_3d(
            game & /*g*/, const Creature & /*c*/, const world_coord & /*o*/,
            const bool /*inv*/ ) override {}
        void draw_terrain_highlight_tile(
            game & /*g*/, const map & /*h*/, const world_coord & /*p*/,
            const std::optional<world_coord> & /*c*/ ) override {}
        std::optional<world_coord> get_terrain_mouse_coordinates(
            const game & /*g*/, const input_context & /*ctxt*/, const ScreenPos2D & /*off*/,
            const bool /*center*/ ) override {
            return std::nullopt;
        }
};

class MockCampMissionPromptPort final : public ICampMissionPromptPort
{
    public:
        int option_calls = 0;

        std::string select_camp_option_by_id(
            const std::vector<std::pair<std::string, std::string>> &id_and_labels,
            const std::string & /*option*/ ) override {
            ++option_calls;
            return id_and_labels.empty() ? std::string() : id_and_labels.front().first;
        }
        int choose_camp_crafter(
            const std::vector<const npc *> & /*assigned_npcs*/,
            const recipe & /*making*/ ) override {
            return 0;
        }
        bool negotiate_camp_recruit_offer(
            const basecamp & /*camp*/, const npc & /*recruit*/,
            int & /*appeal*/, int & /*food_desire*/ ) override {
            return true;
        }
        void select_basecamp_equipment_into(
            const basecamp & /*c*/, const std::function<bool( const item_location & )> & /*f*/,
            const std::string & /*t*/, const std::string & /*col*/, const std::string & /*e*/,
            const std::function<void( const item_location &, int )> & /*emit*/ ) override {}
        void select_give_basecamp_equipment_into(
            basecamp & /*c*/, Character * /*pc*/,
            const std::function<bool( const item_location & )> & /*f*/,
            const std::string & /*m*/, const std::string & /*t*/,
            std::int64_t & /*vol*/, std::int64_t & /*mass*/,
            const std::function<void( const item_location &, int )> & /*emit*/ ) override {}
        void select_get_basecamp_equipment_into(
            basecamp & /*c*/, tinymap * /*bay*/, const world_coord & /*tgt*/, Character * /*pc*/,
            const std::function<bool( const item_location & )> & /*f*/,
            const std::string & /*m*/, const std::string & /*t*/,
            std::int64_t & /*vol*/, std::int64_t & /*mass*/,
            const std::function<void( const item_location &, int )> & /*emit*/ ) override {}
        void run_basecamp_player_eats_meal( basecamp & /*camp*/ ) override {}
        void run_basecamp_worker_assignment_ui( basecamp & /*camp*/ ) override {}
        void run_basecamp_job_assignment_ui( basecamp & /*camp*/ ) override {}
        bool display_and_choose_mission_opts(
            mission_data & /*k*/, const world_coord & /*p*/, const std::string & /*r*/,
            const std::string & /*t*/ ) override {
            return true;
        }
        std::optional<int> companion_choose_by_skills(
            const std::vector<std::pair<std::string, int>> & /*skills*/,
            const bool /*silent*/ ) override {
            return 77;
        }
};

class MockScriptingPromptPort final : public IScriptingPromptPort
{
    public:
        int confirm_calls = 0;

        std::optional<world_coord> choose_scripting_map_square(
            const world_coord &c, const std::string & /*m*/, const bool /*v*/ ) override {
            return c;
        }
        std::optional<world_coord> choose_scripting_visible_map_square(
            const std::string & /*m*/, const int /*r*/ ) override {
            return std::nullopt;
        }
        std::optional<std::pair<world_coord, world_coord>> choose_scripting_area(
            const world_coord & /*c*/, const std::string & /*m*/, const bool /*v*/ ) override {
            return std::nullopt;
        }
        std::optional<world_coord> choose_scripting_overmap_point(
            const std::string & /*m*/, const world_coord & /*c*/,
            const std::optional<int> & /*d*/ ) override {
            return std::nullopt;
        }
        bool confirm_scripting_interaction(
            const char * /*s*/, const std::string & /*m*/ ) override {
            ++confirm_calls;
            return true;
        }
        std::optional<std::string> prompt_scripting_text_input(
            const char * /*s*/, const PromptTextInputConfig &spec ) override {
            return spec.default_value;
        }
        std::optional<int> prompt_scripting_number_input(
            const char * /*s*/, const std::string & /*d*/, const int def ) override {
            return def;
        }
        int choose_scripting_menu(
            const char * /*s*/, const PromptMenuConfig & /*c*/,
            const std::vector<PromptMenuOption> & /*o*/ ) override {
            return 1;
        }
        int choose_scripting_simple_menu(
            const char * /*s*/, const std::string & /*t*/,
            const std::vector<std::string> & /*l*/, const bool /*a*/ ) override {
            return 0;
        }
        void notify_scripting_popup( const char * /*s*/, const std::string & /*m*/ ) override {}
        void choose_scripting_inventory_item_into(
            Character & /*w*/, const std::string & /*t*/,
            const std::function<bool( const item_location & )> & /*f*/,
            item_location & /*o*/ ) override {}
        void choose_scripting_inventory_items_into(
            Character & /*w*/, const std::string & /*t*/,
            const std::function<bool( const item_location & )> & /*f*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void choose_scripting_map_inventory_items_into(
            Character & /*w*/, const std::string & /*t*/,
            const std::vector<world_coord> & /*p*/, const bool /*acc*/, const bool /*mult*/,
            const std::function<bool( const item_location & )> & /*f*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void canvas_draw_rect_ui(
            float, float, float, float, float, float, float, float ) override {}
        void canvas_draw_text_ui(
            float, float, const std::string &, float, float, float, float ) override {}
        bool canvas_draw_sprite_ui(
            const std::string &, float, float, float, float ) override {
            return true;
        }
        bool canvas_draw_button_ui(
            const std::string &, const std::string &, float, float, float, float, bool ) override {
            return false;
        }
        bool canvas_ui_available() override {
            return true;
        }
        bool run_platform_canvas_window_ui(
            const std::string &, int, int, bool, const std::string &,
            const ScriptingCanvasFrameCallback & ) override {
            return true;
        }
        void presentation_notice_ui( const char * /*s*/, const std::string & /*m*/ ) override {}
        int presentation_notice_any_key_ui(
            const char * /*s*/, const std::string & /*m*/ ) override {
            return ' ';
        }
        int presentation_notice_top_ui( const char * /*s*/, const std::string & /*m*/ ) override {
            return ' ';
        }
        int presentation_notice_large_ui(
            const char * /*s*/, const std::string & /*m*/ ) override {
            return ' ';
        }
        bool presentation_confirm_ui( const char * /*s*/, const std::string & /*q*/ ) override {
            return true;
        }
        int presentation_choose_ui(
            const char * /*s*/, const std::string & /*p*/,
            const std::vector<ScriptingPresentationChoice> & /*c*/ ) override {
            return 0;
        }
        std::optional<std::string> presentation_input_text_ui(
            const char * /*s*/, const std::string & /*p*/, const std::string &init,
            const std::string & /*d*/, int, int, bool ) override {
            return init;
        }
        std::vector<const recipe *> recipes_from_category_by_id(
            const recipe_subset & /*r*/, const std::string & /*c*/,
            const std::string & /*s*/ ) override {
            return {};
        }
};

class MockInventoryPromptPort final : public IInventoryPromptPort
{
    public:
        int compare_calls = 0;
        int sort_armor_calls = 0;

        void inv_titled_menu_into(
            Character & /*y*/, const std::string & /*t*/,
            const std::string & /*n*/, item_location & /*o*/ ) override {}
        void inv_titled_filter_item_into(
            const std::function<bool( const item & )> & /*f*/,
            Character & /*y*/, const std::string & /*t*/, int,
            const std::string & /*n*/, item_location & /*o*/ ) override {}
        void inv_titled_filter_loc_into(
            const std::function<bool( const item_location & )> & /*f*/,
            Character & /*y*/, const std::string & /*t*/, int,
            const std::string & /*n*/, item_location & /*o*/ ) override {}
        void inv_titled_multi_filter_into(
            const std::function<bool( const item_location & )> & /*f*/,
            Character & /*y*/, const std::string & /*t*/, int,
            const std::string & /*n*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_common() override {}
        void inv_common_loc( item_location & /*l*/ ) override {}
        void inv_compare( const std::optional<world_coord> & /*o*/ ) override {}
        void inv_reassign_letter( item & /*i*/ ) override {}
        void inv_swap_letters() override {}
        bool inv_confirm_compare_items(
            const item & /*a*/, const item & /*b*/, const std::string & /*m*/ ) override {
            ++compare_calls;
            return true;
        }
        void inv_multidrop_into(
            Character & /*y*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_pickup_into(
            const std::vector<world_coord> & /*t*/,
            const std::vector<SelectedItemLocationRef> & /*s*/,
            Pickup::pick_info * /*i*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_smoke_food_into(
            Character & /*y*/, std::int64_t, std::int64_t,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_consume_into(
            const std::string & /*f*/, const item_location * /*c*/,
            item_location & /*o*/ ) override {}
        void inv_container_for_into(
            Character & /*y*/, const item & /*l*/, int,
            const item * /*a*/, item_location & /*o*/ ) override {}
        void inv_disassemble_into( Character & /*y*/, item_location & /*o*/ ) override {}
        void inv_gun_to_modify_into(
            Character & /*y*/, const item & /*g*/, item_location & /*o*/ ) override {}
        void inv_gunmod_to_remove_into(
            Character & /*y*/, item & /*g*/, item_location & /*o*/ ) override {}
        void inv_read_into( Character & /*y*/, item_location & /*o*/ ) override {}
        std::string inv_read_chapter_time(
            const Character & /*y*/, const item & /*b*/, const Character & /*r*/ ) override {
            return "5 m";
        }
        void inv_ereader_to_use_into( Character & /*y*/, item_location & /*o*/ ) override {}
        void inv_ebookread_into(
            Character & /*y*/, item_location & /*e*/, item_location & /*o*/ ) override {}
        void inv_ebooksave_into(
            Character & /*w*/, item_location & /*e*/,
            const std::function<void( const item_location &, int )> & /*em*/ ) override {}
        void inv_edevice_select_into(
            Character & /*w*/, item_location & /*u*/, bool, bool, bool, efile_action,
            const std::function<void( const item_location &, int )> & /*em*/ ) override {}
        void inv_efile_select_into(
            Character & /*w*/, item_location & /*u*/,
            const std::vector<item_location> & /*t*/, efile_action, bool,
            const std::function<void( const item_location &, int )> & /*em*/ ) override {}
        void inv_steal_into( Character & /*v*/, item_location & /*o*/ ) override {}
        void inv_use_into( item_location & /*o*/ ) override {}
        void inv_wield_into( item_location & /*o*/ ) override {}
        void inv_holster_into(
            const item_location & /*h*/,
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_insert_items( item_location & /*h*/ ) override {}
        void inv_unload_container_into(
            const std::function<void( const item_location &, int )> & /*e*/ ) override {}
        void inv_saw_barrel_into(
            Character & /*y*/, item & /*t*/, item_location & /*o*/ ) override {}
        void inv_saw_stock_into(
            Character & /*y*/, item & /*t*/, item_location & /*o*/ ) override {}
        void inv_pick_target_practice_gun_into(
            Character & /*y*/, item_location & /*o*/ ) override {}
        void inv_molle_attach_into(
            Character & /*y*/, item & /*t*/, item_location & /*o*/ ) override {}
        void inv_veh_tool_attach_into(
            Character & /*y*/, const std::string & /*v*/,
            const std::vector<std::string> & /*a*/, item_location & /*o*/ ) override {}
        void inv_wear_into(
            Character & /*y*/, const std::string & /*b*/, item_location & /*o*/ ) override {}
        void inv_take_off_into( item_location & /*o*/ ) override {}
        void inv_salvage_into(
            Character & /*y*/, const salvage_actor * /*a*/, item_location & /*o*/ ) override {}
        void inv_repair_into(
            Character & /*y*/, const repair_item_actor * /*a*/,
            const item * /*m*/, item_location & /*o*/ ) override {}
        void inv_install_bionic_into(
            Character & /*i*/, Character & /*p*/, Character & /*pa*/, bool,
            item_location & /*o*/ ) override {}
        void inv_change_sprite_into( Character & /*y*/, item_location & /*o*/ ) override {}
        bool inv_unload_into( Character & /*y*/, item_location & /*o*/ ) override {
            return true;
        }
        void inv_select_ammo_into(
            Character & /*y*/, const item_location & /*l*/, bool, bool,
            ccb::domains::items::ItemReloadOption & /*o*/ ) override {}
        void show_gunmod_ui(
            Character & /*w*/, const item_location & /*g*/, bool ) override {}
        void collect_trade_item_locations(
            Character & /*y*/, npc & /*t*/, trade_item_locations & /*o*/ ) override {}
        void run_trade_ui(
            Character & /*y*/, npc & /*t*/, int, const std::string & /*ti*/,
            trade_run_result & /*o*/ ) override {}
        void pocket_management_menu(
            const std::string & /*t*/,
            const std::vector<item_location> & /*o*/ ) override {}
        void favorite_settings_menu( const item_location & /*i*/ ) override {}
        void sort_armor_ui( Character & /*g*/ ) override {
            ++sort_armor_calls;
        }
        void create_advanced_inv() override {}
        void cancel_aim_processing() override {}
        void show_pet_equipment( monster & /*p*/ ) override {}
        void show_pet_transfer( monster & /*p*/ ) override {}
        char get_free_bionic_invlet( Character & /*p*/ ) override {
            return 'b';
        }
        const std::set<int> &reserved_spell_invlets() override {
            return reserved_;
        }

    private:
        std::set<int> reserved_{ 'z' };
};

class MockVehicleMapPromptPort final : public IVehicleMapPromptPort
{
    public:
        int choose_calls = 0;

        void run_veh_interact( map & /*h*/, vehicle & /*v*/, world_coord, int ) override {}
        std::optional<int> select_vehicle_part_index(
            map & /*h*/, const vehicle & /*v*/,
            const std::function<bool( const map &, const vehicle_part & )> & /*s*/,
            const std::string & /*t*/ ) override {
            return 3;
        }
        bool select_vehicle_service_action(
            map & /*h*/, vehicle & /*v*/, const std::vector<std::string> & /*a*/,
            const std::function<bool( const map &, const vehicle_part & )> & /*r*/,
            vehicle_service_selection & /*o*/ ) override {
            return false;
        }
        double query_vehicle_part_direction_on_veh_deg(
            map & /*h*/, const vehicle & /*t*/, const vpart_info & /*i*/,
            const std::optional<world_coord> & /*p*/ ) override {
            return 90.0;
        }
        double query_vehicle_part_direction_at_pos_deg(
            map & /*h*/, world_coord, const vpart_info & /*i*/, const double facing ) override {
            return facing + 45.0;
        }
        void orient_vehicle_part(
            map & /*h*/, vehicle * /*v*/, const vpart_info & /*i*/, int,
            const std::optional<world_coord> & /*p*/ ) override {}
        void act_vehicle_siphon( map & /*h*/, vehicle * /*v*/ ) override {}
        void change_vehicle_part_shape( map & /*h*/, vehicle & /*v*/, int ) override {}
        void run_veh_appliance_ui( map & /*h*/, vehicle & /*v*/, world_coord ) override {}
        void run_smart_controller_ui( bool &en, int &lo, int &hi ) override {
            en = true;
            lo = 20;
            hi = 80;
        }
        bool query_veh_menu( veh_menu & /*m*/ ) override {
            return true;
        }
        VehicleTileDecorationInfo query_vehicle_tile_decoration(
            const vehicle & /*v*/, world_coord ) override {
            return { true, false, false, "vp_frame" };
        }
        std::optional<world_coord> choose_adjacent_tile(
            const std::string & /*m*/, bool ) override {
            ++choose_calls;
            return world_coord{ 1, 2, 0 };
        }
        std::optional<world_coord> choose_adjacent_tile_from(
            const world_coord o, const std::string & /*m*/, bool ) override {
            return world_coord{ o.x + 1, o.y, o.z };
        }
        std::optional<world_coord> choose_direction_delta(
            const std::string & /*m*/, bool, bool ) override {
            return world_coord{ -1, 0, 0 };
        }
        std::optional<world_coord> choose_adjacent_highlight_action(
            map & /*h*/, const std::string & /*m*/, const std::string & /*f*/,
            action_id, bool, bool ) override {
            return world_coord{ 2, 3, 0 };
        }
        std::optional<world_coord> choose_adjacent_highlight_pred(
            map & /*h*/, const std::string & /*m*/, const std::string & /*f*/,
            const std::function<bool( world_coord )> & /*a*/, bool, bool ) override {
            return world_coord{ 3, 4, 0 };
        }
        std::optional<world_coord> choose_adjacent_highlight_from_pred(
            map & /*h*/, world_coord o, const std::string & /*m*/,
            const std::string & /*f*/,
            const std::function<bool( world_coord )> & /*a*/, bool, bool ) override {
            return o;
        }
        action_id get_movement_action_from_delta( world_coord, iso_rotate ) override {
            return static_cast<action_id>( 5 );
        }
        world_coord get_delta_from_movement_action( action_id, iso_rotate ) override {
            return world_coord{ 0, -1, 0 };
        }
        action_id handle_action_menu_ui( map & /*h*/ ) override {
            return static_cast<action_id>( 7 );
        }
        action_id handle_interact_menu_ui( map & /*h*/, world_coord ) override {
            return static_cast<action_id>( 8 );
        }
        action_id handle_main_menu_ui() override {
            return static_cast<action_id>( 9 );
        }
        void omap_display() override {}
        void omap_display_visible_weather() override {}
        void omap_force_quit() override {}
        std::optional<world_coord> omap_choose_point(
            const std::string & /*m*/, bool, int ) override {
            return world_coord{ 10, 20, 0 };
        }
        std::optional<world_coord> omap_choose_point_z(
            const std::string & /*m*/, const int z, bool, int ) override {
            return world_coord{ 10, 20, z };
        }
        std::optional<world_coord> omap_choose_point_from(
            const std::string & /*m*/, const world_coord o, bool, int ) override {
            return o;
        }
        void omap_range_mark(
            world_coord, int, bool, const std::string & /*m*/ ) override {}
        void omap_line_mark(
            world_coord, world_coord, bool, const std::string & /*m*/ ) override {}
        void omap_path_mark(
            const std::vector<world_coord> & /*p*/, bool,
            const std::string & /*m*/ ) override {}
        std::string query_oter_colorized_symbol(
            world_coord, oter_display_args & /*a*/,
            const oter_display_options & /*o*/, oter_display_lru * /*l*/ ) override {
            return "F";
        }
        std::string query_blended_omt_colorized_name(
            world_coord, om_vision_level ) override {
            return "forest";
        }
        void update_avatar_map_memory( map & /*h*/, avatar & /*y*/ ) override {}
        void place_construction_ui( const std::vector<std::string> & /*g*/ ) override {}
        std::optional<std::string> construction_menu_ui( bool ) override {
            return std::string( "constr_wall_wood" );
        }
        void display_zone_manager_ui(
            const std::shared_ptr<zone_edit_session> & /*d*/ ) override {}
        void display_zone_actions_ui(
            const std::shared_ptr<zone_edit_session> & /*d*/ ) override {}
        study_zone_ui_result query_study_zone_skills_ui(
            study_zone_options & /*o*/ ) override {
            return static_cast<study_zone_ui_result>( 1 );
        }
        void run_surroundings_menu(
            avatar & /*y*/, map & /*m*/, bool, int,
            const std::function<void( const std::function<std::optional<world_coord>()> & )> & /*a*/,
            const std::function<void( const view_action & )> & /*e*/ ) override {}
        void run_editmap_handle_action() override {}
};

void test_non_interactive_defaults()
{
    reset_all_prompt_ports();
    CHECK( !has_interactive_prompt_ports() );
    CHECK( combat_prompt_port() == nullptr );
    CHECK( movement_prompt_port() == nullptr );
    CHECK( crafting_prompt_port() == nullptr );
    CHECK( item_prompt_port() == nullptr );
    CHECK( iexamine_prompt_port() == nullptr );
    CHECK( dialogue_prompt_port() == nullptr );
    CHECK( gameplay_prompt_port() == nullptr );
    CHECK( gameplay_bridge_port() == nullptr );
    CHECK( camp_mission_prompt_port() == nullptr );
    CHECK( scripting_prompt_port() == nullptr );
    CHECK( inventory_prompt_port() == nullptr );
    CHECK( vehicle_map_prompt_port() == nullptr );

    CHECK( !confirm_combat_yn( "t", "q" ) );
    CHECK( !confirm_movement_yn( "t", "q" ) );
    CHECK( !confirm_crafting_yn( "t", "q" ) );
    CHECK( !confirm_item_yn( "t", "q" ) );
    CHECK( !confirm_iexamine_yn( "t", "q" ) );
    CHECK( !confirm_dialogue_yn( "t", "q" ) );
    CHECK( !confirm_mp_yn( "t", "q" ) );
    CHECK( !confirm_gameplay_yn( "t", "q" ) );
    CHECK( confirm_gameplay_ynq( "t", "q" ) == 2 );

    notify_combat_popup( "t", "msg" );
    notify_crafting_popup( "t", "msg", true );
    CHECK( !notify_item_popup( "t", "msg", false ) );
    notify_iexamine_popup( "t", "msg", false, true );
    notify_dialogue_popup( "t", "msg", 0 );
    notify_mp_popup( "t", "msg" );
    CHECK( !notify_gameplay_popup( "t", "msg", 0 ) );
    CHECK( !notify_gameplay_popup_getkey( "t", "msg" ) );
    CHECK( !notify_gameplay_popup_ontop( "t", "msg" ) );

    PromptMenuOption header_opt;
    header_opt.retval = 1;
    header_opt.id = "HDR";
    header_opt.label = "Header";
    header_opt.enabled = true;
    header_opt.is_header = true;

    const std::vector<PromptMenuOption> opts = {
        header_opt,
        PromptMenuOption{ 5, "DISABLED", "Disabled", false },
        PromptMenuOption{ 9, "SECOND", "Second", true },
        PromptMenuOption{ 12, "THIRD", "Third", true }
    };

    PromptMenuConfig cancel_cfg;
    cancel_cfg.title = "Pick one";
    cancel_cfg.allow_cancel = true;

    PromptMenuConfig required_cfg;
    required_cfg.title = "Must pick";
    required_cfg.allow_cancel = false;

    CHECK( choose_combat_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_combat_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_crafting_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_crafting_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_item_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_item_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_iexamine_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_iexamine_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_dialogue_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_dialogue_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_mp_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_mp_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_gameplay_menu( "t", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_gameplay_menu( "t", required_cfg, opts ) == 9 );
    CHECK( choose_gameplay_point_menu( "t", cancel_cfg, opts, {} ) == PROMPT_CANCEL );
    CHECK( choose_gameplay_point_menu( "t", required_cfg, opts, {} ) == 9 );

    const std::vector<std::string> labels = { "A", "B" };
    CHECK( choose_combat_label( "t", "L", labels, true ) == PROMPT_CANCEL );
    CHECK( choose_combat_label( "t", "L", labels, false ) == 0 );
    CHECK( choose_item_label( "t", "L", labels, true ) == PROMPT_CANCEL );
    CHECK( choose_item_label( "t", "L", labels, false ) == 0 );
    CHECK( choose_iexamine_label( "t", "L", labels ) == PROMPT_CANCEL );
    CHECK( choose_gameplay_label( "t", "L", labels, {}, true ) == PROMPT_CANCEL );
    CHECK( choose_gameplay_label( "t", "L", labels, {}, false ) == 0 );
    CHECK( choose_gameplay_label( "t", "Empty", {}, {}, false ) == PROMPT_CANCEL );

    CHECK( !select_movement_point( world_coord{ 0, 0, 0 }, {}, true ).has_value() );
    CHECK( !choose_adjacent_point( "Where?", false ).has_value() );
    CHECK( !prompt_push_direction( "Push?" ).has_value() );
    CHECK( !query_reprogram_manhack_menu( "Hack", "Reprogram" ).has_value() );
    CHECK( !run_autopeek_prompt( []() {
        return true;
    } ) );
    CHECK( !prompt_dialogue_look_around( true, world_coord{ 0, 0, 0 }, false ).has_value() );
    CHECK( !prompt_dialogue_target_los( world_coord{ 0, 0, 0 }, 5 ).has_value() );
    CHECK( !prompt_dialogue_omt_point( "Target", world_coord{ 0, 0, 0 }, 10 ).has_value() );
    CHECK( !prompt_gameplay_omt_point( "OMT", 0 ).has_value() );

    CHECK( prompt_yes_no_always_never( "t", "Ask", false ) == "NO" );
    CHECK( prompt_friends_me_cancel( "t", "Ask" ) == "CANCEL" );

    bool ran_popup_fn = false;
    with_gameplay_static_popup( "Working...", [&ran_popup_fn]() {
        ran_popup_fn = true;
    }, true, true );
    CHECK( ran_popup_fn );

    {
        ScopedItemBanner banner( "Banner 1" );
        banner.set_message( "Banner 2" );
        ScopedGameplayStatusPopup status;
        status.update( "Step 1", false );
        ScopedGameplayDeathcamPopup death( "Dead" );
        ScopedGameplayWorldGenWait wait( "Generating" );
    }

    CHECK( format_item_stat_ratio( 3, 10, nullptr ) == "3/10" );
    CHECK( format_item_stat_ratio( 3, 10, []( const int v ) {
        return std::to_string( v ) + "u";
    } ) == "3u/10u" );

    CHECK( gameplay_terrain_window_dims().width == 80 );
    CHECK( gameplay_terrain_window_dims().height == 24 );
    CHECK( !is_imgui_clear_pending() );
    CHECK( !has_gameplay_pixel_minimap() );
    CHECK( !has_curses_screen_bridge() );
    CHECK( !supports_256_colors_bridge() );
    CHECK( create_game_frontend_windows() == nullptr );
    CHECK( autodrive_overlay_color_code( AutodriveOverlayColor::red ) == 0 );
    CHECK( select_camp_option_by_id( { { "rec_a", "Recipe A" } }, "Build" ).empty() );
    CHECK( !companion_choose_by_skills( {}, false ).has_value() );
    CHECK( !confirm_scripting_interaction( "lua::ok", "Confirm?" ) );
    CHECK( choose_scripting_menu( "lua::menu", cancel_cfg, opts ) == PROMPT_CANCEL );
    CHECK( choose_scripting_menu( "lua::menu", required_cfg, opts ) == 9 );
    CHECK( choose_scripting_simple_menu( "lua::simple", "Title", labels, true ) == PROMPT_CANCEL );
    CHECK( choose_scripting_simple_menu( "lua::simple", "Title", labels, false ) == 0 );
    CHECK( presentation_choose_ui( "lua::pres", "Choose", {} ) == -1 );
    CHECK( !canvas_ui_available() );
    {
        ScopedMainUiBridge main_guard;
        computer_terminal_window dummy_term;
        ScopedComputerTerminalUi term_guard( dummy_term, []() {} );
    }

    item dummy_item_a;
    item dummy_item_b;
    Character dummy_char;
    vehicle dummy_veh;
    CHECK( !inv_confirm_compare_items( dummy_item_a, dummy_item_b, "Compare?" ) );
    CHECK( get_free_bionic_invlet( dummy_char ) == ' ' );
    CHECK( reserved_spell_invlets().empty() );
    CHECK( !choose_adjacent_tile( "Adj?", false ).has_value() );
    CHECK( !choose_direction_delta( "Dir?", false, false ).has_value() );
    CHECK( !omap_choose_point( "OM?", false, 10 ).has_value() );
    CHECK( !construction_menu_ui( false ).has_value() );
    CHECK( !query_vehicle_tile_decoration( dummy_veh, world_coord{ 0, 0, 0 } ).has_part );
}

void test_scripted_driver_and_scoping()
{
    reset_all_prompt_ports();
    CHECK( active_scripted_prompt_driver() == nullptr );

    ScriptedPromptQueueDriver outer( ScriptedFallbackPolicy::cancel );
    {
        ScopedScriptedPromptDriver outer_scope( &outer );
        CHECK( active_scripted_prompt_driver() == &outer );

        ScriptedPromptDecision yn_yes;
        yn_yes.accepted = true;
        outer.enqueue_decision( yn_yes );
        CHECK( confirm_combat_yn( "combat::hit", "Continue?" ) );

        ScriptedPromptDecision ynq_no;
        ynq_no.selected_id = "NO";
        ynq_no.selected_retval = 1;
        outer.enqueue_decision( ynq_no );
        CHECK( confirm_gameplay_ynq( "game::sleep", "Sleep?" ) == 1 );

        const std::vector<PromptMenuOption> menu_opts = {
            { 10, "DISABLED", "Disabled", false },
            { 20, "ALPHA", "Alpha", true },
            { 30, "BETA", "Beta", true }
        };
        PromptMenuConfig cfg;
        cfg.title = "Select option";
        cfg.allow_cancel = true;

        // Selecting enabled option by id works when selected_retval < 0.
        ScriptedPromptDecision pick_beta;
        pick_beta.accepted = true;
        pick_beta.selected_retval = -1;
        pick_beta.selected_id = "BETA";
        outer.enqueue_decision( pick_beta );
        CHECK( choose_item_menu( "item::pick", cfg, menu_opts ) == 30 );

        // Disabled retval and disabled id are both rejected to PROMPT_CANCEL.
        ScriptedPromptDecision pick_disabled_retval;
        pick_disabled_retval.accepted = true;
        pick_disabled_retval.selected_retval = 10;
        outer.enqueue_decision( pick_disabled_retval );
        CHECK( choose_crafting_menu( "craft::pick", cfg, menu_opts ) == PROMPT_CANCEL );

        ScriptedPromptDecision pick_disabled_id;
        pick_disabled_id.accepted = true;
        pick_disabled_id.selected_retval = -1;
        pick_disabled_id.selected_id = "DISABLED";
        outer.enqueue_decision( pick_disabled_id );
        CHECK( choose_dialogue_menu( "dlg::pick", cfg, menu_opts ) == PROMPT_CANCEL );

        // Queued text and int inputs.
        ScriptedPromptDecision txt_ok;
        txt_ok.accepted = true;
        txt_ok.text_value = "custom_name";
        outer.enqueue_decision( txt_ok );
        CHECK( prompt_iexamine_text( "iex::name", 20, "def", "Name" ) ==
               std::optional<std::string>( "custom_name" ) );

        ScriptedPromptDecision num_ok;
        num_ok.accepted = true;
        num_ok.number_value = 42.0;
        outer.enqueue_decision( num_ok );
        CHECK( prompt_item_int( "item::qty", "Amount", 10, 5 ) == std::optional<int>( 42 ) );

        CHECK( outer.pending_queue_size() == 0 );

        // Queue exhausted: cancel policy cancels interactive prompts and accepts popup_info.
        CHECK( !confirm_movement_yn( "move::pit", "Step in pit?" ) );
        CHECK( choose_iexamine_menu( "iex::empty", cfg, menu_opts ) == PROMPT_CANCEL );
        CHECK( notify_gameplay_popup( "game::notice", "Saved", 0 ) );
        CHECK( !prompt_gameplay_query_int( "game::count", "How many?", true, 7 ).has_value() );

        // Nested driver takes precedence and restores outer on exit.
        ScriptedPromptQueueDriver inner( ScriptedFallbackPolicy::accept_default );
        {
            ScopedScriptedPromptDriver inner_scope( &inner );
            CHECK( active_scripted_prompt_driver() == &inner );
            CHECK( confirm_dialogue_yn( "dlg::accept", "Proceed?" ) );
            CHECK( confirm_gameplay_ynq( "game::ynq", "Confirm?" ) == 0 );
            CHECK( choose_gameplay_menu( "game::pick", cfg, menu_opts ) == 20 );
            CHECK( prompt_crafting_text( "craft::txt", 20, "fallback_txt", "Label" ) ==
                   std::optional<std::string>( "fallback_txt" ) );
            CHECK( prompt_iexamine_query_int( "iex::int", "Number", 17 ) ==
                   std::optional<int>( 17 ) );
        }
        CHECK( active_scripted_prompt_driver() == &outer );
        CHECK( inner.audit_log().size() == 5 );

        // FallbackPolicy::first_enabled also selects first enabled option and default text/number.
        outer.set_fallback_policy( ScriptedFallbackPolicy::first_enabled );
        CHECK( choose_mp_menu( "mp::pick", cfg, menu_opts ) == 20 );
        CHECK( prompt_mp_text( "mp::name", 20, "Title", "mp_def" ) ==
               std::optional<std::string>( "mp_def" ) );
    }
    CHECK( active_scripted_prompt_driver() == nullptr );
    CHECK( outer.audit_log().size() == 13 );
    CHECK( outer.audit_log().front().seq == 1 );
    CHECK( outer.audit_log().front().source == "combat::hit" );
    CHECK( outer.audit_log().back().seq == 13 );
    CHECK( outer.audit_log().back().source == "mp::name" );
}

void test_mock_port_registration_and_override()
{
    reset_all_prompt_ports();
    MockCombatPromptPort mock_combat;
    MockGameplayPromptPort mock_gameplay;

    register_combat_prompt_port( &mock_combat );
    register_gameplay_prompt_port( &mock_gameplay );
    CHECK( has_interactive_prompt_ports() );
    CHECK( combat_prompt_port() == &mock_combat );
    CHECK( gameplay_prompt_port() == &mock_gameplay );

    CHECK( confirm_combat_yn( "c", "Attack?" ) );
    CHECK( mock_combat.confirm_calls == 1 );
    PromptMenuConfig cfg;
    CHECK( choose_combat_menu( "c", cfg, {} ) == 42 );
    CHECK( mock_combat.choose_calls == 1 );
    redraw_combat_ui();
    CHECK( mock_combat.redraw_calls == 1 );

    bool popup_fn_ran = false;
    with_gameplay_static_popup( "Busy", [&popup_fn_ran]() {
        popup_fn_ran = true;
    }, false, false );
    CHECK( popup_fn_ran );
    CHECK( mock_gameplay.static_popup_calls == 1 );
    CHECK( gameplay_ui_stack_depth() == 3 );

    {
        ScopedGameplayStatusPopup status;
        status.update( "working", false );
        ScopedGameplayDeathcamPopup death( "bye" );
        ScopedGameplayWorldGenWait gen( "gen" );
        CHECK( mock_gameplay.guard_balance == 2 );
    }
    CHECK( mock_gameplay.guard_balance == 0 );
    CHECK( mock_gameplay.status_updates.size() == 1 );
    CHECK( mock_gameplay.status_updates.front() == "working" );

    // Scripted driver overrides registered interactive ports while active.
    ScriptedPromptQueueDriver scripted( ScriptedFallbackPolicy::cancel );
    {
        ScopedScriptedPromptDriver guard( &scripted );
        CHECK( !confirm_combat_yn( "c", "Overridden?" ) );
        CHECK( choose_combat_menu( "c", cfg, { { 1, "ONE", "One", true } } ) == PROMPT_CANCEL );
        redraw_combat_ui();
        CHECK( mock_combat.confirm_calls == 1 );
        CHECK( mock_combat.choose_calls == 1 );
        CHECK( mock_combat.redraw_calls == 1 );
    }

    // After scripted scope ends, interactive ports resume receiving calls.
    CHECK( confirm_combat_yn( "c", "Resumed?" ) );
    CHECK( mock_combat.confirm_calls == 2 );

    reset_all_prompt_ports();
    CHECK( !has_interactive_prompt_ports() );
    CHECK( combat_prompt_port() == nullptr );
    CHECK( gameplay_prompt_port() == nullptr );
}

void test_extended_ports_scripted_and_mock()
{
    reset_all_prompt_ports();
    MockGameplayBridgePort mock_bridge;
    MockCampMissionPromptPort mock_camp;
    MockScriptingPromptPort mock_scripting;

    register_gameplay_bridge_port( &mock_bridge );
    register_camp_mission_prompt_port( &mock_camp );
    register_scripting_prompt_port( &mock_scripting );
    CHECK( has_interactive_prompt_ports() );
    CHECK( gameplay_bridge_port() == &mock_bridge );
    CHECK( camp_mission_prompt_port() == &mock_camp );
    CHECK( scripting_prompt_port() == &mock_scripting );

    const ScreenDims2D dims = gameplay_terrain_window_dims();
    CHECK( dims.width == 120 && dims.height == 40 );
    CHECK( mock_bridge.dims_calls == 1 );
    CHECK( autodrive_overlay_color_code( AutodriveOverlayColor::green ) == 2 );
    CHECK( mock_bridge.autodrive_calls == 1 );
    bool redrawn = false;
    {
        ScopedMainUiBridge main_guard;
        computer_terminal_window dummy_term;
        ScopedComputerTerminalUi term_guard( dummy_term, [&redrawn]() {
            redrawn = true;
        } );
        CHECK( mock_bridge.guard_balance == 2 );
    }
    CHECK( redrawn );
    CHECK( mock_bridge.guard_balance == 0 );

    const std::vector<std::pair<std::string, std::string>> camp_opts = {
        { "rec_1", "First" },
        { "rec_2", "Second" }
    };
    CHECK( select_camp_option_by_id( camp_opts, "Pick" ) == "rec_1" );
    CHECK( mock_camp.option_calls == 1 );
    CHECK( companion_choose_by_skills( {}, false ) == std::optional<int>( 77 ) );
    CHECK( confirm_scripting_interaction( "lua::confirm", "Proceed?" ) );
    CHECK( mock_scripting.confirm_calls == 1 );
    CHECK( canvas_ui_available() );

    // Scripted driver overrides camp/scripting ports cleanly.
    ScriptedPromptQueueDriver scripted( ScriptedFallbackPolicy::cancel );
    {
        ScopedScriptedPromptDriver guard( &scripted );
        CHECK( !canvas_ui_available() );

        ScriptedPromptDecision pick_second;
        pick_second.accepted = true;
        pick_second.selected_retval = 1;
        scripted.enqueue_decision( pick_second );
        CHECK( select_camp_option_by_id( camp_opts, "Pick" ) == "rec_2" );
        CHECK( select_camp_option_by_id( camp_opts, "Pick" ).empty() );
        CHECK( mock_camp.option_calls == 1 );

        CHECK( !confirm_scripting_interaction( "lua::confirm", "Overridden?" ) );
        CHECK( mock_scripting.confirm_calls == 1 );

        ScriptedPromptDecision pick_disabled;
        pick_disabled.accepted = true;
        pick_disabled.selected_retval = 0;
        scripted.enqueue_decision( pick_disabled );
        ScriptedPromptDecision pick_enabled;
        pick_enabled.accepted = true;
        pick_enabled.selected_retval = -1;
        pick_enabled.selected_id = "ch_ok";
        scripted.enqueue_decision( pick_enabled );

        const std::vector<ScriptingPresentationChoice> pres_choices = {
            { "ch_dis", "Disabled", "", false, std::nullopt },
            { "ch_ok", "Enabled", "Details", true, std::nullopt }
        };
        CHECK( presentation_choose_ui( "lua::pres", "Pick", pres_choices ) == -1 );
        CHECK( presentation_choose_ui( "lua::pres", "Pick", pres_choices ) == 1 );

        ScriptedPromptDecision txt_ok;
        txt_ok.accepted = true;
        txt_ok.text_value = "hero";
        scripted.enqueue_decision( txt_ok );
        PromptTextInputConfig spec;
        spec.label = "Name";
        spec.default_value = "anon";
        CHECK( prompt_scripting_text_input( "lua::txt", spec ) ==
               std::optional<std::string>( "hero" ) );

        ScriptedPromptDecision num_ok;
        num_ok.accepted = true;
        num_ok.number_value = 9.0;
        scripted.enqueue_decision( num_ok );
        CHECK( prompt_scripting_number_input( "lua::num", "Count", 1 ) ==
               std::optional<int>( 9 ) );
    }

    reset_all_prompt_ports();
    CHECK( !has_interactive_prompt_ports() );
    CHECK( gameplay_bridge_port() == nullptr );
    CHECK( camp_mission_prompt_port() == nullptr );
    CHECK( scripting_prompt_port() == nullptr );
    CHECK( inventory_prompt_port() == nullptr );
    CHECK( vehicle_map_prompt_port() == nullptr );
}

void test_inventory_and_vehicle_map_ports()
{
    reset_all_prompt_ports();
    MockInventoryPromptPort mock_inv;
    MockVehicleMapPromptPort mock_veh_map;
    register_inventory_prompt_port( &mock_inv );
    register_vehicle_map_prompt_port( &mock_veh_map );
    CHECK( has_interactive_prompt_ports() );
    CHECK( inventory_prompt_port() == &mock_inv );
    CHECK( vehicle_map_prompt_port() == &mock_veh_map );

    item dummy_a;
    item dummy_b;
    Character dummy_char;
    vehicle dummy_veh;

    CHECK( inv_confirm_compare_items( dummy_a, dummy_b, "Compare?" ) );
    CHECK( mock_inv.compare_calls == 1 );
    sort_armor_ui( dummy_char );
    CHECK( mock_inv.sort_armor_calls == 1 );
    CHECK( get_free_bionic_invlet( dummy_char ) == 'b' );
    CHECK( reserved_spell_invlets().count( 'z' ) == 1 );

    const std::optional<world_coord> adj = choose_adjacent_tile( "Adj?", false );
    CHECK( adj.has_value() && adj->x == 1 && adj->y == 2 && adj->z == 0 );
    CHECK( mock_veh_map.choose_calls == 1 );
    CHECK( construction_menu_ui( false ) == std::optional<std::string>( "constr_wall_wood" ) );
    const VehicleTileDecorationInfo deco =
        query_vehicle_tile_decoration( dummy_veh, world_coord{ 0, 0, 0 } );
    CHECK( deco.has_part && deco.tileset_id == "vp_frame" );

    bool sc_enabled = false;
    int sc_lo = 0;
    int sc_hi = 0;
    run_smart_controller_ui( sc_enabled, sc_lo, sc_hi );
    CHECK( sc_enabled && sc_lo == 20 && sc_hi == 80 );

    ScriptedPromptQueueDriver scripted( ScriptedFallbackPolicy::cancel );
    {
        ScopedScriptedPromptDriver guard( &scripted );
        CHECK( !inv_confirm_compare_items( dummy_a, dummy_b, "Overridden?" ) );
        CHECK( mock_inv.compare_calls == 1 );
        CHECK( !choose_adjacent_tile( "Overridden?", false ).has_value() );
        CHECK( mock_veh_map.choose_calls == 1 );
        CHECK( !construction_menu_ui( false ).has_value() );
    }

    reset_all_prompt_ports();
    CHECK( !has_interactive_prompt_ports() );
    CHECK( inventory_prompt_port() == nullptr );
    CHECK( vehicle_map_prompt_port() == nullptr );
}

} // namespace

int main()
{
    test_non_interactive_defaults();
    test_scripted_driver_and_scoping();
    test_mock_port_registration_and_override();
    test_extended_ports_scripted_and_mock();
    test_inventory_and_vehicle_map_ports();
    return 0;
}
