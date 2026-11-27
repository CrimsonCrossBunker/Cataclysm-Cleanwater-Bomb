#pragma once
#ifndef CATA_SRC_DOMAINS_COMPUTER_COMPUTER_FSM_H
#define CATA_SRC_DOMAINS_COMPUTER_COMPUTER_FSM_H

#include <string>
#include <vector>

namespace ccb::domains::computer
{

enum class computer_menu_phase {
    init = 0,
    login_blocked_any,
    login_confirm,
    login_denied_any,
    login_failed_any,
    login_success_any,
    main_menu,
    option_confirm,
    exit_done,
};

struct computer_menu_option_view {
    int index = 0;
    bool activatable = false;
    std::string label;
};

struct computer_menu_context {
    std::string computer_name;
    std::string access_denied_msg;
    int security = 0;
    bool attempt_blocked = false;
    bool has_failures = false;
    int alerts = 0;
    std::vector<computer_menu_option_view> options;
    std::vector<int> option_securities;
};

struct computer_menu_state {
    computer_menu_phase phase = computer_menu_phase::init;
    int selected = 0;
    int pending_option = -1;
    int headless_iters = 0;
};

enum class computer_step_kind {
    prompt_any = 0,
    prompt_ynq,
    choose_menu,
    attempt_hack_main,
    attempt_hack_option,
    execute_action,
    trigger_failure,
    exit_done,
};

enum class computer_reply_choice {
    none = 0,
    yes,
    no,
    quit,
    hack_ok,
    hack_fail,
    select_index,
    cancel,
};

struct computer_menu_step {
    computer_step_kind kind = computer_step_kind::exit_done;
    std::string source_id;
    std::string title;
    std::string message;
    std::string error_header;
    bool reset_terminal = false;
    int option_index = -1;
    int option_security = 0;
    std::vector<computer_menu_option_view> menu_options;
};

computer_menu_step step_computer_menu(
    computer_menu_state &state,
    const computer_menu_context &ctx,
    computer_reply_choice reply = computer_reply_choice::none,
    int selected_index = -1 );

} // namespace ccb::domains::computer

#endif // CATA_SRC_DOMAINS_COMPUTER_COMPUTER_FSM_H
