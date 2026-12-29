#pragma once
#ifndef CATA_SRC_ANDROID_NATIVE_UI_H
#define CATA_SRC_ANDROID_NATIVE_UI_H

#include <string>

#if defined(__ANDROID__)
    #include <optional>
    #include <vector>
#endif

namespace android_native_ui
{
std::string sanitize_dialog_text( const std::string &text );
std::string format_list_header( const std::string &title, const std::string &text );
std::string format_list_entry( const std::string &txt, const std::string &ctxt,
                               const std::string &desc, bool desc_enabled );

struct native_list_eligibility {
    bool native_ui_enabled = false;
    bool has_entries = false;
    bool has_desired_bounds = false;
    bool has_callback = false;
    bool has_additional_actions = false;
    bool allow_anykey = false;
    bool allow_additional = false;
    bool has_categories = false;
    bool allow_disabled = false;
    bool allow_cancel = true;
    bool has_footer_text = false;
};

bool can_use_native_single_choice_list( const native_list_eligibility &cfg ) noexcept;

#if defined(__ANDROID__)
void show_android_hud_manager();

std::optional<std::string> text_input( const std::string &title,
                                       const std::string &initial_value,
                                       int max_length = 0 );

int single_choice_list( const std::string &header,
                        const std::vector<std::string> &options,
                        const std::vector<bool> &enabled );
#endif
} // namespace android_native_ui

#endif // CATA_SRC_ANDROID_NATIVE_UI_H
