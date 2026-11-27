#pragma once
#ifndef CATA_SRC_CORE_UI_PROMPT_HOOK_H
#define CATA_SRC_CORE_UI_PROMPT_HOOK_H

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace ccb::core
{

enum class ui_prompt_kind : std::uint8_t {
    confirm_yn = 0,
    confirm_ynq,
    choose_option,
    popup_info,
    text_input,
    number_input
};

struct ui_prompt_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
};

struct ui_prompt_call {
    ui_prompt_kind kind = ui_prompt_kind::confirm_yn;
    std::string source;
    std::string title;
    std::string message;
    std::vector<ui_prompt_option> options;
    bool allow_cancel = true;
    std::string default_text;
    double default_number = 0.0;
};

struct ui_prompt_decision {
    bool handled = false;
    bool cancelled = false;
    bool accepted = false;
    int selected_retval = -1;
    std::string selected_id;
    std::string text_value;
    double number_value = 0.0;
};

struct ui_prompt_audit_entry {
    std::uint64_t seq = 0;
    ui_prompt_kind kind = ui_prompt_kind::confirm_yn;
    std::string source;
    std::string title;
    std::string message;
    std::size_t option_count = 0;
    bool cancelled = false;
    bool accepted = false;
    int selected_retval = -1;
    std::string selected_id;
};

enum class ui_prompt_fallback_policy : std::uint8_t {
    cancel = 0,
    accept_default,
    first_enabled
};

class ui_prompt_handler_iface
{
    public:
        virtual ~ui_prompt_handler_iface() = default;
        virtual ui_prompt_decision handle_prompt( const ui_prompt_call &call ) = 0;
};

class scripted_ui_prompt_handler final : public ui_prompt_handler_iface
{
    public:
        explicit scripted_ui_prompt_handler(
            ui_prompt_fallback_policy fallback = ui_prompt_fallback_policy::cancel );

        void set_fallback_policy( ui_prompt_fallback_policy policy ) noexcept {
            fallback_ = policy;
        }
        ui_prompt_fallback_policy fallback_policy() const noexcept {
            return fallback_;
        }

        void enqueue_decision( ui_prompt_decision decision );
        void clear_queue();
        std::size_t pending_queue_size() const noexcept {
            return queue_.size();
        }

        const std::vector<ui_prompt_audit_entry> &audit_log() const noexcept {
            return audit_;
        }
        void clear_audit() {
            audit_.clear();
        }

        ui_prompt_decision handle_prompt( const ui_prompt_call &call ) override;

    private:
        ui_prompt_fallback_policy fallback_;
        std::deque<ui_prompt_decision> queue_;
        std::vector<ui_prompt_audit_entry> audit_;
        std::uint64_t next_seq_ = 1;
};

class scoped_ui_prompt_hook
{
    public:
        explicit scoped_ui_prompt_hook( ui_prompt_handler_iface *handler ) noexcept;
        ~scoped_ui_prompt_hook() noexcept;
        scoped_ui_prompt_hook( const scoped_ui_prompt_hook & ) = delete;
        scoped_ui_prompt_hook &operator=( const scoped_ui_prompt_hook & ) = delete;

    private:
        ui_prompt_handler_iface *prev_ = nullptr;
};

bool has_active_ui_prompt_hook() noexcept;
ui_prompt_decision dispatch_ui_prompt( const ui_prompt_call &call );

std::optional<bool> try_headless_confirm_yn( const std::string &source,
        const std::string &message );
std::optional<int> try_headless_choose( const std::string &source,
                                        const std::string &title,
                                        const std::vector<ui_prompt_option> &options,
                                        bool allow_cancel = true );
bool try_headless_notify_popup( const std::string &source, const std::string &message );
std::optional<std::string> try_headless_text_input( const std::string &source,
        const std::string &title,
        const std::string &default_text = "" );
std::optional<double> try_headless_number_input( const std::string &source,
        const std::string &title,
        double default_number = 0.0 );

} // namespace ccb::core

#endif // CATA_SRC_CORE_UI_PROMPT_HOOK_H
