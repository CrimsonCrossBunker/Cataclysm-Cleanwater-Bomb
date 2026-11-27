#include "domains/computer/computer_fsm.h"

#include <cstddef>

namespace ccb::domains::computer
{

namespace
{

constexpr int max_headless_computer_menu_iters = 64;

computer_menu_step make_main_menu_step( computer_menu_state &state,
        const computer_menu_context &ctx )
{
    state.phase = computer_menu_phase::main_menu;
    computer_menu_step step;
    step.kind = computer_step_kind::choose_menu;
    step.source_id = "computer_session::use";
    step.title = ctx.computer_name;
    step.menu_options = ctx.options;
    return step;
}

computer_menu_step finish_exit( computer_menu_state &state, const bool reset_term = true )
{
    state.phase = computer_menu_phase::exit_done;
    computer_menu_step step;
    step.kind = computer_step_kind::exit_done;
    step.reset_terminal = reset_term;
    return step;
}

} // namespace

computer_menu_step step_computer_menu(
    computer_menu_state &state,
    const computer_menu_context &ctx,
    const computer_reply_choice reply,
    const int selected_index )
{
    switch( state.phase ) {
        case computer_menu_phase::init: {
            if( ctx.security > 0 ) {
                if( ctx.attempt_blocked ) {
                    state.phase = computer_menu_phase::login_blocked_any;
                    computer_menu_step step;
                    step.kind = computer_step_kind::prompt_any;
                    step.source_id = "computer_session::login_blocked";
                    step.error_header = "access_blocked";
                    return step;
                }
                state.phase = computer_menu_phase::login_confirm;
                computer_menu_step step;
                step.kind = computer_step_kind::prompt_ynq;
                step.source_id = "computer_session::bypass_security";
                step.error_header = ctx.access_denied_msg;
                return step;
            }
            state.phase = computer_menu_phase::login_success_any;
            computer_menu_step step;
            step.kind = computer_step_kind::prompt_any;
            step.source_id = "computer_session::login_success";
            step.reset_terminal = true;
            return step;
        }

        case computer_menu_phase::login_blocked_any:
        case computer_menu_phase::login_denied_any:
        case computer_menu_phase::login_failed_any:
            return finish_exit( state, true );

        case computer_menu_phase::login_confirm: {
            if( reply == computer_reply_choice::quit ) {
                return finish_exit( state, true );
            }
            if( reply == computer_reply_choice::no ) {
                state.phase = computer_menu_phase::login_denied_any;
                computer_menu_step step;
                step.kind = computer_step_kind::prompt_any;
                step.source_id = "computer_session::shutting_down";
                return step;
            }
            if( reply == computer_reply_choice::yes ) {
                computer_menu_step step;
                step.kind = computer_step_kind::attempt_hack_main;
                step.source_id = "computer_session::hack_main";
                return step;
            }
            if( reply == computer_reply_choice::hack_ok ) {
                state.phase = computer_menu_phase::login_success_any;
                computer_menu_step step;
                step.kind = computer_step_kind::prompt_any;
                step.source_id = "computer_session::login_success";
                step.reset_terminal = true;
                return step;
            }
            if( reply == computer_reply_choice::hack_fail ) {
                if( !ctx.has_failures ) {
                    state.phase = computer_menu_phase::login_failed_any;
                    computer_menu_step step;
                    step.kind = computer_step_kind::prompt_any;
                    step.source_id = "computer_session::max_attempts";
                    return step;
                }
                state.phase = computer_menu_phase::exit_done;
                computer_menu_step step;
                step.kind = computer_step_kind::trigger_failure;
                step.reset_terminal = true;
                return step;
            }
            return finish_exit( state, true );
        }

        case computer_menu_phase::login_success_any: {
            return make_main_menu_step( state, ctx );
        }

        case computer_menu_phase::main_menu: {
            if( reply == computer_reply_choice::none ) {
                if( state.headless_iters >= max_headless_computer_menu_iters ) {
                    return finish_exit( state, true );
                }
                return make_main_menu_step( state, ctx );
            }
            if( reply == computer_reply_choice::cancel || selected_index < 0 ||
                static_cast<std::size_t>( selected_index ) >= ctx.options.size() ||
                !ctx.options[static_cast<std::size_t>( selected_index )].activatable ) {
                return finish_exit( state, true );
            }
            state.selected = selected_index;
            state.pending_option = selected_index;
            const int opt_sec =
                static_cast<std::size_t>( selected_index ) < ctx.option_securities.size()
                ? ctx.option_securities[static_cast<std::size_t>( selected_index )]
                : 0;
            if( opt_sec + ctx.alerts > 0 ) {
                state.phase = computer_menu_phase::option_confirm;
                computer_menu_step step;
                step.kind = computer_step_kind::prompt_ynq;
                step.source_id = "computer_session::hack_option";
                step.option_index = selected_index;
                step.option_security = opt_sec;
                step.reset_terminal = true;
                return step;
            }
            computer_menu_step step;
            step.kind = computer_step_kind::execute_action;
            step.option_index = selected_index;
            step.reset_terminal = true;
            return step;
        }

        case computer_menu_phase::option_confirm: {
            const int opt_idx = state.pending_option;
            const int opt_sec =
                opt_idx >= 0 && static_cast<std::size_t>( opt_idx ) < ctx.option_securities.size()
                ? ctx.option_securities[static_cast<std::size_t>( opt_idx )]
                : 0;
            if( reply == computer_reply_choice::yes ) {
                computer_menu_step step;
                step.kind = computer_step_kind::attempt_hack_option;
                step.option_index = opt_idx;
                step.option_security = opt_sec;
                return step;
            }
            if( reply == computer_reply_choice::hack_ok ) {
                state.phase = computer_menu_phase::main_menu;
                computer_menu_step step;
                step.kind = computer_step_kind::execute_action;
                step.option_index = opt_idx;
                step.reset_terminal = true;
                return step;
            }
            if( reply == computer_reply_choice::hack_fail ) {
                state.phase = computer_menu_phase::exit_done;
                computer_menu_step step;
                step.kind = computer_step_kind::trigger_failure;
                step.reset_terminal = true;
                return step;
            }
            return make_main_menu_step( state, ctx );
        }

        case computer_menu_phase::exit_done:
            return finish_exit( state, false );
    }
    return finish_exit( state, false );
}

} // namespace ccb::domains::computer
