#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_HELPERS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_HELPERS_H

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "sim/prompts/dialogue_prompt_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/prompts/movement_prompt_port.h"
#include "sim/prompts/prompt_types.h"

class Character;
class dialogue_window;
class game;

namespace ccb::legacy_frontends::menus
{

bool is_prompt_headless();

bool confirm_yn( const char *source, const std::string &msg );
int confirm_ynq( const char *source, const std::string &msg );
bool notify_popup( const char *source, const std::string &msg, int flags = 0,
                   bool headless_add_msg = false, bool headless_warning = false );

std::optional<int> try_choose_headless_menu(
    const char *source, const std::string &prompt,
    const std::vector<ccb::sim::prompts::PromptMenuOption> &options,
    bool allow_cancel = true,
    bool skip_headers = false,
    bool fallback_desc_label = false,
    bool validate_choice = true );

int choose_menu( const char *source,
                 const ccb::sim::prompts::PromptMenuConfig &config,
                 const std::vector<ccb::sim::prompts::PromptMenuOption> &options,
                 int *out_selected = nullptr,
                 int *out_fselected = nullptr,
                 std::string *out_ret_act = nullptr,
                 bool redraw_before = false,
                 bool validate_headless_choice = true );

int choose_label( const char *source, const std::string &title,
                  const std::vector<std::string> &labels,
                  const std::vector<std::string> &ids = {},
                  bool allow_cancel = true,
                  bool set_both_title_and_text = false );

int choose_point_menu( const char *source, const std::string &title,
                       const std::vector<std::string> &labels,
                       const std::vector<tripoint_bub_ms> &locations,
                       bool set_menu_text = false );

int choose_point_menu( const char *source,
                       const ccb::sim::prompts::PromptMenuConfig &config,
                       const std::vector<ccb::sim::prompts::PromptMenuOption> &options,
                       const std::vector<tripoint_bub_ms> &locations );

std::optional<int> prompt_int( const char *source, const std::string &title, int default_val,
                               int width = 34, const std::string &desc = {},
                               bool round_headless = false );

std::optional<int> prompt_int_labeled( const char *source, int width, int default_val,
                                       const std::string &label, const std::string &desc = {} );

std::optional<int> prompt_query_int( const char *source, const std::string &msg,
                                     bool show_default = false, int default_val = 0,
                                     bool clamp_non_negative = false );

std::optional<std::string> prompt_text( const char *source,
                                        const ccb::sim::prompts::PromptTextInputConfig &config );

std::optional<std::string> prompt_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, int max_length = 0,
    bool only_digits = false, bool desc_monofont = false );

int prompt_getkey( const char *source, const std::string &msg );
void wait_any_key();
bool navigate_list( const std::string &action, int &val, int page_delta, int size, bool wrap );

void copy_text_to_clipboard( const std::string &text );
void with_gameplay_static_popup( const std::string &msg, const std::function<void()> &fn,
                                 bool on_top = false, bool wait_msg = false );
void show_gameplay_wait_spinner( const std::string &msg );
void show_gameplay_progress_popup( game &g_inst, const std::string &wait_message );
void reset_gameplay_wait_popup( game &g_inst );
void show_gameplay_wait_overlay( game &g_inst, const std::string &wait_message );

std::unique_ptr<ccb::sim::prompts::IScopedBannerHandle> make_legacy_item_banner(
    const std::string &initial_msg );
std::unique_ptr<ccb::sim::prompts::IScopedStatusPopupHandle> make_legacy_status_popup();
std::unique_ptr<ccb::sim::prompts::IScopedUiGuardHandle> make_legacy_deathcam_popup(
    const std::string &msg );
std::unique_ptr<ccb::sim::prompts::IScopedUiGuardHandle> make_legacy_world_gen_wait(
    const std::string &msg );

// Specialized interactive legacy dialogs (used by legacy_prompt_ports*.cpp)
std::string prompt_combat_filter_imgui( const char *source, int width,
                                        const std::string &default_val,
                                        const std::string &label,
                                        const std::string &identifier = {} );
std::string prompt_slow_weapon_warning( const char *source, const std::string &msg );
void open_debug_mode_menu();

bool confirm_water_affect_items( const ccb::sim::prompts::WaterAffectPromptData &data );
bool confirm_non_hostile_melee( const ccb::sim::prompts::NonHostileMeleePrompt &prompt,
                                const std::function<bool()> &still_distracted );
std::optional<bool> query_reprogram_manhack_menu( const std::string &title,
        const std::string &opt_label );
std::optional<tripoint_bub_ms> select_point_menu( const tripoint_bub_ms &origin,
        const std::vector<tripoint_bub_ms> &pts, bool up );
bool query_vertical_move_options(
    const std::string &title,
    const std::vector<ccb::sim::prompts::VerticalPromptOptionView> &options,
    const std::function<bool()> &unchanged,
    const std::function<bool( const std::string & )> &char_confirm,
    const std::function<bool()> &resolve_unwield,
    ccb::sim::prompts::VerticalPromptDecision &out_decision );
std::optional<tripoint_rel_ms> prompt_push_direction( const std::string &msg,
        bool allow_vertical = false );
bool run_autopeek_prompt( const std::function<bool()> &look_around_fn );

int choose_spellbook_spell( const char *source, const std::string &title,
                            const std::vector<std::string> &spell_ids,
                            const std::vector<ccb::sim::prompts::PromptMenuOption> &options );
void browse_item_descriptions( const char *menu_source, const char *desc_source,
                               const std::string &title,
                               const std::vector<std::string> &labels,
                               const std::vector<std::string> &descriptions );
std::string prompt_yes_no_always_never( const char *source, const std::string &msg,
                                        bool force_capital_yn );
std::string prompt_friends_me_cancel( const char *source, const std::string &msg );

void show_dialogue_static_popup( const std::string &message, bool on_top = true );
std::optional<tripoint_bub_ms> prompt_dialogue_look_around(
    bool center_on_player, const tripoint_bub_ms &center, bool allow_z );
std::optional<tripoint_bub_ms> prompt_dialogue_target_los(
    const tripoint_abs_ms &origin_abs, int range );
std::optional<tripoint_abs_omt> prompt_dialogue_omt_point(
    const std::string &message, const tripoint_abs_omt &target_pos, int distance );

int prompt_terminal_ynq(
    const char *source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal );
bool wait_terminal_any_key( const char *source, const std::string &msg,
                            const std::function<void()> &redraw_terminal );
std::optional<tripoint_abs_omt> prompt_gameplay_omt_point(
    const std::string &message, int z_level = 0 );
std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase );
void prompt_portal_storm_ack( const std::string &text );
void show_blood_test_results( const std::vector<std::string> &effect_descriptions,
                              const std::vector<nc_color> &colors );
void show_gameplay_scrollable_text( const std::string &title, const std::string &text );

std::shared_ptr<dialogue_window> active_mp_dialogue_window();

ccb::sim::prompts::MpDialoguePromptResult run_active_mp_dialogue_prompt_ui(
    bool is_computer,
    bool is_not_conversation,
    const std::string &remote_name,
    const std::string &speaker_name,
    const std::vector<ccb::sim::prompts::MpDialoguePromptOption> &options,
    const std::function<bool()> &is_avatar_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_HELPERS_H
