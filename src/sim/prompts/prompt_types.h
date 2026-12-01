#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_PROMPT_TYPES_H
#define CATA_SRC_SIM_PROMPTS_PROMPT_TYPES_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/handles.h"

class item_location;

namespace ccb::sim::prompts
{

constexpr int PROMPT_CANCEL = -1027;

using TurnInputSessionId = std::uint64_t;
using DialogueSessionId = std::uint64_t;
using ComputerTerminalSessionId = std::uint64_t;
using FrontendWindowsHandleId = std::uint64_t;

struct ScreenDims2D {
    int width = 0;
    int height = 0;
};

struct ScreenPos2D {
    int col = 0;
    int row = 0;
};

struct SelectedItemLocationRef {
    const item_location *loc = nullptr;
    int count = 0;
};

struct ColorAttrView {
    int color_pair_index = 0;
    bool is_bold = false;
    bool is_blink = false;
};

enum class AutodriveOverlayColor : std::uint8_t {
    red = 0,
    green,
    yellow,
    bright_yellow,
    cyan,
    white
};

enum class EntryAccentColor : std::uint8_t {
    none = 0,
    magenta,
    cyan,
    yellow,
    green,
    red
};

struct PromptMenuOption {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = auto-assign, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;
    std::string ctxt;
    std::string binding;
    int action_hotkey = -1;
    EntryAccentColor accent = EntryAccentColor::none;
    bool is_header = false;
    bool highlight_green = false;
    bool header_yellow = false;
    bool use_empty_input_event = false;

    PromptMenuOption() = default;
    PromptMenuOption( const int retval_, std::string id_, std::string label_,
                      const bool enabled_ = true, const int hotkey_ = -1,
                      std::string desc_ = {}, std::string col2_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ) {}
};

struct PromptMenuConfig {
    std::string title;
    std::string text;
    std::string footer_text;
    std::string input_category;
    bool allow_cancel = true;
    bool allow_anykey = false;
    bool desc_enabled = false;
    bool allow_disabled = false;
    bool hilight_disabled = false;
    int initial_selected = 0;
    std::optional<int> fallback_retval;
    std::vector<ccb::protocol::world_coord> points;
};

struct PromptTextInputConfig {
    std::string title;
    std::string label;
    std::string description;
    std::string default_value;
    std::string identifier;
    int width = 55;
    int max_length = 0;
    bool only_digits = false;
    bool desc_monofont = false;
    bool draw_border = true;
    bool prefer_imgui = false;
};

enum class ScriptedPromptKind : std::uint8_t {
    confirm_yn = 0,
    confirm_ynq,
    choose_option,
    popup_info,
    text_input,
    number_input
};

struct ScriptedPromptOption {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
};

struct ScriptedPromptCall {
    ScriptedPromptKind kind = ScriptedPromptKind::confirm_yn;
    std::string source;
    std::string title;
    std::string message;
    std::vector<ScriptedPromptOption> options;
    bool allow_cancel = true;
    std::string default_text;
    double default_number = 0.0;
};

struct ScriptedPromptDecision {
    bool handled = false;
    bool cancelled = false;
    bool accepted = false;
    int selected_retval = PROMPT_CANCEL;
    std::string selected_id;
    std::string text_value;
    double number_value = 0.0;
};

struct ScriptedPromptAuditEntry {
    std::uint64_t seq = 0;
    ScriptedPromptKind kind = ScriptedPromptKind::confirm_yn;
    std::string source;
    std::string title;
    std::string message;
    std::size_t option_count = 0;
    bool cancelled = false;
    bool accepted = false;
    int selected_retval = PROMPT_CANCEL;
    std::string selected_id;
};

enum class ScriptedFallbackPolicy : std::uint8_t {
    cancel = 0,
    accept_default,
    first_enabled
};

class IScriptedPromptDriver
{
    public:
        virtual ~IScriptedPromptDriver() = default;
        virtual ScriptedPromptDecision handle_prompt( const ScriptedPromptCall &call ) = 0;
};

class ScriptedPromptQueueDriver final : public IScriptedPromptDriver
{
    public:
        explicit ScriptedPromptQueueDriver(
            ScriptedFallbackPolicy fallback = ScriptedFallbackPolicy::cancel );

        void set_fallback_policy( const ScriptedFallbackPolicy policy ) noexcept {
            fallback_ = policy;
        }
        ScriptedFallbackPolicy fallback_policy() const noexcept {
            return fallback_;
        }

        void enqueue_decision( ScriptedPromptDecision decision );
        void clear_queue();
        std::size_t pending_queue_size() const noexcept {
            return queue_.size();
        }

        const std::vector<ScriptedPromptAuditEntry> &audit_log() const noexcept {
            return audit_;
        }
        void clear_audit() {
            audit_.clear();
        }

        ScriptedPromptDecision handle_prompt( const ScriptedPromptCall &call ) override;

    private:
        ScriptedFallbackPolicy fallback_;
        std::deque<ScriptedPromptDecision> queue_;
        std::vector<ScriptedPromptAuditEntry> audit_;
        std::uint64_t next_seq_ = 1;
};

class ScopedScriptedPromptDriver
{
    public:
        explicit ScopedScriptedPromptDriver( IScriptedPromptDriver *driver ) noexcept;
        ~ScopedScriptedPromptDriver() noexcept;
        ScopedScriptedPromptDriver( const ScopedScriptedPromptDriver & ) = delete;
        ScopedScriptedPromptDriver &operator=( const ScopedScriptedPromptDriver & ) = delete;

    private:
        IScriptedPromptDriver *prev_ = nullptr;
};

IScriptedPromptDriver *active_scripted_prompt_driver() noexcept;

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_PROMPT_TYPES_H
