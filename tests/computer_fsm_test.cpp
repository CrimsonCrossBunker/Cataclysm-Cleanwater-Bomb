#include "cata_catch.h"

#include <vector>

#include "domains/computer/computer_fsm.h"

using ccb::domains::computer::computer_menu_context;
using ccb::domains::computer::computer_menu_option_view;
using ccb::domains::computer::computer_menu_phase;
using ccb::domains::computer::computer_menu_state;
using ccb::domains::computer::computer_menu_step;
using ccb::domains::computer::computer_reply_choice;
using ccb::domains::computer::computer_step_kind;
using ccb::domains::computer::step_computer_menu;

TEST_CASE( "computer_fsm_handles_login_security_and_menu_transitions",
           "[computer_fsm][computer][refactor_safety]" )
{
    SECTION( "blocked attempt exits after prompt_any" ) {
        computer_menu_state state;
        computer_menu_context ctx;
        ctx.computer_name = "Lab Terminal";
        ctx.security = 3;
        ctx.attempt_blocked = true;

        const computer_menu_step s0 = step_computer_menu( state, ctx );
        CHECK( state.phase == computer_menu_phase::login_blocked_any );
        CHECK( s0.kind == computer_step_kind::prompt_any );

        const computer_menu_step s1 = step_computer_menu( state, ctx );
        CHECK( state.phase == computer_menu_phase::exit_done );
        CHECK( s1.kind == computer_step_kind::exit_done );
    }

    SECTION( "secured login bypass -> hack fail with failures triggers failure" ) {
        computer_menu_state state;
        computer_menu_context ctx;
        ctx.security = 4;
        ctx.access_denied_msg = "Access Denied";
        ctx.has_failures = true;

        const computer_menu_step s0 = step_computer_menu( state, ctx );
        REQUIRE( state.phase == computer_menu_phase::login_confirm );
        REQUIRE( s0.kind == computer_step_kind::prompt_ynq );

        const computer_menu_step s1 = step_computer_menu( state, ctx, computer_reply_choice::yes );
        REQUIRE( s1.kind == computer_step_kind::attempt_hack_main );

        const computer_menu_step s2 = step_computer_menu( state, ctx, computer_reply_choice::hack_fail );
        CHECK( state.phase == computer_menu_phase::exit_done );
        CHECK( s2.kind == computer_step_kind::trigger_failure );
    }

    SECTION( "secured login bypass -> hack fail without failures exits cleanly" ) {
        computer_menu_state state;
        computer_menu_context ctx;
        ctx.security = 4;
        ctx.has_failures = false;

        REQUIRE( step_computer_menu( state, ctx ).kind == computer_step_kind::prompt_ynq );
        REQUIRE( step_computer_menu( state, ctx, computer_reply_choice::yes ).kind ==
                 computer_step_kind::attempt_hack_main );
        const computer_menu_step s2 = step_computer_menu( state, ctx, computer_reply_choice::hack_fail );
        REQUIRE( state.phase == computer_menu_phase::login_failed_any );
        REQUIRE( s2.kind == computer_step_kind::prompt_any );

        const computer_menu_step s3 = step_computer_menu( state, ctx );
        CHECK( state.phase == computer_menu_phase::exit_done );
        CHECK( s3.kind == computer_step_kind::exit_done );
    }

    SECTION( "unlocked option executes directly and secured option asks to hack" ) {
        computer_menu_state state;
        computer_menu_context ctx;
        ctx.computer_name = "Research PC";
        ctx.security = 0;
        ctx.options = {
            computer_menu_option_view{ 0, true, "Read logs" },
            computer_menu_option_view{ 1, true, "Unlock vault" },
            computer_menu_option_view{ 2, false, "Disabled action (UNAVAILABLE)" },
        };
        ctx.option_securities = { 0, 5, 0 };

        REQUIRE( step_computer_menu( state, ctx ).kind == computer_step_kind::prompt_any );
        const computer_menu_step m0 = step_computer_menu( state, ctx );
        REQUIRE( state.phase == computer_menu_phase::main_menu );
        REQUIRE( m0.kind == computer_step_kind::choose_menu );
        REQUIRE( m0.menu_options.size() == 3 );

        // Unlocked option executes immediately.
        const computer_menu_step act0 = step_computer_menu(
                                            state, ctx, computer_reply_choice::select_index, 0 );
        CHECK( act0.kind == computer_step_kind::execute_action );
        CHECK( act0.option_index == 0 );
        CHECK( state.selected == 0 );

        // Returning to main menu works cleanly.
        const computer_menu_step m1 = step_computer_menu( state, ctx );
        REQUIRE( m1.kind == computer_step_kind::choose_menu );

        // Secured option requests hack confirmation.
        const computer_menu_step opt_ask = step_computer_menu(
                                               state, ctx, computer_reply_choice::select_index, 1 );
        REQUIRE( state.phase == computer_menu_phase::option_confirm );
        REQUIRE( opt_ask.kind == computer_step_kind::prompt_ynq );
        REQUIRE( opt_ask.option_security == 5 );

        const computer_menu_step opt_hack = step_computer_menu(
                                                state, ctx, computer_reply_choice::yes );
        REQUIRE( opt_hack.kind == computer_step_kind::attempt_hack_option );

        const computer_menu_step opt_exec = step_computer_menu(
                                                state, ctx, computer_reply_choice::hack_ok );
        CHECK( state.phase == computer_menu_phase::main_menu );
        CHECK( opt_exec.kind == computer_step_kind::execute_action );
        CHECK( opt_exec.option_index == 1 );

        // Unavailable or cancel selection exits cleanly.
        const computer_menu_step ex = step_computer_menu(
                                          state, ctx, computer_reply_choice::select_index, 2 );
        CHECK( state.phase == computer_menu_phase::exit_done );
        CHECK( ex.kind == computer_step_kind::exit_done );
    }
}
