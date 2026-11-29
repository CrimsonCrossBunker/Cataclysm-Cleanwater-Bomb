#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_GAMEPLAY_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_GAMEPLAY_PROMPT_PORT_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

namespace ccb::sim::prompts
{

struct GameplayMessageView {
    std::string text_with_count;
    std::string elapsed_clipped;
    int color_pair_index = 0;
    bool is_bold = false;
    bool is_blink = false;
    int type = 0;
    bool is_recent = false;
    bool in_cooldown = false;
};

class IScopedStatusPopupHandle
{
    public:
        virtual ~IScopedStatusPopupHandle() = default;
        virtual void update( const std::string &msg, bool pump_events = false ) = 0;
};

class IScopedUiGuardHandle
{
    public:
        virtual ~IScopedUiGuardHandle() = default;
};

class ScopedGameplayStatusPopup
{
    public:
        ScopedGameplayStatusPopup();
        ~ScopedGameplayStatusPopup();
        ScopedGameplayStatusPopup( const ScopedGameplayStatusPopup & ) = delete;
        ScopedGameplayStatusPopup &operator=( const ScopedGameplayStatusPopup & ) = delete;

        void update( const std::string &msg, bool pump_events = false );

    private:
        std::unique_ptr<IScopedStatusPopupHandle> handle_;
};

class ScopedGameplayDeathcamPopup
{
    public:
        explicit ScopedGameplayDeathcamPopup( const std::string &msg );
        ~ScopedGameplayDeathcamPopup();
        ScopedGameplayDeathcamPopup( const ScopedGameplayDeathcamPopup & ) = delete;
        ScopedGameplayDeathcamPopup &operator=( const ScopedGameplayDeathcamPopup & ) = delete;

    private:
        std::unique_ptr<IScopedUiGuardHandle> handle_;
};

class ScopedGameplayWorldGenWait
{
    public:
        explicit ScopedGameplayWorldGenWait( const std::string &msg );
        ~ScopedGameplayWorldGenWait();
        ScopedGameplayWorldGenWait( const ScopedGameplayWorldGenWait & ) = delete;
        ScopedGameplayWorldGenWait &operator=( const ScopedGameplayWorldGenWait & ) = delete;

    private:
        std::unique_ptr<IScopedUiGuardHandle> handle_;
};

class IGameplayPromptPort
{
    public:
        virtual ~IGameplayPromptPort() = default;

        virtual bool confirm_gameplay_yn( const char *source, const std::string &msg ) = 0;
        virtual int confirm_gameplay_ynq( const char *source, const std::string &msg ) = 0;
        virtual bool notify_gameplay_popup(
            const char *source, const std::string &msg, int flags ) = 0;
        virtual bool notify_gameplay_popup_getkey(
            const char *source, const std::string &msg ) = 0;
        virtual bool notify_gameplay_popup_ontop(
            const char *source, const std::string &msg ) = 0;

        virtual int choose_gameplay_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options,
            int *out_selected, std::string *out_ret_act ) = 0;
        virtual int choose_gameplay_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &ids, bool allow_cancel ) = 0;
        virtual int choose_gameplay_point_menu(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<ccb::protocol::world_coord> &locations ) = 0;
        virtual int choose_gameplay_point_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options,
            const std::vector<ccb::protocol::world_coord> &locations ) = 0;

        virtual std::optional<int> prompt_gameplay_int(
            const char *source, const std::string &title, int default_val,
            int width, const std::string &desc ) = 0;
        virtual std::optional<int> prompt_gameplay_int_labeled(
            const char *source, int width, int default_val,
            const std::string &label, const std::string &desc ) = 0;
        virtual std::optional<int> prompt_gameplay_query_int(
            const char *source, const std::string &msg,
            bool show_default, int default_val ) = 0;
        virtual std::optional<std::string> prompt_gameplay_text(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual int prompt_gameplay_getkey( const char *source, const std::string &msg ) = 0;

        virtual int prompt_terminal_ynq(
            const char *source, const std::string &formatted_text,
            const std::function<void( const std::string & )> &print_prompt,
            const std::function<void()> &redraw_terminal ) = 0;
        virtual bool wait_terminal_any_key(
            const char *source, const std::string &msg,
            const std::function<void()> &redraw_terminal ) = 0;

        virtual std::optional<ccb::protocol::world_coord> prompt_gameplay_omt_point(
            const std::string &message, int z_level ) = 0;
        virtual void wait_gameplay_any_key() = 0;
        virtual bool navigate_gameplay_list(
            const std::string &action, int &val, int page_delta, int size, bool wrap ) = 0;

        virtual std::string prompt_cancel_activity_or_ignore(
            const std::string &text, const std::string &stop_phrase ) = 0;
        virtual void prompt_portal_storm_ack( const std::string &text ) = 0;

        virtual void with_gameplay_static_popup(
            const std::string &msg, const std::function<void()> &fn,
            bool on_top, bool wait_msg ) = 0;
        virtual void show_gameplay_wait_spinner( const std::string &msg ) = 0;
        virtual void show_gameplay_scrollable_text(
            const std::string &title, const std::string &text ) = 0;
        virtual void copy_text_to_clipboard( const std::string &text ) = 0;

        virtual void redraw_gameplay_ui() = 0;
        virtual void redraw_invalidated_gameplay_ui() = 0;
        virtual int gameplay_ui_stack_depth() = 0;

        virtual void show_messages_dialog_view(
            const std::vector<GameplayMessageView> &history_newest_first,
            const std::vector<std::pair<int, const char *>> &msg_types,
            bool log_from_top ) = 0;

        virtual std::unique_ptr<IScopedStatusPopupHandle> make_status_popup() = 0;
        virtual std::unique_ptr<IScopedUiGuardHandle> make_deathcam_popup(
            const std::string &msg ) = 0;
        virtual std::unique_ptr<IScopedUiGuardHandle> make_world_gen_wait(
            const std::string &msg ) = 0;
};

bool confirm_gameplay_yn( const char *source, const std::string &msg );
int confirm_gameplay_ynq( const char *source, const std::string &msg );
bool notify_gameplay_popup( const char *source, const std::string &msg, int flags = 0 );
bool notify_gameplay_popup_getkey( const char *source, const std::string &msg );
bool notify_gameplay_popup_ontop( const char *source, const std::string &msg );

int choose_gameplay_menu( const char *source, const PromptMenuConfig &config,
                          const std::vector<PromptMenuOption> &options,
                          int *out_selected = nullptr,
                          std::string *out_ret_act = nullptr );
int choose_gameplay_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids = {},
                           bool allow_cancel = true );
int choose_gameplay_point_menu(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<ccb::protocol::world_coord> &locations );
int choose_gameplay_point_menu(
    const char *source, const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options,
    const std::vector<ccb::protocol::world_coord> &locations );

std::optional<int> prompt_gameplay_int(
    const char *source, const std::string &title, int default_val,
    int width = 34, const std::string &desc = {} );
std::optional<int> prompt_gameplay_int_labeled(
    const char *source, int width, int default_val,
    const std::string &label, const std::string &desc = {} );
std::optional<int> prompt_gameplay_query_int(
    const char *source, const std::string &msg, bool show_default = false,
    int default_val = 0 );
std::optional<std::string> prompt_gameplay_text(
    const char *source, const PromptTextInputConfig &config );
std::optional<std::string> prompt_gameplay_text(
    const char *source, const std::string &title,
    const std::string &default_val = {}, int width = 55,
    const std::string &desc = {}, int max_length = 0,
    bool only_digits = false );
std::optional<std::string> prompt_gameplay_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, int max_length = 0,
    bool only_digits = false, bool desc_monofont = false );
int prompt_gameplay_getkey( const char *source, const std::string &msg );

int prompt_terminal_ynq(
    const char *source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal );
bool wait_terminal_any_key( const char *source, const std::string &msg,
                            const std::function<void()> &redraw_terminal );

std::optional<ccb::protocol::world_coord> prompt_gameplay_omt_point(
    const std::string &message, int z_level = 0 );
void wait_gameplay_any_key();
bool navigate_gameplay_list( const std::string &action, int &val, int page_delta, int size,
                             bool wrap );

std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase );
void prompt_portal_storm_ack( const std::string &text );

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    bool on_top = false, bool wait_msg = false );
void show_gameplay_wait_spinner( const std::string &msg );
void show_gameplay_scrollable_text( const std::string &title, const std::string &text );
void copy_text_to_clipboard( const std::string &text );

void redraw_gameplay_ui();
void redraw_invalidated_gameplay_ui();
int gameplay_ui_stack_depth();

void show_messages_dialog_view(
    const std::vector<GameplayMessageView> &history_newest_first,
    const std::vector<std::pair<int, const char *>> &msg_types,
    bool log_from_top );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_GAMEPLAY_PROMPT_PORT_H
